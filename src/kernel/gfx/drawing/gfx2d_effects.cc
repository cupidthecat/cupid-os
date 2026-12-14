/**
 * @file gfx2d_effects.cc
 * @brief Render color effects, filters and particle animation.
 *
 * Filters operate on the active screen or surface. The plasma effect
 * and elastic easing share an integer sine approximation. Each particle
 * system tracks positions, velocities and remaining lifetimes.
 */

#include "gfx2d_effects.h"
#include "gfx2d.h"
#include "memory.h"
#include "serial.h"
#include "simd.h"
#include "string.h"

static int clamp255(int v) {
    if (v < 0)
        return 0;
    if (v > 255)
        return 255;
    return v;
}

/* Simple pseudo-RNG (xorshift32) */
static uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

/* Extract RGB */
#define R(c) (int)(((c) >> 16) & 0xFF)
#define G(c) (int)(((c) >> 8) & 0xFF)
#define B(c) (int)((c) & 0xFF)
#define RGB(r, g, b)                                                                               \
    ((uint32_t)(clamp255(r) << 16) | (uint32_t)(clamp255(g) << 8) | (uint32_t)clamp255(b))

void gfx2d_effects_init(void) {
    /* Nothing to initialize currently */
}

/* Blur */

void gfx2d_blur_box(int x, int y, int w, int h, int radius) {
    uint32_t *tmp;
    uint32_t *tmp2;
    uint32_t tmp_size;
    uint32_t *fbuf;
    int fbuf_w;
    int fbuf_h;
    int row;
    int x0;
    int y0;
    int x1;
    int y1;

    if (radius < 1)
        radius = 1;
    if (radius > 8)
        radius = 8;
    if (w <= 0 || h <= 0)
        return;

    fbuf = gfx2d_get_active_fb();
    fbuf_w = gfx2d_width();
    fbuf_h = gfx2d_height();

    x0 = x;
    y0 = y;
    x1 = x + w;
    y1 = y + h;
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > fbuf_w)
        x1 = fbuf_w;
    if (y1 > fbuf_h)
        y1 = fbuf_h;
    if (x1 <= x0 || y1 <= y0)
        return;

    w = x1 - x0;
    h = y1 - y0;

    tmp_size = (uint32_t)w * (uint32_t)h * 4u;
    tmp = (uint32_t *)kmalloc(tmp_size);
    if (!tmp)
        return;

    tmp2 = (uint32_t *)kmalloc(tmp_size);
    if (!tmp2) {
        kfree(tmp);
        return;
    }

    for (row = 0; row < h; row++) {
        simd_memcpy(tmp + (uint32_t)row * (uint32_t)w,
                    fbuf + (uint32_t)(y0 + row) * (uint32_t)fbuf_w + (uint32_t)x0,
                    (uint32_t)w * 4u);
    }

    simd_blur_h_pass(tmp2, tmp, w, h, radius);
    simd_blur_v_pass(tmp, tmp2, w, h, radius);

    for (row = 0; row < h; row++) {
        simd_memcpy(fbuf + (uint32_t)(y0 + row) * (uint32_t)fbuf_w + (uint32_t)x0,
                    tmp + (uint32_t)row * (uint32_t)w, (uint32_t)w * 4u);
    }

    kfree(tmp2);
    kfree(tmp);
}

void gfx2d_blur_box_surface(int surf_handle, int radius) {
    /* Temporarily set surface active, blur, restore */
    gfx2d_surface_set_active(surf_handle);
    gfx2d_blur_box(0, 0, gfx2d_width(), gfx2d_height(), radius);
    gfx2d_surface_unset_active();
}

void gfx2d_blur_gaussian(int x, int y, int w, int h, int radius) {
    /* 3-pass box blur approximates gaussian */
    gfx2d_blur_box(x, y, w, h, radius);
    gfx2d_blur_box(x, y, w, h, radius);
    gfx2d_blur_box(x, y, w, h, radius);
}

void gfx2d_blur_motion(int x, int y, int w, int h, int angle, int distance) {
    int row, col, i;
    uint32_t *tmp;
    uint32_t tmp_size;
    int dx_step, dy_step;

    if (distance < 1)
        distance = 1;
    if (distance > 16)
        distance = 16;
    if (w <= 0 || h <= 0)
        return;

    /* Direction vector (simplified: 8 primary directions) */
    angle = ((angle % 360) + 360) % 360;
    if (angle < 23 || angle >= 338) {
        dx_step = 1;
        dy_step = 0;
    } else if (angle < 68) {
        dx_step = 1;
        dy_step = 1;
    } else if (angle < 113) {
        dx_step = 0;
        dy_step = 1;
    } else if (angle < 158) {
        dx_step = -1;
        dy_step = 1;
    } else if (angle < 203) {
        dx_step = -1;
        dy_step = 0;
    } else if (angle < 248) {
        dx_step = -1;
        dy_step = -1;
    } else if (angle < 293) {
        dx_step = 0;
        dy_step = -1;
    } else {
        dx_step = 1;
        dy_step = -1;
    }

    tmp_size = (uint32_t)w * (uint32_t)h * 4u;
    tmp = (uint32_t *)kmalloc(tmp_size);
    if (!tmp)
        return;

    /* Read source */
    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++)
            tmp[(uint32_t)row * (uint32_t)w + (uint32_t)col] = gfx2d_getpixel(x + col, y + row);

    /* Average along motion direction */
    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            int sr = 0, sg = 0, sb = 0, cnt = 0;
            for (i = -distance; i <= distance; i++) {
                int sc = col + i * dx_step;
                int sr2 = row + i * dy_step;
                if (sc < 0 || sc >= w || sr2 < 0 || sr2 >= h)
                    continue;
                uint32_t px = tmp[(uint32_t)sr2 * (uint32_t)w + (uint32_t)sc];
                sr += R(px);
                sg += G(px);
                sb += B(px);
                cnt++;
            }
            if (cnt > 0) {
                sr /= cnt;
                sg /= cnt;
                sb /= cnt;
            }
            gfx2d_pixel(x + col, y + row, RGB(sr, sg, sb));
        }
    }

    kfree(tmp);
}

/* Color Manipulation */

void gfx2d_brightness(int x, int y, int w, int h, int amount) {
    int row, col;
    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            uint32_t px = gfx2d_getpixel(x + col, y + row);
            int r = R(px) + amount;
            int g = G(px) + amount;
            int b = B(px) + amount;
            gfx2d_pixel(x + col, y + row, RGB(r, g, b));
        }
    }
}

void gfx2d_contrast(int x, int y, int w, int h, int amount) {
    int row, col;
    /* Contrast factor: (259 * (amount + 255)) / (255 * (259 - amount)) */
    /* Scaled to 256 for integer math */
    int factor;
    int denom = 255 * (259 - amount);
    if (denom == 0)
        denom = 1;
    factor = (259 * (amount + 255) * 256) / denom;

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            uint32_t px = gfx2d_getpixel(x + col, y + row);
            int r = ((R(px) - 128) * factor) / 256 + 128;
            int g = ((G(px) - 128) * factor) / 256 + 128;
            int b = ((B(px) - 128) * factor) / 256 + 128;
            gfx2d_pixel(x + col, y + row, RGB(r, g, b));
        }
    }
}

void gfx2d_saturation(int x, int y, int w, int h, int amount) {
    int row, col;
    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            uint32_t px = gfx2d_getpixel(x + col, y + row);
            int r = R(px), g = G(px), b = B(px);
            /* Luminance (approximate) */
            int lum = (r * 77 + g * 150 + b * 29) >> 8;
            /* Interpolate between gray and original */
            r = lum + ((r - lum) * amount) / 256;
            g = lum + ((g - lum) * amount) / 256;
            b = lum + ((b - lum) * amount) / 256;
            gfx2d_pixel(x + col, y + row, RGB(r, g, b));
        }
    }
}

void gfx2d_hue_shift(int x, int y, int w, int h, int degrees) {
    int row, col;
    /* Simplified hue rotation using matrix approximation:
     *   R' = R*cos + (1-cos)/3 + sqrt(1/3)*sin * (G-B-related)
     * We use a lookup and fixed-point. For simplicity we do channel rotation
     * at 120-degree intervals and blend between.*/

    /* Normalize */
    degrees = ((degrees % 360) + 360) % 360;
    if (degrees == 0)
        return;

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            uint32_t px = gfx2d_getpixel(x + col, y + row);
            int r = R(px), g = G(px), b = B(px);
            int nr, ng, nb;

            if (degrees < 120) {
                /* Blend R->G, G->B, B->R */
                int t = degrees * 256 / 120;
                nr = (r * (256 - t) + b * t) >> 8;
                ng = (g * (256 - t) + r * t) >> 8;
                nb = (b * (256 - t) + g * t) >> 8;
            } else if (degrees < 240) {
                int t = (degrees - 120) * 256 / 120;
                nr = (b * (256 - t) + g * t) >> 8;
                ng = (r * (256 - t) + b * t) >> 8;
                nb = (g * (256 - t) + r * t) >> 8;
            } else {
                int t = (degrees - 240) * 256 / 120;
                nr = (g * (256 - t) + r * t) >> 8;
                ng = (b * (256 - t) + g * t) >> 8;
                nb = (r * (256 - t) + b * t) >> 8;
            }

            gfx2d_pixel(x + col, y + row, RGB(nr, ng, nb));
        }
    }
}

void gfx2d_tint_ex(int x, int y, int w, int h, uint32_t color, int alpha, int mode) {
    int row, col;
    int tr = R(color), tg = G(color), tb = B(color);

    if (alpha < 0)
        alpha = 0;
    if (alpha > 255)
        alpha = 255;

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            uint32_t px = gfx2d_getpixel(x + col, y + row);
            int r = R(px), g = G(px), b = B(px);
            int nr, ng, nb;

            switch (mode) {
                case GFX2D_TINT_MULTIPLY:
                    nr = (r * tr) >> 8;
                    ng = (g * tg) >> 8;
                    nb = (b * tb) >> 8;
                    break;
                case GFX2D_TINT_SCREEN:
                    nr = 255 - (((255 - r) * (255 - tr)) >> 8);
                    ng = 255 - (((255 - g) * (255 - tg)) >> 8);
                    nb = 255 - (((255 - b) * (255 - tb)) >> 8);
                    break;
                case GFX2D_TINT_OVERLAY:
                    nr = r < 128 ? (2 * r * tr) >> 8 : 255 - ((2 * (255 - r) * (255 - tr)) >> 8);
                    ng = g < 128 ? (2 * g * tg) >> 8 : 255 - ((2 * (255 - g) * (255 - tg)) >> 8);
                    nb = b < 128 ? (2 * b * tb) >> 8 : 255 - ((2 * (255 - b) * (255 - tb)) >> 8);
                    break;
                default:
                    nr = tr;
                    ng = tg;
                    nb = tb;
                    break;
            }

            /* Blend with alpha */
            int ia = 255 - alpha;
            nr = (nr * alpha + r * ia) / 255;
            ng = (ng * alpha + g * ia) / 255;
            nb = (nb * alpha + b * ia) / 255;

            gfx2d_pixel(x + col, y + row, RGB(nr, ng, nb));
        }
    }
}

/* Edge Detection & Stylization */

void gfx2d_edges(int x, int y, int w, int h, uint32_t edge_color) {
    int row, col;
    uint32_t *tmp;
    uint32_t tmp_size;

    if (w <= 2 || h <= 2)
        return;

    tmp_size = (uint32_t)w * (uint32_t)h * 4u;
    tmp = (uint32_t *)kmalloc(tmp_size);
    if (!tmp)
        return;

    /* Read source */
    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++)
            tmp[(uint32_t)row * (uint32_t)w + (uint32_t)col] = gfx2d_getpixel(x + col, y + row);

    /* Sobel operator */
    for (row = 1; row < h - 1; row++) {
        for (col = 1; col < w - 1; col++) {
            /* Convert 3x3 neighborhood to grayscale */
            int gray[9];
            int idx = 0;
            int dy, dx;
            int gx, gy, mag;
            for (dy = -1; dy <= 1; dy++) {
                for (dx = -1; dx <= 1; dx++) {
                    uint32_t px = tmp[(uint32_t)(row + dy) * (uint32_t)w + (uint32_t)(col + dx)];
                    gray[idx++] = (R(px) * 77 + G(px) * 150 + B(px) * 29) >> 8;
                }
            }

            /* Sobel Gx = [-1 0 1; -2 0 2; -1 0 1] */
            gx = -gray[0] + gray[2] - 2 * gray[3] + 2 * gray[5] - gray[6] + gray[8];
            /* Sobel Gy = [-1 -2 -1; 0 0 0; 1 2 1] */
            gy = -gray[0] - 2 * gray[1] - gray[2] + gray[6] + 2 * gray[7] + gray[8];

            /* Magnitude (approximate) */
            if (gx < 0)
                gx = -gx;
            if (gy < 0)
                gy = -gy;
            mag = gx + gy;

            if (mag > 128)
                gfx2d_pixel(x + col, y + row, edge_color);
            else
                gfx2d_pixel(x + col, y + row, 0x00000000);
        }
    }

    kfree(tmp);
}

void gfx2d_emboss(int x, int y, int w, int h, int angle) {
    /* Emboss kernel based on angle */
    int kernel[9];
    int row, col;
    uint32_t *tmp;
    uint32_t tmp_size;

    (void)angle; /* Simplified: use standard emboss kernel */

    /* Standard emboss kernel: [-2 -1 0; -1 1 1; 0 1 2] */
    kernel[0] = -2;
    kernel[1] = -1;
    kernel[2] = 0;
    kernel[3] = -1;
    kernel[4] = 1;
    kernel[5] = 1;
    kernel[6] = 0;
    kernel[7] = 1;
    kernel[8] = 2;

    if (w <= 2 || h <= 2)
        return;

    tmp_size = (uint32_t)w * (uint32_t)h * 4u;
    tmp = (uint32_t *)kmalloc(tmp_size);
    if (!tmp)
        return;

    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++)
            tmp[(uint32_t)row * (uint32_t)w + (uint32_t)col] = gfx2d_getpixel(x + col, y + row);

    for (row = 1; row < h - 1; row++) {
        for (col = 1; col < w - 1; col++) {
            int sr = 0, sg = 0, sb = 0;
            int ki = 0;
            int dy, dx;
            for (dy = -1; dy <= 1; dy++) {
                for (dx = -1; dx <= 1; dx++) {
                    uint32_t px = tmp[(uint32_t)(row + dy) * (uint32_t)w + (uint32_t)(col + dx)];
                    sr += R(px) * kernel[ki];
                    sg += G(px) * kernel[ki];
                    sb += B(px) * kernel[ki];
                    ki++;
                }
            }
            /* Offset to center around 128 */
            sr = sr + 128;
            sg = sg + 128;
            sb = sb + 128;
            gfx2d_pixel(x + col, y + row, RGB(sr, sg, sb));
        }
    }

    kfree(tmp);
}

void gfx2d_posterize(int x, int y, int w, int h, int levels) {
    int row, col;
    int step;

    if (levels < 2)
        levels = 2;
    if (levels > 256)
        levels = 256;
    step = 256 / levels;

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            uint32_t px = gfx2d_getpixel(x + col, y + row);
            int r = (R(px) / step) * step;
            int g = (G(px) / step) * step;
            int b = (B(px) / step) * step;
            gfx2d_pixel(x + col, y + row, RGB(r, g, b));
        }
    }
}

/* Convolution Kernel System */

void gfx2d_convolve_3x3(int x, int y, int w, int h, int kernel[9], int divisor) {
    int row, col;
    uint32_t *tmp;
    uint32_t tmp_size;

    if (w <= 2 || h <= 2)
        return;
    if (divisor == 0)
        divisor = 1;

    tmp_size = (uint32_t)w * (uint32_t)h * 4u;
    tmp = (uint32_t *)kmalloc(tmp_size);
    if (!tmp)
        return;

    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++)
            tmp[(uint32_t)row * (uint32_t)w + (uint32_t)col] = gfx2d_getpixel(x + col, y + row);

    for (row = 1; row < h - 1; row++) {
        for (col = 1; col < w - 1; col++) {
            int sr = 0, sg = 0, sb = 0;
            int ki = 0;
            int dy, dx;
            for (dy = -1; dy <= 1; dy++) {
                for (dx = -1; dx <= 1; dx++) {
                    uint32_t px = tmp[(uint32_t)(row + dy) * (uint32_t)w + (uint32_t)(col + dx)];
                    sr += R(px) * kernel[ki];
                    sg += G(px) * kernel[ki];
                    sb += B(px) * kernel[ki];
                    ki++;
                }
            }
            sr /= divisor;
            sg /= divisor;
            sb /= divisor;
            gfx2d_pixel(x + col, y + row, RGB(sr, sg, sb));
        }
    }

    kfree(tmp);
}

void gfx2d_convolve_5x5(int x, int y, int w, int h, int kernel[25], int divisor) {
    int row, col;
    uint32_t *tmp;
    uint32_t tmp_size;

    if (w <= 4 || h <= 4)
        return;
    if (divisor == 0)
        divisor = 1;

    tmp_size = (uint32_t)w * (uint32_t)h * 4u;
    tmp = (uint32_t *)kmalloc(tmp_size);
    if (!tmp)
        return;

    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++)
            tmp[(uint32_t)row * (uint32_t)w + (uint32_t)col] = gfx2d_getpixel(x + col, y + row);

    for (row = 2; row < h - 2; row++) {
        for (col = 2; col < w - 2; col++) {
            int sr = 0, sg = 0, sb = 0;
            int ki = 0;
            int dy, dx;
            for (dy = -2; dy <= 2; dy++) {
                for (dx = -2; dx <= 2; dx++) {
                    uint32_t px = tmp[(uint32_t)(row + dy) * (uint32_t)w + (uint32_t)(col + dx)];
                    sr += R(px) * kernel[ki];
                    sg += G(px) * kernel[ki];
                    sb += B(px) * kernel[ki];
                    ki++;
                }
            }
            sr /= divisor;
            sg /= divisor;
            sb /= divisor;
            gfx2d_pixel(x + col, y + row, RGB(sr, sg, sb));
        }
    }

    kfree(tmp);
}

/* Retro / CRT Effects */

void gfx2d_chromatic_aberration(int x, int y, int w, int h, int offset) {
    int row, col;
    uint32_t *tmp;
    uint32_t tmp_size;

    if (w <= 0 || h <= 0 || offset == 0)
        return;

    tmp_size = (uint32_t)w * (uint32_t)h * 4u;
    tmp = (uint32_t *)kmalloc(tmp_size);
    if (!tmp)
        return;

    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++)
            tmp[(uint32_t)row * (uint32_t)w + (uint32_t)col] = gfx2d_getpixel(x + col, y + row);

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            /* Red channel shifted left */
            int r_col = col - offset;
            /* Blue channel shifted right */
            int b_col = col + offset;
            /* Green stays in place */

            uint32_t g_px = tmp[(uint32_t)row * (uint32_t)w + (uint32_t)col];
            int g = G(g_px);

            int r = 0;
            if (r_col >= 0 && r_col < w)
                r = R(tmp[(uint32_t)row * (uint32_t)w + (uint32_t)r_col]);
            else
                r = R(g_px);

            int b = 0;
            if (b_col >= 0 && b_col < w)
                b = B(tmp[(uint32_t)row * (uint32_t)w + (uint32_t)b_col]);
            else
                b = B(g_px);

            gfx2d_pixel(x + col, y + row, RGB(r, g, b));
        }
    }

    kfree(tmp);
}

void gfx2d_scanlines_ex(int x, int y, int w, int h, int alpha, int pattern) {
    int row, col;

    if (alpha < 0)
        alpha = 0;
    if (alpha > 255)
        alpha = 255;

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            int darken = 0;

            switch (pattern) {
                case GFX2D_SCANLINE_HORIZONTAL:
                    darken = ((row + y) & 1);
                    break;
                case GFX2D_SCANLINE_VERTICAL:
                    darken = ((col + x) & 1);
                    break;
                case GFX2D_SCANLINE_GRID:
                    darken = ((row + y) & 1) || ((col + x) & 1);
                    break;
                case GFX2D_SCANLINE_APERTURE:
                    darken = (((row + y) % 3) == 0) || (((col + x) % 3) == 0);
                    break;
                default:
                    darken = ((row + y) & 1);
                    break;
            }

            if (darken) {
                uint32_t px = gfx2d_getpixel(x + col, y + row);
                int r = (R(px) * (255 - alpha)) / 255;
                int g = (G(px) * (255 - alpha)) / 255;
                int b = (B(px) * (255 - alpha)) / 255;
                gfx2d_pixel(x + col, y + row, RGB(r, g, b));
            }
        }
    }
}

void gfx2d_noise(int x, int y, int w, int h, int intensity, uint32_t seed) {
    int row, col;
    uint32_t rng = seed;

    if (intensity < 0)
        intensity = 0;
    if (intensity > 255)
        intensity = 255;
    if (rng == 0)
        rng = 0x12345678;

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            uint32_t px = gfx2d_getpixel(x + col, y + row);
            int noise_val = (int)(xorshift32(&rng) & 0xFF) - 128;
            noise_val = (noise_val * intensity) / 256;

            int r = R(px) + noise_val;
            int g = G(px) + noise_val;
            int b = B(px) + noise_val;
            gfx2d_pixel(x + col, y + row, RGB(r, g, b));
        }
    }
}

/* Color selection and overlays */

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
            gfx2d_pixel(x + col, y + row, gfx2d_color_hsv(hue, ps, pv));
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
            gfx2d_pixel_alpha(px, py, ((uint32_t)a << 24) | (color & 0x00FFFFFFu));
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
            gfx2d_pixel_alpha(px, py, ((uint32_t)a << 24) | (color & 0x00FFFFFFu));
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
            gfx2d_pixel_alpha(sh_x + col, sh_y + row, (a << 24) | rgb);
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
                    gfx2d_pixel(x + col, y + row, c);
            }
            break;
        case GFX2D_DITHER_VLINES:
            for (row = 0; row < h; row++)
                for (col = 0; col < w; col++)
                    gfx2d_pixel(x + col, y + row, (col & 1) ? c2 : c1);
            break;
        case GFX2D_DITHER_DIAGONAL:
            for (row = 0; row < h; row++)
                for (col = 0; col < w; col++)
                    gfx2d_pixel(x + col, y + row, (((row + col) & 3) == 0) ? c2 : c1);
            break;
        default: /* GFX2D_DITHER_CHECKER */
            for (row = 0; row < h; row++)
                for (col = 0; col < w; col++)
                    gfx2d_pixel(x + col, y + row, ((row + col) & 1) ? c2 : c1);
            break;
    }
}

void gfx2d_scanlines(int x, int y, int w, int h, int alpha) {
    int x1 = x;
    int y1 = y;
    int x2 = x + w;
    int y2 = y + h;
    uint32_t *fb = gfx2d_get_active_fb();
    int fb_w = gfx2d_width();
    int fb_h = gfx2d_height();

    if (gfx2d_clip_is_active()) {
        int clip_x, clip_y, clip_w, clip_h;
        gfx2d_clip_get(&clip_x, &clip_y, &clip_w, &clip_h);
        if (x1 < clip_x)
            x1 = clip_x;
        if (y1 < clip_y)
            y1 = clip_y;
        if (x2 > clip_x + clip_w)
            x2 = clip_x + clip_w;
        if (y2 > clip_y + clip_h)
            y2 = clip_y + clip_h;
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

void gfx2d_pixelate(int x, int y, int w, int h, int block_size) {
    int bx, by;
    if (block_size < 2)
        return;
    for (by = y; by < y + h; by += block_size) {
        for (bx = x; bx < x + w; bx += block_size) {
            uint32_t c = gfx2d_getpixel(bx, by);
            int r, c2;
            for (r = 0; r < block_size && by + r < y + h; r++)
                for (c2 = 0; c2 < block_size && bx + c2 < x + w; c2++)
                    gfx2d_pixel(bx + c2, by + r, c);
        }
    }
}

void gfx2d_invert(int x, int y, int w, int h) {
    int row, col;
    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++) {
            uint32_t c = gfx2d_getpixel(x + col, y + row);
            gfx2d_pixel(x + col, y + row, (~c) & 0x00FFFFFFu);
        }
}

void gfx2d_tint(int x, int y, int w, int h, uint32_t color, int alpha) {
    uint32_t argb = ((uint32_t)(alpha & 0xFF) << 24) | (color & 0x00FFFFFFu);
    gfx2d_rect_fill_alpha(x, y, w, h, argb);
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

void gfx2d_plasma(int x, int y, int w, int h, int tick) {
    /* Ultra-optimized plasma: render at 1/4 resolution, scale up 4x */
    uint32_t *fb = gfx2d_get_active_fb();
    int fb_w = gfx2d_width();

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
            gfx2d_pixel(x + col, y + row, ((bx + by) & 1) ? c2 : c1);
        }
    }
}

/* Tweening and easing */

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
        gfx2d_pixel_alpha(sx, sy, argb);
        gfx2d_pixel_alpha(sx + 1, sy, argb); /* 2px wide for visibility */
        gfx2d_pixel_alpha(sx, sy + 1, argb);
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
