import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.checkout import source_file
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

PRESENT = r"""
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define VGA_GFX_WIDTH 8
#define VGA_GFX_SIZE (8 * 6 * 4)

static uint32_t back[8 * 6];
static uint32_t front[8 * 6];
static uint32_t *lfb_ptr = front;
static uint32_t *back_buffer = back;
#define VGA_GFX_HEIGHT 6
void vga_mark_dirty_full(void);
/* REGIONS */
static uint32_t last_flip_ms;
static unsigned int copies;

static uint32_t timer_get_uptime_ms(void) { return 42; }
static void simd_memcpy(void *dest, const void *src, uint32_t bytes) {
    copies++;
    memcpy(dest, src, bytes);
}
static void simd_blit_rect(uint32_t *dest, const uint32_t *src, uint32_t dest_stride,
                           uint32_t src_stride, uint32_t width, uint32_t height) {
    for (unsigned int y = 0; y < height; y++)
        simd_memcpy(dest + y * dest_stride, src + y * src_stride, width * sizeof(*dest));
}

/* FLIP */

int main(void) {
    for (unsigned int i = 0; i < 48; i++) {
        back[i] = i + 1;
        front[i] = 0x12345678u;
    }
    dirty_full = false;
    vga_mark_dirty(0, 1, 8, 4);
    vga_flip();
    if (copies != 1 || region_count || dirty_full || last_flip_ms != 42)
        return 1;
    for (unsigned int i = 0; i < 48; i++)
        if (front[i] != (i >= 8 && i < 40 ? back[i] : 0x12345678u))
            return 2;
    memset(front, 0, sizeof(front));
    vga_mark_dirty(-1, -1, 2, 2);
    vga_mark_dirty(7, 5, 2, 2);
    vga_flip();
    for (unsigned int i = 0; i < 48; i++)
        if (front[i] != (i == 0 || i == 47 ? back[i] : 0))
            return 3;
    for (int i = 0; i < 13; i++)
        vga_mark_dirty(i % 4 * 2 + (i / 4) % 2, i / 4, 1, 1);
    if (!dirty_full)
        return 4;
    vga_flip();
    if (memcmp(front, back, sizeof(back)) != 0)
        return 5;
    return 0;
}
"""


class DoomVideoTests(unittest.TestCase):
    def run_fixture(self, source, description):
        compiler = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
        if compiler is None:
            self.skipTest("native C compiler unavailable")
        with tempfile.TemporaryDirectory(prefix="cupid-doom-video-") as temporary:
            directory = Path(temporary)
            fixture = directory / "video.cc"
            fixture.write_text(source, encoding="utf-8")
            executable = directory / "video.exe"
            compiled = subprocess.run((compiler, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror",
                                       fixture, "-o", executable), capture_output=True, text=True, timeout=30)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            result = subprocess.run((executable,), capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 0, description + result.stderr)

    def test_default_mode_duplicates_packed_pixels_across_both_axes(self):
        source = source_file(ROOT, "src/kernel/doom/src/i_video.cc").read_text(encoding="utf-8")
        fixture = HARNESS.replace("/* SCALE */", function(source, "static void draw_rgba8888_2x("))
        self.run_fixture(fixture, "scale the indexed screen in both axes")

    def test_full_width_present_copies_the_viewport_and_preserves_the_letterbox(self):
        source = source_file(ROOT, "src/drivers/vga/vga.cc").read_text(encoding="utf-8")
        regions = source[source.index("#define VGA_DIRTY_LIMIT"):source.index("void vga_mark_dirty_full(")]
        regions += function(source, "void vga_mark_dirty_full(")
        fixture = PRESENT.replace("/* REGIONS */", regions)
        fixture = fixture.replace("/* FLIP */", function(source, "void vga_flip("))
        self.run_fixture(fixture, "copy only the rows marked dirty")
