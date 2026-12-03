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


def check_notepad(image: Path, smoke: tuple[str, ...], logs: Path, source: Path | None = None) -> None:
    with tempfile.TemporaryDirectory(prefix="cupid-release-notepad-") as directory:
        scratch = Path(directory)
        copy = scratch / "notepad.img"
        shutil.copyfile(image, copy)
        output = f"/home/{NOTEPAD_OUTPUT}"
        fixture = source or ROOT / "test_iso/fixtures/readme.txt"
        original = fixture.read_bytes()
        expected = scratch / NOTEPAD_OUTPUT
        if source:
            keys = ("ctrl-a", "z", "ctrl-z", "x", "ctrl-s")
            expected.write_bytes(b"x" + original)
            ready = rf"\[notepad[.]cc\] opened {len(original)} bytes"
            saved = rf"\[notepad[.]cc\] saved {len(original) + 1} bytes"
        else:
            keys = ("ctrl-a", *(key_name(ch) for ch in NOTEPAD_EDIT), "ctrl-s")
            expected.write_bytes(NOTEPAD_EDIT.encode("ascii"))
            ready = r"\[notepad[.]cc\] window created: [0-9]+"
            # Older releases only report the HomeFS flush. Newer ones also
            # flush their temporary file before replacing the destination.
            saved = (rf"\[notepad[.]cc\] saved {len(NOTEPAD_EDIT)} bytes|"
                     rf"{ready}(?:(?!\[notepad[.]cc\] opened).)*?\[homefs\] flushed [0-9]+ bytes")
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
        extra_files = ()
        setup = ()
        if source:
            extra_files = (f"{ROOT / 'tests/fixtures/notepad/document.cc'}:/e.cc",)
            setup = ("--setup-command", "cc /disk/e.cc",
                     "--setup-success-pattern", r"\[release-notepad\] document check passed")
        run("tools/hostbuild.py", "stage", "--image", str(copy), "--fat-start-lba", str(FAT_START_LBA),
            f"{fixture}:/np.txt", f"{launcher}:/np.cc", *extra_files)
        arguments = tuple(argument for key in keys for argument in ("--followup-key", key))
        run(*smoke, "--image", str(copy), "--log", str(logs / "release-notepad.log"),
            *setup, "--command", "cc /disk/np.cc",
            "--failure-pattern", r"\[release-notepad\] (?:fixture copy failed|document check failed)",
            "--interaction-pattern", ready, *arguments,
            "--success-pattern", saved)
        compare_homefs_files(read_homefs(copy), {NOTEPAD_OUTPUT: expected})


def check_ed(image: Path, smoke: tuple[str, ...], logs: Path, source: Path) -> None:
    with tempfile.TemporaryDirectory(prefix="cupid-release-ed-") as directory:
        scratch = Path(directory)
        disk = scratch / "ed.img"
        shutil.copyfile(image, disk)
        run("tools/hostbuild.py", "stage", "--image", str(disk), "--fat-start-lba", str(FAT_START_LBA),
            f"{source}:/s.txt", f"{ROOT / 'tests/fixtures/ed/commands.cc'}:/e.cc")
        write_and_quit = (*map(key_name, "wq /home/esave.txt"), "ret")
        keys = tuple(argument for key in write_and_quit for argument in ("--followup-key", key))
        run(*smoke, "--image", str(disk), "--log", str(logs / "release-ed.log"),
            "--setup-command", "cc /disk/e.cc", "--setup-success-pattern", r"\[ed-check\] passed",
            "--command", "ed /disk/s.txt", "--interaction-pattern",
            rf"\[print_int\] num={source.stat().st_size} ", *keys,
            "--failure-pattern", r"\[ed-check\] failed|\[cupidc\] error",
            "--success-pattern", r"\[cupidc\] JIT execution complete")
        appended = scratch / "appended.txt"
        appended.write_bytes(source.read_bytes() * 2)
        compare_homefs_files(read_homefs(disk), {"esave.txt": source, "edout.txt": appended})


def check_doom(image: Path, smoke: tuple[str, ...], logs: Path, *, interactive: bool = False) -> None:
    wad_loaded = r"doom: using IWAD /disk/wads/freedo~1[.]wad\r?\n"
    shell_return = r"\[doom\] returned to shell"
    if interactive:
        command = "doom -warp 1 1"
        log = logs / "release-doom-interactive.log"
        graphics = "I_InitGraphics: DOOM screen size:"
        success = wad_loaded + rf".*?{graphics}.*?{shell_return}"
        interaction = ("--interaction-pattern", graphics, "--followup-key", "up", "--followup-key", "up",
                       "--followup-key", "f10", "--followup-key", "y")
    else:
        command = "doom -timedemo demo1"
        log = logs / "release-doom.log"
        success = wad_loaded + rf".*?timed 7117 gametics in [0-9]+ realtics.*?{shell_return}"
        interaction = ()

    run(*smoke, "--image", str(image), "--private-image", "--log", str(log),
        "--setup-command", "ls", "--setup-success-pattern", LS, "--command", command,
        "--failure-pattern", r"doom: no WAD found|IWAD file '[^']+' not found!",
        "--success-pattern", success, *interaction)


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
    scope.add_argument("--notepad-source", type=Path, metavar="FILE",
                       help="edit a copy of FILE in Notepad, undo, save and compare every byte")
    scope.add_argument("--ed-source", type=Path, metavar="FILE",
                       help="edit and write a copy of FILE in ed and check its complete contents")
    scope.add_argument("--doom-only", action="store_true", help="run only the Freedoom timedemo")
    scope.add_argument("--doom-interactive", action="store_true",
                       help="start Freedoom, send keyboard input and quit to Terminal")
    parser.add_argument("--capture-ac97", type=Path, metavar="WAV",
                        help="save and verify AC97 audio during a Doom check")
    args = parser.parse_args()
    doom_only = args.doom_only or args.doom_interactive
    if args.capture_ac97 and not doom_only:
        parser.error("--capture-ac97 requires --doom-only or --doom-interactive")

    image = args.image.resolve(strict=True)
    logs = args.logs.resolve()
    setup_timeout = args.timeout if args.notepad_source or args.ed_source else 180
    smoke = ("tools/gui_terminal_smoke.py", "--qemu", args.qemu, "--cpu", "max", "--smp", "4",
             "--nic", "e1000", "--timeout", str(args.timeout), "--setup-timeout", str(setup_timeout),
             "--key-pause", str(args.key_pause), "--require-command-completion", "--verify-smp-runtime")
    if args.capture_ac97:
        smoke += ("--capture-ac97", str(args.capture_ac97.resolve()))
    if doom_only:
        check_doom(image, smoke, logs, interactive=args.doom_interactive)
        return
    if args.ed_source:
        check_ed(image, smoke, logs, args.ed_source)
        return
    if not (args.notepad_only or args.notepad_source):
        check_programs(image, smoke, logs)
    if not args.programs_only:
        check_notepad(image, smoke, logs, args.notepad_source)
    if not (args.programs_only or args.notepad_only or args.notepad_source):
        check_doom(image, smoke, logs)


if __name__ == "__main__":
    main()
