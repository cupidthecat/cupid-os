/**
 * gfx2d.cc - 2D graphics library for Cupid OS
 *
 * Software-rendered 2D graphics with alpha blending, gradients,
 * drop shadows, retro effects, sprites, and demo-scene aesthetics.
 * All drawing respects the global clip rectangle.
 */

#include "gfx2d.h"
#include "desktop.h"
#include "font_8x8.h"
#include "fontsys.h"
#include "gfx2d_handoff.h"
#include "graphics.h"
#include "gui.h"
#include "keyboard.h"
#include "memory.h"
#include "mouse.h"
#include "process.h"
#include "serial.h"
#include "shell.h"
#include "simd.h"
#include "string.h"
#include "timer.h"
#include "ui.h"
#include "vfs.h"
#include "vga.h"

static uint32_t *g2d_fb;
static gfx2d_handoff_t g2d_handoff;

#define GFX2D_PROCESS_RELEASE_RETRIES 4096u
#define GFX2D_PROCESS_RELEASE_DEFERRED -2

typedef struct {
    uint32_t remaining;
    int bounded;
} gfx2d_release_budget_t;

static int g2d_clip_active;
static int g2d_clip_x, g2d_clip_y, g2d_clip_w, g2d_clip_h;

/* Sprite pool */
#define GFX2D_MAX_SPRITES 32
static uint32_t *g2d_sprite_data[GFX2D_MAX_SPRITES];
static int g2d_sprite_w[GFX2D_MAX_SPRITES];
static int g2d_sprite_h[GFX2D_MAX_SPRITES];
static int g2d_sprite_used[GFX2D_MAX_SPRITES];

/* Blend mode state */
static int g2d_blend_mode_val = GFX2D_BLEND_NORMAL;

/* Offscreen surface pool */
static uint32_t *g2d_surf_data[GFX2D_MAX_SURFACES];
static int g2d_surf_w[GFX2D_MAX_SURFACES];
static int g2d_surf_h[GFX2D_MAX_SURFACES];
static int g2d_surf_used[GFX2D_MAX_SURFACES];

/* The active render target (NULL = main framebuffer) */
static uint32_t *g2d_active_fb = NULL;
static int g2d_active_w = 640;
static int g2d_active_h = 480;

/* Particle systems */
typedef struct {
    int x, y;   /* position (fixed-point, >>8 for screen coord) */
    int vx, vy; /* velocity (fixed-point, >>8 per frame) */
    uint32_t color;
    int life; /* remaining frames */
    int max_life;
} g2d_particle_t;

typedef struct {
    g2d_particle_t particles[GFX2D_MAX_PARTICLES_PER_SYS];
    int used;
} g2d_psys_t;

static g2d_psys_t g2d_psys[GFX2D_MAX_PARTICLE_SYSTEMS];
static int g2d_psys_used[GFX2D_MAX_PARTICLE_SYSTEMS];

/* Screen dimensions */
#define G2D_W 640
#define G2D_H 480

/* Returns floor(sqrt(n)), used for rounded-rect and circle helpers */
static int g2d_isqrt(int n) {
    if (n <= 0)
        return 0;
    int x = n;
    int x1 = (x + 1) >> 1;
    while (x1 < x) {
        x = x1;
        x1 = (x + n / x) >> 1;
    }
    return x;
}

/* Returns 127*sin(2*PI*a/256), parabolic approximation */
static int32_t g2d_isin(int32_t a) {
    int32_t half, qr, v;
    a &= 255;
    half = (a < 128) ? a : 256 - a;       /* 0..128, half wave */
    qr = (half < 64) ? half : 128 - half; /* 0..64, quarter wave */
    v = (qr * (128 - qr) * 127) / 4096;
    return (a < 128) ? v : -v;
}

/* Fast blend: (a*s + ia*d + 128) >> 8  ≈ (a*s + ia*d) / 255 */
static uint32_t g2d_blend(uint32_t src, uint32_t dst, uint32_t a) {
    uint32_t ia = 255u - a;
    uint32_t r = (((src >> 16) & 0xFFu) * a + ((dst >> 16) & 0xFFu) * ia + 128u) >> 8;
    uint32_t g = (((src >> 8) & 0xFFu) * a + ((dst >> 8) & 0xFFu) * ia + 128u) >> 8;
    uint32_t b = (((src) & 0xFFu) * a + ((dst) & 0xFFu) * ia + 128u) >> 8;
    return (r << 16) | (g << 8) | b;
}

/* Linear interpolation of two colors, t in [0, max] */
static uint32_t g2d_lerp(uint32_t c1, uint32_t c2, int t, int max) {
    if (max <= 0)
        return c1;
    uint32_t r = ((c1 >> 16 & 0xFFu) * (uint32_t)(max - t) + (c2 >> 16 & 0xFFu) * (uint32_t)t) /
                 (uint32_t)max;
    uint32_t g =
        ((c1 >> 8 & 0xFFu) * (uint32_t)(max - t) + (c2 >> 8 & 0xFFu) * (uint32_t)t) / (uint32_t)max;
    uint32_t b = ((c1 & 0xFFu) * (uint32_t)(max - t) + (c2 & 0xFFu) * (uint32_t)t) / (uint32_t)max;
    return (r << 16) | (g << 8) | b;
}

/* Apply current blend mode: src over dst */
static uint32_t g2d_apply_blend(uint32_t src, uint32_t dst) {
    uint32_t sr = (src >> 16) & 0xFF, sg = (src >> 8) & 0xFF, sb = src & 0xFF;
    uint32_t dr = (dst >> 16) & 0xFF, dg = (dst >> 8) & 0xFF, db = dst & 0xFF;
    uint32_t r, g, b;
    switch (g2d_blend_mode_val) {
        case GFX2D_BLEND_ADD:
            r = sr + dr;
            if (r > 255)
                r = 255;
            g = sg + dg;
            if (g > 255)
                g = 255;
            b = sb + db;
            if (b > 255)
                b = 255;
            break;
        case GFX2D_BLEND_MULTIPLY:
            r = (sr * dr) >> 8;
            g = (sg * dg) >> 8;
            b = (sb * db) >> 8;
            break;
        case GFX2D_BLEND_SCREEN:
            r = 255 - (((255 - sr) * (255 - dr)) >> 8);
            g = 255 - (((255 - sg) * (255 - dg)) >> 8);
            b = 255 - (((255 - sb) * (255 - db)) >> 8);
            break;
        case GFX2D_BLEND_OVERLAY:
            r = dr < 128 ? (2 * sr * dr) >> 8 : 255 - ((2 * (255 - sr) * (255 - dr)) >> 8);
            g = dg < 128 ? (2 * sg * dg) >> 8 : 255 - ((2 * (255 - sg) * (255 - dg)) >> 8);
            b = db < 128 ? (2 * sb * db) >> 8 : 255 - ((2 * (255 - sb) * (255 - db)) >> 8);
            break;
        default: /* NORMAL */
            return src;
    }
    return (r << 16) | (g << 8) | b;
}

static void g2d_put(int x, int y, uint32_t c) {
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int w = g2d_active_w, h = g2d_active_h;
    if (g2d_clip_active) {
        if (x < g2d_clip_x || x >= g2d_clip_x + g2d_clip_w)
            return;
        if (y < g2d_clip_y || y >= g2d_clip_y + g2d_clip_h)
            return;
    }
    if (x < 0 || x >= w || y < 0 || y >= h)
        return;
    uint32_t idx = (uint32_t)y * (uint32_t)w + (uint32_t)x;
    if (g2d_blend_mode_val != GFX2D_BLEND_NORMAL) {
        c = g2d_apply_blend(c, fb[idx]);
    }
    fb[idx] = c;
}

static void g2d_put_alpha(int x, int y, uint32_t argb) {
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int w = g2d_active_w, h = g2d_active_h;
    uint32_t a = (argb >> 24) & 0xFFu;
    if (a == 0u)
        return;
    if (a >= 255u) {
        g2d_put(x, y, argb & 0x00FFFFFFu);
        return;
    }
    if (g2d_clip_active) {
        if (x < g2d_clip_x || x >= g2d_clip_x + g2d_clip_w)
            return;
        if (y < g2d_clip_y || y >= g2d_clip_y + g2d_clip_h)
            return;
    }
    if (x < 0 || x >= w || y < 0 || y >= h)
        return;
    uint32_t dst = fb[(uint32_t)y * (uint32_t)w + (uint32_t)x];
    fb[(uint32_t)y * (uint32_t)w + (uint32_t)x] = g2d_blend(argb & 0x00FFFFFFu, dst, a);
}

static uint32_t g2d_get(int x, int y) {
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int w = g2d_active_w, h = g2d_active_h;
    if (x < 0 || x >= w || y < 0 || y >= h)
        return 0u;
    return fb[(uint32_t)y * (uint32_t)w + (uint32_t)x];
}

static void gfx2d_init_locked(void) {
    int i;
    g2d_fb = vga_get_framebuffer();
    g2d_clip_active = 0;
    g2d_clip_x = 0;
    g2d_clip_y = 0;
    g2d_clip_w = G2D_W;
    g2d_clip_h = G2D_H;
    for (i = 0; i < GFX2D_MAX_SPRITES; i++) {
        if (g2d_sprite_used[i])
            continue; /* preserve in-use sprites */
        g2d_sprite_data[i] = NULL;
        g2d_sprite_w[i] = 0;
        g2d_sprite_h[i] = 0;
        g2d_sprite_used[i] = 0;
    }
    /* Initialize blend mode */
    g2d_blend_mode_val = GFX2D_BLEND_NORMAL;
    /* Initialize surface pool - skip surfaces still in use (from minimized apps) */
    for (i = 0; i < GFX2D_MAX_SURFACES; i++) {
        if (g2d_surf_used[i])
            continue; /* preserve in-use surfaces */
        g2d_surf_data[i] = NULL;
        g2d_surf_w[i] = 0;
        g2d_surf_h[i] = 0;
        g2d_surf_used[i] = 0;
    }
    g2d_active_fb = NULL;
    g2d_active_w = G2D_W;
    g2d_active_h = G2D_H;
    /* Initialize particle systems */
    for (i = 0; i < GFX2D_MAX_PARTICLE_SYSTEMS; i++) {
        if (g2d_psys_used[i])
            continue; /* preserve in-use systems */
        g2d_psys_used[i] = 0;
    }
    serial_printf("[gfx2d] initialized\n");
}

void gfx2d_init(void) {
    int writer_lease = gfx2d_shared_writer_begin();
    gfx2d_init_locked();
    gfx2d_shared_writer_end(writer_lease);
}

static int g2d_debug_frame = 0;
static uint32_t g2d_last_flip_ms = 0;

static void g2d_fill32(uint32_t *dst, int n, uint32_t color) {
    if (n <= 0)
        return;
    simd_memset32(dst, color, (uint32_t)n);
}

void gfx2d_clear(uint32_t color) {
    if (g2d_active_fb) {
        int n = g2d_active_w * g2d_active_h;
        g2d_fill32(g2d_active_fb, n, color);
        return;
    }
    if (g2d_debug_frame < 3)
        serial_printf("[gfx2d] clear frame=%d\n", g2d_debug_frame);
    vga_clear_screen(color);
}

void gfx2d_set_framebuffer(uint32_t *new_fb) {
    g2d_fb = new_fb;
}

void gfx2d_flip(void) {
    if (gfx2d_fullscreen_active()) {
        uint32_t now = timer_get_uptime_ms();
        if (g2d_last_flip_ms != 0) {
            /* Yield until ~16ms have elapsed.  Was hlt - but if the calling
             * process happens to be running with IF=0 (e.g. if a kernel call
             * earlier disabled interrupts and never re-enabled), hlt waits
             * for an IRQ that never arrives and the app freezes.  Yielding to
             * the scheduler is safer and lets other processes run while we
             * wait for the next frame.*/
            while ((uint32_t)(now - g2d_last_flip_ms) < 16u) {
                process_yield();
                now = timer_get_uptime_ms();
            }
        }
        g2d_last_flip_ms = now;
    } else {
        /* Windowed mode: still cap to ~60 fps so app loops don't flood
         * VRAM with memcpy calls faster than QEMU can display them.*/
        if (!vga_flip_ready())
            return;
        g2d_last_flip_ms = 0;
    }

    if (g2d_debug_frame < 3)
        serial_printf("[gfx2d] flip frame=%d\n", g2d_debug_frame);
    g2d_debug_frame++;
    vga_flip();
}

uint32_t *gfx2d_get_active_fb(void) {
    return g2d_active_fb ? g2d_active_fb : g2d_fb;
}

int gfx2d_width(void) {
    return g2d_active_w;
}

int gfx2d_height(void) {
    return g2d_active_h;
}

void gfx2d_pixel(int x, int y, uint32_t color) {
    g2d_put(x, y, color);
}

uint32_t gfx2d_getpixel(int x, int y) {
    return g2d_get(x, y);
}

void gfx2d_pixel_alpha(int x, int y, uint32_t argb) {
    g2d_put_alpha(x, y, argb);
}

void gfx2d_hline(int x, int y, int w, uint32_t color) {
    int x1, x2;
    uint32_t *row;
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int fb_w = g2d_active_w;
    int fb_h = g2d_active_h;
    int i, n;
    if (y < 0 || y >= fb_h)
        return;
    if (g2d_clip_active && (y < g2d_clip_y || y >= g2d_clip_y + g2d_clip_h))
        return;
    x1 = x;
    x2 = x + w - 1;
    if (g2d_clip_active) {
        if (x1 < g2d_clip_x)
            x1 = g2d_clip_x;
        if (x2 >= g2d_clip_x + g2d_clip_w)
            x2 = g2d_clip_x + g2d_clip_w - 1;
    }
    if (x1 < 0)
        x1 = 0;
    if (x2 >= fb_w)
        x2 = fb_w - 1;
    if (x1 > x2)
        return;
    row = fb + (uint32_t)y * (uint32_t)fb_w + (uint32_t)x1;
    n = x2 - x1 + 1;
    (void)i;
    g2d_fill32(row, n, color);
}

void gfx2d_vline(int x, int y, int h, uint32_t color) {
    int y1, y2;
    uint32_t *col;
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int fb_w = g2d_active_w;
    int fb_h = g2d_active_h;
    int i;
    if (x < 0 || x >= fb_w)
        return;
    if (g2d_clip_active && (x < g2d_clip_x || x >= g2d_clip_x + g2d_clip_w))
        return;
    y1 = y;
    y2 = y + h - 1;
    if (g2d_clip_active) {
        if (y1 < g2d_clip_y)
            y1 = g2d_clip_y;
        if (y2 >= g2d_clip_y + g2d_clip_h)
            y2 = g2d_clip_y + g2d_clip_h - 1;
    }
    if (y1 < 0)
        y1 = 0;
    if (y2 >= fb_h)
        y2 = fb_h - 1;
    if (y1 > y2)
        return;
    col = fb + (uint32_t)y1 * (uint32_t)fb_w + (uint32_t)x;
    for (i = y1; i <= y2; i++, col += fb_w)
        *col = color;
}

void gfx2d_line(int x1, int y1, int x2, int y2, uint32_t color) {
    if (y1 == y2) {
        int x = x1 < x2 ? x1 : x2;
        int w = (x1 < x2 ? x2 - x1 : x1 - x2) + 1;
        gfx2d_hline(x, y1, w, color);
        return;
    }
    if (x1 == x2) {
        int y = y1 < y2 ? y1 : y2;
        int h = (y1 < y2 ? y2 - y1 : y1 - y2) + 1;
        gfx2d_vline(x1, y, h, color);
        return;
    }

    int dx = x2 - x1, dy = y2 - y1;
    int sx = (dx >= 0) ? 1 : -1;
    int sy = (dy >= 0) ? 1 : -1;
    if (dx < 0)
        dx = -dx;
    if (dy < 0)
        dy = -dy;
    int err = dx - dy;
    for (;;) {
        g2d_put(x1, y1, color);
        if (x1 == x2 && y1 == y2)
            break;
        int e2 = err * 2;
        if (e2 > -dy) {
            err -= dy;
            x1 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y1 += sy;
        }
    }
}

void gfx2d_rect(int x, int y, int w, int h, uint32_t color) {
    gfx2d_hline(x, y, w, color);
    gfx2d_hline(x, y + h - 1, w, color);
    gfx2d_vline(x, y, h, color);
    gfx2d_vline(x + w - 1, y, h, color);
}

void gfx2d_rect_fill(int x, int y, int w, int h, uint32_t color) {
    int x1, x2, y1, y2, row, n;
    uint32_t *dst;
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int fb_w = g2d_active_w;
    int fb_h = g2d_active_h;
    x1 = x;
    x2 = x + w - 1;
    y1 = y;
    y2 = y + h - 1;
    if (g2d_clip_active) {
        if (x1 < g2d_clip_x)
            x1 = g2d_clip_x;
        if (x2 >= g2d_clip_x + g2d_clip_w)
            x2 = g2d_clip_x + g2d_clip_w - 1;
        if (y1 < g2d_clip_y)
            y1 = g2d_clip_y;
        if (y2 >= g2d_clip_y + g2d_clip_h)
            y2 = g2d_clip_y + g2d_clip_h - 1;
    }
    if (x1 < 0)
        x1 = 0;
    if (x2 >= fb_w)
        x2 = fb_w - 1;
    if (y1 < 0)
        y1 = 0;
    if (y2 >= fb_h)
        y2 = fb_h - 1;
    if (x1 > x2 || y1 > y2)
        return;
    n = x2 - x1 + 1;
    dst = fb + (uint32_t)y1 * (uint32_t)fb_w + (uint32_t)x1;
    for (row = y1; row <= y2; row++, dst += fb_w) {
        g2d_fill32(dst, n, color);
    }
}

void gfx2d_rect_round(int x, int y, int w, int h, int r, uint32_t color) {
    int i;
    if (r <= 0) {
        gfx2d_rect(x, y, w, h, color);
        return;
    }
    /* Top/bottom horizontal edges */
    gfx2d_hline(x + r, y, w - 2 * r, color);
    gfx2d_hline(x + r, y + h - 1, w - 2 * r, color);
    /* Left/right vertical edges */
    gfx2d_vline(x, y + r, h - 2 * r, color);
    gfx2d_vline(x + w - 1, y + r, h - 2 * r, color);
    /* Corners using midpoint circle quarter */
    for (i = 0; i <= r; i++) {
        int j = r * r - i * i;
        int k = g2d_isqrt(j);
        /* 4 corners */
        g2d_put(x + r - i, y + r - k, color);
        g2d_put(x + w - 1 - r + i, y + r - k, color);
        g2d_put(x + r - i, y + h - 1 - r + k, color);
        g2d_put(x + w - 1 - r + i, y + h - 1 - r + k, color);
    }
}

void gfx2d_rect_round_fill(int x, int y, int w, int h, int r, uint32_t color) {
    int row;
    if (r <= 0) {
        gfx2d_rect_fill(x, y, w, h, color);
        return;
    }
    for (row = 0; row < h; row++) {
        int yy = y + row;
        int off = 0;
        if (row < r) {
            int dy = r - row;
            off = r - g2d_isqrt(r * r - dy * dy);
        } else if (row >= h - r) {
            int dy = row - (h - r - 1);
            off = r - g2d_isqrt(r * r - dy * dy);
        }
        gfx2d_hline(x + off, yy, w - 2 * off, color);
    }
}

void gfx2d_circle(int cx, int cy, int r, uint32_t color) {
    int x = 0, y = r, d = 3 - 2 * r;
    while (x <= y) {
        g2d_put(cx + x, cy + y, color);
        g2d_put(cx - x, cy + y, color);
        g2d_put(cx + x, cy - y, color);
        g2d_put(cx - x, cy - y, color);
        g2d_put(cx + y, cy + x, color);
        g2d_put(cx - y, cy + x, color);
        g2d_put(cx + y, cy - x, color);
        g2d_put(cx - y, cy - x, color);
        if (d < 0)
            d += 4 * x + 6;
        else {
            d += 4 * (x - y) + 10;
            y--;
        }
        x++;
    }
}

void gfx2d_circle_fill(int cx, int cy, int r, uint32_t color) {
    int x = 0, y = r, d = 3 - 2 * r;
    while (x <= y) {
        gfx2d_hline(cx - x, cy + y, 2 * x + 1, color);
        gfx2d_hline(cx - x, cy - y, 2 * x + 1, color);
        gfx2d_hline(cx - y, cy + x, 2 * y + 1, color);
        gfx2d_hline(cx - y, cy - x, 2 * y + 1, color);
        if (d < 0)
            d += 4 * x + 6;
        else {
            d += 4 * (x - y) + 10;
            y--;
        }
        x++;
    }
}

void gfx2d_ellipse(int cx, int cy, int rx, int ry, uint32_t color) {
    int x, y;
    int dx, dy, d1, d2;
    x = 0;
    y = ry;
    d1 = (ry * ry) - (rx * rx * ry) + (rx * rx / 4);
    dx = 2 * ry * ry * x;
    dy = 2 * rx * rx * y;
    while (dx < dy) {
        g2d_put(cx + x, cy + y, color);
        g2d_put(cx - x, cy + y, color);
        g2d_put(cx + x, cy - y, color);
        g2d_put(cx - x, cy - y, color);
        if (d1 < 0) {
            x++;
            dx += 2 * ry * ry;
            d1 += dx + ry * ry;
        } else {
            x++;
            y--;
            dx += 2 * ry * ry;
            dy -= 2 * rx * rx;
            d1 += dx - dy + ry * ry;
        }
    }
    d2 = (ry * ry) * ((x) * (x) + x) + (rx * rx) * ((y - 1) * (y - 1)) - (rx * rx * ry * ry);
    while (y >= 0) {
        g2d_put(cx + x, cy + y, color);
        g2d_put(cx - x, cy + y, color);
        g2d_put(cx + x, cy - y, color);
        g2d_put(cx - x, cy - y, color);
        if (d2 > 0) {
            y--;
            dy -= 2 * rx * rx;
            d2 += rx * rx - dy;
        } else {
            y--;
            x++;
            dx += 2 * ry * ry;
            dy -= 2 * rx * rx;
            d2 += dx - dy + rx * rx;
        }
    }
}

void gfx2d_ellipse_fill(int cx, int cy, int rx, int ry, uint32_t color) {
    int y;
    for (y = -ry; y <= ry; y++) {
        /* width at this y: xw = rx * sqrt(1 - (y/ry)^2) */
        int dy2 = y * y;
        int ry2 = ry * ry;
        int xw = (int)((rx * g2d_isqrt(ry2 - dy2)) / ry);
        gfx2d_hline(cx - xw, cy + y, 2 * xw + 1, color);
    }
}

void gfx2d_rect_fill_alpha(int x, int y, int w, int h, uint32_t argb) {
    uint32_t a = (argb >> 24) & 0xFFu;
    if (a == 0u)
        return;
    if (a >= 255u) {
        /* Fully opaque: use fast fill */
        gfx2d_rect_fill(x, y, w, h, argb & 0x00FFFFFFu);
        return;
    }
    /* Partial alpha: blend row by row */
    int row, col;
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int fb_w = g2d_active_w;
    int fb_h = g2d_active_h;
    uint32_t rgb = argb & 0x00FFFFFFu;
    uint32_t ia = 255u - a;
    /* Pre-clip */
    int x1 = x, x2 = x + w - 1, y1 = y, y2 = y + h - 1;
    if (g2d_clip_active) {
        if (x1 < g2d_clip_x)
            x1 = g2d_clip_x;
        if (x2 >= g2d_clip_x + g2d_clip_w)
            x2 = g2d_clip_x + g2d_clip_w - 1;
        if (y1 < g2d_clip_y)
            y1 = g2d_clip_y;
        if (y2 >= g2d_clip_y + g2d_clip_h)
            y2 = g2d_clip_y + g2d_clip_h - 1;
    }
    if (x1 < 0)
        x1 = 0;
    if (x2 >= fb_w)
        x2 = fb_w - 1;
    if (y1 < 0)
        y1 = 0;
    if (y2 >= fb_h)
        y2 = fb_h - 1;
    if (x1 > x2 || y1 > y2)
        return;
    int n = x2 - x1 + 1;
    /* Precompute blended src contribution (constant across all pixels) */
    uint32_t src_r = ((rgb >> 16) & 0xFFu) * a;
    uint32_t src_g = ((rgb >> 8) & 0xFFu) * a;
    uint32_t src_b = (rgb & 0xFFu) * a;
    for (row = y1; row <= y2; row++) {
        uint32_t *dst = fb + (uint32_t)row * (uint32_t)fb_w + (uint32_t)x1;
        for (col = 0; col < n; col++) {
            uint32_t d = dst[col];
            uint32_t r = (src_r + ((d >> 16) & 0xFFu) * ia + 128u) >> 8;
            uint32_t g = (src_g + ((d >> 8) & 0xFFu) * ia + 128u) >> 8;
            uint32_t b = (src_b + (d & 0xFFu) * ia + 128u) >> 8;
            dst[col] = (r << 16) | (g << 8) | b;
        }
    }
}

void gfx2d_gradient_h(int x, int y, int w, int h, uint32_t c1, uint32_t c2) {
    int x1, x2, y1, y2, row, col, n;
    uint32_t *first_row;
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int fb_w = g2d_active_w;
    int fb_h = g2d_active_h;
    x1 = x;
    x2 = x + w - 1;
    y1 = y;
    y2 = y + h - 1;
    if (g2d_clip_active) {
        if (x1 < g2d_clip_x)
            x1 = g2d_clip_x;
        if (x2 >= g2d_clip_x + g2d_clip_w)
            x2 = g2d_clip_x + g2d_clip_w - 1;
        if (y1 < g2d_clip_y)
            y1 = g2d_clip_y;
        if (y2 >= g2d_clip_y + g2d_clip_h)
            y2 = g2d_clip_y + g2d_clip_h - 1;
    }
    if (x1 < 0)
        x1 = 0;
    if (x2 >= fb_w)
        x2 = fb_w - 1;
    if (y1 < 0)
        y1 = 0;
    if (y2 >= fb_h)
        y2 = fb_h - 1;
    if (x1 > x2 || y1 > y2)
        return;
    n = x2 - x1 + 1;
    /* Incremental fixed-point interpolation: 3 divisions total (at setup),
     * zero divisions in the per-pixel loop - replaces g2d_lerp per pixel.*/
    first_row = fb + (uint32_t)y1 * (uint32_t)fb_w + (uint32_t)x1;
    {
        int32_t steps = (w > 1) ? w - 1 : 1;
        int32_t r_fp = (int32_t)((c1 >> 16) & 0xFFu) << 16;
        int32_t g_fp = (int32_t)((c1 >> 8) & 0xFFu) << 16;
        int32_t b_fp = (int32_t)(c1 & 0xFFu) << 16;
        int32_t r_step =
            (((int32_t)((c2 >> 16) & 0xFFu) - (int32_t)((c1 >> 16) & 0xFFu)) << 16) / steps;
        int32_t g_step =
            (((int32_t)((c2 >> 8) & 0xFFu) - (int32_t)((c1 >> 8) & 0xFFu)) << 16) / steps;
        int32_t b_step = (((int32_t)(c2 & 0xFFu) - (int32_t)(c1 & 0xFFu)) << 16) / steps;
        int32_t skip = x1 - x; /* left-clip offset into gradient */
        r_fp += r_step * skip;
        g_fp += g_step * skip;
        b_fp += b_step * skip;
        for (col = 0; col < n; col++) {
            first_row[col] = (((uint32_t)(r_fp >> 16) & 0xFFu) << 16) |
                             (((uint32_t)(g_fp >> 16) & 0xFFu) << 8) |
                             ((uint32_t)(b_fp >> 16) & 0xFFu);
            r_fp += r_step;
            g_fp += g_step;
            b_fp += b_step;
        }
    }
    for (row = y1 + 1; row <= y2; row++) {
        uint32_t *r = fb + (uint32_t)row * (uint32_t)fb_w + (uint32_t)x1;
        simd_memcpy(r, first_row, (uint32_t)n * 4u);
    }
}

void gfx2d_gradient_v(int x, int y, int w, int h, uint32_t c1, uint32_t c2) {
    int x1, x2, y1, y2;
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int fb_w = g2d_active_w;
    int fb_h = g2d_active_h;

    x1 = x;
    x2 = x + w - 1;
    y1 = y;
    y2 = y + h - 1;
    if (g2d_clip_active) {
        if (x1 < g2d_clip_x)
            x1 = g2d_clip_x;
        if (x2 >= g2d_clip_x + g2d_clip_w)
            x2 = g2d_clip_x + g2d_clip_w - 1;
        if (y1 < g2d_clip_y)
            y1 = g2d_clip_y;
        if (y2 >= g2d_clip_y + g2d_clip_h)
            y2 = g2d_clip_y + g2d_clip_h - 1;
    }
    if (x1 < 0)
        x1 = 0;
    if (x2 >= fb_w)
        x2 = fb_w - 1;
    if (y1 < 0)
        y1 = 0;
    if (y2 >= fb_h)
        y2 = fb_h - 1;
    if (x1 > x2 || y1 > y2)
        return;

    int n = x2 - x1 + 1;
    /* Incremental fixed-point interpolation per row - no per-row division. */
    {
        int32_t steps = (h > 1) ? h - 1 : 1;
        int32_t r_fp = (int32_t)((c1 >> 16) & 0xFFu) << 16;
        int32_t g_fp = (int32_t)((c1 >> 8) & 0xFFu) << 16;
        int32_t b_fp = (int32_t)(c1 & 0xFFu) << 16;
        int32_t r_step =
            (((int32_t)((c2 >> 16) & 0xFFu) - (int32_t)((c1 >> 16) & 0xFFu)) << 16) / steps;
        int32_t g_step =
            (((int32_t)((c2 >> 8) & 0xFFu) - (int32_t)((c1 >> 8) & 0xFFu)) << 16) / steps;
        int32_t b_step = (((int32_t)(c2 & 0xFFu) - (int32_t)(c1 & 0xFFu)) << 16) / steps;
        int32_t skip = y1 - y; /* top-clip offset */
        r_fp += r_step * skip;
        g_fp += g_step * skip;
        b_fp += b_step * skip;
        for (int row = y1; row <= y2; row++) {
            uint32_t c = (((uint32_t)(r_fp >> 16) & 0xFFu) << 16) |
                         (((uint32_t)(g_fp >> 16) & 0xFFu) << 8) | ((uint32_t)(b_fp >> 16) & 0xFFu);
            uint32_t *dst = fb + (uint32_t)row * (uint32_t)fb_w + (uint32_t)x1;
            g2d_fill32(dst, n, c);
            r_fp += r_step;
            g_fp += g_step;
            b_fp += b_step;
        }
    }
}

/* Vertical 2-stop gradient masked to a rounded rectangle. Used by the
 * browser to paint `background: linear-gradient(...)` behind a
 * `border-radius`. Each row interpolates color top->bottom (same fixed-
 * point math as gfx2d_gradient_v) and clips its horizontal extent past
 * the corner offset, mirroring gfx2d_rect_round_fill's per-row mask.*/
void gfx2d_gradient_v_round(int x, int y, int w, int h, int r, uint32_t c1, uint32_t c2) {
    if (w <= 0 || h <= 0)
        return;
    if (r <= 0) {
        gfx2d_gradient_v(x, y, w, h, c1, c2);
        return;
    }
    if (r * 2 > w)
        r = w / 2;
    if (r * 2 > h)
        r = h / 2;

    int32_t steps = (h > 1) ? h - 1 : 1;
    int32_t r_fp = (int32_t)((c1 >> 16) & 0xFFu) << 16;
    int32_t g_fp = (int32_t)((c1 >> 8) & 0xFFu) << 16;
    int32_t b_fp = (int32_t)(c1 & 0xFFu) << 16;
    int32_t r_step =
        (((int32_t)((c2 >> 16) & 0xFFu) - (int32_t)((c1 >> 16) & 0xFFu)) << 16) / steps;
    int32_t g_step = (((int32_t)((c2 >> 8) & 0xFFu) - (int32_t)((c1 >> 8) & 0xFFu)) << 16) / steps;
    int32_t b_step = (((int32_t)(c2 & 0xFFu) - (int32_t)(c1 & 0xFFu)) << 16) / steps;
    int row;
    for (row = 0; row < h; row++) {
        uint32_t c = (((uint32_t)(r_fp >> 16) & 0xFFu) << 16) |
                     (((uint32_t)(g_fp >> 16) & 0xFFu) << 8) | ((uint32_t)(b_fp >> 16) & 0xFFu);
        int off = 0;
        if (row < r) {
            int dy = r - row;
            off = r - g2d_isqrt(r * r - dy * dy);
        } else if (row >= h - r) {
            int dy = row - (h - r - 1);
            off = r - g2d_isqrt(r * r - dy * dy);
        }
        gfx2d_hline(x + off, y + row, w - 2 * off, c);
        r_fp += r_step;
        g_fp += g_step;
        b_fp += b_step;
    }
}

/* Horizontal 2-stop gradient masked to a rounded rectangle. The
 * gradient runs along x so every row is the same color sequence; only
 * the per-row clip shrinks past the corner offsets.*/
void gfx2d_gradient_h_round(int x, int y, int w, int h, int r, uint32_t c1, uint32_t c2) {
    if (w <= 0 || h <= 0)
        return;
    if (r <= 0) {
        gfx2d_gradient_h(x, y, w, h, c1, c2);
        return;
    }
    if (r * 2 > w)
        r = w / 2;
    if (r * 2 > h)
        r = h / 2;

    int32_t steps = (w > 1) ? w - 1 : 1;
    int row;
    for (row = 0; row < h; row++) {
        int off = 0;
        if (row < r) {
            int dy = r - row;
            off = r - g2d_isqrt(r * r - dy * dy);
        } else if (row >= h - r) {
            int dy = row - (h - r - 1);
            off = r - g2d_isqrt(r * r - dy * dy);
        }
        /* Per-pixel interp along the visible run [off .. w-off-1]. */
        int32_t r_fp = (int32_t)((c1 >> 16) & 0xFFu) << 16;
        int32_t g_fp = (int32_t)((c1 >> 8) & 0xFFu) << 16;
        int32_t b_fp = (int32_t)(c1 & 0xFFu) << 16;
        int32_t r_step =
            (((int32_t)((c2 >> 16) & 0xFFu) - (int32_t)((c1 >> 16) & 0xFFu)) << 16) / steps;
        int32_t g_step =
            (((int32_t)((c2 >> 8) & 0xFFu) - (int32_t)((c1 >> 8) & 0xFFu)) << 16) / steps;
        int32_t b_step = (((int32_t)(c2 & 0xFFu) - (int32_t)(c1 & 0xFFu)) << 16) / steps;
        r_fp += r_step * off;
        g_fp += g_step * off;
        b_fp += b_step * off;
        int col;
        for (col = off; col < w - off; col++) {
            uint32_t c = (((uint32_t)(r_fp >> 16) & 0xFFu) << 16) |
                         (((uint32_t)(g_fp >> 16) & 0xFFu) << 8) | ((uint32_t)(b_fp >> 16) & 0xFFu);
            g2d_put(x + col, y + row, c);
            r_fp += r_step;
            g_fp += g_step;
            b_fp += b_step;
        }
    }
}

void gfx2d_gradient_radial(int x, int y, int w, int h, uint32_t inner, uint32_t outer) {
    if (w <= 0 || h <= 0)
        return;

    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int fb_w = g2d_active_w;
    int fb_h = g2d_active_h;

    /* Pre-clip to avoid per-pixel checks */
    int x1 = x, x2 = x + w - 1, y1 = y, y2 = y + h - 1;
    if (g2d_clip_active) {
        if (x1 < g2d_clip_x)
            x1 = g2d_clip_x;
        if (x2 >= g2d_clip_x + g2d_clip_w)
            x2 = g2d_clip_x + g2d_clip_w - 1;
        if (y1 < g2d_clip_y)
            y1 = g2d_clip_y;
        if (y2 >= g2d_clip_y + g2d_clip_h)
            y2 = g2d_clip_y + g2d_clip_h - 1;
    }
    if (x1 < 0)
        x1 = 0;
    if (x2 >= fb_w)
        x2 = fb_w - 1;
    if (y1 < 0)
        y1 = 0;
    if (y2 >= fb_h)
        y2 = fb_h - 1;
    if (x1 > x2 || y1 > y2)
        return;

    int gcx = x + (w / 2);
    int gcy = y + (h / 2);
    int rx = (w > 1) ? (w - 1) / 2 : 1;
    int ry = (h > 1) ? (h - 1) / 2 : 1;
    int maxd2 = rx * rx + ry * ry;
    if (maxd2 <= 0)
        maxd2 = 1;

    /* Only write blend_mode == NORMAL fast path */
    if (g2d_blend_mode_val == GFX2D_BLEND_NORMAL) {
        for (int py = y1; py <= y2; py++) {
            int dy = py - gcy;
            uint32_t *row_ptr = fb + (uint32_t)py * (uint32_t)fb_w + (uint32_t)x1;
            for (int px = x1; px <= x2; px++) {
                int dx = px - gcx;
                int d2 = dx * dx + dy * dy;
                if (d2 > maxd2)
                    d2 = maxd2;
                *row_ptr++ = g2d_lerp(inner, outer, d2, maxd2);
            }
        }
    } else {
        for (int py = y1; py <= y2; py++) {
            int dy = py - gcy;
            for (int px = x1; px <= x2; px++) {
                int dx = px - gcx;
                int d2 = dx * dx + dy * dy;
                if (d2 > maxd2)
                    d2 = maxd2;
                g2d_put(px, py, g2d_lerp(inner, outer, d2, maxd2));
            }
        }
    }
}

static int g2d_color_clamp(int v, int lo, int hi) {
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

uint32_t gfx2d_color_hsv(int hue, int sat, int val) {
    int h = hue;
    int s = g2d_color_clamp(sat, 0, 255);
    int v = g2d_color_clamp(val, 0, 255);

    while (h < 0)
        h += 360;
    while (h >= 360)
        h -= 360;

    if (s == 0) {
        return ((uint32_t)v << 16) | ((uint32_t)v << 8) | (uint32_t)v;
    }

    {
        int region = h / 60;
        int f = h % 60;
        int p = (v * (255 - s)) / 255;
        int q = (v * (255 - ((s * f) / 60))) / 255;
        int t = (v * (255 - ((s * (60 - f)) / 60))) / 255;
        int r = 0, g = 0, b = 0;

        if (region == 0) {
            r = v;
            g = t;
            b = p;
        } else if (region == 1) {
            r = q;
            g = v;
            b = p;
        } else if (region == 2) {
            r = p;
            g = v;
            b = t;
        } else if (region == 3) {
            r = p;
            g = q;
            b = v;
        } else if (region == 4) {
            r = t;
            g = p;
            b = v;
        } else {
            r = v;
            g = p;
            b = q;
        }

        return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }
}

void gfx2d_color_picker_draw_sv(int x, int y, int w, int h, int hue, int sat, int val) {
    if (w <= 1 || h <= 1)
        return;

    for (int row = 0; row < h; row++) {
        int pv = 255 - ((row * 255) / (h - 1));
        for (int col = 0; col < w; col++) {
            int ps = (col * 255) / (w - 1);
            g2d_put(x + col, y + row, gfx2d_color_hsv(hue, ps, pv));
        }
    }

    gfx2d_rect(x, y, w, h, 0x203040u);

    {
        int cx = x + ((g2d_color_clamp(sat, 0, 255) * (w - 1)) / 255);
        int cy = y + (((255 - g2d_color_clamp(val, 0, 255)) * (h - 1)) / 255);
        gfx2d_circle(cx, cy, 4, 0xFFFFFFu);
        gfx2d_circle(cx, cy, 5, 0x000000u);
    }
}

void gfx2d_color_picker_draw_hue(int x, int y, int w, int h, int hue) {
    if (w <= 1 || h <= 1)
        return;

    for (int row = 0; row < h; row++) {
        int ph = (row * 359) / (h - 1);
        uint32_t c = gfx2d_color_hsv(ph, 255, 255);
        gfx2d_hline(x, y + row, w, c);
    }

    gfx2d_rect(x, y, w, h, 0x203040u);

    {
        int marker = (g2d_color_clamp(hue, 0, 359) * (h - 1)) / 359;
        int yy = y + marker;
        gfx2d_hline(x, yy, w, 0xFFFFFFu);
        if (yy + 1 < y + h)
            gfx2d_hline(x, yy + 1, w, 0x000000u);
    }
}

int gfx2d_color_picker_pick_hue(int x, int y, int w, int h, int mx, int my) {
    (void)x;
    (void)w;
    (void)mx;
    int py;
    if (h <= 1)
        return 0;
    py = g2d_color_clamp(my - y, 0, h - 1);
    return (py * 359) / (h - 1);
}

int gfx2d_color_picker_pick_sat(int x, int y, int w, int h, int mx, int my) {
    (void)y;
    (void)h;
    (void)my;
    int px;
    if (w <= 1)
        return 0;
    px = g2d_color_clamp(mx - x, 0, w - 1);
    return (px * 255) / (w - 1);
}

int gfx2d_color_picker_pick_val(int x, int y, int w, int h, int mx, int my) {
    (void)x;
    (void)w;
    (void)mx;
    int py;
    if (h <= 1)
        return 255;
    py = g2d_color_clamp(my - y, 0, h - 1);
    return 255 - ((py * 255) / (h - 1));
}

void gfx2d_glow_circle(int cx, int cy, int radius, uint32_t color, int alpha) {
    if (radius <= 0 || alpha <= 0)
        return;
    if (alpha > 255)
        alpha = 255;

    int r2 = radius * radius;
    if (r2 <= 0)
        return;

    int x0 = cx - radius;
    int x1 = cx + radius;
    int y0 = cy - radius;
    int y1 = cy + radius;

    for (int py = y0; py <= y1; py++) {
        int dy = py - cy;
        for (int px = x0; px <= x1; px++) {
            int dx = px - cx;
            int d2 = dx * dx + dy * dy;
            if (d2 > r2)
                continue;

            int a = (alpha * (r2 - d2)) / r2;
            if (a <= 0)
                continue;
            g2d_put_alpha(px, py, ((uint32_t)a << 24) | (color & 0x00FFFFFFu));
        }
    }
}

void gfx2d_light_sweep(int x, int y, int w, int h, int tick, uint32_t color, int alpha) {
    if (w <= 0 || h <= 0 || alpha <= 0)
        return;
    if (alpha > 255)
        alpha = 255;

    int center = tick % (w + h + 40);
    int band = 18;

    for (int row = 0; row < h; row++) {
        int py = y + row;
        for (int col = 0; col < w; col++) {
            int px = x + col;
            int k = col + row;
            int dist = k - center;
            if (dist < 0)
                dist = -dist;
            if (dist > band)
                continue;

            int a = (alpha * (band - dist)) / band;
            if (a <= 0)
                continue;
            g2d_put_alpha(px, py, ((uint32_t)a << 24) | (color & 0x00FFFFFFu));
        }
    }
}

void gfx2d_shadow(int x, int y, int w, int h, int blur, uint32_t color) {
    /* Single-pass shadow: for each pixel in the extended shadow region,
     * take the max alpha from overlapping blur passes.  Since each pass i
     * covers offset (i+2,i+2) with alpha = base_a*(blur-i)/blur, the
     * outermost pixel at offset blur+1 only gets one contribution while
     * inner pixels accumulate.  We compute the alpha by counting how many
     * passes cover a given (row,col) offset - equivalent to pass index 0..n-1
     * where n = min(row-2, col-2, blur) when those are >=0.*/
    uint32_t base_a = (color >> 24) & 0xFFu;
    if (base_a == 0u)
        base_a = 180u;
    if (blur <= 0)
        return;

    uint32_t rgb = color & 0x00FFFFFFu;
    /* The shadow rect spans from (2,2) to (blur+1+w, blur+1+h) relative to (x,y) */
    int sh_x = x + 2;
    int sh_y = y + 2;
    int sh_w = w + blur - 1;
    int sh_h = h + blur - 1;

    for (int row = 0; row < sh_h; row++) {
        for (int col = 0; col < sh_w; col++) {
            /* How many blur passes cover this pixel?
             * Pass i covers cols [i..i+w-1], rows [i..i+h-1].
             * Number of passes covering (col,row): passes where i<=col && i<=row && i<blur
             * => n_passes = min(col, row, blur-1) + 1  (clamped to passes that also fit w,h)
             * For simplicity use min(col,row,blur-1)+1 which gives fade at edges*/
            int nc = (col < blur) ? col : blur - 1;
            int nr = (row < blur) ? row : blur - 1;
            int n_passes = (nc < nr ? nc : nr) + 1;
            /* Average alpha: sum of base_a*(blur-i)/blur for i=0..n_passes-1
             * = base_a/blur * sum(blur-i for i=0..n_p-1)
             * = base_a/blur * (blur*n_p - n_p*(n_p-1)/2)
             * We cap at base_a*/
            uint32_t a = (uint32_t)base_a * (uint32_t)n_passes / (uint32_t)blur;
            if (a > base_a)
                a = base_a;
            if (a == 0)
                continue;
            g2d_put_alpha(sh_x + col, sh_y + row, (a << 24) | rgb);
        }
    }
}

void gfx2d_dither_rect(int x, int y, int w, int h, uint32_t c1, uint32_t c2, int pattern) {
    int row, col;
    /* Hoist switch outside loops to avoid per-pixel branch */
    switch (pattern) {
        case GFX2D_DITHER_HLINES:
            for (row = 0; row < h; row++) {
                uint32_t c = (row & 1) ? c2 : c1;
                for (col = 0; col < w; col++)
                    g2d_put(x + col, y + row, c);
            }
            break;
        case GFX2D_DITHER_VLINES:
            for (row = 0; row < h; row++)
                for (col = 0; col < w; col++)
                    g2d_put(x + col, y + row, (col & 1) ? c2 : c1);
            break;
        case GFX2D_DITHER_DIAGONAL:
            for (row = 0; row < h; row++)
                for (col = 0; col < w; col++)
                    g2d_put(x + col, y + row, (((row + col) & 3) == 0) ? c2 : c1);
            break;
        default: /* GFX2D_DITHER_CHECKER */
            for (row = 0; row < h; row++)
                for (col = 0; col < w; col++)
                    g2d_put(x + col, y + row, ((row + col) & 1) ? c2 : c1);
            break;
    }
}

void gfx2d_scanlines(int x, int y, int w, int h, int alpha) {
    int x1 = x;
    int y1 = y;
    int x2 = x + w;
    int y2 = y + h;
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int fb_w = g2d_active_w;
    int fb_h = g2d_active_h;

    if (g2d_clip_active) {
        if (x1 < g2d_clip_x)
            x1 = g2d_clip_x;
        if (y1 < g2d_clip_y)
            y1 = g2d_clip_y;
        if (x2 > g2d_clip_x + g2d_clip_w)
            x2 = g2d_clip_x + g2d_clip_w;
        if (y2 > g2d_clip_y + g2d_clip_h)
            y2 = g2d_clip_y + g2d_clip_h;
    }

    if (x1 < 0)
        x1 = 0;
    if (y1 < 0)
        y1 = 0;
    if (x2 > fb_w)
        x2 = fb_w;
    if (y2 > fb_h)
        y2 = fb_h;
    if (x1 >= x2 || y1 >= y2)
        return;

    uint32_t a = (uint32_t)(alpha & 0xFF);
    if (a == 0u)
        return;
    uint32_t ia = 255u - a;

    int row = y1;
    if (row & 1)
        row++;
    for (; row < y2; row += 2) {
        uint32_t *dst = fb + (uint32_t)row * (uint32_t)fb_w + (uint32_t)x1;
        int n = x2 - x1;
        for (int col = 0; col < n; col++) {
            uint32_t d = dst[col];
            /* Packed multiply: scale R and B simultaneously, then G */
            uint32_t rb = ((d & 0x00FF00FFu) * ia + 0x00800080u) >> 8;
            uint32_t g = (((d >> 8) & 0xFFu) * ia + 128u) >> 8;
            dst[col] = (rb & 0x00FF00FFu) | (g << 8);
        }
    }
}

void gfx2d_clip_set(int x, int y, int w, int h) {
    g2d_clip_active = 1;
    g2d_clip_x = x;
    g2d_clip_y = y;
    g2d_clip_w = w;
    g2d_clip_h = h;
}

void gfx2d_clip_clear(void) {
    g2d_clip_active = 0;
}

bool gfx2d_clip_is_active(void) {
    return g2d_clip_active != 0;
}

void gfx2d_clip_get(int *x, int *y, int *w, int *h) {
    if (x)
        *x = g2d_clip_x;
    if (y)
        *y = g2d_clip_y;
    if (w)
        *w = g2d_clip_w;
    if (h)
        *h = g2d_clip_h;
}

int gfx2d_sprite_load(const char *path) {
    int i, fd;
    uint32_t w, h, px_count, px_bytes;
    uint32_t *data;
    for (i = 0; i < GFX2D_MAX_SPRITES; i++) {
        if (!g2d_sprite_used[i])
            break;
    }
    if (i >= GFX2D_MAX_SPRITES) {
        serial_printf("[gfx2d] sprite pool full\n");
        return -1;
    }
    fd = vfs_open(path, O_RDONLY);
    if (fd < 0) {
        serial_printf("[gfx2d] sprite_load: cannot open %s\n", path);
        return -1;
    }
    /* Header: 4 bytes width, 4 bytes height */
    if (vfs_read(fd, &w, 4) != 4 || vfs_read(fd, &h, 4) != 4) {
        vfs_close(fd);
        return -1;
    }
    if (w == 0u || h == 0u || w > 512u || h > 512u) {
        vfs_close(fd);
        return -1;
    }
    px_count = w * h;
    px_bytes = px_count * 4u;
    data = (uint32_t *)kmalloc(px_bytes);
    if (!data) {
        vfs_close(fd);
        return -1;
    }
    if ((uint32_t)vfs_read(fd, data, (uint32_t)px_bytes) != px_bytes) {
        kfree(data);
        vfs_close(fd);
        return -1;
    }
    vfs_close(fd);
    g2d_sprite_data[i] = data;
    g2d_sprite_w[i] = (int)w;
    g2d_sprite_h[i] = (int)h;
    g2d_sprite_used[i] = 1;
    serial_printf("[gfx2d] sprite %d loaded: %dx%d\n", i, (int)w, (int)h);
    return i;
}

void gfx2d_sprite_free(int handle) {
    uint32_t *old_data;
    if (handle < 0 || handle >= GFX2D_MAX_SPRITES)
        return;
    if (!g2d_sprite_used[handle])
        return;
    old_data = g2d_sprite_data[handle];
    __atomic_store_n(&g2d_sprite_used[handle], 0, __ATOMIC_SEQ_CST);
    g2d_sprite_data[handle] = NULL;
    g2d_sprite_w[handle] = 0;
    g2d_sprite_h[handle] = 0;
    if (old_data)
        kfree(old_data);
}

void gfx2d_sprite_draw(int handle, int x, int y) {
    int row, col;
    if (handle < 0 || handle >= GFX2D_MAX_SPRITES)
        return;
    if (!g2d_sprite_used[handle])
        return;
    int w = g2d_sprite_w[handle], h = g2d_sprite_h[handle];
    uint32_t *data = g2d_sprite_data[handle];
    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++)
            g2d_put(x + col, y + row,
                    data[(uint32_t)row * (uint32_t)w + (uint32_t)col] & 0x00FFFFFFu);
}

void gfx2d_sprite_draw_alpha(int handle, int x, int y) {
    int row, col;
    if (handle < 0 || handle >= GFX2D_MAX_SPRITES)
        return;
    if (!g2d_sprite_used[handle])
        return;
    int w = g2d_sprite_w[handle], h = g2d_sprite_h[handle];
    uint32_t *data = g2d_sprite_data[handle];
    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++)
            g2d_put_alpha(x + col, y + row, data[(uint32_t)row * (uint32_t)w + (uint32_t)col]);
}

void gfx2d_sprite_draw_scaled(int handle, int x, int y, int dw, int dh) {
    int row, col;
    if (handle < 0 || handle >= GFX2D_MAX_SPRITES)
        return;
    if (!g2d_sprite_used[handle])
        return;
    int sw = g2d_sprite_w[handle], sh = g2d_sprite_h[handle];
    uint32_t *data = g2d_sprite_data[handle];
    for (row = 0; row < dh; row++) {
        int sy = (row * sh) / dh;
        for (col = 0; col < dw; col++) {
            int sx = (col * sw) / dw;
            g2d_put(x + col, y + row,
                    data[(uint32_t)sy * (uint32_t)sw + (uint32_t)sx] & 0x00FFFFFFu);
        }
    }
}

int gfx2d_sprite_width(int handle) {
    if (handle < 0 || handle >= GFX2D_MAX_SPRITES)
        return 0;
    return g2d_sprite_used[handle] ? g2d_sprite_w[handle] : 0;
}

int gfx2d_sprite_height(int handle) {
    if (handle < 0 || handle >= GFX2D_MAX_SPRITES)
        return 0;
    return g2d_sprite_used[handle] ? g2d_sprite_h[handle] : 0;
}

uint32_t gfx2d_sprite_get_pixel(int handle, int x, int y) {
    if (handle < 0 || handle >= GFX2D_MAX_SPRITES)
        return 0u;
    if (!g2d_sprite_used[handle])
        return 0u;
    int w = g2d_sprite_w[handle];
    int h = g2d_sprite_h[handle];
    if (x < 0 || x >= w || y < 0 || y >= h)
        return 0u;
    return g2d_sprite_data[handle][(uint32_t)y * (uint32_t)w + (uint32_t)x];
}

/* TTF-active size for the current logical font slot; 0 if bitmap path. */
static int g2d_ttf_size_for(int font) {
    int face = fontsys_get_os_default_face();
    if (face < 0)
        return 0;
    int sz = fontsys_get_os_default_size();
    if (font == GFX2D_FONT_LARGE)
        sz *= 2;
    else if (font == GFX2D_FONT_SMALL)
        sz = (sz * 3) / 4;
    if (sz < 6)
        sz = 6;
    return sz;
}

/* Blit an alpha bitmap with the active foreground color. */
static void g2d_blit_alpha(const uint8_t *a, int w, int h, int dx, int dy, uint32_t color) {
    if (!a || w <= 0 || h <= 0)
        return;
    uint32_t rgb = color & 0x00FFFFFFu;
    for (int yy = 0; yy < h; yy++) {
        for (int xx = 0; xx < w; xx++) {
            uint8_t cov = a[yy * w + xx];
            if (!cov)
                continue;
            gfx2d_pixel_alpha(dx + xx, dy + yy, ((uint32_t)cov << 24) | rgb);
        }
    }
}

/* TTF glyph blit that mimics bitmap behavior: caller passes the bbox
 * top-left (x, y); we offset by ascent so the baseline lands sensibly
 * inside that cell. Returns the pen advance, or 0 on miss/empty glyph.*/
static int g2d_draw_char_ttf(int x, int y, char c, uint32_t color, int face, int sz) {
    const uint8_t *a;
    int w, h, bx, by, adv;
    if (fontsys_glyph(face, (int)(uint8_t)c, sz, &a, &w, &h, &bx, &by, &adv) != 0) {
        return 0;
    }
    int asc = fontsys_ascent(face, sz);
    int dst_x = x + bx;
    int dst_y = y + asc - by;
    g2d_blit_alpha(a, w, h, dst_x, dst_y, color);
    return adv;
}

static void g2d_draw_char(int x, int y, char c, uint32_t color, int font) {
    int ttf_sz = g2d_ttf_size_for(font);
    if (ttf_sz > 0) {
        g2d_draw_char_ttf(x, y, c, color, fontsys_get_os_default_face(), ttf_sz);
        return;
    }
    uint8_t idx = (uint8_t)c;
    int row, col;
    if (idx >= 128u)
        idx = 0u;
    if (font == GFX2D_FONT_SMALL) {
        /* 6x8: draw only left 6 columns */
        const uint8_t *glyph = font_8x8[idx];
        for (row = 0; row < 8; row++) {
            uint8_t bits = glyph[row];
            for (col = 0; col < 6; col++) {
                if (bits & (uint8_t)(0x80u >> (unsigned)col))
                    g2d_put(x + col, y + row, color);
            }
        }
    } else if (font == GFX2D_FONT_LARGE) {
        /* 16x16: 2x scaled */
        const uint8_t *glyph = font_8x8[idx];
        for (row = 0; row < 8; row++) {
            uint8_t bits = glyph[row];
            for (col = 0; col < 8; col++) {
                if (bits & (uint8_t)(0x80u >> (unsigned)col)) {
                    g2d_put(x + col * 2, y + row * 2, color);
                    g2d_put(x + col * 2 + 1, y + row * 2, color);
                    g2d_put(x + col * 2, y + row * 2 + 1, color);
                    g2d_put(x + col * 2 + 1, y + row * 2 + 1, color);
                }
            }
        }
    } else {
        /* Normal 8x8 */
        const uint8_t *glyph = font_8x8[idx];
        for (row = 0; row < 8; row++) {
            uint8_t bits = glyph[row];
            for (col = 0; col < 8; col++) {
                if (bits & (uint8_t)(0x80u >> (unsigned)col))
                    g2d_put(x + col, y + row, color);
            }
        }
    }
}

void gfx2d_text(int x, int y, const char *str, uint32_t color, int font) {
    int ttf_sz = g2d_ttf_size_for(font);
    if (ttf_sz > 0) {
        int face = fontsys_get_os_default_face();
        int cx = x;
        int asc = fontsys_ascent(face, ttf_sz);
        while (*str) {
            const uint8_t *a;
            int w, h, bx, by, adv;
            if (fontsys_glyph(face, (int)(uint8_t)*str, ttf_sz, &a, &w, &h, &bx, &by, &adv) == 0) {
                g2d_blit_alpha(a, w, h, cx + bx, y + asc - by, color);
                cx += adv;
            }
            str++;
        }
        return;
    }
    int cw = (font == GFX2D_FONT_SMALL) ? 6 : (font == GFX2D_FONT_LARGE) ? 16 : 8;
    int cx = x;
    while (*str) {
        g2d_draw_char(cx, y, *str, color, font);
        cx += cw;
        str++;
    }
}

void gfx2d_text_shadow(int x, int y, const char *str, uint32_t color, uint32_t shadow_color,
                       int font) {
    gfx2d_text(x + 1, y + 1, str, shadow_color, font);
    gfx2d_text(x, y, str, color, font);
}

void gfx2d_text_outline(int x, int y, const char *str, uint32_t color, uint32_t outline_color,
                        int font) {
    gfx2d_text(x - 1, y, str, outline_color, font);
    gfx2d_text(x + 1, y, str, outline_color, font);
    gfx2d_text(x, y - 1, str, outline_color, font);
    gfx2d_text(x, y + 1, str, outline_color, font);
    gfx2d_text(x, y, str, color, font);
}

void gfx2d_text_wrap(int x, int y, int w, const char *str, uint32_t color, int font) {
    if (!str || w <= 0)
        return;

    int char_w = (font == GFX2D_FONT_SMALL) ? 6 : (font == GFX2D_FONT_LARGE) ? 16 : 8;
    int line_h = gfx2d_text_height(font) + 2;
    int max_chars = w / char_w;
    if (max_chars < 1)
        max_chars = 1;

    int cy = y;
    const char *p = str;
    while (*p) {
        if (*p == '\n') {
            p++;
            cy += line_h;
            continue;
        }

        char line[256];
        int len = 0;
        int last_space = -1;
        const char *scan = p;

        while (*scan && *scan != '\n' && len < max_chars && len < 255) {
            line[len] = *scan;
            if (*scan == ' ' || *scan == '\t')
                last_space = len;
            len++;
            scan++;
        }

        if (*scan && *scan != '\n' && len >= max_chars && last_space > 0) {
            len = last_space;
            scan = p + last_space;
            while (*scan == ' ' || *scan == '\t')
                scan++;
        }

        line[len] = '\0';
        gfx2d_text(x, cy, line, color, font);
        cy += line_h;
        p = scan;
    }
}

int gfx2d_text_width(const char *str, int font) {
    int ttf_sz = g2d_ttf_size_for(font);
    if (ttf_sz > 0 && str) {
        int face = fontsys_get_os_default_face();
        int total = 0;
        while (*str) {
            total += fontsys_advance(face, (int)(uint8_t)*str, ttf_sz);
            str++;
        }
        return total;
    }
    int cw = (font == GFX2D_FONT_SMALL) ? 6 : (font == GFX2D_FONT_LARGE) ? 16 : 8;
    int n = 0;
    while (*str) {
        n++;
        str++;
    }
    return n * cw;
}

int gfx2d_text_height(int font) {
    int ttf_sz = g2d_ttf_size_for(font);
    if (ttf_sz > 0) {
        int face = fontsys_get_os_default_face();
        return fontsys_line_height(face, ttf_sz);
    }
    return (font == GFX2D_FONT_LARGE) ? 16 : 8;
}

/* Per-glyph proportional advance, lazily cached. Computed from the
 * rightmost set pixel column of the 8x8 bitmap + 1 (inter-char spacing).
 * Empty glyphs (space) get a fixed 4-px advance. Clamped to keep the
 * page from running too tight or too loose.*/
static uint8_t g2d_glyph_adv_cache[128];
static uint8_t g2d_glyph_adv_cached[128];

static int g2d_glyph_advance_8x8(uint8_t idx) {
    if (g2d_glyph_adv_cached[idx])
        return (int)g2d_glyph_adv_cache[idx];
    const uint8_t *glyph = font_8x8[idx];
    int max_col = -1;
    int row;
    for (row = 0; row < 8; row++) {
        uint8_t bits = glyph[row];
        if (!bits)
            continue;
        int col;
        for (col = 7; col >= 0; col--) {
            if (bits & (uint8_t)(0x80u >> (unsigned)col)) {
                if (col > max_col)
                    max_col = col;
                break;
            }
        }
    }
    int adv;
    if (max_col < 0) {
        adv = 4; /* blank glyph (space) */
    } else {
        adv = max_col + 2; /* +1 col for inter-char gap */
        if (adv < 4)
            adv = 4;
        if (adv > 8)
            adv = 8;
    }
    g2d_glyph_adv_cache[idx] = (uint8_t)adv;
    g2d_glyph_adv_cached[idx] = 1u;
    return adv;
}

int gfx2d_glyph_advance(char c, int font) {
    int ttf_sz = g2d_ttf_size_for(font);
    if (ttf_sz > 0) {
        int face = fontsys_get_os_default_face();
        return fontsys_advance(face, (int)(uint8_t)c, ttf_sz);
    }
    uint8_t idx = (uint8_t)c;
    if (idx >= 128u)
        idx = 0u;
    int base = g2d_glyph_advance_8x8(idx);
    if (font == GFX2D_FONT_LARGE)
        return base * 2;
    if (font == GFX2D_FONT_SMALL) {
        /* SMALL clips to the left 6 columns; pixels beyond are dropped. */
        if (base > 6)
            base = 6;
        if (base < 3)
            base = 3;
        return base;
    }
    return base;
}

int gfx2d_text_width_n(const char *str, int len, int font) {
    if (!str || len <= 0)
        return 0;
    int total = 0;
    int i;
    for (i = 0; i < len; i++) {
        total += gfx2d_glyph_advance(str[i], font);
    }
    return total;
}

void gfx2d_text_n(int x, int y, const char *str, int len, uint32_t color, int font) {
    if (!str || len <= 0)
        return;
    int cx = x;
    int i;
    for (i = 0; i < len; i++) {
        g2d_draw_char(cx, y, str[i], color, font);
        cx += gfx2d_glyph_advance(str[i], font);
    }
}

void gfx2d_vignette(int strength) {
    int x, y;
    for (y = 0; y < G2D_H; y++) {
        for (x = 0; x < G2D_W; x++) {
            int dx = x - G2D_W / 2, dy = y - G2D_H / 2;
            int dist2 = dx * dx + dy * dy;
            int max2 = (G2D_W / 2) * (G2D_W / 2) + (G2D_H / 2) * (G2D_H / 2);
            int dark = (dist2 * strength * 255) / (max2 * 100);
            if (dark > 255)
                dark = 255;
            if (dark > 0) {
                uint32_t d = (uint32_t)dark;
                uint32_t argb = (d << 24); /* black with alpha */
                g2d_put_alpha(x, y, argb);
            }
        }
    }
}

void gfx2d_pixelate(int x, int y, int w, int h, int block_size) {
    int bx, by;
    if (block_size < 2)
        return;
    for (by = y; by < y + h; by += block_size) {
        for (bx = x; bx < x + w; bx += block_size) {
            uint32_t c = g2d_get(bx, by);
            int r, c2;
            for (r = 0; r < block_size && by + r < y + h; r++)
                for (c2 = 0; c2 < block_size && bx + c2 < x + w; c2++)
                    g2d_put(bx + c2, by + r, c);
        }
    }
}

void gfx2d_invert(int x, int y, int w, int h) {
    int row, col;
    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++) {
            uint32_t c = g2d_get(x + col, y + row);
            g2d_put(x + col, y + row, (~c) & 0x00FFFFFFu);
        }
}

void gfx2d_tint(int x, int y, int w, int h, uint32_t color, int alpha) {
    uint32_t argb = ((uint32_t)(alpha & 0xFF) << 24) | (color & 0x00FFFFFFu);
    gfx2d_rect_fill_alpha(x, y, w, h, argb);
}

void gfx2d_bevel(int x, int y, int w, int h, int raised) {
    uint32_t light = raised ? 0x00FFFFFFu : 0x00404040u;
    uint32_t dark = raised ? 0x00404040u : 0x00FFFFFFu;
    /* Top and left edges: highlight */
    gfx2d_hline(x, y, w, light);
    gfx2d_vline(x, y, h, light);
    /* Bottom and right edges: shadow */
    gfx2d_hline(x, y + h - 1, w, dark);
    gfx2d_vline(x + w - 1, y, h, dark);
}

void gfx2d_panel(int x, int y, int w, int h) {
    /* Sunken panel: dark outside, light inside */
    gfx2d_hline(x, y, w, 0x00909090u);
    gfx2d_vline(x, y, h, 0x00909090u);
    gfx2d_hline(x, y + h - 1, w, 0x00F0F0F0u);
    gfx2d_vline(x + w - 1, y, h, 0x00F0F0F0u);
    gfx2d_hline(x + 1, y + 1, w - 2, 0x00606060u);
    gfx2d_vline(x + 1, y + 1, h - 2, 0x00606060u);
}

void gfx2d_titlebar(int x, int y, int w, int h, uint32_t c1, uint32_t c2) {
    gfx2d_gradient_h(x, y, w, h, c1, c2);
}

void gfx2d_copper_bars(int y, int count, int spacing, int *colors) {
    int i, row;
    for (i = 0; i < count; i++) {
        uint32_t c = (uint32_t)colors[i];
        int bar_y = y + i * spacing;
        for (row = 0; row < spacing / 2; row++) {
            /* fade in/out */
            int t = (row < spacing / 4) ? row : (spacing / 2 - row);
            int alpha = (t * 255) / (spacing / 4);
            if (alpha > 255)
                alpha = 255;
            uint32_t rc = g2d_blend(c, 0u, (uint32_t)alpha);
            gfx2d_hline(0, bar_y + row, G2D_W, rc);
        }
    }
}

void gfx2d_plasma(int x, int y, int w, int h, int tick) {
    /* Ultra-optimized plasma: render at 1/4 resolution, scale up 4x */
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int fb_w = g2d_active_w;

    /* Pre-compute color lookup table (256 colors) once */
    static uint32_t color_lut[256];
    static int lut_init = 0;
    if (!lut_init) {
        for (int i = 0; i < 256; i++) {
            int32_t r = g2d_isin((int32_t)(((uint32_t)i + 85u) & 255u)) + 127;
            int32_t g = g2d_isin((int32_t)(((uint32_t)i + 170u) & 255u)) + 127;
            int32_t b = g2d_isin((int32_t)((uint32_t)i & 255u)) + 127;
            if (r > 255)
                r = 255;
            if (r < 0)
                r = 0;
            if (g > 255)
                g = 255;
            if (g < 0)
                g = 0;
            if (b > 255)
                b = 255;
            if (b < 0)
                b = 0;
            color_lut[i] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
        lut_init = 1;
    }

    /* Render at 1/4 resolution and scale up 4x */
    int scale = 4;
    int sw = w / scale, sh = h / scale;

    for (int srow = 0; srow < sh; srow++) {
        int32_t v2 = g2d_isin((srow * 8 + tick / 2) & 255);

        for (int scol = 0; scol < sw; scol++) {
            int32_t v1 = g2d_isin((scol * 8 + tick) & 255);
            int32_t v3 = g2d_isin(((scol + srow + tick) * 8) & 255);
            int32_t v = v1 + v2 + v3;
            v = (v + 381) * 255 / 762;
            uint32_t color = color_lut[v];

            /* Write 4x4 block */
            for (int dy = 0; dy < scale; dy++) {
                uint32_t *dst = fb + (uint32_t)(y + srow * scale + dy) * (uint32_t)fb_w +
                                (uint32_t)(x + scol * scale);
                for (int dx = 0; dx < scale; dx++) {
                    dst[dx] = color;
                }
            }
        }
    }
}

void gfx2d_checkerboard(int x, int y, int w, int h, int size, uint32_t c1, uint32_t c2) {
    int row, col;
    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            int bx = col / size, by = row / size;
            g2d_put(x + col, y + row, ((bx + by) & 1) ? c2 : c1);
        }
    }
}

/* NEW: Blend Modes */

void gfx2d_blend_mode(int mode) {
    g2d_blend_mode_val = mode;
}

/* NEW: Offscreen Surfaces */

int gfx2d_surface_alloc(int w, int h) {
    int i;
    for (i = 0; i < GFX2D_MAX_SURFACES; i++) {
        if (!g2d_surf_used[i]) {
            g2d_surf_data[i] = (uint32_t *)kmalloc((uint32_t)(w * h) * 4);
            if (!g2d_surf_data[i])
                return -1;
            g2d_surf_w[i] = w;
            g2d_surf_h[i] = h;
            g2d_surf_used[i] = 1;
            /* Zero the surface */
            int n = w * h;
            for (int j = 0; j < n; j++)
                g2d_surf_data[i][j] = 0;
            return i;
        }
    }
    return -1;
}

void gfx2d_surface_free(int handle) {
    uint32_t *old_data;
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES)
        return;
    if (!g2d_surf_used[handle])
        return;
    old_data = g2d_surf_data[handle];
    if (g2d_active_fb == old_data)
        gfx2d_surface_unset_active();
    __atomic_store_n(&g2d_surf_used[handle], 0, __ATOMIC_SEQ_CST);
    g2d_surf_data[handle] = NULL;
    g2d_surf_w[handle] = 0;
    g2d_surf_h[handle] = 0;
    if (old_data)
        kfree(old_data);
}

void gfx2d_surface_fill(int handle, uint32_t color) {
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES || !g2d_surf_used[handle])
        return;
    int n = g2d_surf_w[handle] * g2d_surf_h[handle];
    g2d_fill32(g2d_surf_data[handle], n, color);
}

void gfx2d_surface_set_active(int handle) {
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES || !g2d_surf_used[handle])
        return;
    g2d_active_fb = g2d_surf_data[handle];
    g2d_active_w = g2d_surf_w[handle];
    g2d_active_h = g2d_surf_h[handle];
}

void gfx2d_surface_unset_active(void) {
    g2d_active_fb = NULL;
    g2d_active_w = G2D_W;
    g2d_active_h = G2D_H;
}

/* Copy current main framebuffer into an existing surface (fast memcpy). */
void gfx2d_capture_screen_to_surface(int handle) {
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES || !g2d_surf_used[handle])
        return;
    int sw = g2d_surf_w[handle];
    int sh = g2d_surf_h[handle];
    if (sw != G2D_W || sh != G2D_H)
        return; /* only full-screen captures supported */
    memcpy(g2d_surf_data[handle], g2d_fb, (size_t)G2D_W * (size_t)G2D_H * 4u);
}

uint32_t *gfx2d_surface_data(int handle, int *w, int *h) {
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES || !g2d_surf_used[handle])
        return NULL;
    if (w)
        *w = g2d_surf_w[handle];
    if (h)
        *h = g2d_surf_h[handle];
    return g2d_surf_data[handle];
}

void gfx2d_surface_blit(int handle, int x, int y) {
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES || !g2d_surf_used[handle])
        return;
    int sw = g2d_surf_w[handle], sh = g2d_surf_h[handle];
    uint32_t *src = g2d_surf_data[handle];

    {
        uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
        int fb_w = g2d_active_w;
        int fb_h = g2d_active_h;

        if (g2d_blend_mode_val == GFX2D_BLEND_NORMAL && !g2d_clip_active && x >= 0 && y >= 0 &&
            x + sw <= fb_w && y + sh <= fb_h) {
            for (int sy = 0; sy < sh; sy++) {
                memcpy(fb + (uint32_t)(y + sy) * (uint32_t)fb_w + (uint32_t)x,
                       src + (uint32_t)sy * (uint32_t)sw, (uint32_t)sw * 4u);
            }
            return;
        }
    }

    for (int sy = 0; sy < sh; sy++) {
        for (int sx = 0; sx < sw; sx++) {
            g2d_put(x + sx, y + sy, src[(uint32_t)sy * (uint32_t)sw + (uint32_t)sx]);
        }
    }
}

void gfx2d_surface_blit_alpha(int handle, int x, int y, int alpha) {
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES || !g2d_surf_used[handle])
        return;
    if (alpha <= 0)
        return;
    if (alpha > 255)
        alpha = 255;
    int sw = g2d_surf_w[handle], sh = g2d_surf_h[handle];
    uint32_t *src = g2d_surf_data[handle];
    uint32_t *fb = g2d_active_fb ? g2d_active_fb : g2d_fb;
    int fb_w = g2d_active_w;
    int fb_h = g2d_active_h;

    if (alpha >= 255 && g2d_blend_mode_val == GFX2D_BLEND_NORMAL && !g2d_clip_active && x >= 0 &&
        y >= 0 && x + sw <= fb_w && y + sh <= fb_h) {
        for (int sy = 0; sy < sh; sy++) {
            simd_memcpy(fb + (uint32_t)(y + sy) * (uint32_t)fb_w + (uint32_t)x,
                        src + (uint32_t)sy * (uint32_t)sw, (uint32_t)sw * 4u);
        }
        return;
    }

    if (g2d_blend_mode_val == GFX2D_BLEND_NORMAL && !g2d_clip_active && x >= 0 && y >= 0 &&
        x + sw <= fb_w && y + sh <= fb_h) {
        for (int sy = 0; sy < sh; sy++) {
            uint32_t *dst_row = fb + (uint32_t)(y + sy) * (uint32_t)fb_w + (uint32_t)x;
            const uint32_t *src_row = src + (uint32_t)sy * (uint32_t)sw;
            simd_blend_row(dst_row, src_row, (uint32_t)sw, (uint8_t)alpha);
        }
        return;
    }

    uint32_t a = (uint32_t)alpha;
    for (int sy = 0; sy < sh; sy++) {
        for (int sx = 0; sx < sw; sx++) {
            int dx = x + sx, dy = y + sy;
            if (dx < 0 || dx >= fb_w || dy < 0 || dy >= fb_h)
                continue;
            uint32_t s = src[(uint32_t)sy * (uint32_t)sw + (uint32_t)sx];
            uint32_t d = fb[(uint32_t)dy * (uint32_t)fb_w + (uint32_t)dx];
            fb[(uint32_t)dy * (uint32_t)fb_w + (uint32_t)dx] = g2d_blend(s, d, a);
        }
    }
}

void gfx2d_surface_blit_scaled(int handle, int x, int y, int w, int h) {
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES || !g2d_surf_used[handle])
        return;
    if (w <= 0 || h <= 0)
        return;

    int sw = g2d_surf_w[handle], sh = g2d_surf_h[handle];
    if (sw <= 0 || sh <= 0)
        return;

    if (w == sw && h == sh) {
        gfx2d_surface_blit(handle, x, y);
        return;
    }

    uint32_t *src = g2d_surf_data[handle];
    for (int dy = 0; dy < h; dy++) {
        int sy = (dy * sh) / h;
        for (int dx = 0; dx < w; dx++) {
            int sx = (dx * sw) / w;
            g2d_put(x + dx, y + dy, src[(uint32_t)sy * (uint32_t)sw + (uint32_t)sx]);
        }
    }
}

/* NEW: Tweening / Easing Functions */

int gfx2d_tween_linear(int t, int start, int end, int dur) {
    if (dur <= 0)
        return end;
    if (t <= 0)
        return start;
    if (t >= dur)
        return end;
    return start + (end - start) * t / dur;
}

/* Smoothstep: 3t²-2t³ approximation using integer math */
int gfx2d_tween_ease_in_out(int t, int start, int end, int dur) {
    if (dur <= 0)
        return end;
    if (t <= 0)
        return start;
    if (t >= dur)
        return end;
    /* t normalized to 0..1024 */
    int tn = t * 1024 / dur;
    /* smoothstep: 3*tn^2 - 2*tn^3 in 1024-space */
    int s = (3 * tn * tn / 1024) - (2 * tn * tn / 1024 * tn / 1024);
    return start + (end - start) * s / 1024;
}

/* Bounce out */
int gfx2d_tween_bounce(int t, int start, int end, int dur) {
    if (dur <= 0)
        return end;
    if (t <= 0)
        return start;
    if (t >= dur)
        return end;
    int range = end - start;
    /* Normalize t to 0..1024 */
    int tn = t * 1024 / dur;
    int b;
    if (tn < 364) {
        b = (7564 * tn * tn) >> 20;
    } else if (tn < 728) {
        int n = tn - 546;
        b = (7564 * n * n) >> 20;
        b += 768;
    } else if (tn < 910) {
        int n = tn - 819;
        b = (7564 * n * n) >> 20;
        b += 960;
    } else {
        int n = tn - 966;
        b = (7564 * n * n) >> 20;
        b += 992;
    }
    if (b > 1024)
        b = 1024;
    return start + range * b / 1024;
}

/* Elastic out approximation using integer sine */
int gfx2d_tween_elastic(int t, int start, int end, int dur) {
    if (dur <= 0)
        return end;
    if (t <= 0)
        return start;
    if (t >= dur)
        return end;
    int range = end - start;
    int tn = t * 256 / dur; /* 0..256 */
    /* amplitude decay: (256-tn)/256 */
    /* frequency: ~3 oscillations = 3*256 steps */
    int wave = g2d_isin((tn * 3) & 255); /* -127..127 */
    int decay = (256 - tn);
    int elastic = range - (range * wave * decay) / (127 * 256);
    return start + elastic;
}

/* NEW: Particle System */

int gfx2d_particles_create(void) {
    for (int i = 0; i < GFX2D_MAX_PARTICLE_SYSTEMS; i++) {
        if (!g2d_psys_used[i]) {
            /* Zero all particles */
            for (int j = 0; j < GFX2D_MAX_PARTICLES_PER_SYS; j++) {
                g2d_psys[i].particles[j].life = 0;
            }
            g2d_psys_used[i] = 1;
            return i;
        }
    }
    return -1;
}

void gfx2d_particles_free(int handle) {
    if (handle < 0 || handle >= GFX2D_MAX_PARTICLE_SYSTEMS)
        return;
    g2d_psys_used[handle] = 0;
}

void gfx2d_particle_emit(int handle, int x, int y, int vx, int vy, uint32_t color, int life) {
    if (handle < 0 || handle >= GFX2D_MAX_PARTICLE_SYSTEMS)
        return;
    if (!g2d_psys_used[handle])
        return;
    g2d_psys_t *ps = &g2d_psys[handle];
    /* Find dead slot */
    for (int i = 0; i < GFX2D_MAX_PARTICLES_PER_SYS; i++) {
        if (ps->particles[i].life <= 0) {
            ps->particles[i].x = x << 8;
            ps->particles[i].y = y << 8;
            ps->particles[i].vx = vx;
            ps->particles[i].vy = vy;
            ps->particles[i].color = color;
            ps->particles[i].life = life;
            ps->particles[i].max_life = life;
            return;
        }
    }
}

void gfx2d_particles_update(int handle, int gravity) {
    if (handle < 0 || handle >= GFX2D_MAX_PARTICLE_SYSTEMS)
        return;
    if (!g2d_psys_used[handle])
        return;
    g2d_psys_t *ps = &g2d_psys[handle];
    for (int i = 0; i < GFX2D_MAX_PARTICLES_PER_SYS; i++) {
        g2d_particle_t *p = &ps->particles[i];
        if (p->life <= 0)
            continue;
        p->vy += gravity;
        p->x += p->vx;
        p->y += p->vy;
        p->life--;
    }
}

void gfx2d_particles_draw(int handle) {
    if (handle < 0 || handle >= GFX2D_MAX_PARTICLE_SYSTEMS)
        return;
    if (!g2d_psys_used[handle])
        return;
    g2d_psys_t *ps = &g2d_psys[handle];
    for (int i = 0; i < GFX2D_MAX_PARTICLES_PER_SYS; i++) {
        g2d_particle_t *p = &ps->particles[i];
        if (p->life <= 0)
            continue;
        int sx = p->x >> 8, sy = p->y >> 8;
        /* Fade alpha based on remaining life */
        uint32_t alpha = (uint32_t)p->life * 255u / (uint32_t)(p->max_life > 0 ? p->max_life : 1);
        uint32_t argb = (alpha << 24) | (p->color & 0xFFFFFF);
        g2d_put_alpha(sx, sy, argb);
        g2d_put_alpha(sx + 1, sy, argb); /* 2px wide for visibility */
        g2d_put_alpha(sx, sy + 1, argb);
    }
}

int gfx2d_particles_alive(int handle) {
    if (handle < 0 || handle >= GFX2D_MAX_PARTICLE_SYSTEMS)
        return 0;
    if (!g2d_psys_used[handle])
        return 0;
    g2d_psys_t *ps = &g2d_psys[handle];
    int count = 0;
    for (int i = 0; i < GFX2D_MAX_PARTICLES_PER_SYS; i++) {
        if (ps->particles[i].life > 0)
            count++;
    }
    return count;
}

/* NEW: Advanced Drawing Tools */

void gfx2d_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t color) {
    gfx2d_line(x0, y0, x1, y1, color);
    gfx2d_line(x1, y1, x2, y2, color);
    gfx2d_line(x2, y2, x0, y0, color);
}

void gfx2d_line_thick(int x0, int y0, int x1, int y1, int thickness, uint32_t color) {
    if (thickness <= 1) {
        gfx2d_line(x0, y0, x1, y1, color);
        return;
    }

    int dx = x1 - x0, dy = y1 - y0;
    int sx = (dx >= 0) ? 1 : -1;
    int sy = (dy >= 0) ? 1 : -1;
    if (dx < 0)
        dx = -dx;
    if (dy < 0)
        dy = -dy;
    int err = dx - dy;
    int half = thickness / 2;

    for (;;) {
        gfx2d_rect_fill(x0 - half, y0 - half, thickness, thickness, color);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = err * 2;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void gfx2d_circle_thick(int x, int y, int r, int thickness, uint32_t color) {
    if (r <= 0)
        return;
    if (thickness <= 1) {
        gfx2d_circle(x, y, r, color);
        return;
    }
    if (thickness >= r) {
        gfx2d_circle_fill(x, y, r, color);
        return;
    }

    int r_in = r - thickness + 1;
    if (r_in < 0)
        r_in = 0;

    for (int yy = -r; yy <= r; yy++) {
        int yy2 = yy * yy;
        int xo = 0;
        while ((xo + 1) * (xo + 1) + yy2 <= r * r)
            xo++;

        int xi = 0;
        if (r_in > 0) {
            while ((xi + 1) * (xi + 1) + yy2 <= r_in * r_in)
                xi++;
        }

        if (xo > 0) {
            gfx2d_hline(x - xo, y + yy, xo - xi + 1, color);
            gfx2d_hline(x + xi, y + yy, xo - xi + 1, color);
        }
    }
}

/* Quadratic Bezier: iterative parametric evaluation (no recursion) */
void gfx2d_bezier(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t color) {
    /* Use parametric form: B(t) = (1-t)^2*P0 + 2(1-t)t*P1 + t^2*P2 */
    /* Evaluate at fixed number of steps based on curve length */
    int dx = x2 - x0, dy = y2 - y0;
    int len = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
    int steps = len / 2; /* Approximate steps needed */
    if (steps < 10)
        steps = 10;
    if (steps > 200)
        steps = 200; /* Limit for performance */

    int prev_x = x0, prev_y = y0;
    for (int i = 1; i <= steps; i++) {
        /* t goes from 0 to 256 (fixed point, 256 = 1.0) */
        int t = (i * 256) / steps;
        int t2 = t * t / 256;
        int mt = 256 - t;
        int mt2 = mt * mt / 256;
        int mtt2 = 2 * mt * t / 256;

        int bx = (mt2 * x0 + mtt2 * x1 + t2 * x2) / 256;
        int by = (mt2 * y0 + mtt2 * y1 + t2 * y2) / 256;

        /* Draw line segment from previous point */
        gfx2d_line(prev_x, prev_y, bx, by, color);
        prev_x = bx;
        prev_y = by;
    }
}

/* Filled triangle - scanline rasterization */
void gfx2d_tri_fill(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t color) {
    /* Sort vertices by y */
    int tx, ty;
    if (y1 < y0) {
        tx = x0;
        ty = y0;
        x0 = x1;
        y0 = y1;
        x1 = tx;
        y1 = ty;
    }
    if (y2 < y0) {
        tx = x0;
        ty = y0;
        x0 = x2;
        y0 = y2;
        x2 = tx;
        y2 = ty;
    }
    if (y2 < y1) {
        tx = x1;
        ty = y1;
        x1 = x2;
        y1 = y2;
        x2 = tx;
        y2 = ty;
    }

    int total_h = y2 - y0;
    if (total_h == 0)
        return;

    for (int y = y0; y <= y2; y++) {
        int second_half = (y > y1 || y1 == y0);
        int seg_h = second_half ? (y2 - y1) : (y1 - y0);
        if (seg_h == 0)
            seg_h = 1;
        int alpha = (y - y0) * 256 / total_h;
        int beta = second_half ? ((y - y1) * 256 / seg_h) : ((y - y0) * 256 / seg_h);
        int ax = x0 + (x2 - x0) * alpha / 256;
        int bx = second_half ? (x1 + (x2 - x1) * beta / 256) : (x0 + (x1 - x0) * beta / 256);
        if (ax > bx) {
            int t = ax;
            ax = bx;
            bx = t;
        }
        gfx2d_hline(ax, y, bx - ax + 1, color);
    }
}

void gfx2d_tri_fill_gradient(int x0, int y0, uint32_t c0, int x1, int y1, uint32_t c1, int x2,
                             int y2, uint32_t c2) {
    int min_x = x0;
    int max_x = x0;
    int min_y = y0;
    int max_y = y0;
    if (x1 < min_x)
        min_x = x1;
    if (x2 < min_x)
        min_x = x2;
    if (x1 > max_x)
        max_x = x1;
    if (x2 > max_x)
        max_x = x2;
    if (y1 < min_y)
        min_y = y1;
    if (y2 < min_y)
        min_y = y2;
    if (y1 > max_y)
        max_y = y1;
    if (y2 > max_y)
        max_y = y2;

    int den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2);
    if (den == 0)
        return;
    int den_sign = den;
    if (den < 0)
        den = -den;

    uint32_t r0 = (c0 >> 16) & 0xFFu, g0 = (c0 >> 8) & 0xFFu, b0 = c0 & 0xFFu;
    uint32_t r1 = (c1 >> 16) & 0xFFu, g1 = (c1 >> 8) & 0xFFu, b1 = c1 & 0xFFu;
    uint32_t r2 = (c2 >> 16) & 0xFFu, g2 = (c2 >> 8) & 0xFFu, b2 = c2 & 0xFFu;

    for (int py = min_y; py <= max_y; py++) {
        for (int px = min_x; px <= max_x; px++) {
            int w0 = (y1 - y2) * (px - x2) + (x2 - x1) * (py - y2);
            int w1 = (y2 - y0) * (px - x2) + (x0 - x2) * (py - y2);
            int w2 = den_sign - w0 - w1;

            if (den_sign < 0) {
                w0 = -w0;
                w1 = -w1;
                w2 = -w2;
            }

            if (w0 >= 0 && w1 >= 0 && w2 >= 0) {
                uint32_t r =
                    (r0 * (uint32_t)w0 + r1 * (uint32_t)w1 + r2 * (uint32_t)w2) / (uint32_t)den;
                uint32_t g =
                    (g0 * (uint32_t)w0 + g1 * (uint32_t)w1 + g2 * (uint32_t)w2) / (uint32_t)den;
                uint32_t b =
                    (b0 * (uint32_t)w0 + b1 * (uint32_t)w1 + b2 * (uint32_t)w2) / (uint32_t)den;
                g2d_put(px, py, (r << 16) | (g << 8) | b);
            }
        }
    }
}

/* Wu's anti-aliased line */
void gfx2d_line_aa(int x0, int y0, int x1, int y1, uint32_t color) {
    int steep = (y1 - y0 < 0 ? -(y1 - y0) : (y1 - y0)) > (x1 - x0 < 0 ? -(x1 - x0) : (x1 - x0));
    if (steep) {
        int t;
        t = x0;
        x0 = y0;
        y0 = t;
        t = x1;
        x1 = y1;
        y1 = t;
    }
    if (x0 > x1) {
        int t;
        t = x0;
        x0 = x1;
        x1 = t;
        t = y0;
        y0 = y1;
        y1 = t;
    }

    int dx = x1 - x0, dy = y1 - y0;
    int gradient = (dx == 0) ? 256 : dy * 256 / dx;

    /* integer y intersection, scaled by 256 */
    int intery = y0 * 256 + gradient;

    for (int x = x0; x <= x1; x++) {
        int iy = intery >> 8;
        int frac = intery & 0xFF; /* fractional part */
        uint32_t a1 = (uint32_t)(255 - frac);
        uint32_t a2 = (uint32_t)frac;
        uint32_t argb1 = (a1 << 24) | (color & 0xFFFFFF);
        uint32_t argb2 = (a2 << 24) | (color & 0xFFFFFF);
        if (steep) {
            g2d_put_alpha(iy, x, argb1);
            g2d_put_alpha(iy + 1, x, argb2);
        } else {
            g2d_put_alpha(x, iy, argb1);
            g2d_put_alpha(x, iy + 1, argb2);
        }
        intery += gradient;
    }
}

/* Flood fill - optimized scanline algorithm (much faster than 4-way BFS) */
#define FLOOD_STACK_SIZE 4096

void gfx2d_flood_fill(int x, int y, uint32_t color) {
    uint32_t target = g2d_get(x, y);
    if (target == color)
        return;

    /* Check clipping bounds */
    int clip_x1 = g2d_clip_active ? g2d_clip_x : 0;
    int clip_y1 = g2d_clip_active ? g2d_clip_y : 0;
    int clip_x2 = g2d_clip_active ? (g2d_clip_x + g2d_clip_w - 1) : (G2D_W - 1);
    int clip_y2 = g2d_clip_active ? (g2d_clip_y + g2d_clip_h - 1) : (G2D_H - 1);

    if (x < clip_x1 || x > clip_x2 || y < clip_y1 || y > clip_y2)
        return;

    /* Stack stores (x, y) pairs as x*1024+y */
    static int flood_stack[FLOOD_STACK_SIZE];
    int sp = 0;
    flood_stack[sp++] = x * 1024 + y;

    while (sp > 0) {
        int v = flood_stack[--sp];
        int cx = v / 1024, cy = v % 1024;

        /* Skip if out of bounds or not target color */
        if (cy < clip_y1 || cy > clip_y2)
            continue;
        if (g2d_get(cx, cy) != target)
            continue;

        /* Scanline fill: extend left and right */
        int lx = cx;
        while (lx > clip_x1 && g2d_get(lx - 1, cy) == target)
            lx--;
        int rx = cx;
        while (rx < clip_x2 && g2d_get(rx + 1, cy) == target)
            rx++;

        /* Fill the entire scanline at once */
        for (int i = lx; i <= rx; i++)
            g2d_put(i, cy, color);

        /* Push spans above and below */
        int above = cy - 1;
        int below = cy + 1;

        if (above >= clip_y1 && sp < FLOOD_STACK_SIZE - 2) {
            int span_start = -1;
            for (int i = lx; i <= rx; i++) {
                if (g2d_get(i, above) == target) {
                    if (span_start < 0)
                        span_start = i;
                } else {
                    if (span_start >= 0) {
                        flood_stack[sp++] = span_start * 1024 + above;
                        span_start = -1;
                    }
                }
            }
            if (span_start >= 0)
                flood_stack[sp++] = span_start * 1024 + above;
        }

        if (below <= clip_y2 && sp < FLOOD_STACK_SIZE - 2) {
            int span_start = -1;
            for (int i = lx; i <= rx; i++) {
                if (g2d_get(i, below) == target) {
                    if (span_start < 0)
                        span_start = i;
                } else {
                    if (span_start >= 0) {
                        flood_stack[sp++] = span_start * 1024 + below;
                        span_start = -1;
                    }
                }
            }
            if (span_start >= 0)
                flood_stack[sp++] = span_start * 1024 + below;
        }
    }
}

/* Fullscreen mode owns the shared back buffer after desktop quiescence. */

static uint32_t g2d_handoff_save_and_cli(void) {
    uint32_t eflags;
    __asm__ volatile("" ::: "memory");
    __asm__ volatile("pushf; pop %0; cli" : "=r"(eflags));
    __asm__ volatile("" ::: "memory");
    return eflags;
}

static void g2d_handoff_restore_if(uint32_t eflags) {
    __asm__ volatile("" ::: "memory");
    if (eflags & (1u << 9))
        __asm__ volatile("sti");
    __asm__ volatile("" ::: "memory");
}

int gfx2d_desktop_render_begin(void) {
    uint32_t eflags = g2d_handoff_save_and_cli();
    int acquired = gfx2d_handoff_desktop_begin(&g2d_handoff, process_get_current_pid() + 1u);
    g2d_handoff_restore_if(eflags);
    return acquired;
}

int gfx2d_shared_writer_try_begin(void) {
    uint32_t eflags = g2d_handoff_save_and_cli();
    int acquired = gfx2d_handoff_writer_begin(&g2d_handoff, process_get_current_pid() + 1u);
    g2d_handoff_restore_if(eflags);
    return acquired;
}

int gfx2d_desktop_writer_owned_by_other(void) {
    return gfx2d_handoff_desktop_owned_by_other(&g2d_handoff, process_get_current_pid() + 1u);
}

void gfx2d_shared_writer_end(int lease) {
    if (lease == GFX2D_HANDOFF_WRITER_DESKTOP)
        gfx2d_desktop_render_end();
}

int gfx2d_shared_writer_begin(void) {
    int lease;
    do {
        lease = gfx2d_shared_writer_try_begin();
        if (lease == GFX2D_HANDOFF_WRITER_BUSY)
            process_yield();
    } while (lease == GFX2D_HANDOFF_WRITER_BUSY);
    return lease;
}

void gfx2d_desktop_render_end(void) {
    int released = gfx2d_handoff_desktop_end_owned(&g2d_handoff, process_get_current_pid() + 1u);
    if (released < 0)
        serial_printf("[gfx2d] ignored desktop render end from non-owner\n");
}

void gfx2d_fullscreen_enter(void) {
    int acquired;
    uint32_t eflags;
    uint32_t owner = process_get_current_pid() + 1u;
    do {
        eflags = g2d_handoff_save_and_cli();
        acquired = gfx2d_handoff_try_request_fullscreen(&g2d_handoff, owner);
        g2d_handoff_restore_if(eflags);
        if (!acquired)
            process_yield();
    } while (!acquired);
    while (!gfx2d_handoff_desktop_quiescent(&g2d_handoff))
        process_yield();
    do {
        eflags = g2d_handoff_save_and_cli();
        acquired = gfx2d_handoff_try_mark_fullscreen_entered(&g2d_handoff, owner);
        g2d_handoff_restore_if(eflags);
        if (!acquired)
            process_yield();
    } while (!acquired);
    g2d_last_flip_ms = 0;
    vga_set_vsync_wait(false);
    /* Refresh the framebuffer pointer in case it changed */
    g2d_fb = vga_get_framebuffer();
    serial_printf("[gfx2d] fullscreen mode entered (fb=%x)\n", (uint32_t)g2d_fb);
}

static int gfx2d_release_budget_take(gfx2d_release_budget_t *budget) {
    if (!budget || !budget->bounded)
        return 1;
    if (budget->remaining == 0u)
        return 0;
    budget->remaining--;
    return 1;
}

static void gfx2d_release_budget_pause(void) {
    __asm__ volatile("pause");
}

static int gfx2d_fullscreen_release_token(uint32_t owner, int warn_non_owner,
                                          gfx2d_release_budget_t *budget) {
    int finished;
    int released;
    uint32_t eflags;
    do {
        if (!gfx2d_release_budget_take(budget))
            return GFX2D_PROCESS_RELEASE_DEFERRED;
        eflags = g2d_handoff_save_and_cli();
        released = gfx2d_handoff_try_prepare_fullscreen_release(&g2d_handoff, owner);
        g2d_handoff_restore_if(eflags);
        if (released == GFX2D_HANDOFF_RELEASE_BUSY)
            gfx2d_release_budget_pause();
    } while (released == GFX2D_HANDOFF_RELEASE_BUSY);
    if (released == GFX2D_HANDOFF_RELEASE_NON_OWNER) {
        if (warn_non_owner)
            serial_printf("[gfx2d] ignored fullscreen exit from non-owner\n");
        return released;
    }
    if (released == GFX2D_HANDOFF_RELEASE_ENTERED_FINAL) {
        /* Restore process-global render state before the desktop gate opens. */
        gfx2d_surface_unset_active();
        gfx2d_clip_clear();
        gfx2d_blend_mode(GFX2D_BLEND_NORMAL);
        g2d_last_flip_ms = 0;
        vga_set_vsync_wait(true);
    }
    if (released == GFX2D_HANDOFF_RELEASE_ENTERED_FINAL ||
        released == GFX2D_HANDOFF_RELEASE_PENDING_FINAL) {
        do {
            if (!gfx2d_release_budget_take(budget))
                return GFX2D_PROCESS_RELEASE_DEFERRED;
            eflags = g2d_handoff_save_and_cli();
            finished = gfx2d_handoff_try_finish_fullscreen_release(&g2d_handoff, owner);
            g2d_handoff_restore_if(eflags);
            if (finished == GFX2D_HANDOFF_RELEASE_BUSY)
                gfx2d_release_budget_pause();
        } while (finished == GFX2D_HANDOFF_RELEASE_BUSY);
        if (finished != GFX2D_HANDOFF_RELEASE_ENTERED_FINAL) {
            serial_printf("[gfx2d] fullscreen release finalization failed\n");
            return GFX2D_HANDOFF_RELEASE_NON_OWNER;
        }
        if (released == GFX2D_HANDOFF_RELEASE_ENTERED_FINAL)
            serial_printf("[gfx2d] fullscreen mode exited\n");
    }
    return released;
}

static int gfx2d_fullscreen_release_token_all(uint32_t owner, gfx2d_release_budget_t *budget,
                                              uint32_t *released_depth) {
    uint32_t depth = 0u;
    int released;
    do {
        released = gfx2d_fullscreen_release_token(owner, 0, budget);
        if (released == GFX2D_PROCESS_RELEASE_DEFERRED)
            return 0;
        if (released > 0)
            depth++;
    } while (released == GFX2D_HANDOFF_RELEASE_NESTED);
    if (released_depth)
        *released_depth = depth;
    return 1;
}

void gfx2d_fullscreen_exit(void) {
    gfx2d_release_budget_t budget = {0u, 0};
    (void)gfx2d_fullscreen_release_token(process_get_current_pid() + 1u, 1, &budget);
}

uint32_t gfx2d_fullscreen_release_all(void) {
    gfx2d_release_budget_t budget = {0u, 0};
    uint32_t released_depth = 0u;
    (void)gfx2d_fullscreen_release_token_all(process_get_current_pid() + 1u, &budget,
                                             &released_depth);
    return released_depth;
}

static int gfx2d_release_process_ownership_with_budget(uint32_t pid,
                                                       gfx2d_release_budget_t *budget) {
    int owns_desktop;
    int released;
    uint32_t eflags;
    uint32_t owner;
    if (pid == 0u || pid == 0xFFFFFFFFu)
        return 1;
    owner = pid + 1u;
    if (!gfx2d_fullscreen_release_token_all(owner, budget, NULL))
        return 0;
    do {
        if (!gfx2d_release_budget_take(budget))
            return 0;
        eflags = g2d_handoff_save_and_cli();
        owns_desktop = gfx2d_handoff_owner_has_desktop(&g2d_handoff, owner);
        g2d_handoff_restore_if(eflags);
        if (owns_desktop < 0)
            gfx2d_release_budget_pause();
    } while (owns_desktop < 0);
    if (owns_desktop) {
        /* Restore shared render state while the dead/current owner still gates it. */
        gfx2d_surface_unset_active();
        gfx2d_clip_clear();
        gfx2d_blend_mode(GFX2D_BLEND_NORMAL);
    }
    do {
        if (!gfx2d_release_budget_take(budget))
            return 0;
        eflags = g2d_handoff_save_and_cli();
        released = gfx2d_handoff_desktop_end(&g2d_handoff, owner);
        g2d_handoff_restore_if(eflags);
        if (released == 0)
            gfx2d_release_budget_pause();
    } while (released == 0 || released == 1);
    return 1;
}

void gfx2d_release_process_ownership(uint32_t pid) {
    gfx2d_release_budget_t budget = {0u, 0};
    (void)gfx2d_release_process_ownership_with_budget(pid, &budget);
}

int gfx2d_try_release_process_ownership(uint32_t pid) {
    gfx2d_release_budget_t budget = {
        GFX2D_PROCESS_RELEASE_RETRIES,
        1,
    };
    return gfx2d_release_process_ownership_with_budget(pid, &budget);
}

int gfx2d_try_process_owns_render_state(uint32_t pid) {
    if (pid == 0u || pid == 0xFFFFFFFFu)
        return 0;
    uint32_t eflags = g2d_handoff_save_and_cli();
    int owns_state = gfx2d_handoff_owner_has_state(&g2d_handoff, pid + 1u);
    g2d_handoff_restore_if(eflags);
    return owns_state;
}

int gfx2d_process_owns_render_state(uint32_t pid) {
    int owns_state;
    do {
        owns_state = gfx2d_try_process_owns_render_state(pid);
        if (owns_state < 0)
            __asm__ volatile("pause");
    } while (owns_state < 0);
    return owns_state;
}

int gfx2d_fullscreen_active(void) {
    return gfx2d_handoff_fullscreen_active(&g2d_handoff);
}

int gfx2d_should_quit(void) {
    return shell_jit_program_was_killed();
}

void gfx2d_minimize(const char *app_name) {
    /* Release every nested lease so the desktop can render. */
    uint32_t suspended_depth = gfx2d_fullscreen_release_all();
    if (suspended_depth == 0u)
        return;
    /* Suspend JIT input routing so keys go to the shell/desktop */
    shell_jit_program_suspend();
    /* Run the desktop with a taskbar button for this app */
    desktop_run_minimized_loop(app_name);
    /* Resume JIT input routing for the app */
    shell_jit_program_resume();
    /* Restore the caller's original nesting depth. */
    while (suspended_depth != 0u) {
        suspended_depth--;
        gfx2d_fullscreen_enter();
    }
}

/* App Toolbar (title bar with close/minimize for fullscreen apps) */

int gfx2d_app_toolbar(const char *title, int mx, int my, int clicked) {
    int w = g2d_active_w;
    int h = GFX2D_TOOLBAR_H;
    int btn_sz = h - 4;
    if (btn_sz < 8)
        btn_sz = 8;
    int btn_y = (h - btn_sz) / 2;
    int btn_gap = 2;

    /* Title bar gradient background (Win95-style blue) */
    gfx2d_gradient_h(0, 0, w, h, 0x000080u, 0x1084D0u);

    /* Title text (white, with shadow) */
    gfx2d_text(6, (h - 8) / 2, title, 0xFFFFFFu, GFX2D_FONT_NORMAL);

    /* Close button [X] - right side */
    int close_x = w - 2 - btn_sz;
    gfx2d_rect_fill(close_x, btn_y, btn_sz, btn_sz, 0xC0C0C0u);
    gfx2d_bevel(close_x, btn_y, btn_sz, btn_sz, 1);
    gfx2d_text(close_x + (btn_sz - 8) / 2, btn_y + (btn_sz - 8) / 2, "X", 0x000000u,
               GFX2D_FONT_NORMAL);

    /* Minimize button [_] - left of close */
    int min_x = close_x - btn_gap - btn_sz;
    gfx2d_rect_fill(min_x, btn_y, btn_sz, btn_sz, 0xC0C0C0u);
    gfx2d_bevel(min_x, btn_y, btn_sz, btn_sz, 1);
    gfx2d_text(min_x + (btn_sz - 8) / 2, btn_y + (btn_sz - 8) / 2 + 1, "_", 0x000000u,
               GFX2D_FONT_NORMAL);

    /* Bottom border line */
    gfx2d_hline(0, h - 1, w, 0x808080u);

    /* Hit-test buttons on click */
    if (clicked && my >= btn_y && my < btn_y + btn_sz) {
        if (mx >= close_x && mx < close_x + btn_sz) {
            return GFX2D_TOOLBAR_CLOSE;
        }
        if (mx >= min_x && mx < min_x + btn_sz) {
            return GFX2D_TOOLBAR_MINIMIZE;
        }
    }
    return GFX2D_TOOLBAR_NONE;
}

/* Windowed App Frame Helper (for fullscreen apps) */

static int g2d_win_x = 80;
static int g2d_win_y = 60;
static int g2d_win_w = 480;
static int g2d_win_h = 320;
static int g2d_win_dragging = 0;
static int g2d_win_drag_off_x = 0;
static int g2d_win_drag_off_y = 0;

static int g2d_clamp_i(int v, int lo, int hi) {
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

void gfx2d_window_reset(int x, int y, int w, int h) {
    int sw = g2d_active_w;
    int sh = g2d_active_h;

    if (w < 120)
        w = 120;
    if (h < 80)
        h = 80;
    if (w > sw)
        w = sw;
    if (h > sh)
        h = sh;

    g2d_win_w = w;
    g2d_win_h = h;
    g2d_win_x = g2d_clamp_i(x, 0, sw - g2d_win_w);
    g2d_win_y = g2d_clamp_i(y, 0, sh - g2d_win_h);
    g2d_win_dragging = 0;
    g2d_win_drag_off_x = 0;
    g2d_win_drag_off_y = 0;
}

int gfx2d_window_frame(const char *title, int mx, int my, int clicked, int mouse_down) {
    int title_h = GFX2D_TOOLBAR_H;
    int btn_sz = 14;
    int btn_pad = 3;
    int action = GFX2D_WINDOW_NONE;

    int close_x = g2d_win_x + g2d_win_w - btn_pad - btn_sz;
    int min_x = close_x - 2 - btn_sz;
    int btn_y = g2d_win_y + btn_pad;

    if (clicked) {
        if (my >= btn_y && my < btn_y + btn_sz) {
            if (mx >= close_x && mx < close_x + btn_sz) {
                action = GFX2D_WINDOW_CLOSE;
            } else if (mx >= min_x && mx < min_x + btn_sz) {
                action = GFX2D_WINDOW_MINIMIZE;
            }
        }

        if (action == GFX2D_WINDOW_NONE && mx >= g2d_win_x && mx < g2d_win_x + g2d_win_w &&
            my >= g2d_win_y && my < g2d_win_y + title_h) {
            g2d_win_dragging = 1;
            g2d_win_drag_off_x = mx - g2d_win_x;
            g2d_win_drag_off_y = my - g2d_win_y;
        }
    }

    if (!mouse_down) {
        g2d_win_dragging = 0;
    }

    if (g2d_win_dragging) {
        int sw = g2d_active_w;
        int sh = g2d_active_h;
        int nx = mx - g2d_win_drag_off_x;
        int ny = my - g2d_win_drag_off_y;
        g2d_win_x = g2d_clamp_i(nx, 0, sw - g2d_win_w);
        g2d_win_y = g2d_clamp_i(ny, 0, sh - g2d_win_h);
    }

    gfx2d_shadow(g2d_win_x + 3, g2d_win_y + 3, g2d_win_w, g2d_win_h, 2, 0x000000u);
    gfx2d_rect_fill(g2d_win_x, g2d_win_y, g2d_win_w, g2d_win_h, 0xC0C0C0u);
    gfx2d_bevel(g2d_win_x, g2d_win_y, g2d_win_w, g2d_win_h, 1);

    gfx2d_gradient_h(g2d_win_x + 2, g2d_win_y + 2, g2d_win_w - 4, title_h - 2, 0x000080u,
                     0x1084D0u);
    gfx2d_text(g2d_win_x + 8, g2d_win_y + 6, title, 0xFFFFFFu, GFX2D_FONT_NORMAL);

    gfx2d_rect_fill(close_x, btn_y, btn_sz, btn_sz, 0xC0C0C0u);
    gfx2d_bevel(close_x, btn_y, btn_sz, btn_sz, 1);
    gfx2d_text(close_x + 3, btn_y + 3, "X", 0x000000u, GFX2D_FONT_NORMAL);

    gfx2d_rect_fill(min_x, btn_y, btn_sz, btn_sz, 0xC0C0C0u);
    gfx2d_bevel(min_x, btn_y, btn_sz, btn_sz, 1);
    gfx2d_text(min_x + 4, btn_y + 3, "_", 0x000000u, GFX2D_FONT_NORMAL);

    return action;
}

int gfx2d_window_x(void) {
    return g2d_win_x;
}

int gfx2d_window_y(void) {
    return g2d_win_y;
}

int gfx2d_window_w(void) {
    return g2d_win_w;
}

int gfx2d_window_h(void) {
    return g2d_win_h;
}

int gfx2d_window_content_x(void) {
    return g2d_win_x + 2;
}

int gfx2d_window_content_y(void) {
    return g2d_win_y + GFX2D_TOOLBAR_H + 1;
}

int gfx2d_window_content_w(void) {
    return g2d_win_w - 4;
}

int gfx2d_window_content_h(void) {
    return g2d_win_h - GFX2D_TOOLBAR_H - 3;
}

/* Mouse Cursor Rendering (for fullscreen apps) */

#include "mouse.h"

/* 8x10 arrow cursor bitmap (matches drivers/mouse.cc) */
#define G2D_CURSOR_W 8
#define G2D_CURSOR_H 10

static const uint8_t g2d_cursor_bitmap[G2D_CURSOR_H] = {
    0x80, /* X....... */
    0xC0, /* XX...... */
    0xE0, /* XXX..... */
    0xF0, /* XXXX.... */
    0xF8, /* XXXXX... */
    0xFC, /* XXXXXX.. */
    0xFE, /* XXXXXXX. */
    0xF0, /* XXXX.... */
    0xD8, /* XX.XX... */
    0x18  /* ...XX... */
};

static const uint8_t g2d_cursor_outline[G2D_CURSOR_H] = {
    0xC0, /* XX...... */
    0xE0, /* XXX..... */
    0xF0, /* XXXX.... */
    0xF8, /* XXXXX... */
    0xFC, /* XXXXXX.. */
    0xFE, /* XXXXXXX. */
    0xFF, /* XXXXXXXX */
    0xF8, /* XXXXX... */
    0xFC, /* XXXXXX.. */
    0x3C  /* ..XXXX.. */
};

/* Save-under buffer for cursor */
static uint32_t g2d_cursor_under[G2D_CURSOR_W * G2D_CURSOR_H];
static int g2d_cursor_saved_x = -1;
static int g2d_cursor_saved_y = -1;

/* Restore pixels under cursor (call before canvas drawing operations) */
void gfx2d_cursor_hide(void) {
    uint32_t *fb = g2d_fb;
    if (g2d_cursor_saved_x >= 0) {
        for (int row = 0; row < G2D_CURSOR_H; row++) {
            uint8_t outline = g2d_cursor_outline[row];
            for (int col = 0; col < G2D_CURSOR_W; col++) {
                int px = g2d_cursor_saved_x + col;
                int py = g2d_cursor_saved_y + row;
                uint8_t mask = (uint8_t)(0x80U >> (unsigned)col);
                if (outline & mask) {
                    if (px >= 0 && px < G2D_W && py >= 0 && py < G2D_H) {
                        fb[(uint32_t)py * G2D_W + (uint32_t)px] =
                            g2d_cursor_under[row * G2D_CURSOR_W + col];
                    }
                }
            }
        }
        g2d_cursor_saved_x = -1; /* Mark as hidden */
    }
}

void gfx2d_draw_cursor(void) {
    int mx = mouse.x;
    int my = mouse.y;
    uint32_t *fb = g2d_fb;

    /* Restore pixels under previous cursor position */
    if (g2d_cursor_saved_x >= 0) {
        for (int row = 0; row < G2D_CURSOR_H; row++) {
            uint8_t outline = g2d_cursor_outline[row];
            for (int col = 0; col < G2D_CURSOR_W; col++) {
                int px = g2d_cursor_saved_x + col;
                int py = g2d_cursor_saved_y + row;
                uint8_t mask = (uint8_t)(0x80U >> (unsigned)col);
                if (outline & mask) {
                    /* Only restore pixels that were part of cursor */
                    if (px >= 0 && px < G2D_W && py >= 0 && py < G2D_H) {
                        fb[(uint32_t)py * G2D_W + (uint32_t)px] =
                            g2d_cursor_under[row * G2D_CURSOR_W + col];
                    }
                }
            }
        }
    }

    /* Save pixels under new cursor position */
    for (int row = 0; row < G2D_CURSOR_H; row++) {
        for (int col = 0; col < G2D_CURSOR_W; col++) {
            int px = mx + col;
            int py = my + row;
            if (px >= 0 && px < G2D_W && py >= 0 && py < G2D_H) {
                g2d_cursor_under[row * G2D_CURSOR_W + col] =
                    fb[(uint32_t)py * G2D_W + (uint32_t)px];
            }
        }
    }
    g2d_cursor_saved_x = mx;
    g2d_cursor_saved_y = my;

    /* Draw cursor at new position */
    for (int row = 0; row < G2D_CURSOR_H; row++) {
        uint8_t outline = g2d_cursor_outline[row];
        uint8_t fill = g2d_cursor_bitmap[row];
        for (int col = 0; col < G2D_CURSOR_W; col++) {
            int px = mx + col;
            int py = my + row;
            uint8_t mask = (uint8_t)(0x80U >> (unsigned)col);
            if (px < 0 || px >= G2D_W || py < 0 || py >= G2D_H)
                continue;
            if (fill & mask) {
                fb[(uint32_t)py * G2D_W + (uint32_t)px] = 0x00FFFFFFu;
            } else if (outline & mask) {
                fb[(uint32_t)py * G2D_W + (uint32_t)px] = 0x00000000u;
            }
        }
    }
}

/* File Dialog - Modal open/save dialog with self-contained event loop
 * Adapted from notepad's file dialog.  Self-contained: renders
 * directly to the gfx2d framebuffer, blocks until the user confirms
 * or cancels.
 */

#define FDLG_SC_ESCAPE 0x01
#define FDLG_SC_BACKSPACE 0x0E
#define FDLG_SC_ENTER 0x1C
#define FDLG_SC_ARROW_UP 0x48
#define FDLG_SC_ARROW_DOWN 0x50
#define FDLG_SC_PAGE_UP 0x49
#define FDLG_SC_PAGE_DOWN 0x51

#define FDLG_FILES_INIT_CAP 64
#define FDLG_FILES_MAX_CAP 2048
#define FDLG_INPUT_MAX 64
#define FDLG_W 400
#define FDLG_H 300
#define FDLG_LIST_H 190
#define FDLG_ITEM_H 14
#define FDLG_SCROLLBAR_W 12
#define FDLG_BTN_W 60
#define FDLG_BTN_H 24
#define FDLG_BACKDROP_PAD 4

typedef struct {
    char name[VFS_MAX_NAME];
    uint32_t size;
    bool is_directory;
} fdlg_file_entry_t;

typedef struct {
    ui_rect_t dialog;
    ui_rect_t titlebar;
    ui_rect_t path_row;
    ui_rect_t list_area;
    ui_rect_t list;
    ui_rect_t scrollbar;
    ui_rect_t input_label;
    ui_rect_t input_field;
    ui_rect_t ok_btn;
    ui_rect_t cancel_btn;
    ui_rect_t status;
    int items_y;
    int items_h;
    int items_visible;
} fdlg_layout_t;

typedef struct {
    fdlg_file_entry_t *files;
    int file_cap;
    int file_count;
    int selected_index;
    int scroll_offset;

    char current_path[VFS_MAX_PATH];

    char input[FDLG_INPUT_MAX];
    int input_len;

    bool save_mode;
    const char *filter_ext;
    int16_t viewport_x;
    int16_t viewport_y;
    uint16_t viewport_w;
    uint16_t viewport_h;

    bool user_confirmed;
    bool done;
    char *result_path;
} fdlg_state_t;

static void fdlg_release_files(fdlg_state_t *dlg) {
    if (!dlg)
        return;
    if (dlg->files) {
        kfree(dlg->files);
        dlg->files = NULL;
    }
    dlg->file_cap = 0;
    dlg->file_count = 0;
}

static bool fdlg_reserve_files(fdlg_state_t *dlg, int needed) {
    if (!dlg || needed <= 0)
        return false;
    if (dlg->file_cap >= needed)
        return true;

    int new_cap = dlg->file_cap > 0 ? dlg->file_cap : FDLG_FILES_INIT_CAP;
    while (new_cap < needed && new_cap < FDLG_FILES_MAX_CAP) {
        int doubled = new_cap * 2;
        if (doubled <= new_cap)
            break;
        new_cap = doubled;
    }
    if (new_cap < needed)
        new_cap = needed;
    if (new_cap > FDLG_FILES_MAX_CAP)
        return false;

    size_t bytes = (size_t)new_cap * sizeof(fdlg_file_entry_t);
    fdlg_file_entry_t *buf = (fdlg_file_entry_t *)kmalloc((uint32_t)bytes);
    if (!buf)
        return false;

    if (dlg->files && dlg->file_count > 0) {
        memcpy(buf, dlg->files, (size_t)dlg->file_count * sizeof(fdlg_file_entry_t));
    }
    if (dlg->files)
        kfree(dlg->files);

    dlg->files = buf;
    dlg->file_cap = new_cap;
    return true;
}

static int fdlg_strlen(const char *s) {
    int n = 0;
    while (s[n])
        n++;
    return n;
}

static void fdlg_strcpy(char *dst, const char *src) {
    int i = 0;
    while (src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int fdlg_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

/* Case-insensitive compare */
static int fdlg_strcasecmp(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a, cb = *b;
        if (ca >= 'A' && ca <= 'Z')
            ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z')
            cb = (char)(cb + 32);
        if (ca != cb)
            return (int)(unsigned char)ca - (int)(unsigned char)cb;
        a++;
        b++;
    }
    char ca = *a, cb = *b;
    if (ca >= 'A' && ca <= 'Z')
        ca = (char)(ca + 32);
    if (cb >= 'A' && cb <= 'Z')
        cb = (char)(cb + 32);
    return (int)(unsigned char)ca - (int)(unsigned char)cb;
}

static bool fdlg_matches_filter(const char *filename, const char *filter_ext, bool is_directory) {
    if (is_directory)
        return true;
    if (!filter_ext || filter_ext[0] == '\0')
        return true;

    /* Find last '.' in filename */
    const char *dot = NULL;
    const char *p = filename;
    while (*p) {
        if (*p == '.')
            dot = p;
        p++;
    }
    if (!dot)
        return false;

    return fdlg_strcasecmp(dot, filter_ext) == 0;
}

static void fdlg_sort_files(fdlg_file_entry_t *files, int count) {
    /* Simple insertion sort - acceptable for dialog-sized lists */
    for (int i = 1; i < count; i++) {
        fdlg_file_entry_t tmp;
        memcpy(&tmp, &files[i], sizeof(tmp));
        int j = i - 1;
        while (j >= 0) {
            /* ".." always stays at index 0 */
            if (files[j].name[0] == '.' && files[j].name[1] == '.' && files[j].name[2] == '\0')
                break;

            bool swap = false;
            if (tmp.is_directory && !files[j].is_directory) {
                swap = true;
            } else if (tmp.is_directory == files[j].is_directory) {
                if (fdlg_strcasecmp(tmp.name, files[j].name) < 0)
                    swap = true;
            }

            if (!swap)
                break;
            memcpy(&files[j + 1], &files[j], sizeof(fdlg_file_entry_t));
            j--;
        }
        memcpy(&files[j + 1], &tmp, sizeof(fdlg_file_entry_t));
    }
}

static void fdlg_populate(fdlg_state_t *dlg) {
    dlg->file_count = 0;
    dlg->selected_index = -1;
    dlg->scroll_offset = 0;

    if (!fdlg_reserve_files(dlg, FDLG_FILES_INIT_CAP))
        return;

    int fd = vfs_open(dlg->current_path, O_RDONLY);
    if (fd < 0) {
        /* Fallback to root */
        fd = vfs_open("/", O_RDONLY);
        if (fd < 0)
            return;
        dlg->current_path[0] = '/';
        dlg->current_path[1] = '\0';
    }

    /* Add ".." if not at root */
    if (dlg->current_path[0] != '/' || dlg->current_path[1] != '\0') {
        if (!fdlg_reserve_files(dlg, dlg->file_count + 1)) {
            vfs_close(fd);
            return;
        }
        fdlg_file_entry_t *fe = &dlg->files[dlg->file_count];
        fdlg_strcpy(fe->name, "..");
        fe->size = 0;
        fe->is_directory = true;
        dlg->file_count++;
    }

    vfs_dirent_t ent;
    while (vfs_readdir(fd, &ent) > 0) {
        /* Apply extension filter */
        bool is_dir = (ent.type == VFS_TYPE_DIR);
        if (!fdlg_matches_filter(ent.name, dlg->filter_ext, is_dir))
            continue;

        if (!fdlg_reserve_files(dlg, dlg->file_count + 1))
            break;

        fdlg_file_entry_t *fe = &dlg->files[dlg->file_count];
        int i = 0;
        while (ent.name[i] && i < VFS_MAX_NAME - 1) {
            fe->name[i] = ent.name[i];
            i++;
        }
        fe->name[i] = '\0';
        fe->size = ent.size;
        fe->is_directory = is_dir;
        dlg->file_count++;
    }

    vfs_close(fd);

    /* Sort: directories first, then alphabetical */
    if (dlg->file_count > 1) {
        int start = 0;
        /* Skip ".." entry at index 0 */
        if (dlg->files[0].name[0] == '.' && dlg->files[0].name[1] == '.' &&
            dlg->files[0].name[2] == '\0')
            start = 1;
        fdlg_sort_files(&dlg->files[start], dlg->file_count - start);
    }
}

static void fdlg_navigate(fdlg_state_t *dlg, const char *dname) {
    if (dname[0] == '.' && dname[1] == '.' && dname[2] == '\0') {
        /* Go up: strip last path component */
        int plen = fdlg_strlen(dlg->current_path);
        if (plen > 1) {
            plen--;
            while (plen > 0 && dlg->current_path[plen] != '/')
                plen--;
            if (plen == 0)
                plen = 1; /* keep root "/" */
            dlg->current_path[plen] = '\0';
        }
    } else {
        int plen = fdlg_strlen(dlg->current_path);
        if (plen > 1 && plen < VFS_MAX_PATH - 2)
            dlg->current_path[plen++] = '/';
        int k = 0;
        while (dname[k] && plen < VFS_MAX_PATH - 1)
            dlg->current_path[plen++] = dname[k++];
        dlg->current_path[plen] = '\0';
    }
    dlg->input_len = 0;
    dlg->input[0] = '\0';
    fdlg_populate(dlg);
}

static void fdlg_build_result_path(fdlg_state_t *dlg, char *out) {
    int plen = fdlg_strlen(dlg->current_path);
    int nlen = fdlg_strlen(dlg->input);

    int i = 0;
    /* Copy current_path */
    for (int j = 0; j < plen && i < VFS_MAX_PATH - 2; j++)
        out[i++] = dlg->current_path[j];

    /* Add separator if needed */
    if (plen > 1 && i < VFS_MAX_PATH - 1)
        out[i++] = '/';

    /* Copy filename */
    for (int j = 0; j < nlen && i < VFS_MAX_PATH - 1; j++)
        out[i++] = dlg->input[j];

    out[i] = '\0';
}

static fdlg_layout_t fdlg_get_layout(const fdlg_state_t *dlg) {
    fdlg_layout_t L;
    int view_x = 0;
    int view_y = 0;
    int view_w = G2D_W;
    int view_h = G2D_H;

    if (dlg) {
        view_x = dlg->viewport_x;
        view_y = dlg->viewport_y;
        if (dlg->viewport_w > 0)
            view_w = dlg->viewport_w;
        if (dlg->viewport_h > 0)
            view_h = dlg->viewport_h;
    }

    /* Center in the current viewport. */
    int16_t dx = (int16_t)(view_x + (view_w - FDLG_W) / 2);
    int16_t dy = (int16_t)(view_y + (view_h - FDLG_H) / 2);

    L.dialog = ui_rect(dx, dy, FDLG_W, FDLG_H);

    /* Title bar */
    L.titlebar = ui_rect((int16_t)(dx + 3), (int16_t)(dy + 3), (uint16_t)(FDLG_W - 6), 20);

    /* Current path row */
    L.path_row = ui_rect((int16_t)(dx + 10), (int16_t)(dy + 28), (uint16_t)(FDLG_W - 20), 10);

    /* File list + scrollbar sunken area */
    int16_t list_x = (int16_t)(dx + 10);
    int16_t list_y = (int16_t)(dy + 40);
    uint16_t list_inner_w = (uint16_t)(FDLG_W - 20 - FDLG_SCROLLBAR_W);

    L.list_area = ui_rect(list_x, list_y, (uint16_t)(FDLG_W - 20), FDLG_LIST_H);
    L.list = ui_rect(list_x, list_y, list_inner_w, FDLG_LIST_H);
    L.scrollbar = ui_rect((int16_t)(list_x + (int16_t)list_inner_w), (int16_t)(list_y + 1),
                          FDLG_SCROLLBAR_W, (uint16_t)(FDLG_LIST_H - 2));

    /* Items area (below column header row) */
    L.items_y = (int)list_y + FDLG_ITEM_H + 1;
    L.items_h = FDLG_LIST_H - FDLG_ITEM_H - 2;
    L.items_visible = L.items_h / FDLG_ITEM_H;
    if (L.items_visible < 1)
        L.items_visible = 1;

    /* Input row */
    int16_t row_y = (int16_t)(dy + 40 + FDLG_LIST_H + 14);
    L.input_label = ui_rect((int16_t)(dx + 10), row_y, 40, 20);
    L.input_field = ui_rect((int16_t)(dx + 50), row_y, (uint16_t)(FDLG_W - 60 - 140), 20);

    /* Buttons (right side) */
    int16_t btn_y = row_y;
    L.ok_btn = ui_rect((int16_t)(dx + FDLG_W - 140), btn_y, FDLG_BTN_W, FDLG_BTN_H);
    L.cancel_btn = ui_rect((int16_t)(dx + FDLG_W - 70), btn_y, FDLG_BTN_W, FDLG_BTN_H);

    /* Status text (own bottom line) */
    int16_t status_x = (int16_t)(dx + 10);
    int16_t status_y = (int16_t)(dy + FDLG_H - 14);
    L.status = ui_rect(status_x, status_y, (uint16_t)(FDLG_W - 20), 10);

    return L;
}

static void fdlg_copy_region(uint32_t *buf, const uint32_t *fb, int stride, int x, int y, int w,
                             int h) {
    for (int row = 0; row < h; row++) {
        memcpy(buf + row * w, fb + (uint32_t)(y + row) * (uint32_t)stride + (uint32_t)x,
               (uint32_t)w * 4u);
    }
}

static void fdlg_restore_region(uint32_t *fb, int stride, const uint32_t *buf, int x, int y, int w,
                                int h) {
    for (int row = 0; row < h; row++) {
        memcpy(fb + (uint32_t)(y + row) * (uint32_t)stride + (uint32_t)x, buf + row * w,
               (uint32_t)w * 4u);
    }
}

static int fdlg_itoa(char *buf, uint32_t val) {
    if (val == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return 1;
    }
    char tmp[12];
    int ti = 0;
    while (val > 0) {
        tmp[ti++] = (char)('0' + (val % 10));
        val /= 10;
    }
    int sp = 0;
    for (int j = ti - 1; j >= 0; j--)
        buf[sp++] = tmp[j];
    buf[sp] = '\0';
    return sp;
}

static void fdlg_render(fdlg_state_t *dlg) {
    fdlg_layout_t L = fdlg_get_layout(dlg);

    /* Drop shadow + dialog panel */
    ui_draw_shadow(L.dialog, COLOR_TEXT, 3);
    ui_draw_panel(L.dialog, COLOR_BORDER, true, true);

    /* Title bar */
    {
        char title[48];
        int ti = 0;
        const char *base = dlg->save_mode ? "Save File" : "Open File";
        while (base[ti]) {
            title[ti] = base[ti];
            ti++;
        }

        /* Show filter in title if present */
        if (dlg->filter_ext && dlg->filter_ext[0]) {
            title[ti++] = ' ';
            title[ti++] = '(';
            title[ti++] = '*';
            const char *ext = dlg->filter_ext;
            while (*ext && ti < 44)
                title[ti++] = *ext++;
            title[ti++] = ')';
        }
        title[ti] = '\0';
        gfx_fill_rect(L.titlebar.x, L.titlebar.y, L.titlebar.w, L.titlebar.h, 0x000080);
        gfx_draw_rect(L.titlebar.x, L.titlebar.y, L.titlebar.w, L.titlebar.h, COLOR_TEXT_LIGHT);
        gfx_draw_text((int16_t)(L.titlebar.x + 6), (int16_t)(L.titlebar.y + 6), title, 0xFFFFFF);
    }

    /* Current path row */
    {
        char path_disp[64];
        int pi = 0;
        while (dlg->current_path[pi] && pi < 63) {
            path_disp[pi] = dlg->current_path[pi];
            pi++;
        }
        path_disp[pi] = '\0';
        gfx_draw_text(L.path_row.x, L.path_row.y, path_disp, COLOR_BLACK);
    }

    /* File list area (sunken) */
    ui_draw_panel(L.list_area, COLOR_TEXT_LIGHT, true, false);

    /* Column header */
    gfx_fill_rect((int16_t)(L.list.x + 1), (int16_t)(L.list.y + 1), (uint16_t)(L.list.w - 1),
                  FDLG_ITEM_H, COLOR_BORDER);
    gfx_draw_text((int16_t)(L.list.x + 4), (int16_t)(L.list.y + 2), "Name", COLOR_BLACK);
    int size_col_x = (int)L.list.x + (int)L.list.w - 50;
    gfx_draw_text((int16_t)size_col_x, (int16_t)(L.list.y + 2), "Size", COLOR_BLACK);
    gfx_draw_vline((int16_t)(size_col_x - 3), (int16_t)(L.list.y + 1), FDLG_ITEM_H, COLOR_TEXT);

    /* File entries */
    for (int i = 0; i < L.items_visible; i++) {
        int fi = i + dlg->scroll_offset;
        if (fi >= dlg->file_count)
            break;
        int16_t fy = (int16_t)(L.items_y + i * FDLG_ITEM_H);
        int16_t list_bottom = (int16_t)(L.list.y + (int16_t)L.list.h - 1);
        if (fy < L.list.y || fy + FONT_H >= list_bottom)
            continue;

        /* Highlight selected row */
        if (fi == dlg->selected_index) {
            gfx_fill_rect((int16_t)(L.list.x + 1), fy, (uint16_t)(L.list.w - 1), FDLG_ITEM_H,
                          0x000080);
        }

        uint32_t tc = (fi == dlg->selected_index) ? COLOR_TEXT_LIGHT : COLOR_BLACK;

        char name_buf[40];
        {
            int name_start_x =
                (dlg->files[fi].is_directory) ? ((int)L.list.x + 28) : ((int)L.list.x + 18);
            int max_name_px = size_col_x - name_start_x - 4;
            int max_name_chars = max_name_px / FONT_W;
            if (max_name_chars < 1)
                max_name_chars = 1;
            if (max_name_chars > 35)
                max_name_chars = 35;

            int ni = 0;
            const char *src_name = dlg->files[fi].name;
            while (src_name[ni] && ni < max_name_chars) {
                name_buf[ni] = src_name[ni];
                ni++;
            }
            if (src_name[ni] && max_name_chars >= 3) {
                name_buf[max_name_chars - 3] = '.';
                name_buf[max_name_chars - 2] = '.';
                name_buf[max_name_chars - 1] = '.';
                ni = max_name_chars;
            }
            name_buf[ni] = '\0';
        }

        if (dlg->files[fi].is_directory) {
            uint32_t dir_col = (fi == dlg->selected_index) ? COLOR_TEXT_LIGHT : 0x0000AA;
            gfx_draw_text((int16_t)(L.list.x + 3), (int16_t)(fy + 1), "[D]", dir_col);
            gfx_draw_text((int16_t)(L.list.x + 28), (int16_t)(fy + 1), name_buf, tc);
            /* Show <DIR> in size column */
            gfx_draw_text((int16_t)size_col_x, (int16_t)(fy + 1), "<DIR>", tc);
        } else {
            gfx_draw_char((int16_t)(L.list.x + 3), (int16_t)(fy + 1), '|', COLOR_TEXT);
            gfx_draw_char((int16_t)(L.list.x + 8), (int16_t)(fy + 1), '=', COLOR_TEXT);
            gfx_draw_text((int16_t)(L.list.x + 18), (int16_t)(fy + 1), name_buf, tc);

            /* File size */
            char size_buf[16];
            uint32_t sz = dlg->files[fi].size;
            int sp;
            if (sz < 1024) {
                sp = fdlg_itoa(size_buf, sz);
                size_buf[sp++] = 'B';
                size_buf[sp] = '\0';
            } else {
                uint32_t kb = sz / 1024;
                if (kb == 0)
                    kb = 1;
                sp = fdlg_itoa(size_buf, kb);
                size_buf[sp++] = 'K';
                size_buf[sp] = '\0';
            }
            gfx_draw_text((int16_t)size_col_x, (int16_t)(fy + 1), size_buf, tc);
        }
    }

    if (dlg->file_count == 0) {
        gfx_draw_text((int16_t)(L.list.x + 8), (int16_t)(L.items_y + 4), "(empty)", COLOR_TEXT);
    }

    /* Vertical scrollbar */
    ui_draw_vscrollbar(L.scrollbar, dlg->file_count, L.items_visible, dlg->scroll_offset);

    /* "File:" label + input field */
    ui_draw_label(L.input_label, "File:", COLOR_BLACK, UI_ALIGN_LEFT);
    ui_draw_textfield(L.input_field, dlg->input, dlg->input_len);

    /* OK / Cancel buttons */
    ui_draw_button(L.ok_btn, "OK", true);
    ui_draw_button(L.cancel_btn, "Cancel", true);

    /* File count status */
    {
        char count_buf[24];
        int cp = fdlg_itoa(count_buf, (uint32_t)dlg->file_count);
        count_buf[cp++] = ' ';
        count_buf[cp++] = 'f';
        count_buf[cp++] = 'i';
        count_buf[cp++] = 'l';
        count_buf[cp++] = 'e';
        count_buf[cp++] = 's';
        count_buf[cp] = '\0';
        ui_draw_label(L.status, count_buf, COLOR_TEXT, UI_ALIGN_LEFT);
    }
}

static void fdlg_confirm(fdlg_state_t *dlg) {
    /* If no input but something is selected, use selected name */
    if (dlg->input_len == 0 && dlg->selected_index >= 0 && dlg->selected_index < dlg->file_count) {
        fdlg_strcpy(dlg->input, dlg->files[dlg->selected_index].name);
        dlg->input_len = fdlg_strlen(dlg->input);
    }

    if (dlg->input_len > 0) {
        /* If selected item is a directory - navigate */
        int sel = dlg->selected_index;
        if (sel >= 0 && sel < dlg->file_count && dlg->files[sel].is_directory) {
            /* Navigate if the input matches the selected directory name */
            if (fdlg_strcmp(dlg->input, dlg->files[sel].name) == 0) {
                fdlg_navigate(dlg, dlg->files[sel].name);
                return;
            }
        }
        /* Confirm with current input */
        dlg->user_confirmed = true;
        dlg->done = true;
        return;
    }

    /* Nothing selected and no input - do nothing */
}

static void fdlg_handle_key(fdlg_state_t *dlg, uint8_t scancode, char ch) {
    if (scancode == FDLG_SC_ESCAPE) {
        dlg->done = true;
        return;
    }

    if (scancode == FDLG_SC_ENTER) {
        fdlg_confirm(dlg);
        return;
    }

    if (scancode == FDLG_SC_ARROW_UP) {
        if (dlg->selected_index > 0) {
            dlg->selected_index--;
            fdlg_strcpy(dlg->input, dlg->files[dlg->selected_index].name);
            dlg->input_len = fdlg_strlen(dlg->input);
            if (dlg->selected_index < dlg->scroll_offset)
                dlg->scroll_offset = dlg->selected_index;
        }
        return;
    }

    if (scancode == FDLG_SC_ARROW_DOWN) {
        if (dlg->selected_index < dlg->file_count - 1) {
            dlg->selected_index++;
            fdlg_strcpy(dlg->input, dlg->files[dlg->selected_index].name);
            dlg->input_len = fdlg_strlen(dlg->input);
            fdlg_layout_t L = fdlg_get_layout(dlg);
            if (dlg->selected_index >= dlg->scroll_offset + L.items_visible)
                dlg->scroll_offset = dlg->selected_index - L.items_visible + 1;
        }
        return;
    }

    if (scancode == FDLG_SC_PAGE_UP) {
        fdlg_layout_t L = fdlg_get_layout(dlg);
        dlg->scroll_offset -= L.items_visible;
        if (dlg->scroll_offset < 0)
            dlg->scroll_offset = 0;
        dlg->selected_index -= L.items_visible;
        if (dlg->selected_index < 0)
            dlg->selected_index = 0;
        if (dlg->selected_index < dlg->file_count) {
            fdlg_strcpy(dlg->input, dlg->files[dlg->selected_index].name);
            dlg->input_len = fdlg_strlen(dlg->input);
        }
        return;
    }

    if (scancode == FDLG_SC_PAGE_DOWN) {
        fdlg_layout_t L = fdlg_get_layout(dlg);
        int max_scroll = dlg->file_count - L.items_visible;
        if (max_scroll < 0)
            max_scroll = 0;
        dlg->scroll_offset += L.items_visible;
        if (dlg->scroll_offset > max_scroll)
            dlg->scroll_offset = max_scroll;
        dlg->selected_index += L.items_visible;
        if (dlg->selected_index >= dlg->file_count)
            dlg->selected_index = dlg->file_count - 1;
        if (dlg->selected_index >= 0 && dlg->selected_index < dlg->file_count) {
            fdlg_strcpy(dlg->input, dlg->files[dlg->selected_index].name);
            dlg->input_len = fdlg_strlen(dlg->input);
        }
        return;
    }

    if (scancode == FDLG_SC_BACKSPACE) {
        if (dlg->input_len > 0) {
            dlg->input_len--;
            dlg->input[dlg->input_len] = '\0';
        }
        return;
    }

    /* Regular printable character */
    if (ch >= 32 && ch < 127 && dlg->input_len < FDLG_INPUT_MAX - 1) {
        dlg->input[dlg->input_len++] = ch;
        dlg->input[dlg->input_len] = '\0';
    }
}

static void fdlg_handle_mouse(fdlg_state_t *dlg, int16_t mx, int16_t my, uint8_t buttons,
                              uint8_t prev_buttons) {
    bool pressed = (buttons & MOUSE_LEFT) && !(prev_buttons & MOUSE_LEFT);
    if (!pressed)
        return;

    fdlg_layout_t L = fdlg_get_layout(dlg);

    /* Scrollbar clicks */
    {
        bool page = false;
        int dir = ui_vscrollbar_hit(L.scrollbar, mx, my, &page);
        if (dir != 0) {
            int max_scroll = dlg->file_count - L.items_visible;
            if (max_scroll < 0)
                max_scroll = 0;
            if (page)
                dlg->scroll_offset += dir * L.items_visible;
            else
                dlg->scroll_offset += dir;
            if (dlg->scroll_offset < 0)
                dlg->scroll_offset = 0;
            if (dlg->scroll_offset > max_scroll)
                dlg->scroll_offset = max_scroll;
            return;
        }
    }

    /* OK button */
    if (ui_contains(L.ok_btn, mx, my)) {
        fdlg_confirm(dlg);
        return;
    }

    /* Cancel button */
    if (ui_contains(L.cancel_btn, mx, my)) {
        dlg->done = true;
        return;
    }

    /* File list item click */
    {
        ui_rect_t items_area = ui_rect(L.list.x, (int16_t)L.items_y, L.list.w, (uint16_t)L.items_h);
        if (ui_contains(items_area, mx, my)) {
            int item = ((int)my - L.items_y) / FDLG_ITEM_H + dlg->scroll_offset;
            if (item >= 0 && item < dlg->file_count) {
                /* Double-click: clicking same item again */
                if (dlg->selected_index == item) {
                    if (dlg->files[item].is_directory) {
                        fdlg_navigate(dlg, dlg->files[item].name);
                        return;
                    }
                    /* Double-click on file: select it */
                    if (!dlg->save_mode) {
                        fdlg_strcpy(dlg->input, dlg->files[item].name);
                        dlg->input_len = fdlg_strlen(dlg->input);
                        dlg->user_confirmed = true;
                        dlg->done = true;
                        return;
                    }
                }
                dlg->selected_index = item;
                fdlg_strcpy(dlg->input, dlg->files[item].name);
                dlg->input_len = fdlg_strlen(dlg->input);
            }
        }
    }
}

static void fdlg_handle_scroll(fdlg_state_t *dlg, int8_t delta) {
    fdlg_layout_t L = fdlg_get_layout(dlg);
    int max_scroll = dlg->file_count - L.items_visible;
    if (max_scroll < 0)
        max_scroll = 0;
    dlg->scroll_offset += (int)delta;
    if (dlg->scroll_offset < 0)
        dlg->scroll_offset = 0;
    if (dlg->scroll_offset > max_scroll)
        dlg->scroll_offset = max_scroll;
}

static int fdlg_run_screen(fdlg_state_t *dlg) {
    uint8_t prev_buttons = mouse.buttons;
    fdlg_layout_t L = fdlg_get_layout(dlg);
    int bx = (int)L.dialog.x - FDLG_BACKDROP_PAD;
    int by = (int)L.dialog.y - FDLG_BACKDROP_PAD;
    int bw = (int)L.dialog.w + FDLG_BACKDROP_PAD * 2;
    int bh = (int)L.dialog.h + FDLG_BACKDROP_PAD * 2;
    uint32_t *backdrop = NULL;
    uint32_t *fb;
    int writer_lease = gfx2d_shared_writer_begin();
    int result = 0;

    fb = g2d_fb;

    if (bx < 0) {
        bw += bx;
        bx = 0;
    }
    if (by < 0) {
        bh += by;
        by = 0;
    }
    if (bx + bw > G2D_W)
        bw = G2D_W - bx;
    if (by + bh > G2D_H)
        bh = G2D_H - by;

    gfx2d_cursor_hide();
    mouse_restore_under_cursor();

    if (bw > 0 && bh > 0) {
        backdrop = (uint32_t *)kmalloc((uint32_t)bw * (uint32_t)bh * 4u);
        if (backdrop) {
            fdlg_copy_region(backdrop, fb, G2D_W, bx, by, bw, bh);
        }
    }

    while (!dlg->done) {
        /* Read keyboard events */
        key_event_t evt;
        while (keyboard_read_event(&evt)) {
            if (evt.pressed) {
                fdlg_handle_key(dlg, evt.scancode, evt.character);
                if (dlg->done)
                    break;
            }
        }
        if (dlg->done)
            break;

        /* Read mouse state */
        int16_t mx = mouse.x;
        int16_t my = mouse.y;
        uint8_t btns = mouse.buttons;

        fdlg_handle_mouse(dlg, mx, my, btns, prev_buttons);
        prev_buttons = btns;

        /* Scroll wheel */
        if (mouse.scroll_z != 0) {
            fdlg_handle_scroll(dlg, mouse.scroll_z);
            mouse.scroll_z = 0;
        }

        /* Render */
        gfx2d_cursor_hide();
        if (backdrop) {
            fdlg_restore_region(fb, G2D_W, backdrop, bx, by, bw, bh);
        }
        fdlg_render(dlg);
        gfx2d_draw_cursor();
        vga_mark_dirty_full();
        gfx2d_flip();

        process_yield();
    }

    gfx2d_cursor_hide();
    if (backdrop) {
        fdlg_restore_region(fb, G2D_W, backdrop, bx, by, bw, bh);
        kfree(backdrop);
    }
    mouse_save_under_cursor();
    mouse_draw_cursor();
    vga_mark_dirty_full();
    vga_flip();

    if (dlg->user_confirmed && dlg->input_len > 0) {
        fdlg_build_result_path(dlg, dlg->result_path);
        result = 1;
    }
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

static bool fdlg_window_modal_target(int *out_wid, uint32_t *out_owner, int *out_cw, int *out_ch) {
    window_t *win = gui_get_focused_window();
    int cw;
    int ch;

    if (!win || win->redraw || gfx2d_fullscreen_active())
        return false;

    cw = (int)win->width - 2;
    ch = (int)win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER;
    if (cw < FDLG_W + FDLG_BACKDROP_PAD * 2 || ch < FDLG_H + FDLG_BACKDROP_PAD * 2) {
        return false;
    }

    if (out_wid)
        *out_wid = (int)win->id;
    if (out_owner)
        *out_owner = win->owner_pid;
    if (out_cw)
        *out_cw = cw;
    if (out_ch)
        *out_ch = ch;
    return true;
}

static int fdlg_run_window(fdlg_state_t *dlg, int wid, uint32_t expected_owner, int content_w,
                           int content_h) {
    uint8_t prev_buttons = mouse.buttons;
    fdlg_layout_t L = fdlg_get_layout(dlg);
    int bx = (int)L.dialog.x - FDLG_BACKDROP_PAD;
    int by = (int)L.dialog.y - FDLG_BACKDROP_PAD;
    int bw = (int)L.dialog.w + FDLG_BACKDROP_PAD * 2;
    int bh = (int)L.dialog.h + FDLG_BACKDROP_PAD * 2;
    uint32_t *backdrop = NULL;
    uint32_t *surface_fb;
    window_t *win;
    int stride;
    int height;
    int paint_result;

    if (bx < 0) {
        bw += bx;
        bx = 0;
    }
    if (by < 0) {
        bh += by;
        by = 0;
    }
    if (bx + bw > content_w)
        bw = content_w - bx;
    if (by + bh > content_h)
        bh = content_h - by;

    do {
        paint_result = gui_begin_window_paint(wid);
        if (paint_result == GUI_ERR_BUSY)
            process_yield();
    } while (paint_result == GUI_ERR_BUSY);
    if (paint_result != GUI_OK)
        return GUI_ERR_INVALID_ARGS;

    win = gui_get_window(wid);
    if (!win || win->owner_pid != expected_owner || (int)win->width - 2 != content_w ||
        (int)win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER != content_h) {
        gui_end_window_paint(wid);
        return GUI_ERR_INVALID_ARGS;
    }
    surface_fb = gfx2d_get_active_fb();
    stride = gfx2d_width();
    height = gfx2d_height();
    if (!surface_fb || stride != content_w || height != content_h) {
        gui_end_window_paint(wid);
        return GUI_ERR_INVALID_ARGS;
    }

    if (bw > 0 && bh > 0) {
        backdrop = (uint32_t *)kmalloc((uint32_t)bw * (uint32_t)bh * 4u);
        if (backdrop)
            fdlg_copy_region(backdrop, surface_fb, stride, bx, by, bw, bh);
    }
    gui_end_window_paint(wid);

    while (!dlg->done) {
        paint_result = gui_begin_window_paint(wid);
        if (paint_result == GUI_ERR_BUSY) {
            process_yield();
            continue;
        }
        if (paint_result != GUI_OK)
            break;
        win = gui_get_window(wid);
        if (!win || win->owner_pid != expected_owner || (int)win->width - 2 != content_w ||
            (int)win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER != content_h) {
            gui_end_window_paint(wid);
            break;
        }

        /* Read keys from the host window's per-window queue rather than the
         * global keyboard ring. The desktop loop routes key events into the
         * focused window's key_queue via gui_handle_key(); if we read the
         * global queue directly we race with desktop dispatch, so typed
         * chars can leak past the dialog into the underlying app.*/
        while (win->key_head != win->key_tail) {
            uint32_t packed = (uint32_t)win->key_queue[win->key_head];
            win->key_head = (win->key_head + 1) % GUI_KEY_QUEUE_SIZE;
            uint8_t scancode = (uint8_t)((packed >> 8) & 0xFFu);
            char ch = (char)(packed & 0xFFu);
            fdlg_handle_key(dlg, scancode, ch);
            if (dlg->done)
                break;
        }
        if (!dlg->done) {
            int screen_cx = (int)win->x + 1;
            int screen_cy = (int)win->y + TITLEBAR_H + WINDOW_CONTENT_TOP_PAD;
            int16_t mx = (int16_t)(mouse.x - screen_cx);
            int16_t my = (int16_t)(mouse.y - screen_cy);
            uint8_t btns = mouse.buttons;

            fdlg_handle_mouse(dlg, mx, my, btns, prev_buttons);
            prev_buttons = btns;
        }

        if (!dlg->done && mouse.scroll_z != 0) {
            fdlg_handle_scroll(dlg, mouse.scroll_z);
            mouse.scroll_z = 0;
        }

        if (!dlg->done) {
            surface_fb = gfx2d_get_active_fb();
            if (surface_fb && backdrop) {
                fdlg_restore_region(surface_fb, stride, backdrop, bx, by, bw, bh);
            }
            fdlg_render(dlg);
        }
        gui_end_window_paint(wid);
        if (dlg->done)
            break;
        (void)gui_present_windows();

        process_yield();
    }

    do {
        paint_result = gui_begin_window_paint(wid);
        if (paint_result == GUI_ERR_BUSY)
            process_yield();
    } while (paint_result == GUI_ERR_BUSY);
    if (paint_result == GUI_OK) {
        win = gui_get_window(wid);
        if (!win || win->owner_pid != expected_owner || (int)win->width - 2 != content_w ||
            (int)win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER != content_h) {
            gui_end_window_paint(wid);
            win = NULL;
        }
    } else {
        win = NULL;
    }
    if (win) {
        /* Drop keys that arrived during the dialog so they do not replay into
         * the host app after the modal loop returns. */
        win->key_head = win->key_tail;
        surface_fb = gfx2d_get_active_fb();
        if (surface_fb && backdrop) {
            fdlg_restore_region(surface_fb, stride, backdrop, bx, by, bw, bh);
        }
        gui_end_window_paint(wid);
        (void)gui_present_windows();
    }

    if (backdrop)
        kfree(backdrop);

    if (dlg->user_confirmed && dlg->input_len > 0) {
        fdlg_build_result_path(dlg, dlg->result_path);
        return 1;
    }
    return 0;
}

static int fdlg_run(fdlg_state_t *dlg) {
    uint32_t owner = 0u;
    int wid = -1;
    int cw = G2D_W;
    int ch = G2D_H;
    int writer_lease = gfx2d_shared_writer_begin();
    bool window_target = fdlg_window_modal_target(&wid, &owner, &cw, &ch);
    gfx2d_shared_writer_end(writer_lease);

    if (window_target) {
        dlg->viewport_x = 0;
        dlg->viewport_y = 0;
        dlg->viewport_w = (uint16_t)cw;
        dlg->viewport_h = (uint16_t)ch;
        return fdlg_run_window(dlg, wid, owner, cw, ch);
    }

    dlg->viewport_x = 0;
    dlg->viewport_y = 0;
    dlg->viewport_w = G2D_W;
    dlg->viewport_h = G2D_H;
    return fdlg_run_screen(dlg);
}

int gfx2d_file_dialog_open(const char *start_path, char *result_path, const char *filter_ext) {
    if (!result_path)
        return VFS_EINVAL;

    fdlg_state_t dlg;
    memset(&dlg, 0, sizeof(dlg));
    dlg.save_mode = false;
    dlg.filter_ext = filter_ext;
    dlg.result_path = result_path;
    dlg.done = false;
    dlg.user_confirmed = false;

    /* Set start path */
    if (start_path && start_path[0]) {
        int i = 0;
        while (start_path[i] && i < VFS_MAX_PATH - 1) {
            dlg.current_path[i] = start_path[i];
            i++;
        }
        dlg.current_path[i] = '\0';
    } else {
        dlg.current_path[0] = '/';
        dlg.current_path[1] = '\0';
    }

    fdlg_populate(&dlg);
    {
        int rc = fdlg_run(&dlg);
        fdlg_release_files(&dlg);
        return rc;
    }
}

int gfx2d_file_dialog_save(const char *start_path, const char *default_name, char *result_path,
                           const char *filter_ext) {
    if (!result_path)
        return VFS_EINVAL;

    fdlg_state_t dlg;
    memset(&dlg, 0, sizeof(dlg));
    dlg.save_mode = true;
    dlg.filter_ext = filter_ext;
    dlg.result_path = result_path;
    dlg.done = false;
    dlg.user_confirmed = false;

    /* Set start path */
    if (start_path && start_path[0]) {
        int i = 0;
        while (start_path[i] && i < VFS_MAX_PATH - 1) {
            dlg.current_path[i] = start_path[i];
            i++;
        }
        dlg.current_path[i] = '\0';
    } else {
        dlg.current_path[0] = '/';
        dlg.current_path[1] = '\0';
    }

    /* Pre-fill default filename */
    if (default_name && default_name[0]) {
        int i = 0;
        while (default_name[i] && i < FDLG_INPUT_MAX - 1) {
            dlg.input[i] = default_name[i];
            i++;
        }
        dlg.input[i] = '\0';
        dlg.input_len = i;
    }

    fdlg_populate(&dlg);
    {
        int rc = fdlg_run(&dlg);
        fdlg_release_files(&dlg);
        return rc;
    }
}

/* Confirm Dialog - modal Yes/No dialog */

int gfx2d_confirm_dialog(const char *message) {
    if (!message)
        return 0;

    int writer_lease = gfx2d_shared_writer_begin();

    int sw = gfx2d_width();
    int sh = gfx2d_height();
    int16_t dw = 300, dh = 120;
    int16_t dx = (int16_t)((sw - dw) / 2);
    int16_t dy = (int16_t)((sh - dh) / 2);

    ui_rect_t dialog = ui_rect(dx, dy, (uint16_t)dw, (uint16_t)dh);
    ui_rect_t body = dialog;
    ui_rect_t tbar = ui_cut_top(&body, 20);
    ui_rect_t btn_row = ui_cut_bottom(&body, 30);

    ui_rect_t yes_btn = ui_rect((int16_t)(dx + dw / 2 - 80), (int16_t)(btn_row.y + 5), 70, 20);
    ui_rect_t no_btn = ui_rect((int16_t)(dx + dw / 2 + 10), (int16_t)(btn_row.y + 5), 70, 20);

    int result = -1;
    uint8_t prev_buttons = mouse.buttons;

    while (result < 0) {
        /* Keyboard */
        key_event_t evt;
        while (keyboard_read_event(&evt)) {
            if (!evt.pressed)
                continue;
            if (evt.character == 'y' || evt.character == 'Y')
                result = 1;
            if (evt.character == 'n' || evt.character == 'N')
                result = 0;
            if (evt.scancode == FDLG_SC_ESCAPE)
                result = 0;
            if (evt.scancode == FDLG_SC_ENTER)
                result = 1;
            if (result >= 0)
                break;
        }

        /* Mouse */
        int16_t mx = mouse.x, my = mouse.y;
        uint8_t btns = mouse.buttons;
        bool pressed = (btns & MOUSE_LEFT) && !(prev_buttons & MOUSE_LEFT);
        prev_buttons = btns;

        if (pressed) {
            if (ui_contains(yes_btn, mx, my))
                result = 1;
            if (ui_contains(no_btn, mx, my))
                result = 0;
        }

        /* Render */
        gfx2d_cursor_hide();
        ui_draw_shadow(dialog, COLOR_TEXT, 2);
        ui_draw_panel(dialog, COLOR_WINDOW_BG, true, true);
        ui_draw_titlebar(tbar, "Confirm", true);

        ui_rect_t msg_area = ui_pad(body, 8);
        ui_draw_label(msg_area, message, COLOR_BLACK, UI_ALIGN_CENTER);
        ui_draw_button(yes_btn, "Yes", true);
        ui_draw_button(no_btn, "No", false);
        gfx2d_draw_cursor();
        gfx2d_flip();
        process_yield();
    }
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

/* Input Dialog - modal text input dialog */

int gfx2d_input_dialog(const char *prompt, char *result, int maxlen) {
    if (!prompt || !result || maxlen <= 0)
        return 0;

    int writer_lease = gfx2d_shared_writer_begin();

    int sw = gfx2d_width();
    int sh = gfx2d_height();
    int16_t dw = 340, dh = 140;
    int16_t dx = (int16_t)((sw - dw) / 2);
    int16_t dy = (int16_t)((sh - dh) / 2);

    ui_rect_t dialog = ui_rect(dx, dy, (uint16_t)dw, (uint16_t)dh);
    ui_rect_t body = dialog;
    ui_rect_t tbar = ui_cut_top(&body, 20);
    ui_rect_t btn_row = ui_cut_bottom(&body, 30);

    ui_rect_t ok_btn = ui_rect((int16_t)(dx + dw / 2 - 80), (int16_t)(btn_row.y + 5), 70, 20);
    ui_rect_t cancel_btn = ui_rect((int16_t)(dx + dw / 2 + 10), (int16_t)(btn_row.y + 5), 70, 20);

    char input[128];
    int input_len = 0;
    input[0] = '\0';

    int done = 0;
    int confirmed = 0;
    uint8_t prev_buttons = mouse.buttons;

    while (!done) {
        /* Keyboard */
        key_event_t evt;
        while (keyboard_read_event(&evt)) {
            if (!evt.pressed)
                continue;
            if (evt.scancode == FDLG_SC_ESCAPE) {
                done = 1;
                break;
            }
            if (evt.scancode == FDLG_SC_ENTER) {
                confirmed = 1;
                done = 1;
                break;
            }
            if (evt.scancode == FDLG_SC_BACKSPACE) {
                if (input_len > 0) {
                    input_len--;
                    input[input_len] = '\0';
                }
            } else if (evt.character >= 0x20 && evt.character < 0x7F) {
                if (input_len < maxlen - 1 && input_len < 126) {
                    input[input_len] = evt.character;
                    input_len++;
                    input[input_len] = '\0';
                }
            }
        }

        /* Mouse */
        int16_t mx = mouse.x, my = mouse.y;
        uint8_t btns = mouse.buttons;
        bool pressed = (btns & MOUSE_LEFT) && !(prev_buttons & MOUSE_LEFT);
        prev_buttons = btns;

        if (pressed) {
            if (ui_contains(ok_btn, mx, my)) {
                confirmed = 1;
                done = 1;
            }
            if (ui_contains(cancel_btn, mx, my)) {
                done = 1;
            }
        }

        /* Render */
        gfx2d_cursor_hide();
        ui_draw_shadow(dialog, COLOR_TEXT, 2);
        ui_draw_panel(dialog, COLOR_WINDOW_BG, true, true);
        ui_draw_titlebar(tbar, "Input", true);

        ui_rect_t prompt_area =
            ui_rect((int16_t)(dx + 10), (int16_t)(tbar.y + tbar.h + 8), (uint16_t)(dw - 20), 16);
        ui_draw_label(prompt_area, prompt, COLOR_BLACK, UI_ALIGN_LEFT);

        ui_rect_t field =
            ui_rect((int16_t)(dx + 10), (int16_t)(prompt_area.y + 22), (uint16_t)(dw - 20), 20);
        ui_draw_textfield(field, input, input_len);

        ui_draw_button(ok_btn, "OK", true);
        ui_draw_button(cancel_btn, "Cancel", false);
        gfx2d_draw_cursor();
        gfx2d_flip();
        process_yield();
    }

    if (confirmed && input_len > 0) {
        int i = 0;
        while (i < input_len && i < maxlen - 1) {
            result[i] = input[i];
            i++;
        }
        result[i] = '\0';
    }
    gfx2d_shared_writer_end(writer_lease);
    return confirmed && input_len > 0;
}

/* Message Dialog - modal OK dialog */

static const char *g2d_message_next_line(const char *p, int max_chars, char *out, int out_cap) {
    int len = 0;
    int last_space = -1;
    const char *scan;

    if (!p) {
        if (out && out_cap > 0)
            out[0] = '\0';
        return p;
    }

    if (*p == '\n') {
        if (out && out_cap > 0)
            out[0] = '\0';
        return p + 1;
    }

    scan = p;
    while (*scan && *scan != '\n' && len < max_chars && len < out_cap - 1) {
        if (*scan == ' ' || *scan == '\t')
            last_space = len;
        len++;
        scan++;
    }

    if (*scan && *scan != '\n' && len >= max_chars && last_space > 0) {
        len = last_space;
        scan = p + last_space;
        while (*scan == ' ' || *scan == '\t')
            scan++;
    }

    if (out && out_cap > 0) {
        int i;
        for (i = 0; i < len && i < out_cap - 1; i++)
            out[i] = p[i];
        out[i] = '\0';
    }

    if (*scan == '\n')
        return scan + 1;
    return scan;
}

static int g2d_message_count_lines(const char *message, int max_chars) {
    int lines = 0;
    const char *p = message;
    char sink[2];

    if (!message || !message[0])
        return 1;

    while (*p) {
        const char *next = g2d_message_next_line(p, max_chars, sink, sizeof(sink));
        lines++;
        if (next <= p) {
            p++;
        } else {
            p = next;
        }
    }

    if (lines < 1)
        lines = 1;
    return lines;
}

void gfx2d_message_dialog(const char *message) {
    if (!message)
        return;

    int writer_lease = gfx2d_shared_writer_begin();

    int sw = gfx2d_width();
    int sh = gfx2d_height();
    int16_t dw = 300;
    if (sw > 360) {
        int want = sw - 120;
        if (want > 520)
            want = 520;
        if (want < 300)
            want = 300;
        dw = (int16_t)want;
    }

    int text_w = dw - 20;
    int char_w = 8;
    int max_chars = text_w / char_w;
    if (max_chars < 1)
        max_chars = 1;

    int lines = g2d_message_count_lines(message, max_chars);

    int line_h = gfx2d_text_height(GFX2D_FONT_NORMAL) + 2;
    int text_h = lines * line_h;

    int16_t dh = (int16_t)(20 + 30 + text_h + 18);
    if (dh < 110)
        dh = 110;
    {
        int max_h = sh - 80;
        if (max_h > 240)
            max_h = 240;
        if (max_h < 110)
            max_h = 110;
        if (dh > max_h)
            dh = (int16_t)max_h;
    }

    int16_t dx = (int16_t)((sw - dw) / 2);
    int16_t dy = (int16_t)((sh - dh) / 2);

    ui_rect_t dialog = ui_rect(dx, dy, (uint16_t)dw, (uint16_t)dh);
    ui_rect_t body = dialog;
    ui_rect_t tbar = ui_cut_top(&body, 20);
    ui_rect_t btn_row = ui_cut_bottom(&body, 30);
    ui_rect_t msg_area = ui_pad(body, 8);

    ui_rect_t ok_btn = ui_rect((int16_t)(dx + dw / 2 - 35), (int16_t)(btn_row.y + 5), 70, 20);

    int visible_lines = msg_area.h / line_h;
    if (visible_lines < 1)
        visible_lines = 1;
    int max_scroll = lines - visible_lines;
    if (max_scroll < 0)
        max_scroll = 0;
    int scroll_line = 0;

    int done = 0;
    uint8_t prev_buttons = mouse.buttons;

    while (!done) {
        key_event_t evt;
        while (keyboard_read_event(&evt)) {
            if (!evt.pressed)
                continue;
            if (evt.scancode == FDLG_SC_ESCAPE || evt.scancode == FDLG_SC_ENTER)
                done = 1;
            else if (evt.scancode == FDLG_SC_ARROW_UP) {
                if (scroll_line > 0)
                    scroll_line--;
            } else if (evt.scancode == FDLG_SC_ARROW_DOWN) {
                if (scroll_line < max_scroll)
                    scroll_line++;
            } else if (evt.scancode == FDLG_SC_PAGE_UP) {
                scroll_line -= visible_lines;
                if (scroll_line < 0)
                    scroll_line = 0;
            } else if (evt.scancode == FDLG_SC_PAGE_DOWN) {
                scroll_line += visible_lines;
                if (scroll_line > max_scroll)
                    scroll_line = max_scroll;
            }
        }

        if (mouse.scroll_z != 0) {
            scroll_line -= (int)mouse.scroll_z;
            if (scroll_line < 0)
                scroll_line = 0;
            if (scroll_line > max_scroll)
                scroll_line = max_scroll;
            mouse.scroll_z = 0;
        }

        int16_t mx = mouse.x, my = mouse.y;
        uint8_t btns = mouse.buttons;
        bool pressed = (btns & MOUSE_LEFT) && !(prev_buttons & MOUSE_LEFT);
        prev_buttons = btns;

        if (pressed && ui_contains(ok_btn, mx, my))
            done = 1;

        gfx2d_cursor_hide();
        ui_draw_shadow(dialog, COLOR_TEXT, 2);
        ui_draw_panel(dialog, COLOR_WINDOW_BG, true, true);
        ui_draw_titlebar(tbar, "Message", true);

        if (msg_area.h > 0) {
            gfx2d_clip_set(msg_area.x, msg_area.y, msg_area.w, msg_area.h);
            {
                const char *p = message;
                int line_idx = 0;
                int drawn = 0;
                int y0 = msg_area.y;
                char line[256];

                if (lines <= visible_lines) {
                    int spare = visible_lines - lines;
                    if (spare > 0)
                        y0 += (spare * line_h) / 2;
                }

                while (*p && line_idx < scroll_line) {
                    const char *next = g2d_message_next_line(p, max_chars, line, (int)sizeof(line));
                    if (next <= p)
                        p++;
                    else
                        p = next;
                    line_idx++;
                }

                while (*p && drawn < visible_lines) {
                    const char *next = g2d_message_next_line(p, max_chars, line, (int)sizeof(line));
                    gfx2d_text(msg_area.x, y0 + drawn * line_h, line, COLOR_BLACK,
                               GFX2D_FONT_NORMAL);
                    if (next <= p)
                        p++;
                    else
                        p = next;
                    drawn++;
                }
            }
            gfx2d_clip_clear();
        }
        ui_draw_button(ok_btn, "OK", true);
        gfx2d_draw_cursor();
        gfx2d_flip();
        process_yield();
    }
    gfx2d_shared_writer_end(writer_lease);
}

/* Popup Menu - modal context menu, returns selected index or -1 */

int gfx2d_popup_menu(int x, int y, const char **items, int count) {
    if (!items || count <= 0)
        return -1;
    if (count > 16)
        count = 16;

    int writer_lease = gfx2d_shared_writer_begin();
    serial_printf("[gfx2d] popup input ready\n");

    int item_h = 18;
    int pad = 4;
    int max_w = 60;

    /* Measure widths */
    int i;
    for (i = 0; i < count; i++) {
        int tw = gfx2d_text_width(items[i], 1) + pad * 4;
        if (tw > max_w)
            max_w = tw;
    }

    int menu_w = max_w;
    int menu_h = count * item_h + pad * 2;
    int msw = gfx2d_width();
    int msh = gfx2d_height();

    /* Clamp to screen */
    if (x + menu_w > msw)
        x = msw - menu_w;
    if (y + menu_h > msh)
        y = msh - menu_h;
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;

    int hover = -1;
    int selected = -1;
    uint8_t prev_buttons = mouse.buttons;

    while (selected < 0) {
        key_event_t evt;
        while (keyboard_read_event(&evt)) {
            if (!evt.pressed)
                continue;
            if (evt.scancode == FDLG_SC_ESCAPE) {
                selected = -2;
                break;
            }
            if (evt.scancode == FDLG_SC_ENTER && hover >= 0) {
                selected = hover;
                break;
            }
            if (evt.scancode == FDLG_SC_ARROW_UP) {
                hover--;
                if (hover < 0)
                    hover = count - 1;
            }
            if (evt.scancode == FDLG_SC_ARROW_DOWN) {
                hover++;
                if (hover >= count)
                    hover = 0;
            }
        }
        if (selected == -2) {
            selected = -1;
            break;
        }

        int mx = mouse.x, my = mouse.y;
        uint8_t btns = mouse.buttons;
        bool pressed = (btns & MOUSE_LEFT) && !(prev_buttons & MOUSE_LEFT);
        prev_buttons = btns;

        /* Update hover from mouse position */
        if (mx >= x && mx < x + menu_w && my >= y + pad && my < y + menu_h - pad) {
            hover = (my - y - pad) / item_h;
            if (hover >= count)
                hover = count - 1;
        }

        if (pressed) {
            if (mx >= x && mx < x + menu_w && my >= y + pad && my < y + menu_h - pad) {
                selected = (my - y - pad) / item_h;
                if (selected >= count)
                    selected = count - 1;
            } else {
                /* Clicked outside */
                selected = -1;
                break;
            }
        }

        /* Render */
        gfx2d_cursor_hide();

        /* Shadow */
        gfx2d_rect_fill(x + 2, y + 2, menu_w, menu_h, 0x00404040);
        /* Background */
        gfx2d_rect_fill(x, y, menu_w, menu_h, COLOR_WINDOW_BG);
        gfx2d_rect(x, y, menu_w, menu_h, COLOR_BORDER);

        for (i = 0; i < count; i++) {
            int iy = y + pad + i * item_h;
            if (i == hover) {
                gfx2d_rect_fill(x + 1, iy, menu_w - 2, item_h, COLOR_BUTTON);
                gfx2d_text(x + pad * 2, iy + 3, items[i], COLOR_TEXT_LIGHT, 1);
            } else {
                gfx2d_text(x + pad * 2, iy + 3, items[i], COLOR_BLACK, 1);
            }
        }

        gfx2d_draw_cursor();
        gfx2d_flip();
        process_yield();
    }
    gfx2d_shared_writer_end(writer_lease);
    return selected;
}

void gfx2d_tooltip(int x, int y, const char *text) {
    if (!text || !text[0])
        return;

    int sw = gfx2d_width();
    int sh = gfx2d_height();
    int tw = gfx2d_text_width(text, GFX2D_FONT_NORMAL);
    int th = gfx2d_text_height(GFX2D_FONT_NORMAL);
    int pad = 4;
    int bw = tw + pad * 2;
    int bh = th + pad * 2;

    if (x + bw > sw)
        x = sw - bw;
    if (y + bh > sh)
        y = sh - bh;
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;

    gfx2d_rect_fill_alpha(x, y, bw, bh, 0xC0000000u);
    gfx2d_rect(x, y, bw, bh, 0x00FFFFFFu);
    gfx2d_text(x + pad, y + pad, text, 0x00FFFFFFu, GFX2D_FONT_NORMAL);
}
