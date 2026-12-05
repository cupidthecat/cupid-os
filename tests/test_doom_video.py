import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.test_doom_input_handoff import function


ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <stdint.h>

#define SCREENWIDTH 320
#define SCREENHEIGHT 200
typedef uint8_t byte;
static uint32_t rgba8888_palette[256];
static byte input[SCREENWIDTH * SCREENHEIGHT];
static uint32_t output[sizeof(input) * 4u + 2u];

/* SCALE */

int main(void) {
    uint32_t *pixels = output + 1;
    output[0] = 0x12345678u;
    output[sizeof(input) * 4u + 1u] = 0x87654321u;
    for (unsigned i = 0; i < 256; ++i)
        rgba8888_palette[i] = (i << 16) | ((255u - i) << 8) | (i ^ 127u);
    for (unsigned y = 0; y < SCREENHEIGHT; ++y)
        for (unsigned x = 0; x < SCREENWIDTH; ++x)
            input[y * SCREENWIDTH + x] = (x * 37u + y * 13u) & 255u;

    draw_rgba8888_2x(pixels, input);

    if (output[0] != 0x12345678u || output[sizeof(input) * 4u + 1u] != 0x87654321u)
        return 1;
    for (unsigned y = 0; y < SCREENHEIGHT * 2u; ++y)
        for (unsigned x = 0; x < SCREENWIDTH * 2u; ++x)
            if (pixels[y * SCREENWIDTH * 2u + x] != rgba8888_palette[input[y / 2u * SCREENWIDTH + x / 2u]])
                return 2;
    return 0;
}
"""


class DoomVideoTests(unittest.TestCase):
    def test_default_mode_duplicates_packed_pixels_across_both_axes(self):
        compiler = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
        if compiler is None:
            self.skipTest("native C compiler unavailable")
        source = (ROOT / "kernel/doom/src/i_video.cc").read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory(prefix="cupid-doom-video-") as temporary:
            directory = Path(temporary)
            fixture = directory / "video.cc"
            fixture.write_text(HARNESS.replace("/* SCALE */", function(source, "static void draw_rgba8888_2x(")),
                               encoding="utf-8")
            executable = directory / "video.exe"
            compiled = subprocess.run((compiler, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror",
                                       fixture, "-o", executable), capture_output=True, text=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            result = subprocess.run((executable,), capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 0, result.stderr)
