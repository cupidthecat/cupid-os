"""Keep the source review separate from archived and generated code."""

from pathlib import Path
import tempfile
import unittest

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
        self.assertIsNone(layout.header_problem("src/entry.ASM", b"; @file entry.ASM\n"))
        self.assertIn("2 file", layout.header_problem("a.cc", b"/** @file a.cc\n * @file a.cc\n"))
        self.assertIn("filename", layout.header_problem("a.h", b"/** @file b.h */"))
        self.assertIn("brief", layout.header_problem("a.h", b"/** @file a.h */"))
        self.assertIsNone(layout.header_problem("a.h", b"/** @file a.h\r\n * @brief Declare A.\r\n */"))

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
