"""Exercise the shell preprocessor against source files in both compiler modes."""

import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

from tests.test_private_cupidc_float_truth_emitter import _compiler_command


ROOT = Path(__file__).resolve().parents[1]
LANG = ROOT / "kernel/lang"

# Use the kernel preprocessor with host file and heap operations.
HOST = r"""
#define _CRT_SECURE_NO_WARNINGS
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define kmalloc malloc
#define kfree free
#define print(s) fputs(s, stderr)
typedef struct { uint32_t size; } vfs_stat_t;
static int vfs_stat(const char *path, vfs_stat_t *st) {
    FILE *file = fopen(path, "rb");
    if (!file)
        return -1;
    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    fclose(file);
    if (length < 0)
        return -1;
    st->size = (uint32_t)length;
    return 0;
}
static int vfs_read_all(const char *path, void *buf, uint32_t size) {
    FILE *file = fopen(path, "rb");
    if (!file)
        return -1;
    if (size && getenv("CUPID_TEST_SHORT_SOURCE"))
        size--;
    int count = (int)fread(buf, 1, size, file);
    return fclose(file) == 0 ? count : -1;
}
"""
DRIVER = r"""
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    char *result = cc_preprocess_source("main.cc", atoi(argv[1]));
    if (!result)
        return 1;
    fputs(result, stdout);
    free(result);
    return 0;
}
"""


class ShellPreprocessorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = _compiler_command()
        if not compiler:
            raise unittest.SkipTest("native C compiler unavailable")
        workspace = tempfile.TemporaryDirectory(prefix="cupid-shell-pp-")
        cls.addClassCleanup(workspace.cleanup)
        cls.root = Path(workspace.name)
        cls.program = cls.root / ("shellpp.exe" if os.name == "nt" else "shellpp")
        kernel = (LANG / "cupidc.cc").read_text(encoding="utf-8")
        limit = re.search(r"^#define CC_MAX_IDENT\s+\d+", (LANG / "cupidc.h").read_text(), re.M)[0]
        preprocessor = kernel[kernel.index("#define CC_PP_MAX_OUTPUT"):kernel.index("/* Compiler State Initialization */")]
        unit = cls.root / "shellpp.c"
        unit.write_text("\n".join((HOST, limit, preprocessor, DRIVER)), encoding="utf-8")
        subprocess.run([*compiler, "-std=c11", str(unit), "-o", str(cls.program)], check=True)

    def preprocess(self, source, jit, *, short_read=False):
        (self.root / "main.cc").write_text(source, encoding="ascii", newline="\n")
        env = os.environ.copy()
        if short_read:
            env["CUPID_TEST_SHORT_SOURCE"] = "1"
        return subprocess.run([self.program, str(jit)], cwd=self.root, env=env,
                              capture_output=True, text=True, timeout=10)

    def test_incomplete_and_binary_source_never_reach_the_parser(self):
        for jit in (0, 1):
            for source, short, message in (("return 42;", True, "could not read complete source"),
                                           ("return 42;\0more", False, "source contains a null byte")):
                with self.subTest(jit=jit, source=source):
                    result = self.preprocess(source, jit, short_read=short)
                    self.assertEqual(result.returncode, 1)
                    self.assertIn(message, result.stderr)
                    self.assertEqual(result.stdout, "")

    def test_include_can_release_and_redefine_a_macro(self):
        (self.root / "part.h").write_text("BEFORE KEEP\n#undef /* reason */ BEFORE // released\n", encoding="ascii")
        source = (
            '#define BEFORE 11\n#define KEEP 42\n#include "part.h"\n'
            '#ifdef BEFORE\nunexpected\n#endif\n#undef unknown\n'
            '#ifdef absent\n#undef KEEP extra\n#endif\n'
            '#define BEFORE 9\nBEFORE KEEP\n#undef BEFORE /* trailing\n'
            '#undef KEEP\n*/\nBEFORE KEEP\n'
        )
        for jit in (0, 1):
            result = self.preprocess(source, jit)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("11 42", result.stdout)
            self.assertNotIn("unexpected", result.stdout)
            self.assertIn("9 42", result.stdout)
            self.assertIn("BEFORE 42", result.stdout)

    def test_comments_are_whitespace_in_active_and_inactive_directives(self):
        source = (
            '#define FLAG 42\n#ifdef absent\n/*\n#else\n#endif\n*/\n'
            'unwanted\n#endif\n/* lead */ #undef /* gap */ FLAG /* end */\n'
            '#ifdef FLAG\nunwanted\n#endif\n#define TOKEN one/**/two\n'
            'TOKEN "///* literal"\n'
        )
        for jit in (0, 1):
            result = self.preprocess(source, jit)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertNotIn("unwanted", result.stdout)
            self.assertIn('one two "///* literal"', result.stdout)
            broken = self.preprocess("#define X 1\n#undef X /* unclosed", jit)
            self.assertNotEqual(broken.returncode, 0)
            self.assertIn("unterminated block comment", broken.stderr)

    def test_undef_releases_slots(self):
        source = "".join(f"#define N{n} {n}\n#undef N{n}\n" for n in range(260))
        result = self.preprocess(source + "#define FINAL 87\nFINAL\n", 1)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), "87")

    def test_malformed_undef_fails_instead_of_continuing(self):
        for operand in ("", "2bad", "NAME extra", "NAME()", "X" * 96):
            with self.subTest(operand=operand):
                result = self.preprocess(f"#define NAME 1\n#undef {operand}\nNAME\n", 0)
                self.assertEqual(result.returncode, 1)
                self.assertIn("#undef requires one macro name", result.stderr)
                self.assertEqual(result.stdout, "")

    def test_exe_preserves_source_after_inline_and_multiline_blocks(self):
        source = (
            '#define VALUE 42\n'
            '#exe { if (1) { record(VALUE, "}\\\"{"); } } int after_inline = VALUE;\n'
            '#exe {\n'
            "  if (1) { record(VALUE, '}'); } /* } */\n"
            '} int main() { return after_inline; }\n'
        )
        jit = self.preprocess(source, 1)
        aot = self.preprocess(source, 0)
        for result in (jit, aot):
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("int after_inline = 42;", result.stdout)
            self.assertIn("int main() { return after_inline; }", result.stdout)
            self.assertEqual(result.stdout.count("\n"), source.count("\n"))
        self.assertIn('void __cc_exe_0(void) { if (1) { record(42, "}\\\"{"); } }', jit.stdout)
        self.assertIn("void __cc_exe_1(void) {\n  if (1) { record(42, '}'); }", jit.stdout)
        self.assertNotIn("record", aot.stdout)
        self.assertEqual(aot.stderr.count("#exe blocks skipped in AOT mode"), 1)

    def test_unclosed_exe_fails_in_the_file_that_opened_it(self):
        (self.root / "open.h").write_text("#exe {\n  record(42);\n", encoding="ascii")
        for jit in (0, 1):
            for source in ("#exe {\n  record(42);\n", '#include "open.h"\n}\nint main() {}\n'):
                with self.subTest(jit=jit, source=source):
                    result = self.preprocess(source, jit)
                    self.assertEqual(result.returncode, 1)
                    self.assertIn("unterminated #exe block", result.stderr)
                    self.assertEqual(result.stdout, "")
            recovery = self.preprocess('#ifdef INACTIVE\n#exe {\n#endif\nint main() {}\n', jit)
            self.assertEqual(recovery.returncode, 0, recovery.stderr)
            self.assertIn("int main() {}", recovery.stdout)
