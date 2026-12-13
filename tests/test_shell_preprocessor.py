"""Exercise the shell preprocessor against source files in both compiler modes."""

import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from tests.checkout import include_flags, source_file
from tests.private_cupidc.emitter import compiler_command as _compiler_command


ROOT = Path(__file__).resolve().parents[1]
LANG = source_file(ROOT, "src/kernel/lang/cupidc/cupidc.cc").parent

# Use the kernel preprocessor with host file and heap operations.
HOST = r"""
#define _CRT_SECURE_NO_WARNINGS
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cupidc.h"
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
static char *cc_preprocess_source(const char *path, int jit_mode);
static int vfs_read_all(const char *path, void *buf, uint32_t size) {
    if (strcmp(path, "nested.h") == 0) {
        char *inner = cc_preprocess_source("inner.cc", 0);
        if (!inner)
            return -1;
        fputs(inner, stdout);
        free(inner);
    }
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
    if (argc < 2)
        return 2;
    for (int i = 1; i < argc; i++) {
        char *result = cc_preprocess_source("main.cc", atoi(argv[i]));
        if (!result)
            return 1;
        fputs(result, stdout);
        free(result);
    }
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
        adapter = kernel[kernel.index("/* Source File / Preprocessor Helpers */"):
                         kernel.index("/* Compiler State Initialization */")]
        (cls.root / "types.h").write_text("#include <stddef.h>\n#include <stdint.h>\n")
        unit = cls.root / "shellpp.c"
        unit.write_text("\n".join((HOST, adapter, DRIVER)), encoding="utf-8")
        subprocess.run([
            *compiler, "-x", "c", "-std=c11", "-I", str(cls.root),
            *include_flags(ROOT, "kernel/lang"), *include_flags(ROOT, "toolchain"),
            str(LANG / "cupidc_lex.cc"), str(unit), "-o", str(cls.program),
        ], check=True)

    def preprocess(self, source, jit, *, short_read=False, repeat=1):
        (self.root / "main.cc").write_text(source, encoding="ascii", newline="\n")
        env = os.environ.copy()
        if short_read:
            env["CUPID_TEST_SHORT_SOURCE"] = "1"
        return subprocess.run([self.program, *([str(jit)] * repeat)], cwd=self.root, env=env,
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

    def test_macro_limits_preserve_exact_names_and_values(self):
        name = "A" * 95
        value = "x" * 255
        for jit in (0, 1):
            result = self.preprocess(f"#define {name} {value}\n{name} {name}Z\n", jit)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout, f"\n{value} {name}Z\n")
            for definition, message in ((name + "Z 1", "macro name too long"),
                                        ("VALID " + value + "z", "macro value too long")):
                with self.subTest(jit=jit, definition=definition):
                    result = self.preprocess(f"#define {definition}\n{name} VALID\n", jit)
                    self.assertEqual(result.returncode, 1)
                    self.assertIn(message, result.stderr)
                    self.assertEqual(result.stdout, "")

    def test_pragma_once_reports_a_full_table_instead_of_repeating_a_header(self):
        lines = []
        for n in range(65):
            (self.root / f"once{n}.h").write_text("#pragma once\nhit\n", encoding="ascii")
            lines.append(f'#include "once{n}.h"\n')
        full = "".join(lines[:64])
        for jit in (0, 1):
            result = self.preprocess(full + full, jit)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout.split(), ["hit"] * 64)
            result = self.preprocess(full + lines[-1] * 2, jit)
            self.assertEqual(result.returncode, 1)
            self.assertIn("too many #pragma once files", result.stderr)

    def test_expansion_reserves_one_byte_for_the_terminator(self):
        prefix = "#define T " + "x" * 255 + "\n"
        source = prefix + "T " * 4095 + "!" * 254
        result = self.preprocess(source, 1)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, "\n" + ("x" * 255 + " ") * 4095 + "!" * 254)
        for overflow in (source + "!", source + "T"):
            result = self.preprocess(overflow, 1)
            self.assertEqual(result.returncode, 1)
            self.assertIn("expanded source too large", result.stderr)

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

    def test_each_include_balances_its_own_conditionals(self):
        header = self.root / "branch.h"
        parent = '#define FLAG\n#ifdef FLAG\n#include "branch.h"\nparent_selected\n#endif\n'
        for jit in (0, 1):
            for contents, source, diagnostic in (
                ("#endif\n", parent, "unmatched #endif"),
                ("#else\n", parent, "unmatched #else"),
                ("#ifdef FLAG\n", '#define FLAG\n#include "branch.h"\n#endif\n',
                 "unterminated #ifdef/#ifndef block"),
            ):
                with self.subTest(jit=jit, contents=contents):
                    header.write_text(contents, encoding="ascii")
                    result = self.preprocess(source, jit)
                    self.assertEqual(result.returncode, 1)
                    self.assertIn(diagnostic, result.stderr)
                    self.assertEqual(result.stdout, "")

            header.write_text("#ifndef FLAG\nchild_skipped\n#else\nchild_selected\n#define VALUE 42\n#endif\n",
                              encoding="ascii")
            recovered = self.preprocess(parent + "VALUE\n", jit)
            self.assertEqual(recovered.returncode, 0, recovered.stderr)
            self.assertEqual(recovered.stdout.split(), ["child_selected", "parent_selected", "42"])

    def test_malformed_conditional_directives_fail(self):
        for jit in (0, 1):
            for source, diagnostic in (
                ("#ifdef\n#endif\n", "#ifdef requires one macro name"),
                ("#ifndef 7\n#endif\n", "#ifndef requires one macro name"),
                ("#ifdef NAME extra\n#endif\n", "#ifdef requires one macro name"),
                ("#ifdef " + "N" * 96 + "\n#endif\n", "#ifdef requires one macro name"),
                ("#ifdef NAME\n#else token\n#endif\n", "#else takes no operands"),
                ("#ifdef NAME\n#endif token\n", "#endif takes no operands"),
                ("#ifdef NAME\n#else\n#else\n#endif\n", "duplicate #else"),
            ):
                with self.subTest(jit=jit, source=source):
                    result = self.preprocess(source, jit)
                    self.assertEqual(result.returncode, 1)
                    self.assertIn(diagnostic, result.stderr)
                    self.assertEqual(result.stdout, "")

    def test_quoted_includes_must_name_one_file(self):
        (self.root / "empty.h").write_bytes(b"")
        (self.root / "alias.h").write_text("included\n", encoding="ascii")
        source = ('#include "empty.h"\n#include "alias.h" /* comment */\n'
                  '#ifdef INACTIVE\n#include ignored\n#endif\nafter\n')
        for jit in (0, 1):
            result = self.preprocess(source, jit)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout.split(), ["included", "after"])
            for operand in ('', 'alias.h', '""', '"alias.h" extra', '"alias.h'):
                with self.subTest(jit=jit, operand=operand):
                    result = self.preprocess(f"#include {operand}\nafter\n", jit)
                    self.assertEqual(result.returncode, 1)
                    self.assertIn("malformed #include", result.stderr)
                    self.assertEqual(result.stdout, "")

    def test_include_path_is_never_truncated(self):
        directory = self.root / ("a" * 112)
        directory.mkdir()
        (directory / "nested.h").write_text('#include "' + "b" * 160 + '"\n', encoding="ascii")
        for operand in (f'"{directory.name}/nested.h"', '"' + "a" * 256 + '"'):
            for jit in (0, 1):
                with self.subTest(jit=jit, operand=operand):
                    result = self.preprocess(f"#include {operand}\n", jit)
                    self.assertEqual(result.returncode, 1)
                    self.assertIn("#include path is too long", result.stderr)
                    self.assertEqual(result.stdout, "")

    def test_nested_compilation_cannot_replace_the_callers_once_table(self):
        (self.root / "outer.h").write_text("#pragma once\nVALUE\n", encoding="ascii")
        (self.root / "inner.cc").write_text("#pragma once\n#define VALUE 2\nVALUE\n",
                                            encoding="ascii")
        (self.root / "nested.h").write_text("VALUE\n", encoding="ascii")
        source = ('#define VALUE 1\n#include "outer.h"\n#include "nested.h"\n'
                  '#include "outer.h"\n')
        result = self.preprocess(source, 1)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.split(), ["2", "1", "1"])

    def test_pragma_once_starts_fresh_for_each_invocation(self):
        (self.root / "once.h").write_text("#pragma once\nselected\n", encoding="ascii")
        source = '#include "once.h"\n#include "once.h"\n'
        for jit in (0, 1):
            result = self.preprocess(source, jit, repeat=2)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout.split(), ["selected", "selected"])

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
