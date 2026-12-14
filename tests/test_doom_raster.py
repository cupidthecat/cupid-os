from pathlib import Path
import tempfile
import unittest

from tests.checkout import source_file
from tests.test_doom_input_handoff import function
from tests.test_doom_opl3 import START
from tools.bootstrap_toolchain import ToolRunner
from tools.cupidc_toolchain_contracts import _run_clean


ROOT = Path(__file__).resolve().parents[1]
SEED = ROOT / "bootstrap/seeds/i386-linux"

CONTRACT = r"""
#include "raster_i386.h"

#define DOOM_PORT_CUPIDOS 1
#define INT_MAX 2147483647
#define INT_MIN (-INT_MAX - 1)
typedef int fixed_t;
/* FIXED */

static uint32_t palette[256];
static uint8_t light[256];
static uint8_t texture[4096];
static uint32_t scaled[7 * 5 * 4 + 2];
static uint8_t pixels[8 * 12 + 2];

static int check_scale(void) {
    scaled[0] = scaled[7 * 5 * 4 + 1] = 0x12345678u;
    doom_expand_rgba2x(scaled + 1, texture, palette, 7, 5);
    doom_expand_rgba2x(scaled, texture, palette, 0, 5);
    doom_expand_rgba2x(scaled, texture, palette, 7, 0);
    if (scaled[0] != 0x12345678u || scaled[7 * 5 * 4 + 1] != 0x12345678u)
        return 1;
    for (int y = 0; y < 10; y++)
        for (int x = 0; x < 14; x++)
            if (scaled[1 + y * 14 + x] != palette[texture[(y / 2) * 7 + x / 2]])
                return 2;
    return 0;
}

static int check_column(void) {
    uint32_t position = 0xffe37a01u;
    uint32_t step = 0x42eb3u;
    doom_raster_column(pixels + 1, texture, light, position, step, 8, 12);
    doom_raster_column(pixels, texture, light, position, step, 8, 0);
    for (int i = 0; i < 12; i++) {
        if (pixels[i * 8 + 1] != light[texture[(position >> 16) & 127u]])
            return 3;
        for (int x = 2; x <= 8; x++)
            if (pixels[i * 8 + x] != 0)
                return 4;
        position += step;
    }
    return pixels[0] == 0 && pixels[97] == 0 ? 0 : 5;
}

static int check_span(void) {
    uint32_t position = 0xef9bc69au;
    uint32_t step = 0x1552fa7u;
    doom_raster_span(pixels + 2, texture, light, position, step, 19);
    doom_raster_span(pixels, texture, light, position, step, 0);
    for (int i = 0; i < 19; i++) {
        unsigned texel = ((position >> 4) & 0x0fc0u) | (position >> 26);
        if (pixels[i + 2] != light[texture[texel]])
            return 6;
        position += step;
    }
    return pixels[0] == 0 && pixels[21] == 0 ? 0 : 7;
}

static int check_fixed(void) {
    if (FixedDiv(100, 0) != INT_MAX || FixedDiv(-100, 0) != INT_MIN ||
        FixedDiv(INT_MIN, 1) != INT_MIN || FixedDiv(INT_MIN, INT_MIN) != 65536)
        return 8;
    uint32_t seed = 24;
    for (int i = 0; i < 1000; i++) {
        seed = 1664525u * seed + 1013904223u;
        int a = (int)seed;
        int b = (int)(seed >> 11) + 0x200000;
        if (i & 1)
            b = -b;
        if (FixedMul(a, b) != (int)(((int64_t)a * (int64_t)b) >> 16))
            return 9;
        if (FixedDiv(a, b) != (int)(((int64_t)a * 65536) / b))
            return 10;
    }
    return 0;
}

int main(void) {
    for (unsigned i = 0; i < 256; i++) {
        light[i] = (uint8_t)(i ^ 97u);
        palette[i] = 0xff260000u | (i * 37u);
    }
    for (unsigned i = 0; i < 4096; i++)
        texture[i] = (uint8_t)((i * 29u) ^ (i >> 4));
    int result = check_scale();
    if (!result)
        result = check_column();
    if (!result)
        result = check_span();
    if (!result)
        result = check_fixed();
    return result;
}
"""


class DoomRasterTests(unittest.TestCase):
    def test_checked_i386_raster_matches_pixel_and_fixed_point_references(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="raster-contract-", dir=build) as directory:
            fixture = Path(directory)
            logical = "/" + fixture.relative_to(ROOT).as_posix()
            fixed = source_file(ROOT, "src/kernel/doom/src/m_fixed.cc").read_text(encoding="utf-8")
            fixed_functions = function(fixed, "fixed_t FixedMul(") + function(fixed, "fixed_t FixedDiv(")
            (fixture / "raster.cc").write_text(
                CONTRACT.replace("/* FIXED */", fixed_functions), encoding="ascii"
            )
            (fixture / "start.asm").write_text(START, encoding="ascii")
            runner = ToolRunner(ROOT)
            _run_clean(runner, SEED / "cupidc.elf",
                       ("--root", ROOT, "-c", logical + "/raster.cc", "-I", "/kernel/doom",
                        "-I", "/kernel/core", "-o", logical + "/contract.o"),
                       "compile the raster oracle", 120)
            _run_clean(runner, SEED / "cupidasm.elf",
                       ("-f", "elf32", fixture / "start.asm", "-o", fixture / "start.o"),
                       "assemble the raster entry point", 120)
            _run_clean(runner, SEED / "cupidasm.elf",
                       ("-f", "elf32", ROOT / "src/kernel/doom/raster_i386.asm", "-o", fixture / "raster.o"),
                       "assemble the production raster loops", 120)
            program = fixture / "raster.elf"
            _run_clean(runner, SEED / "cupidld.elf",
                       ("-m", "elf_i386", "--text-address", "0x08048000", "--entry", "_start", "-o", program,
                        fixture / "start.o", fixture / "contract.o", fixture / "raster.o"),
                       "link the raster oracle", 120)
            _run_clean(runner, program, (), "compare pixels, bounds and signed fixed-point values", 120)
