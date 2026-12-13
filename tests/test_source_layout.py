"""Keep the source review separate from archived and generated code."""

from pathlib import Path
import tempfile
import unittest

from tests.checkout import source_file
from tools import source_layout as layout


class SourceLayoutTests(unittest.TestCase):
    def test_exclusions_and_local_doom_headers(self):
        for name in ("TempleOS/keep.cc", "third_party/source.h", "build/main.o"):
            self.assertIsNone(layout.source_role(name))
        self.assertEqual(layout.source_role("kernel/audio/memio.cc"), "vendored")
        self.assertEqual(layout.source_role("kernel/doom/src/g_game.cc"), "vendored")
        self.assertEqual(layout.source_role("kernel/doom/src/include_stubs/stdio.h"), "project")
        self.assertEqual(layout.source_role("kernel/tls/tls_ca_bundle_data.cc"), "generated")

    def test_assembly_case_and_c_tags(self):
        self.assertIsNone(layout.header_problem("src/entry.ASM", b"; @file entry.ASM\n; @brief Hand off to C.\n"))
        self.assertIn("2 file", layout.header_problem("a.cc", b"/** @file a.cc\n * @file a.cc\n"))
        self.assertIn("filename", layout.header_problem("a.h", b"/** @file b.h */"))
        self.assertIn("brief", layout.header_problem("a.h", b"/**\n * @file a.h\n */"))
        self.assertIsNone(layout.header_problem("a.h", b"/**\r\n * @file a.h\r\n * @brief Declare A.\r\n *\r\n * Used by B.\r\n */"))

    def test_assembly_comment_matches_the_assembler(self):
        name = "tests/support/windows_i386_stack.S"
        header = b"# @file windows_i386_stack.S\n# @brief Switch stacks.\n"
        self.assertIsNone(layout.header_problem(name, header))
        self.assertIn("hash", layout.header_problem(name, header.replace(b"#", b";")))
        self.assertIn("semicolon", layout.header_problem("other/windows_i386_stack.S", header))

    def test_distinct_header_styles_and_scope(self):
        c_header = b"/**\n * @file a.asm\n * @brief Enter C.\n *\n * Uses the boot stack.\n */"
        self.assertIn("semicolon", layout.header_problem("a.asm", c_header))
        self.assertIn("Doxygen", layout.header_problem("a.cc", b"; @file a.cc\n; @brief Run.\n"))
        self.assertIn("paragraph", layout.header_problem("a.h", b"/**\n * @file a.h\n * @brief Declare A.\n */"))

    def test_graphics_and_kernel_assembly_headers(self):
        root = Path(__file__).resolve().parents[1]
        inventory = root / "bootstrap/guest/workdisk/source-files.lst"
        sources = [
            name for name in inventory.read_text(encoding="utf-8").splitlines()
            if name.startswith(("src/kernel/gfx/drawing/", "src/kernel/gfx/assets/",
                                "src/kernel/lang/assembly/", "src/kernel/lang/ctool_kernel."))
            and name.endswith((".cc", ".h"))
        ]
        self.assertTrue(sources)
        for name in sources:
            with self.subTest(source=name):
                data = source_file(root, name).read_bytes()
                self.assertIsNone(layout.header_problem(name, data))

    def test_move_plan_groups_related_files_and_rejects_collisions(self):
        for source, owner in (
            ("kernel/core/scheduler.h", "src/kernel/scheduler/legacy/scheduler.h"),
            ("kernel/gui/notepad.cc", "src/kernel/gui/legacy/notepad.cc"),
            ("kernel/gui/notepad.h", "src/kernel/gui/notepad.h"),
            ("kernel/lang/cupidc_runtime.h", "src/kernel/lang/runtime/cupidc_runtime.h"),
            ("bin/build.cup", "src/apps/legacy/build.cup"),
            ("drivers/ata.h", "src/drivers/ata/ata.h"),
            ("drivers/ata.cc", "src/drivers/ata/ata.cc"),
            ("kernel/audio/ac97.cc", "src/drivers/audio/ac97/ac97.cc"),
            ("kernel/usb/usb_hc.h", "src/drivers/usb/usb_hc.h"),
            ("src/kernel/gfx/drawing/gfx2d_assets.h", "src/kernel/gfx/assets/gfx2d_assets.h"),
            ("src/kernel/gfx/drawing/gfx2d_icons.cc", "src/kernel/gfx/assets/gfx2d_icons.cc"),
            ("kernel/fs/loopdev.cc", "src/kernel/fs/block/loopdev.cc"),
            ("kernel/fs/fat16_control.h", "src/kernel/fs/fat16/fat16_control.h"),
            ("kernel/fs/vfs_helpers.h", "src/kernel/fs/vfs/vfs_helpers.h"),
            ("user/Makefile", "src/user/Makefile"),
            ("kernel/doom/src/g_game.cc", "src/kernel/doom/src/g_game.cc"),
            ("toolchain/cupidbuild_host.h", "toolchain/cupidbuild/host/cupidbuild_host.h"),
            ("user/jobs/ls.job", "src/user/jobs/ls.job"),
            ("bin/browser/dom.cc", "src/apps/bin/browser/dom.cc"),
            ("toolchain/cupidc_ir.cc", "toolchain/cupidc/cupidc_ir.cc"),
            ("toolchain/elf32.h", "toolchain/shared/elf32.h"),
        ):
            self.assertEqual(layout.destination(source), owner)
            self.assertEqual(layout.destination(owner), owner)
        self.assertEqual(layout.pending_moves(["src/kernel/doom/src/g_game.cc", "TempleOS/x.cc"]), [])
        for name in ("src/kernel/doom/src/g_game.cc", "src/kernel/audio/memio.cc"):
            self.assertEqual(layout.source_role(name), "vendored")
        self.assertEqual(layout.source_role("src/kernel/tls/tls_ca_bundle_data.cc"), "generated")
        with self.assertRaisesRegex(ValueError, "both map"):
            layout.pending_moves(["drivers/ata.cc", "src/drivers/ata/ATA.cc"])

    def test_inventory_threshold_and_active_status(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            names = ["kernel.cc", "runner.py", "short.cc"]
            (root / names[0]).write_bytes(b"x\r\n" * 1999 + b"x")
            (root / names[1]).write_bytes(b"x\n" * 2001)
            (root / names[2]).write_bytes(b"x\n" * 1999)
            dirs, headers, large, issues = layout.inventory(root, names + ["TempleOS/a.cc"], {"kernel.cc"})
            self.assertEqual(dirs, {".": 3})
            self.assertEqual(headers, {"project": 2})
            self.assertEqual(large, [(True, 2000, "kernel.cc"), (False, 2001, "runner.py")])
            self.assertEqual([name for name, _ in issues], ["kernel.cc", "short.cc"])

    def test_inventory_preserves_roles_under_mapped_checkout_paths(self):
        names = {
            "kernel/audio/memio.cc": "src/kernel/audio/midi/memio.cc",
            "kernel/tls/tls_ca_bundle_data.cc": "src/kernel/tls/trust/tls_ca_bundle_data.cc",
        }
        self.assertEqual([layout.destination(name, names) for name in names], list(names.values()))
        dirs, headers, large, issues = layout.inventory(Path(), list(names.values()), set(), names)
        self.assertEqual(dirs, {"src/kernel/audio/midi": 1, "src/kernel/tls/trust": 1})
        self.assertEqual(headers, {"vendored": 1, "generated": 1})
        self.assertEqual((large, issues), ([], []))

    def test_checked_compiler_inputs_match_the_checkout(self):
        root = Path(__file__).resolve().parents[1]
        names = dict(line.split() for line in
                     (root / "bootstrap/host/source-paths.txt").read_text().splitlines())
        path = root / "toolchain/cupidbuild/cupidbuild_compile_inputs.inc"
        if not path.is_file():
            path = root / "toolchain/cupidbuild_compile_inputs.inc"
        current = path.read_text(encoding="ascii")
        self.assertEqual(layout.compiler_paths(current, names), current)
        for replacement in ("", "../elsewhere.cc", names["kernel/core/process.cc"]):
            with self.subTest(replacement=replacement), self.assertRaises(ValueError):
                layout.compiler_paths(current, {**names, "kernel/cpu/math.cc": replacement})
