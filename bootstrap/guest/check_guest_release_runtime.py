#!/usr/bin/env python3
## @file
#  @brief Boot a published disk and check its staged ISO, programs, Notepad, and Doom.
"""Check an existing release disk on private copies."""

import argparse
from pathlib import Path
import shutil
import tempfile

from check_guest_runtime import BUILD, FAT_START_LBA, ROOT, compare_homefs_files, read_homefs, run
from tools.gui_terminal_smoke import key_name


LS = r"\[cupidc\] JIT compile: /bin/ls[.]cc.*?\[cupidc\] JIT execution complete"
CAT = r"\[cupidc\] JIT compile: /bin/cat[.]cc.*?\[cupidc\] JIT execution complete"
ISO_OUTPUT = "release-iso.txt"
NOTEPAD_OUTPUT = "npcheck.txt"
NOTEPAD_EDIT = "edit saved 42"
MOUNT_ISO = ("--setup-command", "mount /disk/hello.iso /iso",
             "--setup-success-pattern", r"VFS: mounted 'iso9660' at '/iso'")


def check_programs(image: Path, smoke: tuple[str, ...], logs: Path) -> None:
    with tempfile.TemporaryDirectory(prefix="cupid-release-programs-") as directory:
        scratch = Path(directory)
        copy = scratch / "programs.img"
        shutil.copyfile(image, copy)
        run(*smoke, "--image", str(copy), "--log", str(logs / "release-programs.log"),
            "--setup-command", "ls", "--setup-success-pattern", LS,
            *MOUNT_ISO,
            "--setup-command", f"cp /iso/readme.txt /home/{ISO_OUTPUT}",
            "--setup-success-pattern", r"\[terminal\] command complete",
            "--command", "cat /iso/readme.txt", "--success-pattern", CAT)
        expected = scratch / ISO_OUTPUT
        expected.write_bytes((ROOT / "test_iso/fixtures/readme.txt").read_bytes())
        compare_homefs_files(read_homefs(copy), {ISO_OUTPUT: expected})


def check_notepad(image: Path, smoke: tuple[str, ...], logs: Path) -> None:
    with tempfile.TemporaryDirectory(prefix="cupid-release-notepad-") as directory:
        scratch = Path(directory)
        copy = scratch / "notepad.img"
        shutil.copyfile(image, copy)
        output = f"/home/{NOTEPAD_OUTPUT}"
        fixture = ROOT / "test_iso/fixtures/readme.txt"
        launcher = scratch / "np.cc"
        launcher.write_text(
            "void main() {\n"
            f'    if (vfs_copy_file("/disk/np.txt", "{output}") != {fixture.stat().st_size}) {{\n'
            '        serial_printf("[release-notepad] fixture copy failed\\n");\n'
            "        return;\n"
            "    }\n"
            f'    notepad_open_file("{output}");\n'
            "}\n",
            encoding="ascii", newline="\n",
        )
        run("tools/hostbuild.py", "stage", "--image", str(copy), "--fat-start-lba", str(FAT_START_LBA),
            f"{fixture}:/np.txt", f"{launcher}:/np.cc")
        keys = ("ctrl-a", *(key_name(ch) for ch in NOTEPAD_EDIT), "ctrl-s")
        arguments = tuple(argument for key in keys for argument in ("--followup-key", key))
        run(*smoke, "--image", str(copy), "--log", str(logs / "release-notepad.log"),
            "--command", "cc /disk/np.cc",
            "--failure-pattern", r"\[release-notepad\] fixture copy failed",
            "--interaction-pattern", r"\[notepad.cc\] window created: [0-9]+", *arguments,
            "--success-pattern", r"\[notepad.cc\] window created: [0-9]+.*?\[homefs\] flushed [0-9]+ bytes")
        expected = scratch / NOTEPAD_OUTPUT
        expected.write_bytes(NOTEPAD_EDIT.encode("ascii"))
        compare_homefs_files(read_homefs(copy), {NOTEPAD_OUTPUT: expected})


def check_doom(image: Path, smoke: tuple[str, ...], logs: Path) -> None:
    run(*smoke, "--image", str(image), "--private-image", "--log", str(logs / "release-doom.log"),
        "--setup-command", "ls", "--setup-success-pattern", LS,
        "--command", "doom -timedemo demo1",
        "--failure-pattern", r"doom: no WAD found|IWAD file '[^']+' not found!",
        "--success-pattern", r"doom: using IWAD /disk/wads/freedo~1[.]wad\r?\n"
                             r".*?timed 7117 gametics in [0-9]+ realtics.*?\[doom\] returned to shell")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="published disk with the checked ISO and Freedoom")
    parser.add_argument("--qemu", default="qemu-system-i386")
    parser.add_argument("--logs", type=Path, default=BUILD)
    parser.add_argument("--timeout", type=float, default=3600)
    parser.add_argument("--key-pause", type=float, default=0.75, help="seconds between emulated key reports")
    scope = parser.add_mutually_exclusive_group()
    scope.add_argument("--programs-only", action="store_true", help="check only ls and the ISO file readback")
    scope.add_argument("--notepad-only", action="store_true", help="check only the Notepad edit and save")
    scope.add_argument("--doom-only", action="store_true", help="run only the Freedoom timedemo")
    args = parser.parse_args()

    image = args.image.resolve(strict=True)
    logs = args.logs.resolve()
    smoke = ("tools/gui_terminal_smoke.py", "--qemu", args.qemu, "--cpu", "max", "--smp", "4",
             "--nic", "e1000", "--timeout", str(args.timeout), "--setup-timeout", "180",
             "--key-pause", str(args.key_pause), "--require-command-completion", "--verify-smp-runtime")
    if not (args.notepad_only or args.doom_only):
        check_programs(image, smoke, logs)
    if not (args.programs_only or args.doom_only):
        check_notepad(image, smoke, logs)
    if not (args.programs_only or args.notepad_only):
        check_doom(image, smoke, logs)


if __name__ == "__main__":
    main()
