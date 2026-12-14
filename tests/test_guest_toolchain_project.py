## @file
#  @brief Check the installed toolchain plan, source closure and runtime evidence.

from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from tests.checkout import guest_project_root, source_file


ROOT = Path(__file__).resolve().parents[1]
GUEST_TOOLS = ROOT / "bootstrap" / "guest"
with patch.object(sys, "path", [str(GUEST_TOOLS), *sys.path]):
    import check_guest_peer_self_host as peer_replay
    import check_guest_toolchain_project as toolchain_project


class GuestToolchainProjectTests(unittest.TestCase):
    def test_jpeg_peer_stages_the_asset_with_its_original_identity(self):
        name = "file_example_JPG_1MB.jpg"
        jobs, inputs, (_, reference) = peer_replay.fixture(ROOT, "cupidobj")
        jpeg = source_file(ROOT, f"src/assets/home/{name}")
        self.assertTrue(jpeg.is_file())
        self.assertEqual(inputs, (f"{jpeg}:/in.jpg",))
        self.assertEqual(jobs[0][1].splitlines()[-1], f"/{name}".encode("ascii"))
        self.assertEqual(reference, ROOT / (name + ".o"))

    def test_shipped_plans_match_every_current_peer_link_order(self):
        expected = toolchain_project.project_plan_files()
        for relative, contents in expected.items():
            self.assertEqual((ROOT / relative).read_bytes(), contents)
        for name, variable in (("cupidc", "GUEST_COMPILER_OBJECTS"), ("cupidasm", "GUEST_ASSEMBLER_OBJECTS"),
                               ("cupiddis", "GUEST_DISASSEMBLER_OBJECTS"), ("cupidld", "GUEST_LINKER_OBJECTS"), ("cupidobj", "GUEST_OBJECTS"),
                               ("cupidbuild", "GUEST_BUILD_OBJECTS")):
            result = subprocess.run(
                ["make", "-s", "-C", "bootstrap/guest", "--eval",
                 f"print-tool-objects:;@echo $({variable})", "print-tool-objects"],
                cwd=guest_project_root(ROOT), capture_output=True, text=True, check=True,
            )
            self.assertEqual([Path(path).name for path in result.stdout.split()], [
                Path(source).with_suffix(".o").name for source in peer_replay.PEERS[name]
            ])

    def test_closure_contains_nested_fragments_and_leaves_host_adapters_out(self):
        paths = toolchain_project.toolchain_project_files(guest_project_root(ROOT))
        self.assertEqual(len(paths), 73)
        self.assertTrue(set(map(Path, peer_replay.PEERS["cupidbuild"])).issubset(paths))
        self.assertIn(Path("toolchain/fat16_name_profiles.inc"), paths)
        self.assertIn(Path("toolchain/cupidobj_install_sources.inc"), paths)
        self.assertIn(Path("toolchain/cupidbuild_jpeg.h"), paths)
        self.assertIn(Path("user/cupid.h"), paths)
        self.assertNotIn(Path("toolchain/ctool_host.cc"), paths)
        self.assertNotIn(Path("toolchain/hosted/i386-linux/runtime.cc"), paths)
        self.assertFalse(any(path.as_posix().startswith("TempleOS/") for path in paths))

    def test_closure_rejects_a_changed_plan_or_missing_header_before_staging(self):
        sources = dict.fromkeys(toolchain_project.TOOL_PLANS, ("toolchain/a.cc",))
        with tempfile.TemporaryDirectory() as temporary, patch.object(toolchain_project, "PEERS", sources):
            root = Path(temporary)
            for relative, contents in toolchain_project.project_plan_files().items():
                (root / relative).parent.mkdir(parents=True, exist_ok=True)
                (root / relative).write_bytes(contents)
            source = root / "toolchain/a.cc"
            source.parent.mkdir()
            source.write_text('#include "missing.h"\n', encoding="ascii")
            with self.assertRaisesRegex(ValueError, "cannot resolve include 'missing.h'"):
                toolchain_project.toolchain_project_files(root)
            source.with_name("missing.h").write_bytes(b"/* ready */\n")
            for path in toolchain_project.BEHAVIOR_FILES:
                (root / path).parent.mkdir(parents=True, exist_ok=True)
                (root / path).write_bytes(b"fixture")
            self.assertIn(Path("toolchain/missing.h"), toolchain_project.toolchain_project_files(root))
            plan = root / toolchain_project.PROJECT_DIRECTORY / "compiler.job"
            plan.write_bytes(plan.read_bytes().replace(b"0x01e00000", b"0x01c00000"))
            with self.assertRaisesRegex(ValueError, "differs from the guest tool source mapping"):
                toolchain_project.toolchain_project_files(root)

    def write_user_reference_files(self, root):
        build = root / "user/build"
        build.mkdir(parents=True)
        for source in toolchain_project.USER_SOURCES:
            name = Path(source).stem
            (build / name).touch()
            (build / f"{name}.o").touch()

    def test_runtime_replaces_every_tool_output_before_rebuilt_worker_runs(self):
        with tempfile.TemporaryDirectory() as temporary:
            scratch = Path(temporary)
            root = scratch / "checkout"
            build = root / "build/guest-engine"
            build.mkdir(parents=True)
            (build / "cupidbuild-guest.elf").touch()
            self.write_user_reference_files(root)
            for source in toolchain_project.USER_PROJECT_FILES:
                relative = Path(source)
                destination = root / relative
                destination.parent.mkdir(parents=True, exist_ok=True)
                destination.write_bytes((guest_project_root(ROOT) / relative).read_bytes())
            plans = toolchain_project.project_plan_files()
            for relative, contents in plans.items():
                destination = root / relative
                destination.parent.mkdir(parents=True, exist_ok=True)
                destination.write_bytes(contents)
            with (
                patch.object(toolchain_project, "toolchain_project_files", return_value=frozenset(plans)),
                patch.object(toolchain_project, "write_homefs") as write_homefs,
                patch.object(toolchain_project, "create_disk"),
                patch.object(toolchain_project, "run") as run,
                patch.object(toolchain_project, "read_homefs", return_value=b"saved"),
                patch.object(toolchain_project, "hosted_disassembly", return_value=b"report"),
                patch.object(toolchain_project, "compare_homefs_files") as compare,
            ):
                toolchain_project.check(scratch, root, "qemu", 75)
            files = dict(write_homefs.call_args.args[1])
            for relative, contents in toolchain_project.project_plan_files().items():
                self.assertEqual(files[f"project/{relative.as_posix()}".encode("ascii")], contents)
            arguments = run.call_args.args
            commands = [arguments[index + 1] for index, value in enumerate(arguments)
                        if value in ("--setup-command", "--command")]
            save = (scratch / "save.cc").read_text(encoding="ascii")
            for name in toolchain_project.TOOL_PLANS:
                self.assertIn(f'/{name}.elf", "/home/project/bootstrap/guest/selfhost/build/previous-{name}.elf") != 0', save)
            self.assertLess(commands.index("cc /disk/save.cc"), commands.index("exec build/previous-cupidbuild.elf"))
            self.assertLess(commands.index("exec build/previous-cupidbuild.elf"), commands.index("exec build/cupidc.elf"))
            shell = source_file(ROOT, "src/kernel/lang/shell/shell_internal.h").read_text(encoding="utf-8")
            limit = int(re.search(r"#define MAX_INPUT_LEN ([0-9]+)", shell).group(1))
            self.assertTrue(all(len(command) < limit for command in commands))
            references = compare.call_args.args[1]
            output = f"project/{toolchain_project.PROJECT_OUTPUT.as_posix()}"
            for name in toolchain_project.TOOL_PLANS:
                self.assertEqual(references[f"{output}/previous-{name}.elf"], references[f"{output}/{name}.elf"])
            self.assertEqual(commands.count("exec build/cupidasm.elf"), 2)
            inspects = [index for index, command in enumerate(commands) if command == "exec build/cupiddis.elf"]
            self.assertEqual(len(inspects), 2)
            self.assertLess(inspects[0], commands.index("cc /disk/bad.cc"))
            self.assertGreater(inspects[1], commands.index("cc /disk/bad.cc"))
            self.assertEqual(references[f"{output}/asm-check.txt"].read_bytes(), b"report")
            self.assertLess(commands.index("cc /disk/bad.cc"),
                            commands.index("exec build/cupidld.elf"))
            failure = arguments[arguments.index("--failure-pattern") + 1]
            self.assertRegex("[toolchain-check] failed cupidbuild", failure)
            self.assertRegex("[exec] Cannot open /home/missing.elf", failure)
            self.assertEqual(len(references), 52)

    def test_resume_rejects_an_incomplete_first_generation_before_boot(self):
        with tempfile.TemporaryDirectory() as temporary:
            scratch = Path(temporary)
            root = scratch / "checkout"
            self.write_user_reference_files(root)
            snapshot = scratch / "saved.sys"
            toolchain_project.write_homefs(snapshot, ((b"project/readme", b"incomplete"),))
            with (
                patch.object(toolchain_project, "toolchain_project_files", return_value=frozenset()),
                patch.object(toolchain_project, "create_disk") as disk,
            ):
                with self.assertRaisesRegex(ValueError, "missing guest files"):
                    toolchain_project.check(scratch, root, "qemu", 75, snapshot)
            disk.assert_not_called()


if __name__ == "__main__":
    unittest.main()
