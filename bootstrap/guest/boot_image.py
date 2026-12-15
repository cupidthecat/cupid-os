#!/usr/bin/env python3
"""Publish the editable checkout image after Make has built the kernel and guest worker."""

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import tempfile

from check_guest_runtime import FAT_START_LBA, ROOT, create_disk, homefs_files, read_disk_file
from check_guest_source_plan import (
    WORK_DISK_MIB, WORK_DISK_TOOLS, WORK_DISK_WORKER, checkout_source_paths, installed_tree_inputs,
    work_disk_tool_files, write_installed_tree,
)
from tools.checkout_paths import seed_root
from tools.hostbuild_disk import _valid_existing_image, _wad_dest


def digest(path: Path) -> str:
    sha = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            sha.update(block)
    return sha.hexdigest()


def boot_digest(image: Path) -> str:
    with image.open("rb") as stream:
        return hashlib.sha256(stream.read(FAT_START_LBA * 512)).hexdigest()


def reusable(image: Path, boot: str, files: dict[str, Path]) -> bool:
    if not _valid_existing_image(image, WORK_DISK_MIB, FAT_START_LBA) or boot_digest(image) != boot:
        return False
    try:
        homefs_files(read_disk_file(image, "/homefs.sys"), {"project/cupidbuild.job"})
        return all(read_disk_file(image, path) == files[path].read_bytes()
                   for path in ("/b", *WORK_DISK_TOOLS) if path in files)
    except ValueError:
        return False


def publish(root: Path, destination: Path, scratch: Path, files: dict[str, Path]) -> None:
    """Reuse the user's running disk until the host project changes."""
    receipt = root / "build/guest-engine/boot-image.sha256"
    inputs = [root / "boot/boot.bin", root / "kernel/kernel.bin", *files.values()]
    key = hashlib.sha256("".join(map(digest, inputs)).encode("ascii")).hexdigest()
    previous = receipt.read_text(encoding="ascii").split() if receipt.is_file() else []
    if len(previous) == 3 and previous[0] == key and reusable(destination, previous[2], files):
        print(f"Keeping editable disk {destination}")
        return

    candidate = scratch / "work.img"
    create_disk(candidate, *(f"{source}:{path}" for path, source in files.items()),
                production_root=root, disk_mib=WORK_DISK_MIB)
    for path, source in files.items():
        if read_disk_file(candidate, path) != source.read_bytes():
            raise ValueError(f"boot disk {path} differs from {source}")
    pending = scratch / "receipt"
    pending.write_text(f"{key} {digest(candidate)} {boot_digest(candidate)}\n", encoding="ascii")
    if destination.exists() and (len(previous) != 3 or digest(destination) != previous[1]):
        # A guest can write anywhere on FAT16. Preserve the entire prior disk.
        with tempfile.NamedTemporaryFile(dir=destination.parent, prefix="cupidos-saved-",
                                         suffix=".img", delete=False) as backup:
            with destination.open("rb") as old:
                shutil.copyfileobj(old, backup, 1024 * 1024)
        print(f"Saved previous disk with guest changes to {backup.name}")
    candidate.replace(destination)
    pending.replace(receipt)
    print(f"Published {destination} with /home/project and the guest tools")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wads", nargs="*", type=Path, default=[])
    args = parser.parse_args()
    # The plan readers run independent Make dry runs in the staged tree.
    for key in ("MAKEFLAGS", "MFLAGS", "MAKEOVERRIDES"):
        os.environ.pop(key, None)
    root = seed_root(ROOT)
    checkout_source_paths(ROOT)
    steps, sources, plan, _ = installed_tree_inputs(
        root, temporary_objects=True, image_mib=200, stage_assets=True, native_project=True)
    assets = {"/hello.iso": root / "test_iso/hello.iso"}
    for index, wad in enumerate(args.wads, 1):
        name = _wad_dest(wad, index)
        if name in assets:
            raise ValueError(f"duplicate WAD destination {name}")
        assets[name] = wad.resolve(strict=True)
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="boot-image-") as directory:
        scratch = Path(directory)
        homefs = scratch / "homefs.sys"
        write_installed_tree(homefs, root, steps, sources, plan, [(name, name) for name in assets],
                             install_tools=True)
        publish(root, ROOT / "cupidos.img", scratch,
                {"/homefs.sys": homefs, "/b": root / WORK_DISK_WORKER, **work_disk_tool_files(root), **assets})


if __name__ == "__main__":
    main()
