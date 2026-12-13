from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bootstrap" / "guest"))

import check_guest_kernel_plan as replay
import check_guest_release_runtime as runtime
import check_guest_source_plan as plan
from tools.hostbuild_disk import StageFile


class GuestReleaseOutputTests(unittest.TestCase):
    def test_checked_wad_accepts_both_wad_headers(self):
        with tempfile.TemporaryDirectory() as directory:
            wad = Path(directory) / "freedoom1.wad"
            for identifier in (b"IWAD", b"PWAD"):
                with self.subTest(identifier=identifier):
                    wad.write_bytes(identifier + b"\0\0\0\0\x0c\0\0\0")
                    self.assertEqual(
                        plan.checked_wad(wad),
                        StageFile(wad.resolve(), "/wads/freedoom1.wad"),
                    )

    def test_invalid_wad_does_not_replace_the_work_disk(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            disk = root / "work.img"
            disk.write_bytes(b"previous work disk")
            wad = root / "freedoom1.wad"
            for contents, diagnostic in (
                (b"version https://git-lfs.github.com/spec/v1\n", "Git LFS pointer"),
                (b"IWAD", "does not have a WAD header"),
                (b"invalid file", "does not have a WAD header"),
            ):
                with self.subTest(contents=contents):
                    wad.write_bytes(contents)
                    result = subprocess.run(
                        [sys.executable, plan.__file__, "--prepare-work-disk", disk, "--stage-wad", wad],
                        capture_output=True, text=True, timeout=20,
                    )
                    self.assertEqual(result.returncode, 2)
                    self.assertIn(diagnostic, result.stderr)
                    self.assertEqual(disk.read_bytes(), b"previous work disk")
                    self.assertCountEqual(root.iterdir(), (disk, wad))

    def test_release_requires_the_rebuilt_worker_to_publish_the_verified_image(self):
        project = "/home/project"
        tools = project + "/bootstrap/guest/selfhost"
        worker = tools + "/build/cupidbuild.elf"
        output = project + "/build/cupidos.img"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            with (patch.object(plan, "prepare_installed_tree", return_value={}) as prepare,
                  patch.object(replay, "run") as run, patch.object(replay, "write_reference_disk"),
                  patch.object(replay, "read_homefs"), patch.object(replay, "compare_homefs_files",
                               return_value={"project/build/cupidos.img": b"checked release"}) as compare,
                  patch.object(replay, "boot_disk") as boot):
                plan.check_installed(root, root, "qemu", 3600, True, image_mib=200, rebuild_worker=True)
            self.assertTrue(prepare.call_args.kwargs["native_project"])
            self.assertEqual(prepare.call_args.kwargs["disk_mib"], 384)
            command = run.call_args.args
            self.assertEqual([command[i + 1] for i, option in enumerate(command) if option == "--setup-command"],
                             [f"cd {tools}", "exec /disk/b", f"cd {project}"])
            self.assertEqual(command[command.index("--command") + 1], f"exec {worker}")
            setup_patterns = [command[i + 1] for i, option in enumerate(command) if option == "--setup-success-pattern"]
            stages = ((setup_patterns[1], "/disk/b", "cupidld", worker),
                      (command[command.index("--success-pattern") + 1], worker, "cupiddisk", output))
            for expression, executable, producer, product in stages:
                with self.subTest(executable=executable):
                    pattern = re.compile(expression, re.S)
                    transcript = (f"[elf] Loaded {executable} as PID 4 (ELF32)\n"
                                  f"[{producer}-guest] wrote {product}\n[cupidbuild-guest] build complete\n"
                                  f'[PROCESS] PID 4 "{executable[:31]}" exiting\n'
                                  "[PROCESS] PID 4 released compiler image lease 2")
                    self.assertRegex(transcript, pattern)
                    for old, new in ((f"Loaded {executable}", "Loaded /other"), (f"wrote {product}", "wrote /other"),
                                     ('PID 4 "', 'PID 3 "'), ("PID 4 released", "PID 3 released")):
                        self.assertNotRegex(transcript.replace(old, new), pattern)
            self.assertEqual(compare.call_args.args[1][worker.removeprefix("/home/")],
                             replay.BUILD / "cupidbuild-guest.elf")
            self.assertEqual(boot.call_args.args[1], b"checked release")

    def test_rebuild_worker_rejects_missing_size_and_conflicting_modes_before_preparation(self):
        script = Path(plan.__file__)
        for arguments, diagnostic in (([], "release size"), (["--link-only"], "full source rebuild"),
                                      (["--check-project-layout"], "full source rebuild"),
                                      (["--prepare-work-disk", "work.img"], "full source rebuild")):
            with self.subTest(arguments=arguments):
                result = subprocess.run([sys.executable, script, "--rebuild-worker", *arguments],
                                        capture_output=True, text=True, timeout=20)
                self.assertEqual(result.returncode, 2)
                self.assertIn(diagnostic, result.stderr)

    def test_export_uses_compared_bytes_only_after_boot(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            destination = scratch / "cupidos.img"
            previous = b"previous checked image"
            checked = b"image read back from HomeFS"
            destination.write_bytes(previous)
            args = (scratch, scratch, scratch / "work.img", "qemu", 10, {})
            kwargs = {"image_mib": 200, "release_output": destination}
            products = {"cupidos.img": checked}
            with (patch.object(replay, "run"), patch.object(replay, "write_reference_disk"),
                  patch.object(replay, "read_homefs"),
                  patch.object(replay, "compare_homefs_files", return_value=products)):
                with patch.object(replay, "boot_disk", side_effect=RuntimeError("boot failed")):
                    with self.assertRaisesRegex(RuntimeError, "boot failed"):
                        replay.execute_kernel_plan(*args, **kwargs)
                self.assertEqual(destination.read_bytes(), previous)

                def check_boot_order(media, contents, smoke, log, *, complete):
                    self.assertEqual(destination.read_bytes(), previous)
                    self.assertEqual(contents, checked)
                    self.assertTrue(complete)

                with patch.object(replay, "boot_disk", side_effect=check_boot_order):
                    replay.execute_kernel_plan(*args, **kwargs)

            self.assertEqual(destination.read_bytes(), checked)
            self.assertEqual(list(scratch.iterdir()), [destination])

    def test_failed_image_writeback_keeps_previous_release(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            destination = scratch / "cupidos.img"
            previous = b"previous checked image"
            destination.write_bytes(previous)
            with patch.object(replay.os, "fsync", side_effect=OSError("writeback failed")):
                with self.assertRaisesRegex(OSError, "writeback failed"):
                    replay.save_checked_disk(destination, b"new checked image")
            self.assertEqual(destination.read_bytes(), previous)
            self.assertEqual(list(scratch.iterdir()), [destination])


class GuestReleaseInputsTests(unittest.TestCase):
    def test_release_assets_stay_on_the_working_fat_volume(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            source = scratch / "main.cc"
            source.write_bytes(b"void main() {}\n")
            iso = scratch / "hello.iso"
            iso.write_bytes(b"ISO staged on FAT only")
            wad = scratch / "freedoom1.wad"
            wad.write_bytes(b"WAD staged on FAT only")
            assets = (StageFile(iso, "/hello.iso"), StageFile(wad, "/wads/freedoom1.wad"))
            image = scratch / "working.img"
            jobs = {Path("cupidbuild.job"): b"project-kernel\nkernel.job\n"}

            with patch.object(plan, "create_disk") as create:
                plan.stage_installed_tree(scratch, scratch, image, (), (Path("main.cc"),),
                                          image_assets=assets, native_plan=jobs)

            manifest = scratch / "stage-expected"
            manifest.write_bytes(b"/disk/release/a0\n/hello.iso\n/disk/release/a1\n/wads/freedoom1.wad\n")
            payload = (scratch / "homefs.sys").read_bytes()
            replay.compare_homefs_files(payload, {
                "project/main.cc": source, "project/disk-assets": manifest,
            })
            self.assertNotIn(iso.read_bytes(), payload)
            self.assertNotIn(wad.read_bytes(), payload)
            self.assertEqual(create.call_args.args[-2:], (f"{iso}:/release/a0", f"{wad}:/release/a1"))


class GuestReleaseRuntimeTests(unittest.TestCase):
    def test_doom_save_uses_the_selected_network_adapter_on_both_boots(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            image = root / "release.img"
            image.write_bytes(b"checked release")
            for adapter, options in (("e1000", ()), ("rtl8139", ("--nic", "rtl8139"))):
                with self.subTest(adapter=adapter):
                    arguments = (str(runtime.__file__), str(image), "--logs", str(root),
                                 "--doom-save", *options)
                    with (patch.object(sys, "argv", arguments),
                          patch.object(runtime, "check_doom_save") as check):
                        runtime.main()
                    check.assert_called_once()
                    selected, smoke, logs = check.call_args.args
                    self.assertEqual((selected, logs), (image, root))
                    self.assertEqual(smoke[smoke.index("--nic") + 1], adapter)

    def test_release_rejects_an_unknown_network_adapter(self):
        result = subprocess.run([sys.executable, runtime.__file__, "release.img", "--nic", "other"],
                                capture_output=True, text=True, timeout=20)
        self.assertEqual(result.returncode, 2)
        self.assertIn("invalid choice", result.stderr)

    def test_notepad_reads_back_the_edited_file_on_a_private_copy(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            image = scratch / "original.img"
            homefs = scratch / "homefs.sys"
            image.write_bytes(b"original disk")

            def run_smoke(program, *command):
                target = Path(command[command.index("--image") + 1])
                self.assertNotEqual(target, image)
                self.assertEqual(target.read_bytes(), image.read_bytes())
                if program == "tools/hostbuild.py":
                    self.assertEqual(command[0], "stage")
                    return
                self.assertEqual(program, "smoke")
                self.assertEqual(command[command.index("--command") + 1], "cc /disk/np.cc")
                keys = [command[index + 1] for index, option in enumerate(command) if option == "--followup-key"]
                self.assertEqual(keys[0], "ctrl-a")
                self.assertEqual(keys[-1], "ctrl-s")
                saved = re.compile(command[command.index("--success-pattern") + 1], re.S)
                window = "[notepad.cc] window created: 2\n"
                flush = "[homefs] flushed 345 bytes\n"
                self.assertRegex(window + flush, saved)
                pending = window + "[notepad.cc] opened 28 bytes\n" + flush
                self.assertNotRegex(pending, saved)
                self.assertRegex(pending + "[notepad.cc] saved 13 bytes", saved)
                self.assertRegex(pending + "[notepad.cc] saved 12 bytes", saved)
                replay.write_homefs(homefs, ((b"npcheck.txt", b"edit saved 42"),))
                target.write_bytes(homefs.read_bytes())

            with patch.object(runtime, "run", side_effect=run_smoke), patch.object(runtime, "read_homefs", Path.read_bytes):
                runtime.check_notepad(image, ("smoke",), scratch)
            self.assertEqual(image.read_bytes(), b"original disk")

    def test_notepad_rejects_a_wrong_save(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            image = scratch / "original.img"
            for saved in (b"unchanged ISO fixture", b"edit sved 42", b"edit saved 24"):
                with self.subTest(saved=saved):
                    replay.write_homefs(image, ((b"npcheck.txt", saved),))
                    with (patch.object(runtime, "run"),
                          patch.object(runtime, "read_homefs", Path.read_bytes)):
                        with self.assertRaisesRegex(ValueError, "differs from the checked file"):
                            runtime.check_notepad(image, ("smoke",), scratch)

    def test_notepad_source_preserves_long_lines_line_endings_and_the_last_byte(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            source = scratch / "sample.cc"
            source.write_bytes(b"p" * 701 + b"\r\n" + b"line\n" * 7000 + b"\xc3\xa9")
            edited = b"x" + source.read_bytes()
            for saved in (edited, edited[:32766], edited[:-1] + b"z"):
                with self.subTest(length=len(saved), last=saved[-1:]):
                    image = scratch / "original.img"
                    replay.write_homefs(image, ((b"npcheck.txt", saved),))
                    with patch.object(runtime, "run") as run, patch.object(runtime, "read_homefs", Path.read_bytes):
                        if saved == edited:
                            runtime.check_notepad(image, ("smoke",), scratch, source)
                            command = run.call_args.args
                            keys = [command[i + 1] for i, option in enumerate(command) if option == "--followup-key"]
                            self.assertEqual(keys, ["ctrl-a", "z", "ctrl-z", "x", "ctrl-s"])
                            pattern = command[command.index("--success-pattern") + 1]
                            self.assertRegex(f"[notepad.cc] saved {len(edited) - 1} bytes", pattern)
                        else:
                            with self.assertRaisesRegex(ValueError, "differs from the checked file"):
                                runtime.check_notepad(image, ("smoke",), scratch, source)

    def test_ed_checks_interactive_write_and_append_without_changing_the_release(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            source = scratch / "long.cc"
            original = b"a" * 610 + b"\r\n" + b"source line\n" * 1300 + b"last"
            source.write_bytes(original)
            release = scratch / "release.img"
            release.write_bytes(b"unchanged release")
            for written, appended in ((original, original * 2), (original[:3751], original * 2),
                                      (original, original * 2 + b"\x00")):
                with self.subTest(written=len(written), appended=len(appended)):
                    def exercise(tool, *command):
                        disk = Path(command[command.index("--image") + 1])
                        self.assertNotEqual(disk, release)
                        if tool == "smoke":
                            self.assertIn("ed /disk/s.txt", command)
                            keys = [command[i + 1] for i, opt in enumerate(command) if opt == "--followup-key"]
                            self.assertEqual(keys, [*map(runtime.key_name, "wq /home/esave.txt"), "ret"])
                            replay.write_homefs(disk, ((b"esave.txt", written), (b"edout.txt", appended)))
                    with patch.object(runtime, "run", side_effect=exercise), patch.object(runtime, "read_homefs", Path.read_bytes):
                        if written == original and appended == original * 2:
                            runtime.check_ed(release, ("smoke",), scratch, source)
                        else:
                            with self.assertRaisesRegex(ValueError, "differs from the checked file"):
                                runtime.check_ed(release, ("smoke",), scratch, source)
                    self.assertEqual(release.read_bytes(), b"unchanged release")

    def test_interactive_doom_checks_graphics_and_shell_return(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            image = root / "release.img"
            image.write_bytes(b"checked release")
            capture = root / "playback.wav"
            arguments = ("check_guest_release_runtime.py", str(image), "--logs", str(root),
                         "--doom-interactive", "--capture-ac97", str(capture))
            with patch.object(sys, "argv", arguments), patch.object(runtime, "run") as run:
                runtime.main()
            run.assert_called_once()
            command = run.call_args.args

        def argument(option):
            return command[command.index(option) + 1]

        self.assertEqual(argument("--command"), "doom -warp 1 1")
        self.assertEqual(argument("--setup-command"), "ls")
        self.assertEqual(argument("--capture-ac97"), str(capture))
        self.assertIn("--private-image", command)
        keys = [command[i + 1] for i, option in enumerate(command) if option == "--followup-key"]
        self.assertEqual(keys, ["up", "up", "f10", "y"])
        graphics = "I_InitGraphics: DOOM screen size: w x h: 320 x 200"
        self.assertRegex(graphics, argument("--interaction-pattern"))
        success = re.compile(argument("--success-pattern"), re.S)
        trace = ("doom: using IWAD /disk/wads/freedo~1.wad\n"
                 + graphics + "\n[doom] returned to shell")
        self.assertRegex(trace, success)
        for incomplete in (trace.replace("freedo~1", "different"),
                           trace.replace(graphics, ""),
                           trace.split("[doom]")[0]):
            with self.subTest(incomplete=incomplete):
                self.assertNotRegex(incomplete, success)
        self.assertRegex("IWAD file '/disk/wads/freedo~1.wad' not found!",
                         argument("--failure-pattern"))

    def test_doom_reports_missing_wad_as_failure(self):
        with patch.object(runtime, "run") as run:
            runtime.check_doom(Path("cupidos.img"), ("smoke",), Path("build"))
        command = run.call_args.args
        failure = command[command.index("--failure-pattern") + 1]
        success = command[command.index("--success-pattern") + 1]
        opened_wrong_path = "IWAD file '/disk/was/freedo~1.wad' not found!\n[doom] returned to shell"
        completed = ("doom: using IWAD /disk/wads/freedo~1.wad\n"
                     "timed 7117 gametics in 19179 realtics (12.987904 fps)\n[doom] returned to shell")
        self.assertRegex(opened_wrong_path, failure)
        self.assertNotRegex(opened_wrong_path, re.compile(success, re.S))
        self.assertRegex(completed, re.compile(success, re.S))
        self.assertNotRegex(completed, failure)

    def test_doom_save_reuses_one_private_disk_across_two_boots(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            image = root / "release.img"
            image.write_bytes(b"checked release")
            boots = []

            def run_smoke(args, *, followup_driver):
                self.assertTrue(callable(followup_driver))
                self.assertNotEqual(args.image, image)
                self.assertFalse(args.private_image)
                boots.append(args)
                args.image.write_bytes(args.image.read_bytes() + b" saved")
                return 0

            def read_saved(disk, slot, description):
                self.assertEqual(disk, boots[0].image)
                self.assertTrue(disk.read_bytes().endswith(b" saved"))
                return {0: b"original slot", 1: b"reloaded slot"}[slot]

            argv = ("check_guest_release_runtime.py", str(image), "--logs", str(root), "--doom-save")
            with (patch.object(sys, "argv", argv), patch.object(runtime.terminal, "run", side_effect=run_smoke),
                  patch.object(runtime, "doom_saved_slot", side_effect=read_saved) as saved):
                runtime.main()

            self.assertEqual(image.read_bytes(), b"checked release")
            self.assertEqual([boot.image for boot in boots], [boots[0].image] * 2)
            self.assertEqual([boot.command for boot in boots], ["doom -warp 1 1", "doom -warp 1 2"])
            self.assertEqual([boot.followup_key[:2] for boot in boots], [["f2", "ret"], ["f3", "ret"]])
            self.assertEqual([call.args[1:] for call in saved.call_args_list],
                             [(0, b"SAVE"), (0, b"SAVE"), (1, b"LOAD")])

    def test_doom_save_requires_the_expected_description_map_and_end_marker(self):
        name = "doom/doomsav1.dsg"
        saved = (b"LOAD".ljust(24, b"\0") + b"version 109".ljust(16, b"\0")
                 + b"\2\1\1\1\0\0\0\0\0\1" + b"archived state\x1d")
        for payload, error in (
            (saved, None),
            (b"NOPE" + saved[4:], "invalid Doom save"),
            (saved[:42] + b"\2" + saved[43:], "did not capture the single-player game on E1M1"),
            (saved[:-1] + b"\0", "invalid Doom save"),
        ):
            with (self.subTest(payload=payload), patch.object(runtime, "read_homefs"),
                  patch.object(runtime, "homefs_files",
                               return_value={name: (memoryview(payload), len(payload))})):
                if error is None:
                    self.assertEqual(runtime.doom_saved_slot(Path("release.img"), 1, b"LOAD"), saved)
                else:
                    with self.assertRaisesRegex(ValueError, error):
                        runtime.doom_saved_slot(Path("release.img"), 1, b"LOAD")

    def test_doom_save_retries_a_missed_command_before_opening_the_wad(self):
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "save.log"
            for wad_opened in (False, True):
                with self.subTest(wad_opened=wad_opened):
                    attempts = []

                    def run_smoke(args, *, followup_driver):
                        attempts.append(args.log)
                        if len(attempts) > 1:
                            return 0
                        text = "doom: using IWAD /disk/wads/freedo~1.wad\n" if wad_opened else ""
                        args.log.write_text(text + runtime.DOOM_COMMAND_MISSED, encoding="ascii")
                        return 1

                    with patch.object(runtime.terminal, "run", side_effect=run_smoke):
                        if wad_opened:
                            with self.assertRaisesRegex(RuntimeError, "Doom menu check failed"):
                                runtime.boot_doom_save(Path("private.img"), ("smoke",), log, 1, ("f2", "ret"))
                            self.assertEqual(attempts, [log])
                        else:
                            runtime.boot_doom_save(Path("private.img"), ("smoke",), log, 1, ("f2", "ret"))
                            self.assertEqual(attempts, [log, log.with_name("save-retry.log")])

    def test_doom_menu_reads_only_the_requested_pixels(self):
        with tempfile.TemporaryDirectory() as directory:
            screen = Path(directory) / "screen.ppm"
            pixels = bytes(range(18))
            screen.write_bytes(b"P6\n3 2\n255\n" + pixels)
            with patch.object(runtime.terminal, "capture_screendump"):
                self.assertEqual(runtime.doom_menu_frame(None, screen, (1, 0, 3, 2)),
                                 pixels[3:9] + pixels[12:18])
                self.assertEqual(runtime.doom_menu_frame(None, screen, (0, 0, 4, 2)), b"")

    def test_doom_save_waits_for_the_menu_title_after_an_unrelated_redraw(self):
        title = bytes((160, 0, 0, 0, 0, 0))
        background_changed = bytes((200, 85, 96, 0, 0, 0))
        monitor = object()
        screen = Path("screen.ppm")
        with (patch.dict(runtime.DOOM_MENU_TITLES, f2=runtime.doom_menu_title_digest(title)),
              patch.object(runtime, "doom_menu_frame", side_effect=(background_changed, title)) as frame,
              patch.object(runtime.terminal, "send_key") as send, patch.object(runtime.time, "sleep")):
            runtime.open_doom_menu(monitor, screen, "f2", 3, runtime.time.monotonic() + 60)
        send.assert_called_once_with(monitor, "f2", 3)
        self.assertEqual(frame.call_count, 2)


if __name__ == "__main__":
    unittest.main()
