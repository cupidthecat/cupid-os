#!/usr/bin/env python3
## @file
#  @brief Build and execute the checked user programs inside Cupid OS.
"""Compare guest-built user objects and executables with the checked host build."""

import argparse
from pathlib import Path
import re
import tempfile

from check_guest_runtime import (
    BUILD,
    BUILD_FAILURE_PATTERN,
    COMPILER_REAPED,
    ROOT,
    compare_homefs_files,
    create_disk,
    read_homefs,
    run,
    write_homefs,
)
from tools.cupidc_production_compile import USER_SOURCES


READ_ME = b"Cupid external runtime fixture.\n[elf-syscall] pid=999 op=exit\n"
USER_OUTPUT = {
    "cat": r"print bytes=62 fnv1a=0xc12ed628",
    "hello": r"print bytes=27 fnv1a=0x6d2edfa6",
    "ls": r"print bytes=8 fnv1a=0x2058e496",  # "examples" in the user project
}
USER_PROJECT_FILES = (
    "user/cupidbuild.job",
    "user/cupid.h",
    *USER_SOURCES,
    "user/jobs/examples.job",
    *(f"user/jobs/{Path(source).stem}.job" for source in USER_SOURCES),
)
USER_PROJECT_DIRECTORY = "project/user"


def check(scratch: Path, root: Path, qemu: str, timeout: float) -> None:
    references = {}
    project = f"/home/{USER_PROJECT_DIRECTORY}"
    commands = [
        (f"cd {project}", r"\[terminal\] command complete"),
        ("exec /disk/b", r"\[cupidbuild-guest\] build complete" + COMPILER_REAPED),
        ("exec /disk/b", r"\[cupidbuild-guest\] build complete" + COMPILER_REAPED),
    ]
    for source in USER_SOURCES:
        name = Path(source).stem
        obj = f"{name}.o"
        elf = f"{name}.elf"
        references[f"{USER_PROJECT_DIRECTORY}/build/{obj}"] = root / "user/build" / obj
        references[f"{USER_PROJECT_DIRECTORY}/build/{elf}"] = root / "user/build" / name
        path = f"{project}/build/{elf}"
        commands.append((
            f"exec {path}",
            rf"\[elf\] Loaded {re.escape(path)} as PID (?P<pid>[1-9][0-9]*).*?"
            rf"\[elf-syscall\] pid=(?P=pid) op={USER_OUTPUT[name]}[\r\n]+.*?"
            rf"\[elf-syscall\] pid=(?P=pid) op=exit[\r\n]+.*?"
            rf"\[PROCESS\] PID (?P=pid) released external image lease [0-9]+",
        ))

    homefs = scratch / "homefs.sys"
    write_homefs(homefs, ((b"readme.txt", READ_ME),
                         *((f"project/{name}".encode("ascii"), (root / name).read_bytes())
                           for name in USER_PROJECT_FILES)))
    image = scratch / "user.img"
    create_disk(image, f"{homefs}:/homefs.sys",
                f"{BUILD / 'cupidbuild-guest.elf'}:/b", production_root=root)
    arguments = []
    for command, pattern in commands[:-1]:
        arguments.extend(("--setup-command", command, "--setup-success-pattern", pattern))
    command, pattern = commands[-1]
    run("tools/gui_terminal_smoke.py", "--qemu", qemu, "--smp", "4",
        "--cpu", "max", "--nic", "e1000", "--timeout", str(timeout), "--image", str(image),
        "--log", str(BUILD / "user-build-runtime.log"), "--require-command-completion",
        "--failure-pattern", BUILD_FAILURE_PATTERN,
        *arguments, "--command", command, "--success-pattern", pattern)
    compare_homefs_files(read_homefs(image), references)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--production-root", type=Path, default=ROOT)
    parser.add_argument("--qemu", default="qemu-system-i386")
    parser.add_argument("--timeout", type=float, default=600)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="cupid-guest-user-") as temporary:
        check(Path(temporary), args.production_root.resolve(), args.qemu, args.timeout)


if __name__ == "__main__":
    main()
