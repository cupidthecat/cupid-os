#!/usr/bin/env python3
## @file
#  @brief Boot a published disk and check its staged ISO, programs, Notepad, and Doom.
"""Check an existing release disk on private copies."""

import argparse
from functools import partial
import hashlib
from pathlib import Path
import re
import shutil
import tempfile
import time

from check_guest_runtime import BUILD, FAT_START_LBA, ROOT, compare_homefs_files, homefs_files, read_homefs, run
from tools import gui_terminal_smoke as terminal
from tools.checkout_paths import iso_fixture_root
from tools.gui_terminal_capture import read_ppm
from tools.gui_terminal_smoke import key_name


LS = r"\[cupidc\] JIT compile: /bin/ls[.]cc.*?\[cupidc\] JIT execution complete"
CAT = r"\[cupidc\] JIT compile: /bin/cat[.]cc.*?\[cupidc\] JIT execution complete"
ISO_OUTPUT = "release-iso.txt"
NOTEPAD_OUTPUT = "npcheck.txt"
NOTEPAD_EDIT = "edit saved 42"
MOUNT_ISO = ("--setup-command", "mount /disk/hello.iso /iso",
             "--setup-success-pattern", r"VFS: mounted 'iso9660' at '/iso'")
DOOM_WAD = r"doom: using IWAD /disk/wads/freedo~1[.]wad\r?\n"
DOOM_GRAPHICS = "I_InitGraphics: Auto-scaling factor:"
DOOM_SHELL_RETURN = r"\[doom\] returned to shell"
DOOM_SAVE_FAILURE = (r"doom: no WAD found|IWAD file '[^']+' not found!|Bad savegame"
                     r"|Failed while (?:reading|writing) savegame file|Failed to replace savegame file"
                     r"|Savegame buffer overrun|\[cupidc\] error")
DOOM_COMMAND_MISSED = "[cupidc] error (line 1): undefined variable"
# Red title glyphs in Freedoom 0.13.0's 640x480 QEMU display. Masking the
# other colors makes this check independent of the game behind the menu.
DOOM_MENU_TITLES = {
    "f2": "1ead3a6bc344fe605059d438f855bd52d7117f95726ea84b2411deeee4e3b857",
    "f3": "5bd13d84d5cb2e7ea98285b28d2e424778f4fa21dbd5a173e038678849a7ea08",
}


def installed_layout_source(root: Path) -> str:
    inventory = (root / "docs/bootstrap/INSTALLED-BIN-INVENTORY.md").read_text(encoding="utf-8")
    rows = re.findall(r"^\| `(/bin/[^ `]+)` \| .+? \| (?:Table|Boot) \| (.+?) \|$", inventory, re.M)
    original = {old for old, _ in rows}
    installed = {dest.strip("`") for _, dest in rows if dest.startswith("`/")}
    if not rows or len(original) != len(rows) or len(installed) != sum(dest.startswith("`/") for _, dest in rows):
        raise ValueError("Invalid installed bin inventory")
    checks = [f'    errors += file_check("{path}", 1);' for path in sorted(installed)]
    checks.extend(f'    errors += file_check("{path}", 0);' for path in sorted(original - installed))
    checks.append('    errors += file_check("/bin/browser", 0);')
    count = sum(path.startswith("/bin/") for path in installed)
    return r"""
int file_check(char *path, int expected) {
    char info[8];
    int found = vfs_stat(path, info) >= 0;
    if (found != expected || (found && info[4] != 0)) {
        serial_printf("[installed-layout] unexpected file state: %s\n", path);
        return 1;
    }
    return 0;
}

void main() {
    int errors = 0;
    int count = 0;
    int fd = vfs_open("/bin", 0);
    if (fd < 0)
        return;
    char entry[136];
    while (vfs_readdir(fd, entry) > 0) {
        count++;
        if (entry[132] != 0)
            errors++;
    }
    vfs_close(fd);
""" + "\n".join(checks) + f"""
    if (count == {count} && errors == 0)
        serial_printf("[installed-layout] PASS %d commands\\n", count);
    else
        serial_printf("[installed-layout] FAIL %d commands, %d errors\\n", count, errors);
}}
"""


def check_programs(image: Path, smoke: tuple[str, ...], logs: Path) -> None:
    with tempfile.TemporaryDirectory(prefix="cupid-release-programs-") as directory:
        scratch = Path(directory)
        copy = scratch / "programs.img"
        shutil.copyfile(image, copy)
        probe = scratch / "layout.cc"
        probe.write_text(installed_layout_source(ROOT), encoding="ascii")
        run("tools/hostbuild.py", "stage", "--image", str(copy), "--fat-start-lba",
            str(FAT_START_LBA), f"{probe}:/layout.cc")
        run(*smoke, "--image", str(copy), "--log", str(logs / "release-programs.log"),
            "--setup-command", "ls /bin", "--setup-success-pattern", LS,
            "--setup-command", "cc /disk/layout.cc",
            "--setup-success-pattern", r"\[installed-layout\] PASS [1-9][0-9]* commands",
            *MOUNT_ISO,
            "--setup-command", f"cp /iso/readme.txt /home/{ISO_OUTPUT}",
            "--setup-success-pattern", r"\[terminal\] command complete",
            "--command", "cat /iso/readme.txt", "--success-pattern", CAT)
        expected = scratch / ISO_OUTPUT
        expected.write_bytes((iso_fixture_root(ROOT) / "fixtures/readme.txt").read_bytes())
        compare_homefs_files(read_homefs(copy), {ISO_OUTPUT: expected})


def check_notepad(image: Path, smoke: tuple[str, ...], logs: Path, source: Path | None = None) -> None:
    with tempfile.TemporaryDirectory(prefix="cupid-release-notepad-") as directory:
        scratch = Path(directory)
        copy = scratch / "notepad.img"
        shutil.copyfile(image, copy)
        output = f"/home/{NOTEPAD_OUTPUT}"
        fixture = source or iso_fixture_root(ROOT) / "fixtures/readme.txt"
        original = fixture.read_bytes()
        expected = scratch / NOTEPAD_OUTPUT
        # Check the saved bytes after QEMU exits, even if the count is wrong.
        saved = r"\[notepad[.]cc\] saved [0-9]+ bytes\b"
        if source:
            keys = ("ctrl-a", "z", "ctrl-z", "x", "ctrl-s")
            expected.write_bytes(b"x" + original)
            ready = rf"\[notepad[.]cc\] opened {len(original)} bytes"
        else:
            keys = ("ctrl-a", *(key_name(ch) for ch in NOTEPAD_EDIT), "ctrl-s")
            expected.write_bytes(NOTEPAD_EDIT.encode("ascii"))
            ready = r"\[notepad[.]cc\] window created: [0-9]+"
            # Older releases only report the HomeFS flush. Newer ones also
            # flush their temporary file before replacing the destination.
            saved += rf"|{ready}(?:(?!\[notepad[.]cc\] opened).)*?\[homefs\] flushed [0-9]+ bytes"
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
    if interactive:
        command = "doom -warp 1 1"
        log = logs / "release-doom-interactive.log"
        graphics = "I_InitGraphics: DOOM screen size:"
        success = DOOM_WAD + rf".*?{graphics}.*?{DOOM_SHELL_RETURN}"
        interaction = ("--interaction-pattern", graphics, "--followup-key", "up", "--followup-key", "up",
                       "--followup-key", "f10", "--followup-key", "y")
    else:
        command = "doom -timedemo demo1"
        log = logs / "release-doom.log"
        success = DOOM_WAD + rf".*?timed 7117 gametics in [0-9]+ realtics.*?{DOOM_SHELL_RETURN}"
        interaction = ()

    run(*smoke, "--image", str(image), "--private-image", "--log", str(log),
        "--setup-command", "ls", "--setup-success-pattern", LS, "--command", command,
        "--failure-pattern", r"doom: no WAD found|IWAD file '[^']+' not found!",
        "--success-pattern", success, *interaction)


def doom_saved_slot(image: Path, slot: int, description: bytes) -> bytes:
    name = f"doom/doomsav{slot}.dsg"
    prefix, size = homefs_files(read_homefs(image), (name,))[name]
    data = prefix.tobytes()
    # The Vanilla header holds a 24-byte description, 16-byte version,
    # skill, episode, map, four player flags and a three-byte level time.
    if (len(data) != size or size <= 50 or data[:24] != description.ljust(24, b"\0")
            or not data[24:40].startswith(b"version ") or data[-1] != 0x1d):
        raise ValueError(f"invalid Doom save at /home/{name}")
    ticks = int.from_bytes(data[47:50], "big")
    if data[40:47] != b"\2\1\1\1\0\0\0" or not ticks:
        raise ValueError(f"/home/{name} did not capture the single-player game on E1M1")
    print(f"/home/{name} saved E1M1 at tick {ticks} ({size} bytes, SHA-256 {hashlib.sha256(data).hexdigest()})")
    return data


def doom_menu_frame(monitor, screen: Path, region: tuple[int, int, int, int]) -> bytes:
    terminal.capture_screendump(monitor, screen)
    width, height, pixels = read_ppm(screen, "Doom menu")
    left, top, right, bottom = region
    if width < right or height < bottom:
        return b""
    return b"".join(pixels[(row * width + left) * 3:(row * width + right) * 3]
                    for row in range(top, bottom))


def doom_menu_title_digest(pixels: bytes) -> str:
    red_glyphs = bytes(red >= 105 and green <= 12 and blue <= 12
                       for red, green, blue in zip(pixels[::3], pixels[1::3], pixels[2::3]))
    return hashlib.sha256(red_glyphs).hexdigest()


def open_doom_menu(monitor, screen: Path, key: str, pause: float, deadline: float) -> None:
    title_region = (142, 95, 360, 132)
    expected = DOOM_MENU_TITLES[key]
    terminal.send_key(monitor, key, pause)
    retry_after = time.monotonic() + 30
    while time.monotonic() < deadline:
        if doom_menu_title_digest(doom_menu_frame(monitor, screen, title_region)) == expected:
            return
        if time.monotonic() >= retry_after:
            # Doom ignores this shortcut while a menu is already active.
            terminal.send_key(monitor, key, pause)
            retry_after = deadline
        time.sleep(0.7)
    raise RuntimeError(f"Doom did not display the {'Save' if key == 'f2' else 'Load'} Game menu")


def drive_doom_save_menu(monitor, log: Path, keys: list[str], pause: float, deadline: float,
                         screen: Path) -> None:
    menu_region = (130, 96, 554, 350)
    slot_region = (150, 146, 422, 189)
    commit = max(index for index, key in enumerate(keys) if key == "ret")
    flush_marker = b"[homefs] flushed "

    def wait_for_frame(region, previous: bytes, phase: str) -> bytes:
        while time.monotonic() < deadline:
            frame = doom_menu_frame(monitor, screen, region)
            if any(frame) and frame != previous:
                return frame
            time.sleep(0.7)
        raise RuntimeError(f"Doom did not redraw {phase}")

    for index, key in enumerate(keys):
        if key in DOOM_MENU_TITLES:
            wait_for_frame(menu_region, b"", f"before {key}")
            open_doom_menu(monitor, screen, key, pause, deadline)
            continue
        region = menu_region if key in ("f10", "down") else slot_region
        before = wait_for_frame(region, b"", f"before {key}")
        if index == commit:
            previous_flushes = log.read_bytes().count(flush_marker)
        terminal.send_key(monitor, key, pause)
        if key != "y":
            wait_for_frame(region, before, f"after {key}")
        if index == commit:
            while log.read_bytes().count(flush_marker) <= previous_flushes:
                if time.monotonic() >= deadline:
                    raise RuntimeError("Doom did not flush its save before quit")
                time.sleep(0.7)


def boot_doom_save(disk: Path, smoke: tuple[str, ...], log: Path, start_map: int,
                   keys: tuple[str, ...]) -> None:
    interaction = [argument for key in keys for argument in ("--followup-key", key)]
    success = (DOOM_WAD + rf".*?startmap: {start_map}  startepisode: 1"
               rf".*?{DOOM_GRAPHICS}.*?{DOOM_SHELL_RETURN}")
    driver = partial(drive_doom_save_menu, screen=disk.with_name("menu.ppm"))
    for attempt_log in (log, log.with_name(f"{log.stem}-retry.log")):
        args = terminal.parse_args([
            *smoke[1:], "--image", str(disk), "--log", str(attempt_log),
            "--setup-command", "ls", "--setup-success-pattern", LS,
            "--command", f"doom -warp 1 {start_map}", "--interaction-pattern", DOOM_GRAPHICS,
            "--failure-pattern", DOOM_SAVE_FAILURE, "--success-pattern", success, *interaction,
        ])
        if terminal.run(args, followup_driver=driver) == 0:
            return
        trace = terminal.read_log(attempt_log)
        if DOOM_COMMAND_MISSED not in trace or "doom: using IWAD " in trace:
            break
    raise RuntimeError(f"Doom menu check failed. See {attempt_log}")


def check_doom_save(image: Path, smoke: tuple[str, ...], logs: Path) -> None:
    logs.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="cupid-release-doom-save-") as directory:
        disk = Path(directory) / "doom-save.img"
        shutil.copyfile(image, disk)
        boot_doom_save(disk, smoke, logs / "release-doom-save.log", 1,
                       ("f2", "ret", *"save", "ret", "f10", "y"))
        first_slot = doom_saved_slot(disk, 0, b"SAVE")
        # Start a different map so the second slot can only contain E1M1 if
        # the load menu restored it from the saved slot on disk.
        boot_doom_save(disk, smoke, logs / "release-doom-reload.log", 2,
                       ("f3", "ret", "f2", "down", "ret", *"load", "ret", "f10", "y"))
        if doom_saved_slot(disk, 0, b"SAVE") != first_slot:
            raise ValueError("Doom changed the original slot during reload")
        doom_saved_slot(disk, 1, b"LOAD")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="published disk with the checked ISO and Freedoom")
    parser.add_argument("--qemu", default="qemu-system-i386")
    parser.add_argument("--nic", choices=("e1000", "rtl8139"), default="e1000")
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
    scope.add_argument("--doom-save", action="store_true",
                       help="save Freedoom from the menu and reload the slot on a second boot")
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
             "--nic", args.nic, "--timeout", str(args.timeout), "--setup-timeout", str(setup_timeout),
             "--key-pause", str(args.key_pause), "--require-command-completion", "--verify-smp-runtime")
    if args.capture_ac97:
        smoke += ("--capture-ac97", str(args.capture_ac97.resolve()))
    if args.doom_save:
        check_doom_save(image, smoke, logs)
        return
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
