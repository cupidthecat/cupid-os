## @file
#  @brief Check the shipped guest user plan and its runtime replay.

from pathlib import Path
import re
import sys
import tempfile
import unittest
from unittest.mock import patch

from tests.checkout import guest_project_root, source_file


ROOT = Path(__file__).resolve().parents[1]
GUEST_TOOLS = ROOT / "bootstrap" / "guest"
with patch.object(sys, "path", [str(GUEST_TOOLS), *sys.path]):
    import check_guest_user_runtime as user_runtime


class GuestUserProjectTests(unittest.TestCase):
    def test_shipped_plan_creates_outputs_and_builds_every_user_example(self):
        lines = source_file(ROOT, "src/user/cupidbuild.job").read_text(encoding="ascii").splitlines()
        self.assertEqual(list(zip(lines[::2], lines[1::2], strict=True)), [
            ("mkdir", "build"),
            ("compile-list", "jobs/examples.job"),
            *(("link", f"jobs/{Path(source).stem}.job") for source in user_runtime.USER_SOURCES),
        ])
        sources = source_file(ROOT, "src/user/jobs/examples.job").read_text(encoding="ascii").splitlines()
        self.assertEqual(sources[:3], ["root .", "include /", "sources"])
        self.assertEqual(list(zip(sources[3::2], sources[4::2], strict=True)), [
            ("/" + Path(source).relative_to("user").as_posix(), f"build/{Path(source).stem}.o")
            for source in user_runtime.USER_SOURCES
        ])
        for source in user_runtime.USER_SOURCES:
            name = Path(source).stem
            self.assertEqual(source_file(ROOT, f"src/user/jobs/{name}.job").read_text(encoding="ascii"),
                             f"build/{name}.elf\n0x01c00000\n_start\nbuild/{name}.o\n")

    def test_runtime_installs_checked_jobs_then_rebuilds_twice_from_the_project(self):
        with tempfile.TemporaryDirectory() as temporary:
            scratch = Path(temporary)
            with (
                patch.object(user_runtime, "write_homefs") as write_homefs,
                patch.object(user_runtime, "create_disk") as create_disk,
                patch.object(user_runtime, "run") as run,
                patch.object(user_runtime, "read_homefs", return_value=b"saved") as read_homefs,
                patch.object(user_runtime, "compare_homefs_files") as compare,
            ):
                root = guest_project_root(ROOT)
                user_runtime.check(scratch, root, "qemu", 75)

            files = dict(write_homefs.call_args.args[1])
            self.assertEqual(set(files), {b"readme.txt", *(
                f"project/{name}".encode("ascii") for name in user_runtime.USER_PROJECT_FILES
            )})
            for name in user_runtime.USER_PROJECT_FILES:
                self.assertEqual(files[f"project/{name}".encode("ascii")], (root / name).read_bytes())
            self.assertNotIn(b"cupidbuild.job", files)
            self.assertFalse(any(".iso:" in str(item) for item in create_disk.call_args.args))

            arguments = run.call_args.args
            commands = [arguments[index + 1] for index, value in enumerate(arguments)
                        if value in ("--setup-command", "--command")]
            project = f"/home/{user_runtime.USER_PROJECT_DIRECTORY}"
            self.assertEqual(commands, [f"cd {project}", "exec /disk/b", "exec /disk/b", *(
                f"exec {project}/build/{Path(source).stem}.elf" for source in user_runtime.USER_SOURCES
            )])
            patterns = [arguments[index + 1] for index, value in enumerate(arguments)
                        if value in ("--setup-success-pattern", "--success-pattern")]
            cat = re.compile(patterns[3], re.DOTALL)
            trace = (
                f"[elf] Loaded {project}/build/cat.elf as PID 4 (ELF32)\n"
                "[elf-syscall] pid=4 op=print bytes=62 fnv1a=0xc12ed628\n"
                "[elf-syscall] pid=4 op=exit\n"
                '[PROCESS] PID 4 "/home/project/user/build/cat.el" exiting\n'
                "[PROCESS] PID 4 released external image lease 1\n"
            )
            self.assertRegex(trace, cat)
            self.assertNotRegex(trace.replace("PID 4 released", "PID 5 released"), cat)
            listing = re.compile(patterns[-1], re.DOTALL)
            trace = trace.replace("cat.elf", "ls.elf").replace("bytes=62 fnv1a=0xc12ed628",
                                                              "bytes=8 fnv1a=0x2058e496")
            self.assertRegex(trace, listing)
            self.assertNotRegex(trace.replace("bytes=8 fnv1a=0x2058e496", "bytes=3 fnv1a=0x5acad8be"),
                                listing)
            read_homefs.assert_called_once_with(scratch / "user.img")
            self.assertEqual(compare.call_args.args, (b"saved", {
                f"{user_runtime.USER_PROJECT_DIRECTORY}/build/{Path(source).stem}{suffix}":
                    root / "user/build" / f"{Path(source).stem}{reference_suffix}"
                for source in user_runtime.USER_SOURCES
                for suffix, reference_suffix in ((".o", ".o"), (".elf", ""))
            }))

    def test_missing_checked_job_stops_before_disk_publication(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            with (
                patch.object(user_runtime, "create_disk") as create_disk,
                patch.object(user_runtime, "run") as run,
            ):
                with self.assertRaises(FileNotFoundError):
                    user_runtime.check(root, root, "qemu", 75)
            create_disk.assert_not_called()
            run.assert_not_called()


if __name__ == "__main__":
    unittest.main()
