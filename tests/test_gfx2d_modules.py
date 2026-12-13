"""Compare graphics output from the separately linked kernel modules on Linux."""

import hashlib
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile
import unittest

from tests.checkout import include_flags, source_file

ROOT = Path(__file__).resolve().parents[1]
PROGRAM = r"""
#include "gfx2d.h"
#include "memory.h"
#include "serial.h"
#include "vfs.h"

static uint32_t screen[640 * 480];
static uint32_t sprite[4];
static int step, short_read, freed, allocations;
static uint32_t tall[2 * 1030];

void *kmalloc_debug(size_t size, const char *file, uint32_t line) {
    allocations++;
    if (size == sizeof(tall)) return tall;
    return size == sizeof(sprite) ? sprite : NULL;
}
void kfree(void *data) { if (data == sprite) freed++; }
void *memcpy(void *dst, const void *src, size_t n) {
    for (size_t i = 0; i < n; i++) ((char *)dst)[i] = ((const char *)src)[i];
    return dst;
}
void serial_printf(const char *fmt, ...) {}
int vfs_open(const char *path, uint32_t flags) { step = 0; return 1; }
int vfs_close(int fd) { return 0; }
int vfs_read(int fd, void *data, uint32_t count) {
    if (step++ < 2) {
        *(uint32_t *)data = 2;
        return 4;
    }
    sprite[0] = 0xff010203;
    sprite[1] = 0x80123456;
    sprite[2] = 0x004488cc;
    sprite[3] = 0xffffffff;
    return short_read ? 8 : 16;
}

static int check_surfaces(void) {
    gfx2d_set_framebuffer(screen);
    int id = gfx2d_surface_alloc(2, 1030);
    if (id < 0) return 10;
    gfx2d_surface_set_active(id);
    gfx2d_flood_fill(0, 1025, 0x102030);
    for (int i = 0; i < 2060; i++)
        if (tall[i] != 0x102030) return 11;
    gfx2d_clip_set(-5, 1025, 6, 20);
    gfx2d_flood_fill(0, 1028, 0x304050);
    if (tall[2048] != 0x102030 || tall[2050] != 0x304050 ||
        tall[2058] != 0x304050 || tall[2059] != 0x102030) return 12;
    gfx2d_clip_clear();
    gfx2d_surface_free(id);
    if (gfx2d_get_active_fb() != screen || gfx2d_width() != 640 || gfx2d_height() != 480)
        return 13;
    int before = allocations;
    if (gfx2d_surface_alloc(-1, 2) >= 0 || gfx2d_surface_alloc(0, 2) >= 0 ||
        gfx2d_surface_alloc(65536, 65536) >= 0 || before != allocations) return 14;
    id = gfx2d_surface_alloc(2, 2);
    if (id < 0) return 15;
    gfx2d_surface_fill(id, 0x808080);
    gfx2d_clip_set(1, 1, 1, 1);
    gfx2d_surface_blit_alpha(id, 0, 0, 128);
    if (screen[0] || screen[1] || screen[640] || screen[641] != 0x404040) return 16;
    gfx2d_surface_blit_alpha(id, 0, 0, 255);
    if (screen[0] || screen[641] != 0x808080) return 17;
    gfx2d_surface_blit(id, 0, 0);
    if (screen[0] || screen[640] || screen[1]) return 18;
    gfx2d_clip_clear();
    sprite[0] = 1;
    sprite[1] = 2;
    sprite[2] = 3;
    sprite[3] = 4;
    gfx2d_surface_blit_scaled(id, -1, -2, 7, 7);
    for (int y = 0; y < 5; y++) {
        for (int x = 0; x < 6; x++) {
            if (screen[640*y+x] != sprite[((y+2)*2/7)*2 + (x+1)*2/7]) return 19;
            screen[640*y+x] = 0;
        }
    }
    gfx2d_surface_blit_scaled(id, -1500000000, -1500000000, 1500000001, 1500000001);
    if (screen[0] != 4) return 20;
    screen[0] = 0;
    gfx2d_surface_free(id);
    screen[641] = 0;
    freed = 0;
    return 0;
}

static int draw(void) {
    gfx2d_set_framebuffer(screen);
    short_read = 1;
    if (gfx2d_sprite_load("bad") != -1 || freed != 1) return 1;
    short_read = 0;
    int id = gfx2d_sprite_load("ok");
    if (id != 0 || gfx2d_sprite_width(id) != 2 || gfx2d_sprite_height(id) != 2) return 2;
    gfx2d_checkerboard(0, 0, 80, 60, 5, 0x336699, 0x774411);
    gfx2d_clip_set(2, 2, 60, 48);
    gfx2d_sprite_draw(id, 1, 1);
    if (screen[641] != 0x336699 || screen[1282] != 0xffffff) return 3;
    gfx2d_sprite_draw_alpha(id, 6, 6);
    gfx2d_sprite_draw_scaled(id, 9, 9, 13, 7);
    gfx2d_sprite_free(id);
    if (freed != 2 || gfx2d_sprite_width(id) || gfx2d_sprite_get_pixel(id,0,0)) return 4;
    gfx2d_dither_rect(20, 14, 38, 35, 0x112233, 0x445566, 3);
    gfx2d_color_picker_draw_sv(28, 28, 16, 16, 215, 100, 150);
    gfx2d_glow_circle(12, 19, 9, 0xff6699, 127);
    gfx2d_light_sweep(7, 13, 20, 14, 21, 0xbbccdd, 173);
    gfx2d_shadow(2, 8, 22, 16, 4, 0x88112233);
    gfx2d_pixelate(16, 5, 22, 13, 3);
    gfx2d_invert(1, 1, 10, 7);
    gfx2d_scanlines(0, 0, 70, 52, 97);
    gfx2d_clip_clear();
    gfx2d_plasma(50, 10, 24, 20, 29);
    int handle = gfx2d_particles_create();
    if (handle < 0) return 5;
    gfx2d_particle_emit(handle, 42, 9, 256, 120, 0x88bb22, 2);
    gfx2d_particles_update(handle, 136);
    gfx2d_particles_draw(handle);
    if (gfx2d_particles_alive(handle) != 1) return 6;
    gfx2d_particles_update(handle, 136);
    if (gfx2d_particles_alive(handle) != 0) return 7;
    gfx2d_particles_free(handle);
    if (gfx2d_particles_create() != handle || gfx2d_particles_alive(handle)) return 8;
    for (int t = 0; t <= 100; t++) {
        screen[64000 + t] = gfx2d_tween_elastic(t, 10, 75, 100);
        screen[65000 + t] = gfx2d_tween_bounce(t, 10, 75, 100);
    }
    return 0;
}
void _start(void) {
    int code = check_surfaces();
    if (!code) code = draw();
    if (!code)
        __asm__ volatile("int $0x80" : : "a"(4), "b"(1), "c"(screen), "d"(sizeof(screen)) : "memory");
    __asm__ volatile("int $0x80" : : "a"(1), "b"(code));
}
"""


@unittest.skipUnless(platform.system() == "Linux" and platform.machine() in ("x86_64", "i686")
                     and shutil.which("gcc"), "requires Linux i386 execution and GCC")
class GraphicsModules(unittest.TestCase):
    def test_rendering_matches_original_framebuffer(self):
        with tempfile.TemporaryDirectory() as tmp:
            program = Path(tmp) / "render"
            flags = ["gcc", "-m32", "-std=gnu11", "-ffreestanding", "-fno-stack-protector",
                     "-fno-pie", "-no-pie", "-nostdlib", "-ffunction-sections", "-fdata-sections",
                     "-O2", "-x", "c"]
            for directory in ("drivers", "kernel/core", "kernel/cpu", "kernel/fs", "kernel/gfx",
                              "kernel/gui", "kernel/lang", "kernel/mm", "kernel/smp", "kernel/util"):
                flags.extend(include_flags(ROOT, directory))
            sources = ["drawing/gfx2d.cc", "drawing/graphics.cc", "assets/gfx2d_assets.cc",
                       "drawing/gfx2d_effects.cc"]
            modules = [source_file(ROOT, "src/kernel/gfx/" + name) for name in sources]
            for name in ("simd.cc", "math.cc"):
                modules.append(source_file(ROOT, "src/kernel/cpu/floating_point/" + name))
            subprocess.run([*flags, *modules, "-", "-Wl,--gc-sections", "-o", program],
                           input=PROGRAM.encode(), check=True, timeout=60)
            frame = subprocess.check_output([program], timeout=10)
            self.assertEqual(len(frame), 640 * 480 * 4)
            self.assertEqual(hashlib.sha256(frame).hexdigest(), "8158620b92369810d4795ce543977deef890a27ab4de3aa03fe1b678ca05b3b2")


class PickerBufferTests(unittest.TestCase):
    def test_guest_callers_reserve_space_for_the_whole_path(self):
        vfs = source_file(ROOT, "src/kernel/fs/vfs/vfs.h").read_text(encoding="utf-8")
        limit = int(re.search(r"#define VFS_MAX_PATH\s+(\d+)", vfs)[1])
        for app, result, saved in (
            ("src/apps/bin/paint.cc", "path", "current_file_path"),
            ("demos/paint.cc", "path", "current_file_path"),
            ("src/apps/bin/notepad.cc", "out", "filename"),
            ("src/apps/bin/bgstudio.cc", "path", "tile_bmp_path"),
        ):
            with self.subTest(app=app):
                code = source_file(ROOT, app).read_text(encoding="utf-8")
                calls = re.findall(r"file_dialog_(?:open|save)\(", code)
                self.assertTrue(calls)
                self.assertEqual(code.count(f"char {result}[{limit}];"), len(calls))
                self.assertIn(f"char {saved}[{limit}];", code)


PICKER = r"""
#include "gfx2d.h"
#include "string.h"
#include "vfs.h"

extern void *malloc(size_t size);
extern void free(void *ptr);
extern int sprintf(char *, const char *, ...);

static int blocks, handles, cursor, fail_at, mode;
static char longest[VFS_MAX_NAME];

void *kmalloc_debug(size_t size, const char *file, uint32_t line) {
    if (fail_at && --fail_at == 0) return NULL;
    blocks++;
    return malloc(size);
}
void kfree(void *p) { blocks--; free(p); }
int vfs_open(const char *path, uint32_t flags) {
    if (!strcmp(path, "/missing")) return -1;
    handles++;
    cursor = 0;
    return !strcmp(path, "/") ? 1 : 2;
}
int vfs_close(int fd) { handles--; return 0; }
int vfs_readdir(int fd, vfs_dirent_t *e) {
    int i = cursor++;
    e->size = i;
    e->type = VFS_TYPE_FILE;
    if (fd == 2) {
        if (i) return 0;
        strcpy(e->name, longest);
    } else if (i < 4) {
        const char *dirs[] = {"zoo", ".", "..", "Art"};
        e->type = VFS_TYPE_DIR;
        strcpy(e->name, dirs[i]);
    } else if (i == 4) strcpy(e->name, "bad.bmp.txt");
    else if (i == 5) strcpy(e->name, "a.BMP");
    else if (i == 6) strcpy(e->name, "A.bmp");
    else if (i < 2100) sprintf(e->name, "b%04d.bmp", 2100-i);
    else return 0;
    return 1;
}

#define CHECK(x) do { if (!(x)) return -__LINE__; } while (0)
int gfx2d_picker_run(gfx2d_file_dialog_t *d) {
    CHECK(!handles && d->selected_index == -1 && !d->scroll_offset);
    if (d->save_mode) {
        gfx2d_picker_confirm(d);
        CHECK(d->user_confirmed && d->done);
        return 1;
    }
    if (mode) {
        CHECK(d->file_count == (mode == 1 ? 0 : 64));
        return 0;
    }
    CHECK(!strcmp(d->current_path, "/") && d->file_count == 2048);
    CHECK(!strcmp(d->files[0].name, "Art") && !strcmp(d->files[1].name, "zoo"));
    CHECK(d->files[2].size == 5 && d->files[3].size == 6);
    for (int i = 4; i < d->file_count; i++) {
        /* Three filtered records precede the first numbered bitmap.
         * The last entry accepted before the cap has directory index 2050. */
        CHECK(d->files[i].size == 2050 - (i - 4));
        if (i > 4) CHECK(strcmp(d->files[i-1].name, d->files[i].name) < 0);
    }
    gfx2d_picker_select(d, 0);
    gfx2d_picker_confirm(d);
    CHECK(!strcmp(d->current_path, "/Art") && !d->input_len && d->file_count == 2);
    CHECK(!strcmp(d->files[0].name, ".."));
    gfx2d_picker_select(d, 0);
    gfx2d_picker_confirm(d);
    CHECK(!strcmp(d->current_path, "/") && d->files[2].size == 5);
    gfx2d_picker_select(d, 0);
    gfx2d_picker_confirm(d);
    gfx2d_picker_select(d, 1);
    CHECK(d->input_len == VFS_MAX_NAME - 1 && !strcmp(d->input, longest));
    gfx2d_picker_confirm(d);
    CHECK(d->done && d->user_confirmed);
    return 1;
}

int main(void) {
    char out[VFS_MAX_PATH], dir[VFS_MAX_PATH + 1];
    memset(longest, 'x', sizeof(longest));
    strcpy(longest + sizeof(longest) - 5, ".bmp");
    int rc = gfx2d_file_dialog_open("/missing", out, ".bmp");
    if (rc != 1) return rc;
    CHECK(!strncmp(out, "/Art/", 5) && !strcmp(out + 5, longest));
    memset(dir, 'z', sizeof(dir));
    dir[0] = '/';
    dir[VFS_MAX_PATH - VFS_MAX_NAME - 1] = 0;
    CHECK(gfx2d_file_dialog_save(dir, longest, out, NULL) == 1);
    CHECK(strlen(out) == VFS_MAX_PATH - 1);
    dir[VFS_MAX_PATH - VFS_MAX_NAME - 1] = 'z';
    dir[VFS_MAX_PATH - VFS_MAX_NAME] = 0;
    strcpy(out, "unchanged");
    CHECK(gfx2d_file_dialog_save(dir, longest, out, NULL) == VFS_EINVAL);
    CHECK(gfx2d_file_dialog_save("/", dir, out, NULL) == VFS_EINVAL);
    dir[VFS_MAX_PATH - VFS_MAX_NAME] = 'z';
    dir[VFS_MAX_PATH] = 0;
    CHECK(gfx2d_file_dialog_open(dir, out, "") == VFS_EINVAL);
    for (mode = 1; mode <= 2; mode++) {
        fail_at = mode;
        CHECK(!gfx2d_file_dialog_open(NULL, out, NULL));
        CHECK(!blocks && !handles && !strcmp(out, "unchanged"));
    }
    return 0;
}
"""


@unittest.skipUnless(platform.system() == "Linux" and shutil.which("gcc"), "needs Linux and GCC")
class FilePickerTests(unittest.TestCase):
    def test_directory_navigation_sorting_and_path_limits(self):
        with tempfile.TemporaryDirectory() as tmp:
            program = Path(tmp) / "picker"
            flags = ["gcc", "-std=gnu11", "-fno-builtin", "-ffunction-sections",
                     "-fdata-sections", "-Wl,--gc-sections", "-O2", "-x", "c"]
            for directory in ("drivers", "kernel/core", "kernel/cpu", "kernel/fs", "kernel/gfx",
                              "kernel/gui", "kernel/lang", "kernel/mm", "kernel/smp", "kernel/util"):
                flags.extend(include_flags(ROOT, directory))
            assets = source_file(ROOT, "src/kernel/gfx/assets/gfx2d_assets.cc")
            subprocess.run([*flags, assets, "-", "-o", program], input=PICKER.encode(),
                           check=True, timeout=60)
            subprocess.run([program], check=True, timeout=10)
