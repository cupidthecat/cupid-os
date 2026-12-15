/**
 * @file graphics.cc
 * @brief Draw clipped shapes and text on the current graphics target.
 *
 * Both drawing APIs share a screen buffer, surface target and clip rectangle.
 * Shapes, gradients, text, blits and flood fill use the active target. The
 * surface pool and ownership rules live in gfx2d.cc.
 */

#include "graphics.h"
#include "font_8x8.h"
#include "fontsys.h"
#include "gfx2d.h"
#include "simd.h"
#include "string.h"
#include "vga.h"

static int g2d_clip_active;
static int g2d_clip_x, g2d_clip_y, g2d_clip_w, g2d_clip_h;

/* Blend mode state */
static int g2d_blend_mode_val = GFX2D_BLEND_NORMAL;

static uint32_t *g2d_fb;
static uint32_t *g2d_active_fb;
static int g2d_active_w = VGA_GFX_WIDTH;
static int g2d_active_h = VGA_GFX_HEIGHT;

void gfx_init(void) {
    g2d_fb = vga_get_framebuffer();
}

void gfx_set_framebuffer(uint32_t *new_fb) {
    g2d_fb = new_fb;
}

uint32_t *gfx_screen_framebuffer(void) {
    return g2d_fb;
}

void gfx2d_set_framebuffer(uint32_t *new_fb) {
    gfx_set_framebuffer(new_fb);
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

void gfx2d_surface_set_active(int handle) {
    int w, h;
    uint32_t *pixels = gfx2d_surface_data(handle, &w, &h);
    if (!pixels)
        return;
    g2d_active_fb = pixels;
    g2d_active_w = w;
    g2d_active_h = h;
}

void gfx2d_surface_unset_active(void) {
    g2d_active_fb = NULL;
    g2d_active_w = VGA_GFX_WIDTH;
    g2d_active_h = VGA_GFX_HEIGHT;
}

/* Intersect a span with inclusive bounds. Only add the extent after
 * ruling out an empty span or a sum past the end of the target. */
static bool gfx_clip_span(int start, int length, int *lo, int *hi) {
    if (length <= 0 || start > *hi)
        return false;
    if (start > *lo)
        *lo = start;
    if (start <= *hi - length)
        *hi = start + length - 1;
    return *lo <= *hi;
}

static void gfx_clip_bounds(int *x1, int *y1, int *x2, int *y2) {
    *x1 = 0;
    *y1 = 0;
    *x2 = g2d_active_w - 1;
    *y2 = g2d_active_h - 1;
    if (g2d_clip_active &&
        (!gfx_clip_span(g2d_clip_x, g2d_clip_w, x1, x2) ||
         !gfx_clip_span(g2d_clip_y, g2d_clip_h, y1, y2))) {
        *x2 = -1;
        *y2 = -1;
    }
}

static bool gfx_clip_rect(int x, int y, int w, int h, int *x1, int *y1, int *x2, int *y2) {
    gfx_clip_bounds(x1, y1, x2, y2);
    return *x1 <= *x2 && *y1 <= *y2 &&
           gfx_clip_span(x, w, x1, x2) && gfx_clip_span(y, h, y1, y2);
}

void gfx_plot_pixel(int16_t x, int16_t y, uint32_t color) {
    uint32_t *dst = gfx2d_get_active_fb();
    int width = g2d_active_w;
    int clip_x1, clip_y1, clip_x2, clip_y2;
    gfx_clip_bounds(&clip_x1, &clip_y1, &clip_x2, &clip_y2);
    if (x < clip_x1 || x > clip_x2 || y < clip_y1 || y > clip_y2)
        return;
    dst[(int32_t)y * width + (int32_t)x] = color;
}

void gfx_draw_hline(int16_t x, int16_t y, uint16_t w, uint32_t color) {
    gfx2d_hline(x, y, w, color);
}

void gfx_draw_vline(int16_t x, int16_t y, uint16_t h, uint32_t color) {
    gfx2d_vline(x, y, h, color);
}

void gfx_draw_line(int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint32_t color) {
    int16_t dx = x2 - x1;
    int16_t dy = y2 - y1;
    int16_t sx = (dx >= 0) ? 1 : -1;
    int16_t sy = (dy >= 0) ? 1 : -1;
    if (dx < 0)
        dx = (int16_t)-dx;
    if (dy < 0)
        dy = (int16_t)-dy;

    int16_t err = dx - dy;

    for (;;) {
        gfx_plot_pixel(x1, y1, color);
        if (x1 == x2 && y1 == y2)
            break;
        int16_t e2 = (int16_t)(err * 2);
        if (e2 > -dy) {
            err = (int16_t)(err - dy);
            x1 = (int16_t)(x1 + sx);
        }
        if (e2 < dx) {
            err = (int16_t)(err + dx);
            y1 = (int16_t)(y1 + sy);
        }
    }
}

void gfx_draw_rect(int16_t x, int16_t y, uint16_t w, uint16_t h, uint32_t color) {
    gfx_draw_hline(x, y, w, color);
    gfx_draw_hline(x, (int16_t)(y + (int16_t)h - 1), w, color);
    gfx_draw_vline(x, y, h, color);
    gfx_draw_vline((int16_t)(x + (int16_t)w - 1), y, h, color);
}

void gfx_fill_rect(int16_t x, int16_t y, uint16_t w, uint16_t h, uint32_t color) {
    gfx2d_rect_fill(x, y, w, h, color);
}

void gfx_draw_char(int16_t x, int16_t y, char c, uint32_t color) {
    /* TTF default active? Forward through gfx2d's TTF-aware char path. */
    if (fontsys_get_os_default_face() >= 0) {
        char buf[2] = {c, 0};
        gfx2d_text((int)x, (int)y, buf, color, GFX2D_FONT_NORMAL);
        return;
    }
    uint32_t *dst = gfx2d_get_active_fb();
    int width = g2d_active_w;
    int height = g2d_active_h;
    int clip_x1, clip_y1, clip_x2, clip_y2;
    uint8_t idx = (uint8_t)c;
    if (idx >= 128U)
        idx = 0U;
    const uint8_t *glyph = font_8x8[idx];
    gfx_clip_bounds(&clip_x1, &clip_y1, &clip_x2, &clip_y2);

    /* Fast path: character entirely within current clip bounds. */
    if ((int)x >= clip_x1 && (int)x + FONT_W - 1 <= clip_x2 && (int)y >= clip_y1 &&
        (int)y + FONT_H - 1 <= clip_y2) {
        for (int row = 0; row < FONT_H; row++) {
            uint8_t bits = glyph[row];
            if (!bits)
                continue;
            uint32_t *rp = dst + (uint32_t)((int)y + row) * (uint32_t)width + (uint32_t)x;
            for (int col = 0; col < FONT_W; col++) {
                if (bits & (0x80U >> (unsigned)col))
                    rp[col] = color;
            }
        }
        return;
    }
    /* Slow path: clip per pixel for edge characters */
    for (int row = 0; row < FONT_H; row++) {
        int py = (int)y + row;
        if (py < clip_y1 || py > clip_y2 || py < 0 || py >= height)
            continue;
        uint8_t bits = glyph[row];
        if (!bits)
            continue;
        uint32_t *rp = dst + (uint32_t)py * (uint32_t)width;
        for (int col = 0; col < FONT_W; col++) {
            if (bits & (0x80U >> (unsigned)col)) {
                int px = (int)x + col;
                if (px >= clip_x1 && px <= clip_x2 && px >= 0 && px < width)
                    rp[px] = color;
            }
        }
    }
}

void gfx_draw_text(int16_t x, int16_t y, const char *text, uint32_t color) {
    if (fontsys_get_os_default_face() >= 0) {
        gfx2d_text((int)x, (int)y, text, color, GFX2D_FONT_NORMAL);
        return;
    }
    int16_t cx = x;
    while (*text) {
        gfx_draw_char(cx, y, *text, color);
        cx = (int16_t)(cx + FONT_W);
        text++;
    }
}

uint16_t gfx_text_width(const char *text) {
    if (fontsys_get_os_default_face() >= 0) {
        return (uint16_t)gfx2d_text_width(text, GFX2D_FONT_NORMAL);
    }
    uint16_t len = 0;
    while (*text) {
        len++;
        text++;
    }
    return (uint16_t)(len * (uint16_t)FONT_W);
}

void gfx_draw_char_scaled(int16_t x, int16_t y, char c, uint32_t color, int scale) {
    if (scale <= 1) {
        gfx_draw_char(x, y, c, color);
        return;
    }

    uint8_t idx = (uint8_t)c;
    if (idx >= 128U)
        idx = 0U;
    const uint8_t *glyph = font_8x8[idx];

    for (int row = 0; row < FONT_H; row++) {
        uint8_t bits = glyph[row];
        for (int col = 0; col < FONT_W; col++) {
            if (bits & (0x80U >> (unsigned)col)) {
                gfx_fill_rect((int16_t)(x + (int16_t)(col * scale)),
                              (int16_t)(y + (int16_t)(row * scale)), (uint16_t)scale,
                              (uint16_t)scale, color);
            }
        }
    }
}

void gfx_draw_text_scaled(int16_t x, int16_t y, const char *text, uint32_t color, int scale) {
    int16_t cx = x;
    int cw = (scale <= 1) ? FONT_W : FONT_W * scale;
    while (*text) {
        gfx_draw_char_scaled(cx, y, *text, color, scale);
        cx = (int16_t)(cx + (int16_t)cw);
        text++;
    }
}

void gfx_draw_3d_rect(int16_t x, int16_t y, uint16_t w, uint16_t h, bool raised) {
    uint32_t light = raised ? COLOR_TEXT_LIGHT : COLOR_TEXT;
    uint32_t dark = raised ? COLOR_TEXT : COLOR_TEXT_LIGHT;
    gfx_draw_hline(x, y, w, light);
    gfx_draw_vline(x, y, h, light);
    gfx_draw_hline(x, (int16_t)(y + (int16_t)h - 1), w, dark);
    gfx_draw_vline((int16_t)(x + (int16_t)w - 1), y, h, dark);
}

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
        if ((uint32_t)x - (uint32_t)g2d_clip_x >= (uint32_t)g2d_clip_w)
            return;
        if ((uint32_t)y - (uint32_t)g2d_clip_y >= (uint32_t)g2d_clip_h)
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
        if ((uint32_t)x - (uint32_t)g2d_clip_x >= (uint32_t)g2d_clip_w)
            return;
        if ((uint32_t)y - (uint32_t)g2d_clip_y >= (uint32_t)g2d_clip_h)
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

static void g2d_fill32(uint32_t *dst, int n, uint32_t color) {
    if (n <= 0)
        return;
    simd_memset32(dst, color, (uint32_t)n);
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
    int x1, y1, x2, y2;
    gfx_clip_bounds(&x1, &y1, &x2, &y2);
    if (y < y1 || y > y2 || !gfx_clip_span(x, w, &x1, &x2))
        return;
    g2d_fill32(gfx2d_get_active_fb() + y * g2d_active_w + x1, x2 - x1 + 1, color);
}

void gfx2d_vline(int x, int y, int h, uint32_t color) {
    int x1, y1, x2, y2;
    gfx_clip_bounds(&x1, &y1, &x2, &y2);
    if (x < x1 || x > x2 || !gfx_clip_span(y, h, &y1, &y2))
        return;
    uint32_t *pixels = gfx2d_get_active_fb();
    for (int row = y1; row <= y2; row++)
        pixels[row * g2d_active_w + x] = color;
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
    uint32_t *fb = gfx2d_get_active_fb();
    int fb_w = g2d_active_w;
    if (!gfx_clip_rect(x, y, w, h, &x1, &y1, &x2, &y2))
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
    uint32_t *fb = gfx2d_get_active_fb();
    int fb_w = g2d_active_w;
    uint32_t rgb = argb & 0x00FFFFFFu;
    uint32_t ia = 255u - a;
    /* Pre-clip */
    int x1, x2, y1, y2;
    if (!gfx_clip_rect(x, y, w, h, &x1, &y1, &x2, &y2))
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
    uint32_t *fb = gfx2d_get_active_fb();
    int fb_w = g2d_active_w;
    if (!gfx_clip_rect(x, y, w, h, &x1, &y1, &x2, &y2))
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
    uint32_t *fb = gfx2d_get_active_fb();
    int fb_w = g2d_active_w;

    if (!gfx_clip_rect(x, y, w, h, &x1, &y1, &x2, &y2))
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

    uint32_t *fb = gfx2d_get_active_fb();
    int fb_w = g2d_active_w;

    /* Pre-clip to avoid per-pixel checks */
    int x1, x2, y1, y2;
    if (!gfx_clip_rect(x, y, w, h, &x1, &y1, &x2, &y2))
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

void gfx2d_clip_set(int x, int y, int w, int h) {
    g2d_clip_active = 1;
    g2d_clip_x = x;
    g2d_clip_y = y;
    g2d_clip_w = w > 0 ? w : 0;
    g2d_clip_h = h > 0 ? h : 0;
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
    for (y = 0; y < VGA_GFX_HEIGHT; y++) {
        for (x = 0; x < VGA_GFX_WIDTH; x++) {
            int dx = x - VGA_GFX_WIDTH / 2, dy = y - VGA_GFX_HEIGHT / 2;
            int dist2 = dx * dx + dy * dy;
            int max2 = (VGA_GFX_WIDTH / 2) * (VGA_GFX_WIDTH / 2) + (VGA_GFX_HEIGHT / 2) * (VGA_GFX_HEIGHT / 2);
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
    if (spacing < 2)
        return;
    int peak = spacing < 4 ? 1 : spacing / 4;
    for (i = 0; i < count; i++) {
        uint32_t c = (uint32_t)colors[i];
        int bar_y = y + i * spacing;
        for (row = 0; row < spacing / 2; row++) {
            /* fade in/out */
            int t = (row < peak) ? row : (spacing / 2 - row);
            int alpha = (t * 255) / peak;
            if (alpha > 255)
                alpha = 255;
            uint32_t rc = g2d_blend(c, 0u, (uint32_t)alpha);
            gfx2d_hline(0, bar_y + row, g2d_active_w, rc);
        }
    }
}

void gfx2d_blend_mode(int mode) {
    g2d_blend_mode_val = mode;
}


void gfx2d_surface_blit(int handle, int x, int y) {
    int sw, sh, x1, y1, x2, y2;
    uint32_t *src = gfx2d_surface_data(handle, &sw, &sh);
    if (!src || !gfx_clip_rect(x, y, sw, sh, &x1, &y1, &x2, &y2))
        return;
    src += (y1 - y) * sw + (x1 - x);
    if (g2d_blend_mode_val == GFX2D_BLEND_NORMAL) {
        uint32_t *dst = gfx2d_get_active_fb() + y1 * g2d_active_w + x1;
        simd_blit_rect(dst, src, g2d_active_w, sw, x2 - x1 + 1, y2 - y1 + 1);
        return;
    }
    for (int row = y1; row <= y2; row++) {
        for (int col = x1; col <= x2; col++)
            g2d_put(col, row, src[(row - y1) * sw + (col - x1)]);
    }
}

void gfx2d_surface_blit_alpha(int handle, int x, int y, int alpha) {
    if (alpha <= 0)
        return;
    if (alpha >= 255 && g2d_blend_mode_val == GFX2D_BLEND_NORMAL) {
        gfx2d_surface_blit(handle, x, y);
        return;
    }
    int sw, sh, x1, y1, x2, y2;
    uint32_t *src = gfx2d_surface_data(handle, &sw, &sh);
    if (!src || !gfx_clip_rect(x, y, sw, sh, &x1, &y1, &x2, &y2))
        return;
    uint32_t *fb = gfx2d_get_active_fb();
    uint8_t opacity = (uint8_t)(alpha > 255 ? 255 : alpha);
    for (int row = y1; row <= y2; row++) {
        uint32_t *dst = fb + row * g2d_active_w + x1;
        const uint32_t *pixels = src + (row - y) * sw + (x1 - x);
        simd_blend_row(dst, pixels, x2 - x1 + 1, opacity);
    }
}

void gfx2d_surface_blit_scaled(int handle, int x, int y, int w, int h) {
    int sw, sh, x1, y1, x2, y2;
    uint32_t *src = gfx2d_surface_data(handle, &sw, &sh);
    if (!src || !gfx_clip_rect(x, y, w, h, &x1, &y1, &x2, &y2))
        return;
    if (w == sw && h == sh) {
        gfx2d_surface_blit(handle, x, y);
        return;
    }
    /* Start at the first visible sample. Carry the fractional part
     * instead of multiplying and dividing at every pixel. */
    uint64_t start_x = (uint64_t)(x1 - x) * (uint32_t)sw;
    uint64_t start_y = (uint64_t)(y1 - y) * (uint32_t)sh;
    uint32_t first = (uint32_t)(start_x / (uint32_t)w);
    uint32_t sy = (uint32_t)(start_y / (uint32_t)h);
    uint32_t error_x = (uint32_t)start_x - first * (uint32_t)w;
    uint32_t error_y = (uint32_t)start_y - sy * (uint32_t)h;
    uint32_t step_x = (uint32_t)sw / (uint32_t)w;
    uint32_t step_y = (uint32_t)sh / (uint32_t)h;
    uint32_t rem_x = (uint32_t)sw % (uint32_t)w;
    uint32_t rem_y = (uint32_t)sh % (uint32_t)h;
    uint32_t *fb = gfx2d_get_active_fb();
    bool direct = g2d_blend_mode_val == GFX2D_BLEND_NORMAL && src != fb;
    uint32_t previous_y = (uint32_t)sh;
    for (int row = y1; row <= y2; row++) {
        uint32_t *out = fb + row * g2d_active_w;
        if (direct && previous_y == sy) {
            simd_memcpy(out + x1, out + x1 - g2d_active_w, (uint32_t)(x2 - x1 + 1) * 4u);
        } else {
            uint32_t sx = first;
            uint32_t fraction = error_x;
            const uint32_t *line = src + sy * (uint32_t)sw;
            for (int col = x1; col <= x2; col++) {
                if (direct)
                    out[col] = line[sx];
                else
                    g2d_put(col, row, line[sx]);
                sx += step_x;
                fraction += rem_x;
                if (fraction >= (uint32_t)w) {
                    fraction -= (uint32_t)w;
                    sx++;
                }
            }
        }
        previous_y = sy;
        sy += step_y;
        error_y += rem_y;
        if (error_y >= (uint32_t)h) {
            error_y -= (uint32_t)h;
            sy++;
        }
    }
}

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

/* Queue one pixel from each neighboring run. A linear index works on
 * surfaces of any height and takes one word per pending run. */
#define FLOOD_STACK_SIZE 4096

void gfx2d_flood_fill(int x, int y, uint32_t color) {
    int x1, y1, x2, y2;
    gfx_clip_bounds(&x1, &y1, &x2, &y2);
    if (x < x1 || x > x2 || y < y1 || y > y2)
        return;

    uint32_t *pixels = gfx2d_get_active_fb();
    int stride = g2d_active_w;
    uint32_t target = pixels[y * stride + x];
    if (target == color)
        return;
    if (g2d_blend_mode_val != GFX2D_BLEND_NORMAL)
        color = g2d_apply_blend(color, target);
    if (target == color)
        return;

    static int pending[FLOOD_STACK_SIZE];
    int count = 0;
    pending[count++] = y * stride + x;
    while (count > 0) {
        int index = pending[--count];
        if (pixels[index] != target)
            continue;
        int row = index / stride;
        uint32_t *line = pixels + row * stride;
        int left = index - row * stride;
        int right = left;
        while (left > x1 && line[left - 1] == target)
            left--;
        while (right < x2 && line[right + 1] == target)
            right++;
        g2d_fill32(line + left, right - left + 1, color);

        for (int dy = -1; dy <= 1; dy += 2) {
            int neighbor = row + dy;
            if (neighbor < y1 || neighbor > y2)
                continue;
            int offset = neighbor * stride;
            bool in_run = false;
            for (int col = left; col <= right; col++) {
                bool matches = pixels[offset + col] == target;
                if (matches && !in_run && count < FLOOD_STACK_SIZE)
                    pending[count++] = offset + col;
                in_run = matches;
            }
        }
    }
}
