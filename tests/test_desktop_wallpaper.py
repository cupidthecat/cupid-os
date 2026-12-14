"""Exercise the desktop, theme and BMP objects together using the bundled bitmap."""

from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
import unittest

from tests.checkout import include_flags, source_file

ROOT = Path(__file__).resolve().parents[1]

PROGRAM = r"""
#include "desktop.h"
#include "bmp.h"
#include "gfx2d.h"
#include "gfx2d_icons.h"
#include "graphics.h"
#include "gui_widgets.h"
#include "serial.h"
#include "simd.h"
#include "string.h"
#include "vfs.h"

extern void *malloc(size_t size);
extern void free(void *p);
extern int getchar(void);

static uint8_t image[65536];
static char config[2048];
static int image_size, config_size, pos, writes, leases, blocks, icons, generation;
static int fail_at;
static uint32_t screen[VGA_GFX_PIXELS];
static uint32_t surface[8 * 8];

void klog(log_level_t level, const char *fmt, ...) {}
void *kmalloc_debug(size_t size, const char *file, uint32_t line) {
    if (fail_at && --fail_at == 0) return NULL;
    blocks++;
    return malloc(size);
}
void kfree(void *p) { blocks--; free(p); }
int vfs_open(const char *path, uint32_t flags) {
    pos = 0;
    if (strcmp(path, "/home/.desktop_bg.conf") != 0)
        return 2;
    if (flags & O_TRUNC) {
        config_size = 0;
        writes++;
    }
    return 1;
}
int vfs_seek(int fd, int32_t offset, int whence) {
    pos = (whence == SEEK_SET ? 0 : pos) + offset;
    return pos;
}
int vfs_close(int fd) { return 0; }
int vfs_read(int fd, void *data, uint32_t count) {
    int left = (fd == 1 ? config_size : image_size) - pos;
    if (left <= 0) return 0;
    int n = count > 37 ? 37 : (int)count;
    if (n > left) n = left;
    memcpy(data, fd == 1 ? (void *)(config + pos) : (void *)(image + pos), n);
    pos += n;
    return n;
}
int vfs_write(int fd, const void *data, uint32_t count) {
    int n = count > 23 ? 23 : (int)count;
    if (config_size + n >= sizeof(config)) return -1;
    memcpy(config + config_size, data, n);
    config_size += n;
    config[config_size] = 0;
    return n;
}

int gfx2d_shared_writer_begin(void) { return ++leases; }
void gfx2d_shared_writer_end(int lease) { leases--; }
uint32_t *vga_get_framebuffer(void) { return screen; }
uint32_t *gfx2d_surface_data(int id, int *w, int *h) { *w = *h = 8; return surface; }
void simd_memcpy(void *dst, const void *src, uint32_t n) { memcpy(dst, src, n); }
void simd_memset32(uint32_t *dst, uint32_t color, uint32_t n) { while (n--) *dst++ = color; }
void simd_blit_rect(uint32_t *d, const uint32_t *s, uint32_t ds, uint32_t ss,
                    uint32_t w, uint32_t h) {
    for (int i = 0; i < h; i++) memcpy(d + i*ds, s + i*ss, 4*w);
}
void gfx2d_icons_draw_all(void) { icons++; }
uint32_t gfx2d_icons_generation(void) { return generation; }
void gfx2d_clip_set(int x, int y, int w, int h) {}
void gfx2d_clip_clear(void) {}
void gfx2d_gradient_v(int x, int y, int w, int h, uint32_t a, uint32_t b) {}
void gfx_fill_rect(int16_t x, int16_t y, uint16_t w, uint16_t h, uint32_t c) {}
void gfx_draw_text(int16_t x, int16_t y, const char *text, uint32_t color) {}

void gfx_draw_hline(int16_t x, int16_t y, uint16_t w, uint32_t color) {}
void gfx_draw_vline(int16_t x, int16_t y, uint16_t h, uint32_t color) {}
void gfx_draw_rect(int16_t x, int16_t y, uint16_t w, uint16_t h, uint32_t color) {}
uint16_t gfx_text_width(const char *s) { return strlen(s) * 8; }
void gfx2d_gradient_h(int x, int y, int w, int h, uint32_t a, uint32_t b) {}
void gfx2d_text(int x, int y, const char *s, uint32_t c, int font) {}
void gfx2d_rect(int x, int y, int w, int h, uint32_t c) {}
void gfx2d_rect_fill(int x, int y, int w, int h, uint32_t c) {}
void gfx2d_line(int x, int y, int x2, int y2, uint32_t c) {}

static int click(ui_wallpaper_state_t *panel, int x, int y) {
    return ui_draw_wallpaper_dialog(panel, "", TASKBAR_Y, x, y, true, false);
}

static int check_dialog(void) {
    ui_wallpaper_state_t panel = {0};
    click(&panel, 130, 240);
    if (!panel.tiled || !panel.use_image) return 21;
    click(&panel, 130, 215);
    if (panel.tiled || panel.use_image) return 22;
    click(&panel, 350, 135);
    if (panel.color != 0xFF0000 || !panel.drag_channel) return 23;
    ui_draw_wallpaper_dialog(&panel, "", TASKBAR_Y, 350, 135, false, true);
    if (panel.drag_channel) return 24;
    if (click(&panel, 355, 212) != UI_WALLPAPER_BROWSE) return 25;
    if (click(&panel, 400, 340) != UI_WALLPAPER_APPLY) return 26;
    if (click(&panel, 470, 340) != UI_WALLPAPER_CANCEL) return 27;
    return 0;
}

static uint32_t original[64 * 64];

int main(void) {
    int c;
    while ((c = getchar()) >= 0 && image_size < sizeof(image))
        image[image_size++] = (uint8_t)c;

    /* Decode the 64x64 fixture independently for a pixel-by-pixel comparison. */
    if (bmp_decode("image.bmp", original, sizeof(original))) return 1;
    char tile[VFS_MAX_PATH], full[VFS_MAX_PATH];
    memset(tile, 't', sizeof(tile) - 1);
    memset(full, 'f', sizeof(full) - 1);
    tile[sizeof(tile) - 1] = full[sizeof(full) - 1] = 0;
    if (desktop_bg_set_mode_tiled_bmp(tile)) return 2;
    desktop_draw_background();
    for (int y = 0; y < TASKBAR_Y; y++)
        for (int x = 0; x < VGA_GFX_WIDTH; x++)
            if (screen[y*VGA_GFX_WIDTH+x] != original[64*(y%64)+x%64]) return 3;

    if (desktop_bg_set_mode_bmp(full)) return 4;
    if (config_size <= 1024 || writes != 2) return 5;
    desktop_bg_load_config();
    if (strcmp(desktop_bg_dialog_path(), full) || !desktop_bg_get_tiled_use_bmp()) return 6;
    desktop_draw_background();
    memset(screen, 0, sizeof(screen));
    desktop_draw_background();
    if (icons != 2) return 7;
    for (int y = 0; y < TASKBAR_Y; y++)
        for (int x = 0; x < VGA_GFX_WIDTH; x++)
            if (screen[y*VGA_GFX_WIDTH+x] != original[64*(y*64/TASKBAR_Y)+x*64/VGA_GFX_WIDTH])
                return 8;
    generation++;
    desktop_draw_background();
    if (icons != 3) return 9;

    int w = 7, h = 4;
    uint32_t *small = NULL;
    if (gfx2d_load_bmp_scaled(full, &w, &h, true, &small) || w != 4 || h != 4) return 10;
    if (bmp_decode_to_surface_fit(full, 0, 4, 4)) return 11;
    for (int i = 0; i < 64; i++) {
        uint32_t expected = (i%8 < 4 && i/8 < 4) ? small[i/8*4 + i%8] : 0xFFFFFF;
        if (surface[i] != expected) return 12;
    }
    kfree(small);

    int before = blocks;
    uint32_t *pixels = desktop_background()->pixels;
    for (int i = 1; i <= 4; i++) {
        fail_at = i;
        if (desktop_bg_set_mode_bmp(full) != BMP_ENOMEM || blocks != before ||
            desktop_background()->pixels != pixels || writes != 2) return 18;
    }

    /* Mark the same rows top-down and check the inverted image at half size. */
    image[22] = 192;
    image[23] = image[24] = image[25] = 255;
    w = h = 32;
    if (gfx2d_load_bmp_scaled(full, &w, &h, false, &small)) return 19;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            if (small[y*32+x] != original[(63-2*y)*64+2*x]) return 20;
    kfree(small);
    image[22] = 64;
    image[23] = image[24] = image[25] = 0;

    image_size -= 10;
    if (desktop_bg_set_mode_bmp("short.bmp") != BMP_EFORMAT ||
        desktop_bg_set_mode_tiled_bmp("short.bmp") != BMP_EFORMAT) return 13;
    if (desktop_bg_set_mode_bmp("bad\npath") != BMP_EINVAL ||
        desktop_bg_set_mode_bmp(NULL) != BMP_EINVAL) return 14;
    if (blocks != before || leases || writes != 2 || desktop_background()->pixels != pixels ||
        desktop_bg_get_mode() != DESKTOP_BG_BMP || strcmp(desktop_bg_dialog_path(), full)) return 15;
    desktop_draw_background();
    if (icons != 3) return 16;

    strcpy(config, "mode=2\r\nsolid=0xAABBCC\r\nsolid=oops\r\nbmp=short.bmp\r\ntile_use_bmp=1\r\n");
    config_size = strlen(config);
    desktop_bg_load_config();
    if (desktop_bg_get_mode() != DESKTOP_BG_SOLID ||
        desktop_bg_get_solid_color() != 0xAABBCC || desktop_bg_get_tiled_use_bmp()) return 17;
    return check_dialog();
}
"""


@unittest.skipUnless(platform.system() == "Linux" and shutil.which("gcc"), "needs Linux and GCC")
class WallpaperTests(unittest.TestCase):
    def test_settings_and_cached_pixels(self):
        with tempfile.TemporaryDirectory() as tmp:
            program = Path(tmp) / "wallpaper"
            flags = ["gcc", "-std=gnu11", "-fno-builtin", "-ffunction-sections",
                     "-fdata-sections", "-Wl,--gc-sections", "-O2", "-x", "c"]
            for directory in ("drivers", "kernel/core", "kernel/cpu", "kernel/fs", "kernel/gfx",
                              "kernel/gui", "kernel/lang", "kernel/mm", "kernel/smp", "kernel/util",
                              "toolchain"):
                flags.extend(include_flags(ROOT, directory))
            modules = [source_file(ROOT, "src/kernel/" + name) for name in
                       ("gui/desktop/desktop.cc", "gui/widgets/gui_themes.cc", "gfx/images/bmp.cc",
                        "gui/widgets/gui_widgets.cc", "gui/ui.cc")]
            subprocess.run([*flags, *modules, "-", "-o", program], input=PROGRAM.encode(),
                           check=True, timeout=60)
            bitmap = source_file(ROOT, "src/assets/home/image.bmp")
            subprocess.run([program], input=bitmap.read_bytes(), check=True, timeout=10)
