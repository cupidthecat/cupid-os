import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.checkout import source_file
from tests.test_doom_input_handoff import function


ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PU_STATIC 1
#define PU_CACHE 2
#define SHORT(value) (value)
#define LONG(value) (value)

typedef unsigned char byte;
typedef struct { int originx, patch; } texpatch_t;
typedef struct { int width, height, patchcount; char name[9]; texpatch_t patches[2]; } texture_t;
typedef struct { int width, columnofs[4]; byte data[32]; } patch_t;

static texture_t single = {4, 4, 1, "SINGLE", {{0, 1}}};
static texture_t composite = {4, 4, 2, "MIXED", {{0, 2}, {1, 3}}};
static texture_t *textures[] = {&single, &composite};
static patch_t patches[] = {{4, {20, 24, 28, 32}, {0}},
                            {3, {20, 24, 28, 0}, {0}},
                            {3, {20, 24, 28, 0}, {0}}};
static byte *texturecomposite[2];
static int texturecompositesize[2];
static short *texturecolumnlump[2];
static unsigned short *texturecolumnofs[2];
static int texturewidthmask[] = {3, 3};
static byte mixed[8];
static int allocations;

static void *Z_Malloc(size_t size, int tag, void *owner) {
    (void)tag;
    (void)owner;
    allocations++;
    return calloc(1, size);
}

static void Z_Free(void *block) { free(block); }
static void *W_CacheLumpNum(int lump, int tag) { (void)tag; return &patches[lump - 1]; }
static void I_Error(const char *message, ...) { (void)message; abort(); }
static void R_GenerateComposite(int texture) { texturecomposite[texture] = mixed; }

/* LOOKUP */

int main(void) {
    if (R_GetColumn(0, 5) != (byte *)&patches[0] + 27 || allocations != 3)
        return 1;
    if (texturecolumnlump[1] || R_GetColumn(0, 2) != (byte *)&patches[0] + 31 || allocations != 3)
        return 2;
    if (R_GetColumn(1, 1) != mixed || R_GetColumn(1, 2) != mixed + 4 || allocations != 6)
        return 3;
    if (R_GetColumn(1, 3) != (byte *)&patches[2] + 31 || texturecompositesize[1] != 8)
        return 4;
    return 0;
}
"""


class DoomTextureLookupTests(unittest.TestCase):
    def test_builds_each_lookup_on_first_use(self):
        compiler = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
        if compiler is None:
            self.skipTest("native C compiler unavailable")
        source = source_file(ROOT, "src/kernel/doom/src/r_data.cc").read_text(encoding="utf-8")
        lookup = function(source, "void R_GenerateLookup(") + function(source, "byte *R_GetColumn(")
        with tempfile.TemporaryDirectory(prefix="cupid-doom-textures-") as temporary:
            directory = Path(temporary)
            fixture = directory / "lookup.cc"
            fixture.write_text(HARNESS.replace("/* LOOKUP */", lookup), encoding="utf-8")
            executable = directory / "lookup.exe"
            compiled = subprocess.run((compiler, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror",
                                       fixture, "-o", executable), capture_output=True, text=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            result = subprocess.run((executable,), capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 0, result.stderr)
