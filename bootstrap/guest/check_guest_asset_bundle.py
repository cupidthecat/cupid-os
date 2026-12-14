#!/usr/bin/env python3
## @file
#  @brief Rebuild the production asset objects in a single guest job.
"""Rebuild the kernel asset bundle and read back each object from an ISO."""

import argparse
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile

from check_guest_runtime import (
    BUILD,
    COMPILER_REAPED,
    ROOT,
    SEED_MANIFEST,
    compare_object_bundle,
    create_disk,
    read_homefs,
    run,
    write_homefs,
)
from source_iso import publish_command, stage_seed_pair, write_manifest
from tools.checkout_paths import guest_project_root


def asset_identity(source: str) -> str:
    """The guest installs app sources under /bin."""
    return source.removeprefix("src/apps/") if source.startswith("src/apps/bin/") else source


def production_assets(root: Path) -> dict[str, tuple[str, str]]:
    recipe = subprocess.run(["make", "--no-print-directory", "-n", "-W", "Makefile", "kernel/kernel.elf"],
                            cwd=root, check=True, capture_output=True, text=True, timeout=180)
    assets = {}
    for line in recipe.stdout.replace("\\\n", "").splitlines():
        _, marker, arguments = line.partition("--tool cupidobj -- ")
        if marker:
            command = shlex.split(arguments)
            if not command or command[0] not in ("wrap", "wrap-text"):
                continue
            if command == ["wrap", "kernel/smp_trampoline.bin", "--stem", "smp_trampoline",
                           "--section", ".rodata", "--readonly", "-o", "src/kernel/smp/smp_trampoline.o"]:
                continue
            if len(command) < 2:
                raise ValueError(f"missing asset source in {arguments}")
            mode, source = command[:2]
            identity = asset_identity(source)
            options = ["--identity", identity] if source != identity else []
            if command[2:-1] != [*options, "-o"] or (options and mode != "wrap-text"):
                raise ValueError(f"unexpected asset recipe {arguments}")
            obj = command[-1]
        elif " embed-jpeg " in line:
            arguments = line.partition(" embed-jpeg ")[2]
            command = shlex.split(arguments)
            if len(command) != 10 or command[::2] != [
                "--seed-manifest", "--root", "--seed-release", "--source", "--output"
            ]:
                raise ValueError(f"unexpected JPEG recipe {arguments}")
            mode, source, obj = "wrap-jpeg", command[7], command[9]
        else:
            continue
        for path in (source, obj):
            if Path(path).is_absolute() or not (root / path).resolve().is_relative_to(root):
                raise ValueError(f"asset recipe path leaves the build root: {path}")
        if obj in assets or not obj.endswith(".o"):
            raise ValueError(f"unexpected asset output {obj}")
        assets[obj] = (source, mode)
    if not assets:
        raise ValueError("no kernel asset recipes were found")
    return assets


def expected_bundle(root: Path, scratch: Path, members: dict[str, str], output: str) -> Path:
    fixtures = scratch / "fixtures"
    fixtures.mkdir(parents=True)
    for name, obj in members.items():
        shutil.copyfile(root / obj, fixtures / name)
    write_manifest(scratch / "manifest", members)
    stage_seed_pair(ROOT, scratch)
    publisher = ROOT / Path(SEED_MANIFEST).with_name("cupidbuild.elf")
    subprocess.run(publish_command(publisher, scratch, output), check=True, timeout=180)
    return scratch / output


def wrap_production_bundle(scratch: Path, root: Path, qemu: str,
                           timeout: float) -> dict[str, Path]:
    scratch.mkdir()
    assets = production_assets(root)
    members = {}
    manifest = []
    staged = []
    for index, (obj, (source, mode)) in enumerate(assets.items()):
        name = f"i{index:03}.o"
        input_alias = f"/in{index // 64}/i{index:03}"
        members[name] = obj
        manifest.extend((f"/disk{input_alias}", f"/{name}", mode, f"/{asset_identity(source)}"))
        staged.append(f"{root / source}:{input_alias}")
    reference = expected_bundle(root, scratch / "reference", members, "assets.iso")
    request = b"/home/assets.list\n/home/assets.iso\nwrap-bundle\n"
    homefs = scratch / "homefs.sys"
    write_homefs(homefs, ((b"cupidobj.job", request),
                          (b"assets.list", ("\n".join(manifest) + "\n").encode("ascii"))))
    disk = scratch / "bundle.img"
    worker = f"{BUILD / 'cupidobj-guest.elf'}:/o"
    create_disk(disk, f"{homefs}:/homefs.sys", worker, *staged, production_root=root)
    run("tools/gui_terminal_smoke.py", "--qemu", qemu, "--smp", "4", "--cpu", "max",
        "--nic", "e1000", "--timeout", str(timeout), "--key-pause", "0.5",
        "--require-command-completion", "--image", str(disk),
        "--log", str(BUILD / "kernel-asset-bundle.log"), "--command", "exec /disk/o",
        "--success-pattern", r"\[cupidobj-guest\] wrote /home/assets[.]iso" + COMPILER_REAPED)

    matched = compare_object_bundle(read_homefs(disk), scratch, reference,
                                    {name: root / obj for name, obj in members.items()})
    disk.unlink()
    print(f"All {len(members)} guest asset objects matched the checked kernel inputs.")
    return {obj: matched[name] for name, obj in members.items()}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--production-root", type=Path, default=ROOT)
    parser.add_argument("--qemu", default="qemu-system-i386")
    parser.add_argument("--timeout", type=float, default=600)
    args = parser.parse_args()
    root = guest_project_root(args.production_root.resolve())
    with tempfile.TemporaryDirectory(prefix="cupid-asset-bundle-") as temporary:
        wrap_production_bundle(Path(temporary) / "wrap", root, args.qemu, args.timeout)


if __name__ == "__main__":
    main()
