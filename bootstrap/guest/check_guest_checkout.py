#!/usr/bin/env python3
"""Check the guest source archive and boot an editable disk published by CupidBuild."""

import argparse
import re
import time
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile

from check_guest_runtime import (
    BUILD, BUILD_FAILURE_PATTERN, ROOT, compare_homefs_files, create_disk, homefs_files,
    read_disk_file, read_homefs, run, write_homefs,
)
from check_guest_source_plan import (
    WORK_DISK_FILES, WORK_DISK_MIB, WORK_DISK_PROJECT, checkout_files, work_disk_inventory,
    work_disk_tool_sources,
)
from check_guest_user_runtime import USER_OUTPUT, USER_PROJECT_FILES
from check_guest_kernel_plan import worker_publication
from export_guest_file import export_file
from tools.checkout_paths import guest_project_root, iso_fixture_root
from tools.gui_terminal_smoke import positive_delay


def check_native(scratch: Path) -> None:
    program = BUILD / "checkout-linux-contract.elf"
    project = scratch / "home/project"
    inventory = project / WORK_DISK_PROJECT / "files.lst"
    inventory.parent.mkdir(parents=True)
    output = project / "build/checkout.sys"
    output.parent.mkdir()
    files = {
        "alpha/data": bytes(range(256)) * 521,
        "beta/data": b"second directory",
        "alpha/empty": b"",
    }
    for name, value in files.items():
        path = project / name
        path.parent.mkdir(exist_ok=True)
        path.write_bytes(value)
    names = (*files, inventory.relative_to(project).as_posix())
    listed = ("\n".join(names) + "\n").encode("ascii")
    inventory.write_bytes(listed)
    expected = scratch / "expected.sys"
    write_homefs(expected, tuple((f"project/{name}".encode(), (project / name).read_bytes()) for name in names),
                 user_bin=True)
    result = subprocess.run([program, scratch], capture_output=True, check=True, timeout=60)
    if b"[checkout] wrote " not in result.stdout or output.read_bytes() != expected.read_bytes():
        raise ValueError(f"checkout differs from the HomeFS reference: {result.stdout!r}")
    for requested, options in (
        (listed, ["--fail-write"]), (b"alpha/\0data\n", []), (listed + b"missing\n", []),
        (listed + b"alpha/data\n", []), (listed + b"alpha/data/child\n", []),
        (b"../private\n", []), (b"build/checkout.sys\n", []), (b"alpha/data", []),
    ):
        inventory.write_bytes(requested)
        result = subprocess.run([program, scratch, *options], capture_output=True, check=True, timeout=60)
        if b"[checkout] could not publish " not in result.stdout or output.read_bytes() != expected.read_bytes():
            raise ValueError(f"rejected checkout changed the prior snapshot: {result.stdout!r}")
        if (output.parent / ".checkout-pending.sys").exists():
            raise ValueError("rejected checkout left a partial snapshot")
    print("The native worker reproduced the source archive and preserved it across eight rejected requests.")


def prepared_inputs(image: Path, scratch: Path) -> tuple[list[tuple[bytes, bytes]], list[str]]:
    payload = read_homefs(image)
    directory = f"project/{WORK_DISK_PROJECT.as_posix()}"
    inventory = f"{directory}/files.lst"
    prefix, size = homefs_files(payload, {inventory})[inventory]
    names = [f"project/{line}" for line in prefix.tobytes().ljust(size, b"\0").decode("ascii").splitlines()]
    selected = homefs_files(payload, set(names))
    files = []
    for name in names:
        prefix, size = selected[name]
        files.append((name.encode("ascii"), prefix.tobytes().ljust(size, b"\0")))
    prefix, size = selected[f"{directory}/publish/assets.lst"]
    staging = prefix.tobytes().ljust(size, b"\0").decode("ascii").splitlines()
    if staging[:4] != ["/home/project/build/checkout.sys", "/homefs.sys",
                       "/home/project/bootstrap/guest/selfhost/build/cupidbuild.elf", "/b"]:
        raise ValueError("work disk must stage the new checkout and the rebuilt worker")
    pairs = staging[4:]
    tools = work_disk_tool_sources()
    tool_pairs = [field for path, source in tools.items() for field in (source, path)]
    assets = []
    if any(path in tools for path in pairs[1::2]):
        if pairs[:len(tool_pairs)] != tool_pairs:
            raise ValueError("unexpected work disk tool list")
        for index, path in enumerate(tools):
            captured = scratch / f"tool-{index}"
            captured.write_bytes(read_disk_file(image, path))
            assets.append(f"{captured}:{path}")
        pairs = pairs[len(tool_pairs):]
    for index in range(0, len(pairs), 2):
        path = pairs[index].removeprefix("/disk")
        known = path in (f"/release/a{index // 2}", "/hello.iso") or re.fullmatch(
            r"/wads/[a-z0-9~]{1,8}[.]wad", path)
        if not known or pairs[index:index + 2] != [f"/disk{path}", path]:
            raise ValueError("unexpected work disk release asset list")
        captured = scratch / f"asset-{index // 2}"
        captured.write_bytes(read_disk_file(image, path))
        assets.append(f"{captured}:{path}")
    return files, assets


def check_guest(scratch: Path, root: Path, qemu: str, timeout: float, source_disk: Path | None = None,
                *, key_pause: float = 0.75) -> None:
    worker = root / "build/guest-engine/cupidbuild-guest.elf"
    boot = root / "boot/boot.bin"
    kernel = root / "kernel/kernel.bin"
    asset = iso_fixture_root(root) / "hello.iso"
    if source_disk:
        files, assets = prepared_inputs(source_disk, scratch)
    else:
        source_names = (*WORK_DISK_FILES, *map(Path, USER_PROJECT_FILES))
        files = [(f"project/{p.as_posix()}".encode(), (root / source).read_bytes())
                 for p, source in checkout_files(root, (*source_names, Path("bootstrap/host/source-paths.txt")))]
        files.extend(work_disk_inventory(files, ["/release/a0"]))
        assets = [f"{asset}:/release/a0"]
    rebuilt = {b"project/bootstrap/guest/selfhost/build/cupidbuild.elf": worker.read_bytes()}
    tool_sources = work_disk_tool_sources()
    for staged in assets:
        source, destination = staged.rsplit(":", 1)
        if destination in tool_sources:
            name = tool_sources[destination].removeprefix("/home/").encode("ascii")
            if name not in rebuilt:
                rebuilt[name] = Path(source).read_bytes()
    edit_target = b"project/src/user/examples/hello.cc"
    edited = dict(files)[edit_target] + b"\n/* Saved on the source work disk. */\n"
    homefs = scratch / "start.sys"
    write_homefs(homefs, (*files, (b"private", b"keep on the original work disk"), (b"edit.txt", edited),
                          (b"project/build/boot.bin", boot.read_bytes()),
                          (b"project/build/kernel.bin", kernel.read_bytes()), *rebuilt.items()))
    initial = scratch / "start.img"
    create_disk(initial, f"{homefs}:/homefs.sys", f"{worker}:/b", *assets,
                production_root=root, disk_mib=WORK_DISK_MIB)
    smoke = ("tools/gui_terminal_smoke.py", "--qemu", qemu, "--cpu", "max", "--nic", "e1000",
             "--require-command-completion", "--timeout", str(timeout),
             "--setup-timeout", str(timeout), "--key-pause", str(key_pause))
    completed = r"\[terminal\] command complete"
    built = r"\[cupidbuild-guest\] build complete.*?released compiler image lease"
    run(*smoke, "--smp", "1", "--image", str(initial), "--log", str(scratch / "publish.log"),
        "--failure-pattern", BUILD_FAILURE_PATTERN + r"|\[checkout\] could not publish",
        "--setup-command", "cd /home/project/bootstrap/guest/workdisk", "--setup-success-pattern", completed,
        "--setup-command", "exec /disk/b", "--setup-success-pattern", built,
        "--setup-command", "cp /home/edit.txt /home/project/src/user/examples/hello.cc", "--setup-success-pattern", completed,
        "--setup-command", "exec build/checkout.elf", "--setup-success-pattern",
        r"\[checkout\] wrote /home/project/build/checkout[.]sys.*?released external image lease",
        "--setup-command", "cd publish", "--setup-success-pattern", completed,
        "--command", "exec /disk/b", "--success-pattern", r"\[cupiddisk-guest\] wrote /home/project/build/work[.]img.*?" + built)
    expected_home = scratch / "expected.sys"
    files = [(name, edited if name == edit_target else data) for name, data in files]
    write_homefs(expected_home, tuple(files), user_bin=True)
    expected = scratch / "expected.img"
    create_disk(expected, f"{expected_home}:/homefs.sys", f"{worker}:/b", *assets,
                production_root=root, disk_mib=WORK_DISK_MIB)
    products = compare_homefs_files(read_homefs(initial), {
        "project/build/checkout.sys": expected_home, "project/build/work.img": expected,
        "project/bootstrap/guest/workdisk/build/checkout.o": BUILD / "checkout.o",
        "project/bootstrap/guest/workdisk/build/checkout.elf": BUILD / "checkout.elf",
    })
    next_disk = scratch / "next.img"
    contents = products["project/build/work.img"]
    next_disk.write_bytes(contents)
    print(f"Guest work disk SHA-256 {hashlib.sha256(contents).hexdigest()}", flush=True)
    del products, contents
    boot_user_project(scratch, next_disk, smoke)


def boot_user_project(scratch: Path, disk: Path, smoke: tuple[str, ...]) -> None:
    run(*smoke, "--smp", "4", "--verify-smp-runtime", "--image", str(disk),
        "--private-image", "--log", str(scratch / "next-boot.log"),
        "--failure-pattern", BUILD_FAILURE_PATTERN + r"|\[exec\] Cannot open|\[cupidc\] error",
        "--setup-command", "cd /home/project", "--setup-success-pattern", r"\[terminal\] command complete",
        "--setup-command", "cd src/user", "--setup-success-pattern", r"\[terminal\] command complete",
        "--setup-command", "exec /disk/b", "--setup-success-pattern",
        worker_publication("/disk/b", "cupidld", "/home/project/src/user/build/ls.elf"),
        "--command", "exec build/hello.elf", "--success-pattern",
        r"\[elf\] Loaded /home/project/src/user/build/hello[.]elf as PID (?P<pid>[1-9][0-9]*) .*?"
        rf"\[elf-syscall\] pid=(?P=pid) op={USER_OUTPUT['hello']}[\r\n]+.*?"
        r"\[elf-syscall\] pid=(?P=pid) op=exit[\r\n]+.*?"
        r"\[PROCESS\] PID (?P=pid) released external image lease [0-9]+")


def check_rebuilt_worker(source_disk: Path, running: Path, worker: str, saved_worker: Path) -> None:
    export_file(running, worker, saved_worker)
    seed = read_disk_file(source_disk, "/b")
    rebuilt = saved_worker.read_bytes()
    if seed != rebuilt:
        seed_hash = hashlib.sha256(seed).hexdigest()
        rebuilt_hash = hashlib.sha256(rebuilt).hexdigest()
        raise ValueError(f"rebuilt CupidBuild differs from /b on the starting disk "
                         f"({seed_hash} staged, {rebuilt_hash} rebuilt). "
                         "Prepare the work disk with CupidBuild built from the same checkout.")
    print("The rebuilt CupidBuild matches /b on the starting disk.", flush=True)


def same_image(first: Path, second: Path) -> bool:
    """Compare the current bytes even on a retry with unchanged file timestamps."""
    if first.stat().st_size != second.stat().st_size:
        return False
    with first.open("rb") as left, second.open("rb") as right:
        while True:
            data = left.read(1024 * 1024)
            if data != right.read(1024 * 1024):
                return False
            if not data:
                return True


def report_phase(name: str, started: float, log: Path | None = None) -> None:
    message = f"[checkout] {name} took {time.monotonic() - started:.1f}s"
    if log is not None and log.is_file():
        saves = re.findall(rb"\[homefs\] flushed ([0-9]+) bytes to HOMEFS[.]SYS", log.read_bytes())
        message += f", {len(saves)} HomeFS saves, {sum(map(int, saves)):,} bytes"
    print(message, flush=True)


def check_fixed_point(scratch: Path, source_disk: Path, qemu: str, timeout: float,
                      *, key_pause: float = 0.85, reference_release: Path | None = None) -> None:
    started = time.monotonic()
    running = scratch / "build.img"
    shutil.copyfile(source_disk, running)
    report_phase("copy starting disk", started)
    tools = "/home/project/bootstrap/guest/selfhost"
    worker = f"{tools}/build/cupidbuild.elf"
    project = "/home/project/bootstrap/guest/workdisk"
    release = "/home/project/build/cupidos.img"
    output = "/home/project/build/work.img"
    completed = r"\[terminal\] command complete"
    smoke = ("tools/gui_terminal_smoke.py", "--qemu", qemu, "--cpu", "max", "--nic", "e1000",
             "--timeout", str(timeout), "--setup-timeout", str(timeout), "--key-pause", str(key_pause),
             "--require-command-completion", "--timings")
    phases = (
        ("tools", (("cd " + tools, completed),),
         "exec /disk/b", worker_publication("/disk/b", "cupidld", worker)),
        ("release", (("cd /home/project", completed),),
         "exec bootstrap/guest/selfhost/build/cupidbuild.elf",
         worker_publication(worker, "cupiddisk", release)),
        ("publish", ((f"rm {release}", completed),
                     ("cd " + project, completed),
                     ("exec ../selfhost/build/cupidbuild.elf",
                      worker_publication(worker, "cupidld", project + "/build/checkout.elf")),
                     ("exec build/checkout.elf", r"\[checkout\] wrote /home/project/build/checkout[.]sys.*?released external image lease"),
                     ("cd publish", completed)),
         "exec ../../selfhost/build/cupidbuild.elf", worker_publication(worker, "cupiddisk", output)),
    )
    for name, setup, command, success in phases:
        begin = time.monotonic()
        arguments = [arg for line, marker in setup
                     for arg in ("--setup-command", line, "--setup-success-pattern", marker)]
        run(*smoke, "--smp", "1", "--image", str(running), "--log", str(scratch / f"{name}.log"),
            "--failure-pattern", BUILD_FAILURE_PATTERN + r"|\[checkout\] could not publish|\[exec\] Cannot open|\[cupidc\] error",
            *arguments, "--command", command, "--success-pattern", success)
        report_phase(name, begin, scratch / f"{name}.log")
        begin = time.monotonic()
        if name == "tools":
            check_rebuilt_worker(source_disk, running, worker, scratch / "rebuilt-cupidbuild.elf")
            report_phase("export and check worker", begin)
        elif name == "release":
            # Preserve the release before freeing its HomeFS backing on the working copy.
            saved_release = scratch / "release.img"
            export_file(running, release, saved_release)
            if reference_release is not None:
                if not same_image(reference_release, saved_release):
                    raise ValueError("the rebuilt release differs from the hosted image")
                print("The native release matches the hosted image.", flush=True)
            report_phase("export release and check any reference", begin)
    produced = scratch / "next.img"
    export_file(running, output, produced)
    if not same_image(source_disk, produced):
        raise ValueError("the rebuilt work disk differs from the starting disk")
    report_phase("export and compare work disk", begin)
    begin = time.monotonic()
    boot_user_project(scratch, produced, smoke)
    report_phase("four-CPU boot and user build", begin, scratch / "next-boot.log")
    report_phase("full verification", started)
    print("Cupid OS reproduced the entire editable work disk and booted the copy.", flush=True)


def main(argv: list[str] | None = None) -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--native", action="store_true")
    parser.add_argument("--production-root", type=Path, default=ROOT)
    mode.add_argument("--source-disk", type=Path, help="test every listed file and release asset from a prepared work disk")
    mode.add_argument("--fixed-point", type=Path, metavar="DISK",
                      help="build the tools, release and next work disk entirely from a copy of the prepared disk")
    parser.add_argument("--reference-release", type=Path, metavar="IMAGE",
                        help="compare the exported native release with this hosted image during a fixed-point check")
    parser.add_argument("--qemu", default="qemu-system-i386")
    parser.add_argument("--timeout", type=positive_delay,
                        help="seconds per guest command (14400 for a full rebuild, 3600 for publication only)")
    parser.add_argument("--key-pause", type=positive_delay,
                        help="seconds between emulated key reports (0.85 for a full rebuild, 0.75 for publication only)")
    parser.add_argument("--work-directory", type=Path, help="create and keep a new directory for the disks and serial logs")
    args = parser.parse_args(argv)
    if args.reference_release is not None:
        if args.fixed_point is None:
            parser.error("--reference-release requires --fixed-point")
        if not args.reference_release.is_file():
            parser.error("--reference-release requires an existing hosted image file")
    with tempfile.TemporaryDirectory(prefix="cupid-checkout-") as temporary:
        scratch = args.work_directory or Path(temporary)
        if args.work_directory:
            scratch.mkdir()
        if args.native:
            check_native(scratch)
        elif args.fixed_point:
            check_fixed_point(scratch, args.fixed_point, args.qemu, args.timeout or 14400,
                              key_pause=args.key_pause if args.key_pause is not None else 0.85,
                              reference_release=args.reference_release)
        else:
            root = guest_project_root(args.production_root.resolve())
            check_guest(scratch, root, args.qemu, args.timeout or 3600, args.source_disk,
                        key_pause=args.key_pause if args.key_pause is not None else 0.75)


if __name__ == "__main__":
    main()
