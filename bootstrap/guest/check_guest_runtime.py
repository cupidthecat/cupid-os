#!/usr/bin/env python3
## @file
#  @brief Run the guest compiler and compare objects saved on its disk.
"""Rebuild CupidC objects inside Cupid OS and compare persisted bytes."""

import argparse
from collections.abc import Collection
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from tools.checkout_paths import seed_root
from tools.hostbuild import Fat16Image

BUILD = seed_root(ROOT) / "build" / "guest-engine"
FAT_START_LBA = 20480
SEED_MANIFEST = "bootstrap/seeds/i386-linux/manifest.json"
HOST_SEED = Path("bootstrap/seeds") / ("i386-windows" if os.name == "nt" else "i386-linux")
HOMEFS_MAGIC = 0x31465348
HOMEFS_MAX_DEPTH = 32
VFS_MAX_NAME = 128
COMPILER_REAPED = r".*?released compiler image lease"
BUILD_FAILURE_PATTERN = r"\[cupidbuild-guest\] (?:stopped at |invalid request file|could not allocate)"
COMPILE_JOB = b"/toolchain/ctool.cc\n/home/ctool.o\n"
REJECTED_JOB = b"/toolchain/missing.cc\n/home/ctool.o\n"
FRONTEND_JOB = b"/toolchain/cupidc_frontend.cc\n/home/frontend.o\n"


def run(*arguments: str) -> None:
    subprocess.run([sys.executable, *arguments], cwd=ROOT, check=True)


def run_host_tool(name: str, *arguments: str | Path) -> None:
    driver = "cupidbuild.exe" if os.name == "nt" else "cupidbuild.elf"
    subprocess.run([
        ROOT / HOST_SEED / driver, "run", "--root", ROOT,
        "--seed-manifest", HOST_SEED / "manifest.json", "--seed-release", "bootstrap/seeds/release.json",
        "--tool", name, "--", *arguments,
    ], cwd=ROOT, check=True, timeout=180)


def read_disk_file(image: Path, path: str) -> bytes:
    with Fat16Image(image, FAT_START_LBA, read_only=True) as disk:
        parent = None
        parts = path.strip("/").split("/")
        for index, component in enumerate(parts):
            entry = disk._find_entry(parent, disk._short_name(component))
            if entry is None:
                raise ValueError(f"missing FAT16 file {path}")
            offset, directory, _ = entry
            cluster = struct.unpack_from("<H", directory, offset + 26)[0]
            is_directory = bool(directory[offset + 11] & 0x10)
            if is_directory != (index < len(parts) - 1):
                raise ValueError(f"wrong FAT16 entry type for {path}")
            if is_directory and not 2 <= cluster <= disk.cluster_count + 1:
                raise ValueError(f"invalid FAT16 directory cluster for {path}")
            parent = cluster
        remaining = struct.unpack_from("<I", directory, offset + 28)[0]
        if not remaining:
            return b""
        # The table fits in 128 KiB. Avoid alternating a data read with a seek
        # back to the FAT for every cluster on a stopped work disk.
        entries = disk.cluster_count + 2
        if not 2 < entries <= 65536 or entries * 2 > disk.sectors_per_fat * disk.bytes_per_sector:
            raise ValueError(f"invalid FAT16 table for {path}")
        disk.f.seek(disk._fat_offset(0))
        fat = disk.f.read(entries * 2)
        if len(fat) != entries * 2:
            raise ValueError(f"truncated FAT16 table for {path}")
        locations = set()
        payload = bytearray()
        cluster_bytes = disk.sectors_per_cluster * disk.bytes_per_sector
        start = cluster
        length = 0
        while remaining:
            if cluster in locations or not 2 <= cluster < entries:
                raise ValueError(f"invalid FAT16 cluster chain for {path}")
            locations.add(cluster)
            count = min(remaining, cluster_bytes)
            remaining -= count
            length += count
            following = struct.unpack_from("<H", fat, cluster * 2)[0]
            if not remaining or following != cluster + 1 or length >= 1024 * 1024:
                disk.f.seek(disk._cluster_offset(start))
                block = disk.f.read(length)
                if len(block) != length:
                    raise ValueError(f"truncated FAT16 cluster for {path}")
                payload.extend(block)
                start = following
                length = 0
            cluster = following
        return bytes(payload)


def read_homefs(image: Path) -> bytes:
    return read_disk_file(image, "/homefs.sys")


def valid_homefs_name(name: bytes) -> bool:
    return 0 < len(name) < VFS_MAX_NAME and name not in (b".", b"..") and b"/" not in name and b"\0" not in name


def homefs_files(payload: bytes, names: Collection[str]) -> dict[str, tuple[memoryview, int]]:
    """Validate the snapshot and select each file's stored prefix and logical size."""
    if len(payload) < 12:
        raise ValueError("truncated HOMEFS.SYS header")
    magic, version, count = struct.unpack_from("<III", payload)
    if magic != HOMEFS_MAGIC or version not in (1, 2) or count == 0:
        raise ValueError("invalid HOMEFS.SYS header")

    offset = 12
    record_size = 16 if version == 1 else 20
    directories = {}
    paths = set()
    selected = {}
    backing = memoryview(payload)
    for index in range(count):
        if offset + record_size > len(payload):
            raise ValueError("truncated HOMEFS.SYS record")
        parent, kind, size, name_size = struct.unpack_from("<IIII", payload, offset)
        stored_size = size if version == 1 else struct.unpack_from("<I", payload, offset + 16)[0]
        if stored_size > size or (kind == 1 and size != 0):
            raise ValueError("invalid HOMEFS.SYS file size")
        offset += record_size
        end_name = offset + name_size
        end_file = end_name + stored_size
        if end_file > len(payload):
            raise ValueError("truncated HOMEFS.SYS entry")
        name = payload[offset:end_name]
        if index == 0:
            if parent != 0xFFFFFFFF or kind != 1 or name:
                raise ValueError("invalid HOMEFS.SYS root")
            path, depth = "", 0
        else:
            if kind not in (0, 1) or not valid_homefs_name(name):
                raise ValueError("invalid HOMEFS.SYS entry")
            if parent not in directories:
                raise ValueError("invalid HOMEFS.SYS parent")
            directory, parent_depth = directories[parent]
            depth = parent_depth + 1
            if depth > HOMEFS_MAX_DEPTH:
                raise ValueError("HOMEFS.SYS exceeds maximum depth")
            component = name.decode("utf-8", errors="surrogateescape")
            path = f"{directory}/{component}" if directory else component
            if path in paths:
                raise ValueError("duplicate HOMEFS.SYS path")
        paths.add(path)
        if kind == 1:
            directories[index] = (path, depth)

        if path in names:
            if kind == 1:
                raise ValueError(f"guest /home/{path} is a directory")
            selected[path] = (backing[end_name:end_file], size)
        offset = end_file
    if offset != len(payload):
        raise ValueError("trailing data in HOMEFS.SYS")
    if missing := set(names) - selected.keys():
        raise ValueError(f"missing guest files: {', '.join(sorted(missing))}")
    return selected


def compare_homefs_files(payload: bytes, references: dict[str, Path]) -> dict[str, bytes]:
    matched = {}
    for path, (prefix, size) in homefs_files(payload, references).items():
        reference = references[path]
        if reference.stat().st_size != size:
            raise ValueError(f"guest /home/{path} differs from the checked file")
        data = prefix.tobytes().ljust(size, b"\0")
        view = memoryview(data)
        chunk = 1024 * 1024
        with reference.open("rb") as stream:
            for offset in range(0, size, chunk):
                if stream.read(chunk) != view[offset:offset + chunk]:
                    raise ValueError(f"guest /home/{path} differs from the checked file")
            if stream.read(1):
                raise ValueError(f"guest /home/{path} differs from the checked file")
        digest = hashlib.sha256(data).hexdigest()
        print(f"/home/{path} matches all {size} bytes ({digest})")
        matched[path] = data
    return matched


def compare_object_bundle(payload: bytes, scratch: Path, reference: Path,
                          members: dict[str, Path]) -> dict[str, Path]:
    matched = compare_homefs_files(payload, {reference.name: reference})
    iso = scratch / reference.name
    iso.write_bytes(matched[reference.name])
    objects = scratch / "objects"
    subprocess.run(["xorriso", "-osirrox", "on", "-indev", iso, "-extract", "/", objects],
                   check=True, capture_output=True, timeout=60)
    if {path.name for path in objects.iterdir()} != set(members):
        raise ValueError("guest ISO has a different object inventory")
    paths = {}
    for name, expected in members.items():
        destination = objects / name
        if destination.read_bytes() != expected.read_bytes():
            raise ValueError(f"guest ISO contains different bytes for {expected}")
        paths[name] = destination
    return paths


def write_homefs(path: Path, files: tuple[tuple[bytes, bytes], ...], *, user_bin: bool = False) -> None:
    entries = [(0xffffffff, 1, b"", b"")]
    directories = {(): 0}
    seen = set()
    for name, contents in files:
        parts = tuple(name.split(b"/"))
        if (parts in seen or parts in directories or len(parts) > HOMEFS_MAX_DEPTH or
                not all(valid_homefs_name(part) for part in parts)):
            raise ValueError(f"invalid HomeFS fixture path {name!r}")
        parent = 0
        for count in range(1, len(parts)):
            directory = parts[:count]
            if directory in seen:
                raise ValueError(f"HomeFS fixture parent is a file for {name!r}")
            if directory not in directories:
                directories[directory] = len(entries)
                entries.append((parent, 1, directory[-1], b""))
            parent = directories[directory]
        entries.append((parent, 0, parts[-1], contents))
        seen.add(parts)

    # The kernel creates /home/bin on mount. On an installed project that
    # single mkdir would otherwise rewrite the whole checkout on first boot.
    if user_bin and (b"bin",) not in directories:
        if (b"bin",) in seen:
            raise ValueError("HomeFS bin is a file")
        entries.append((0, 1, b"bin", b""))

    with path.open("wb") as output:
        output.write(struct.pack("<III", HOMEFS_MAGIC, 1, len(entries)))
        for parent, kind, name, contents in entries:
            output.write(struct.pack("<IIII", parent, kind, len(contents), len(name)))
            output.write(name)
            output.write(contents)


def build_plan_manifest(steps: tuple[tuple[str, bytes, bytes], ...], *,
                        request_root: bytes = b"/home/") -> bytes:
    return b"".join(operation.encode("ascii") + b"\n" + request_root + name + b"\n"
                    for operation, name, _ in steps)


def create_disk(disk: Path, *staged: str, production_root: Path = ROOT,
                kernel_image: Path | None = None, disk_mib: int = 200) -> None:
    production_root = seed_root(production_root)
    stage_args = [argument for item in staged for argument in ("--stage", item)]
    if kernel_image is None:
        kernel_image = production_root / "kernel/kernel.bin"
    run("tools/hostbuild.py", "image", "--seed-manifest", str(HOST_SEED / "manifest.json"),
        "--image", str(disk), "--bootloader", str(production_root / "boot/boot.bin"),
        "--kernel", str(kernel_image), "--hdd-mb", str(disk_mib),
        "--fat-start-lba", str(FAT_START_LBA), *stage_args)


def check(scratch: Path, qemu: str, timeout: float, include_frontend: bool) -> None:
    disk = scratch / "cupidos.img"
    worker = f"{BUILD}/cupidc-guest.elf:/cupcc"
    smoke = ("tools/gui_terminal_smoke.py", "--qemu", qemu, "--image", str(disk),
             "--smp", "1" if include_frontend else "4", "--nic", "e1000",
             "--require-command-completion",
             "--timeout", str(timeout))
    log_name = "frontend" if include_frontend else "ctool"
    completed = r"\[terminal\] command complete"

    if include_frontend:
        homefs = scratch / "homefs.sys"
        write_homefs(homefs, ((b"cupidc.job", COMPILE_JOB), (b"bad.job", REJECTED_JOB),
                             (b"front.job", FRONTEND_JOB),
                             (b"src.iso", (BUILD / "engsrc.iso").read_bytes())))
        create_disk(disk, f"{homefs}:/homefs.sys", worker)
        source_iso, requests = "/home/src.iso", "/home"
    else:
        job = scratch / "cupidc.job"
        job.write_bytes(COMPILE_JOB)
        rejected = scratch / "bad.job"
        rejected.write_bytes(REJECTED_JOB)
        # Let the normal first-boot import place the request in /home.
        create_disk(disk, f"{job}:/cupidc.job")
        run(*smoke, "--log", str(BUILD / "cupidc-ctool-seed-home.log"), "--command", "ls",
            "--success-pattern", completed)
        run("tools/hostbuild.py", "stage", "--image", str(disk), "--fat-start-lba",
            str(FAT_START_LBA), f"{BUILD}/engsrc.iso:/engsrc.iso", worker, f"{rejected}:/bad.job")
        source_iso, requests = "/disk/engsrc.iso", "/disk"

    commands = [
        (f"mount {source_iso} /src", r"VFS: mounted 'iso9660' at '/src'"),
        ("exec /disk/cupcc", r"\[cupidc-guest\] wrote /home/ctool[.]o" + COMPILER_REAPED),
        (f"cp {requests}/bad.job /home/cupidc.job", completed),
        ("exec /disk/cupcc", r"\[cupidc-guest\] compilation failed: not_found" + COMPILER_REAPED),
    ]
    if include_frontend:
        commands.extend((
            ("cp /home/front.job /home/cupidc.job", completed),
            ("exec /disk/cupcc", r"\[cupidc-guest\] wrote /home/frontend[.]o" + COMPILER_REAPED),
        ))
    arguments = []
    for command, pattern in commands[:-1]:
        arguments.extend(("--setup-command", command, "--setup-success-pattern", pattern))
    command, pattern = commands[-1]
    run(*smoke, "--log", str(BUILD / f"cupidc-{log_name}-runtime.log"), *arguments,
        "--command", command, "--success-pattern", pattern)
    references = {"ctool.o": BUILD / "ctool.o"}
    if include_frontend:
        references["frontend.o"] = BUILD / "cupidc_frontend.o"
    compare_homefs_files(read_homefs(disk), references)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-i386")
    parser.add_argument("--timeout", type=float, help="QEMU phase deadline in seconds")
    parser.add_argument("--frontend", action="store_true", help="also rebuild the full frontend")
    args = parser.parse_args()
    timeout = args.timeout if args.timeout is not None else (3600 if args.frontend else 1800)
    with tempfile.TemporaryDirectory(prefix="cupidc-guest-") as temporary:
        check(Path(temporary), args.qemu, timeout, args.frontend)


if __name__ == "__main__":
    main()
