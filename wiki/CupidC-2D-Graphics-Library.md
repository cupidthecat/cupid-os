# CupidC 2D Graphics Library (gfx2d)

`gfx2d` is a software-rendered 2D graphics library exposed through CupidC kernel bindings. It supports desktop applications and retro-style visual effects.

---

## Overview

CupidC programs call `gfx2d_*` functions directly. The kernel registers them
in `src/kernel/lang/cupidc/bindings/cupidc_desktop.cc`. The public declarations live in
`src/kernel/gfx/drawing/gfx2d.h`.

| To change | Look under `src/kernel/gfx/` |
| --- | --- |
| Shapes, text, surfaces and fullscreen drawing | `drawing/gfx2d.cc` |
| Color picker, filters, animation and particles | `drawing/gfx2d_effects.cc` |
| Sprite handles, images and bitmap fonts | `assets/gfx2d_assets.cc` |
| Desktop icons and saved positions | `assets/gfx2d_icons.cc` |

The private compiler exposes the 46 bindings that were missing for
`gfxgui_test.cc`. They cover effects, bitmap-font assets, affine transforms,
GUI module initialization, theme persistence, and three built-in theme
accessors. The accessors return pointers to the existing constant theme
objects. The other 43 bindings call their linked kernel implementations
directly. All 107 runnable top-level programs pass private AOT compilation.
The fixed guest frontier runs the graphics test through AOT and JIT, checks
voluntary-exit recovery from nested fullscreen ownership, then reuses that PID
for a second nested owner. The old generation's delayed request must skip it;
a new foreign helper kills it, and a third AOT graphics run reuses the PID and
renders. It requires an exact custom-font pixel, an isolated
blurred-surface pixel with unchanged screen state, and center and off-center
transformed-image pixels. An off-origin point checks a 90-degree rotation and
nonuniform scale, and popping the transform must restore identity. The later
GodSong command waits for its settings line and a popup marker printed after
the popup owns the shared writer and raw keyboard queue. It does not rely on a
timed delay or an earlier graphics diagnostic. The affine inverse retains
the full 32.32 determinant and inverse translation arithmetic in checked
64-bit form. This keeps the identity matrix and representable sub-word
determinants invertible, accepts large determinants when their inverse words
fit, and rejects unrepresentable coefficients or translations.

**Target display:** 640x480, 32-bit XRGB/ARGB framebuffer (VBE/Bochs)

**Color format:** `0xAARRGGBB` (unsigned int, alpha byte enables transparency)

---

## Compiler Improvements (Required)

Graphics programs rely on the following CupidC features:

### `unsigned` types
```c
unsigned int color = 0xFF112233;   // proper full-range color literals
unsigned char alpha = 255;
```

### `typedef`
```c
typedef int Color;
typedef int Sprite;
Color bg = 0x00FFE8F0;
```

### `const`
```c
const int SCREEN_W = 640;
const int SCREEN_H = 480;
```

---

## API Reference

### Screen

```c
void gfx2d_init();                         // initialize library (called by runtime)
void gfx2d_clear(unsigned int color);      // clear framebuffer
void gfx2d_flip();                         // present back buffer to screen
void gfx2d_set_framebuffer(unsigned int *fb); // update backing buffer (advanced)
int  gfx2d_width();                        // returns 640
int  gfx2d_height();                       // returns 480
```

### Pixels & Lines

```c
void     gfx2d_pixel(int x, int y, unsigned int color);
unsigned int gfx2d_getpixel(int x, int y);
void     gfx2d_line(int x1, int y1, int x2, int y2, unsigned int color);
void     gfx2d_hline(int x, int y, int w, unsigned int color);
void     gfx2d_vline(int x, int y, int h, unsigned int color);
```

### Rectangles

```c
void gfx2d_rect(int x, int y, int w, int h, unsigned int color);
void gfx2d_rect_fill(int x, int y, int w, int h, unsigned int color);
void gfx2d_rect_round(int x, int y, int w, int h, int r, unsigned int color);
void gfx2d_rect_round_fill(int x, int y, int w, int h, int r, unsigned int color);
```

### Circles & Ellipses

```c
void gfx2d_circle(int x, int y, int r, unsigned int color);
void gfx2d_circle_fill(int x, int y, int r, unsigned int color);
void gfx2d_ellipse(int x, int y, int rx, int ry, unsigned int color);
void gfx2d_ellipse_fill(int x, int y, int rx, int ry, unsigned int color);
```

### Alpha Blending

Alpha byte: `0x00` = fully transparent, `0xFF` = fully opaque.

```c
void gfx2d_rect_fill_alpha(int x, int y, int w, int h, unsigned int argb);
void gfx2d_pixel_alpha(int x, int y, unsigned int argb);
```

### Gradients

```c
void gfx2d_gradient_h(int x, int y, int w, int h,
                       unsigned int c1, unsigned int c2);  // left->right
void gfx2d_gradient_v(int x, int y, int w, int h,
                       unsigned int c1, unsigned int c2);  // top->bottom
```

### Drop Shadow

```c
// blur: 1-4 (softness level, integer box blur)
void gfx2d_shadow(int x, int y, int w, int h, int blur, unsigned int color);
```

### Dithering

Win95-style pattern fills. Pattern: `0`=checker, `1`=horizontal, `2`=vertical, `3`=diagonal.

```c
void gfx2d_dither_rect(int x, int y, int w, int h,
                        unsigned int c1, unsigned int c2, int pattern);
```

### Scanlines (CRT Effect)

```c
// alpha: 0-255 intensity of scanline overlay
void gfx2d_scanlines(int x, int y, int w, int h, int alpha);
```

### Clipping

All subsequent draw calls are clipped to the set region.

```c
void gfx2d_clip_set(int x, int y, int w, int h);
void gfx2d_clip_clear();
```

### Sprites

Handle-based. Raw binary format: first 8 bytes are `int width, int height`, then `w*h` pixels as ARGB `unsigned int` each.

```c
int  gfx2d_sprite_load(char *path);
void gfx2d_sprite_free(int handle);
void gfx2d_sprite_draw(int handle, int x, int y);
void gfx2d_sprite_draw_alpha(int handle, int x, int y);
void gfx2d_sprite_draw_scaled(int handle, int x, int y, int w, int h);
int  gfx2d_sprite_width(int handle);
int  gfx2d_sprite_height(int handle);
```

### Text & Fonts

Three built-in bitmap fonts: `FONT_SMALL`=0 (6x8), `FONT_NORMAL`=1 (8x8), `FONT_LARGE`=2 (8x16 doubled).

```c
void gfx2d_text(int x, int y, char *str, unsigned int color, int font);
void gfx2d_text_shadow(int x, int y, char *str,
                        unsigned int color, unsigned int shadow, int font);
void gfx2d_text_outline(int x, int y, char *str,
                         unsigned int color, unsigned int outline, int font);
int  gfx2d_text_width(char *str, int font);
int  gfx2d_text_height(int font);
```

### Retro Atmosphere Effects

```c
void gfx2d_vignette(int strength);                         // darkens corners
void gfx2d_pixelate(int x, int y, int w, int h, int block_size);
void gfx2d_invert(int x, int y, int w, int h);
void gfx2d_tint(int x, int y, int w, int h, unsigned int color, int alpha);
```

### Extended Filters

These functions modify the selected screen or surface region in place.
Convolution kernels contain 9 or 25 signed integer weights.

```c
void gfx2d_effects_init();
void gfx2d_blur_box(int x, int y, int w, int h, int radius);
void gfx2d_blur_box_surface(int surface, int radius);
void gfx2d_blur_gaussian(int x, int y, int w, int h, int radius);
void gfx2d_blur_motion(int x, int y, int w, int h, int angle, int distance);
void gfx2d_brightness(int x, int y, int w, int h, int amount);
void gfx2d_contrast(int x, int y, int w, int h, int amount);
void gfx2d_saturation(int x, int y, int w, int h, int amount);
void gfx2d_hue_shift(int x, int y, int w, int h, int degrees);
void gfx2d_tint_ex(int x, int y, int w, int h,
                   unsigned int color, int alpha, int mode);
void gfx2d_edges(int x, int y, int w, int h, unsigned int color);
void gfx2d_emboss(int x, int y, int w, int h, int angle);
void gfx2d_posterize(int x, int y, int w, int h, int levels);
void gfx2d_convolve_3x3(int x, int y, int w, int h,
                        int kernel[9], int divisor);
void gfx2d_convolve_5x5(int x, int y, int w, int h,
                        int kernel[25], int divisor);
void gfx2d_chromatic_aberration(int x, int y, int w, int h, int offset);
void gfx2d_scanlines_ex(int x, int y, int w, int h, int alpha, int pattern);
void gfx2d_noise(int x, int y, int w, int h,
                 int intensity, unsigned int seed);
```

### Bitmap Font Assets

```c
void gfx2d_assets_init();
int  gfx2d_font_load(char *path);
void gfx2d_font_set_default(int handle);
void gfx2d_text_ex(int x, int y, char *text, unsigned int color,
                   int font_handle, int effects);
void gfx2d_font_free(int handle);
```

### Affine Transform Stack

The six matrix words store `a`, `b`, `c`, `d`, `tx`, and `ty` in Cupid's
fixed-point format.

```c
void gfx2d_transform_init();
void gfx2d_push_transform();
void gfx2d_pop_transform();
void gfx2d_reset_transform();
void gfx2d_translate(int dx, int dy);
void gfx2d_rotate(int angle);
void gfx2d_scale(int sx, int sy);
void gfx2d_set_matrix(int matrix[6]);
void gfx2d_get_matrix(int matrix[6]);
void gfx2d_transform_point(int x, int y, int *out_x, int *out_y);
void gfx2d_image_draw_transformed(int handle, int x, int y);
void gfx2d_sprite_draw_transformed(int handle, int x, int y);
void gfx2d_text_transformed(int x, int y, char *text,
                            unsigned int color, int font);
```

Image and sprite drawing resample through the inverse affine matrix. Text
transforms its origin only; its glyphs remain axis-aligned.

### GUI Modules and Themes

The theme accessors return stable pointers to the kernel's constant theme
objects. Pass one of those pointers to `ui_theme_set`.

```c
void gui_widgets_init();
void gui_containers_init();
void gui_menus_init();
void gui_events_init();
void gui_themes_init();
void ui_theme_set(void *theme);
void ui_theme_reset_default();
int  ui_theme_load(char *path);
int  ui_theme_save(char *path);
void *ui_theme_windows95();
void *ui_theme_dark_mode();
void *ui_theme_pastel_dream();
```

### Win95-Style UI Helpers

```c
void gfx2d_bevel(int x, int y, int w, int h, int raised);  // 1=raised, 0=sunken
void gfx2d_panel(int x, int y, int w, int h);              // sunken inset panel
void gfx2d_titlebar(int x, int y, int w, int h,
                     unsigned int c1, unsigned int c2);     // gradient title bar
```

### Demo Scene Effects

Tick-based - pass `uptime_ms()` for animation. No floating point; plasma uses integer sine LUT.

```c
void gfx2d_copper_bars(int y, int count, int spacing, int *colors);
void gfx2d_plasma(int x, int y, int w, int h, int tick);
void gfx2d_checkerboard(int x, int y, int w, int h,
                         int size, unsigned int c1, unsigned int c2);
```

### Blend Modes

Set the global blend mode for all subsequent drawing operations.

```c
void gfx2d_blend_mode(int mode);

// Mode constants:
// GFX2D_BLEND_NORMAL   = 0  (default: source overwrites dest)
// GFX2D_BLEND_ADD      = 1  (additive: src + dst, clamped)
// GFX2D_BLEND_MULTIPLY = 2  (multiply: src * dst / 255)
// GFX2D_BLEND_SCREEN   = 3  (screen: 1 - (1-src)(1-dst))
// GFX2D_BLEND_OVERLAY  = 4  (overlay: combines multiply + screen)
```

### Offscreen Surfaces

Allocate a surface and select it to draw offscreen. Width and height must
be positive. Freeing the active surface returns drawing to the screen.
Blits respect the current clip rectangle, including when scaled or blended.
Scaling uses the nearest source pixel.

```c
int  gfx2d_surface_alloc(int w, int h);      // returns handle 0..7, or -1
void gfx2d_surface_free(int handle);
void gfx2d_surface_fill(int handle, unsigned int color);
void gfx2d_surface_set_active(int handle);   // redirect drawing here
void gfx2d_surface_unset_active();           // back to screen
void gfx2d_surface_blit(int handle, int x, int y);
void gfx2d_surface_blit_alpha(int handle, int x, int y, int alpha);
void gfx2d_surface_blit_scaled(int handle, int x, int y, int w, int h);
```

### Tweening / Easing

Integer-based easing functions for smooth animations. All map `t=0..dur` to `start..end`.

```c
int gfx2d_tween_linear(int t, int start, int end, int dur);
int gfx2d_tween_ease_in_out(int t, int start, int end, int dur);  // smoothstep
int gfx2d_tween_bounce(int t, int start, int end, int dur);       // bounce out
int gfx2d_tween_elastic(int t, int start, int end, int dur);      // elastic wobble
```

**Example:**
```c
int x = gfx2d_tween_bounce(tick % 120, 50, 400, 120);
```

### Particle System

Particle effects support gravity and alpha fadeout.

```c
int  gfx2d_particles_create();    // allocates system, returns handle
void gfx2d_particles_free(int handle);
void gfx2d_particle_emit(int handle, int x, int y,
                          int vx, int vy, unsigned int color, int life);
void gfx2d_particles_update(int handle, int gravity);  // call each frame
void gfx2d_particles_draw(int handle);
int  gfx2d_particles_alive(int handle);  // count of live particles
```

**Example:**
```c
int psys = gfx2d_particles_create();
gfx2d_particle_emit(psys, 320, 240, -2, -4, 0xFF88FF, 60);
// in game loop:
gfx2d_particles_update(psys, 1);  // gravity = 1
gfx2d_particles_draw(psys);
```

### Advanced Drawing Tools

```c
// Quadratic Bezier curve (recursive subdivision)
void gfx2d_bezier(int x0, int y0, int x1, int y1,
                   int x2, int y2, unsigned int color);

// Filled triangle (scanline rasterization)
void gfx2d_tri_fill(int x0, int y0, int x1, int y1,
                     int x2, int y2, unsigned int color);

// Anti-aliased line (Wu's algorithm)
void gfx2d_line_aa(int x0, int y0, int x1, int y1, unsigned int color);

// Fill connected runs within the current surface and clip rectangle.
void gfx2d_flood_fill(int x, int y, unsigned int color);
```

### Fullscreen Mode

Fullscreen mode waits for any in-flight desktop or retained-window writer,
then gives the calling process exclusive access to the shared framebuffer and
gfx2d state. Entry and exit are owner-tagged and may be nested by the same
process. JIT return, process exit, and remote kill release abandoned
ownership before the PID can be reused.

```c
void gfx2d_fullscreen_enter();
void gfx2d_fullscreen_exit();
int  gfx2d_fullscreen_active();  // returns 1 if active
```

Direct drawing, clip, blend, transform, sprite, surface, particle, image, and
font calls share process-wide state. Keep them inside a fullscreen scope or a
retained window paint scope. A pointer returned by `gfx2d_surface_data`,
`gfx2d_image_data`, `fontsys_glyph`, or `fontsys_face_family` remains owned by
its registry and is valid only while that outer scope is held.

Windowed programs should pair `gui_win_begin_paint` with
`gui_win_end_paint`, then call `gui_win_present`. The compatibility
`gui_win_draw_frame` path must be paired with `gui_win_flip`; it holds the
same writer ownership for the complete pair.

### Mouse Cursor

For fullscreen apps that need to render their own cursor.

```c
void gfx2d_draw_cursor();   // draw cursor at current mouse position
void gfx2d_cursor_hide();   // restore pixels under cursor (call before drawing frame)
```

### File Dialogs

Use `file_dialog_open` or `file_dialog_save` in a CupidC program.
Both wait for a choice and return 1 on confirmation, 0 on cancellation
or a negative error code. Reserve 512 bytes for the result. A name can
use up to 127 bytes and the full path can use up to 511. An oversized
path leaves the output unchanged.

```c
int file_dialog_open(char *start, char *result, char *extension);
int file_dialog_save(char *start, char *name, char *result, char *extension);
```

Use an empty extension to see all files. A filter such as `.bmp` also
matches `.BMP`. The dialog lists up to 2,048 entries, with folders first.
Select a folder and press Enter to open it. Choose `..` to go up one level.

```c
int main() {
    char path[512];
    gfx2d_fullscreen_enter();
    gfx2d_init();
    if (file_dialog_open("/home", path, ".bmp") == 1) {
        if (bmp_decode_to_fb(path, 0, 0) == 0) {
            gfx2d_flip();
            sleep_ms(1000);
        }
    }
    gfx2d_fullscreen_exit();
    return 0;
}
```

### BMP Image Support

Load and save standard 24-bit BMP (bitmap) image files. Decodes to/from 32bpp XRGB pixel buffers (`0x00RRGGBB`), compatible with the framebuffer and sprite system.

```c
int bmp_get_info(char *path, void *info);        // read dimensions without loading pixels
int bmp_decode(char *path, int *buffer, int buffer_size);  // decode BMP to XRGB buffer
int bmp_encode(char *path, int *buffer, int width, int height);  // encode XRGB buffer to BMP
int bmp_decode_to_fb(char *path, int x, int y);  // decode BMP directly to framebuffer
int bmp_decode_to_surface_fit(char *path, int sid, int w, int h);  // decode + scale into a gfx2d surface
```

### PNG / JPEG (in-memory codecs)

For images that are already in memory (e.g. fetched over HTTP, embedded
as data, or read with `vfs_read_all`), `png_decode_mem` and
`jpeg_decode_mem` allocate a fresh XRGB pixel buffer that the caller
must `kfree`.

```c
int png_decode_mem (uint8_t *data, uint32_t len,
                    uint32_t **out_pixels, int *out_w, int *out_h);  // 0 / negative
int jpeg_decode_mem(uint8_t *data, uint32_t len,
                    uint32_t **out_pixels, int *out_w, int *out_h);  // 0 / negative
int kdeflate_raw   (uint8_t *src, uint32_t src_len,
                    uint8_t *out, uint32_t out_len);                 // bytes / negative
```

Supported variants: 8-bit non-interlaced PNGs (color types 0/2/3/6);
baseline JPEGs (SOF0/SOF1, 1- or 3-component, 4:4:4 / 4:2:2 / 4:2:0).

```c
// HTTP -> PNG -> screen
uint8_t *bytes; int n = vfs_read_all("/img.png", &bytes);
uint32_t *px; int w, h;
if (png_decode_mem(bytes, n, &px, &w, &h) == 0) {
    gfx2d_fullscreen_enter();
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) gfx2d_pixel(x, y, px[y*w + x]);
    gfx2d_flip();
    gfx2d_fullscreen_exit();
    kfree(px);
}
kfree(bytes);
```

### CupidASM parity note

Every `gfx2d_*` and image-codec function listed above is also bound from
CupidASM (see `wiki/CupidASM-Assembler.md`) under the same names and calling
convention. The bindings include the image slot (`gfx2d_image_load` /
`_load_mem` / `_draw` / `_draw_scaled` /
`_draw_transformed` / `_get_pixel` / `_width` / `_height` / `_free`),
the thick-stroke shapes (`gfx2d_circle_thick`, `gfx2d_line_thick`,
`gfx2d_tri`, `gfx2d_tri_fill_gradient`), the rounded / radial gradients,
the glyph helpers (`gfx2d_char` / `_char_scaled` / `_text_n` /
`_text_simple` / `_text_width_n` / `_glyph_advance`), and
`gfx2d_capture_screen_to_surface`.

**`bmp_info_t` struct** (passed as `void*` to `bmp_get_info`):

| Field | Type | Description |
|-------|------|-------------|
| `width` | `int` | Image width in pixels |
| `height` | `int` | Image height in pixels |
| `bpp` | `int` | Bits per pixel (24 for supported files) |
| `data_size` | `int` | Bytes needed for XRGB buffer (`width * height * 4`) |

**Error codes:**

| Code | Name | Meaning |
|------|------|--------|
| `0` | `BMP_OK` | Success |
| `-1` | `BMP_EINVAL` | Invalid file or parameters |
| `-2` | `BMP_EFORMAT` | Unsupported BMP format (not 24-bit uncompressed) |
| `-3` | `BMP_EIO` | File I/O error |
| `-4` | `BMP_ENOMEM` | Buffer too small |

**Supported format:** BITMAPINFOHEADER (Windows 3.x+), 24-bit uncompressed only. Max dimension: 8192x8192.

Screenshot example:
```c
void main() {
    gfx2d_fullscreen_enter();
    // Capture the framebuffer as a BMP
    int *fb = 0;  // use gfx2d framebuffer
    // ... draw something first ...
    bmp_encode("/home/screen.bmp", fb, 640, 480);
    gfx2d_fullscreen_exit();
    println("Screenshot saved!");
}
```

Load and display example:
```c
void main() {
    gfx2d_fullscreen_enter();
    // Decode directly to screen
    int ret = bmp_decode_to_fb("/home/logo.bmp", 100, 100);
    gfx2d_fullscreen_exit();
    if (ret < 0) {
        println("Failed to load BMP");
    }
}
```

---

## Example: Retro Window

Call this helper from an active fullscreen or retained-window paint scope.

```c
// Draw a Win95-style window with gradient title bar
void draw_window(int x, int y, int w, int h, char *title) {
    // Drop shadow
    gfx2d_shadow(x + 4, y + 4, w, h, 2, 0x80000000);

    // Window background
    gfx2d_rect_fill(x, y, w, h, 0x00D4D0C8);

    // Gradient title bar
    gfx2d_titlebar(x, y, w, 20, 0x00000080, 0x001084D0);

    // Title text
    gfx2d_text(x + 4, y + 4, title, 0x00FFFFFF, FONT_NORMAL);

    // Bevel border
    gfx2d_bevel(x, y, w, h, 1);
}
```

---

## Implementation Files

| File | Purpose |
|------|---------|
| `src/kernel/gfx/drawing/gfx2d.h` | Public API header (including file dialogs) |
| `src/kernel/gfx/drawing/graphics.cc` | Drawing targets, clipping, shapes, text and blits |
| `src/kernel/gfx/drawing/gfx2d.cc` | Surface allocation, frame timing, modal input and window ownership |
| `src/kernel/gfx/assets/gfx2d_assets.cc` | Images, sprites and file selection |
| `src/kernel/gui/ui.cc` | File dialog layout and drawing |
| `src/kernel/gfx/images/bmp.h` | BMP encoding/decoding API header |
| `src/kernel/gfx/images/bmp.cc` | BMP format implementation |
| `src/kernel/fs/vfs/vfs_helpers.h` | High-level VFS convenience functions |
| `src/kernel/fs/vfs/vfs_helpers.cc` | VFS helpers implementation |
| `src/kernel/lang/cupidc/bindings/cupidc_desktop.cc` | Drawing and window bindings |
| `cupidc_lex.cc` | `unsigned`, `typedef`, `const` keywords |
| `parser/cupidc_types.cc` | Parse type names and compute field offsets |

---

## Internal Design Notes

- Alpha blending uses `out = (src * a + dst * (255 - a)) / 255` for each channel with integer arithmetic.
- Gradient interpolation uses a linear interpolation step for each scanline.
- Shadows apply one to four box-blur passes to an offset solid rectangle.
- Plasma uses a precomputed 256-entry sine lookup table with a two-frequency interference pattern.
- The sprite pool stores at most 32 handles in the kernel heap.
- The surface pool stores at most eight handles. Each surface consumes `w*h*4` bytes of heap memory.
- At most four particle systems may be active, with 64 particles per system and 8.8 fixed-point positions.
- Resource slots are invalidated before their storage is freed. The pools do
  not yet record the creating PID, so a process killed after allocation can
  orphan a handle and eventually exhaust a finite pool.
- Every pixel-writing path checks the global clipping rectangle.
- `FONT_LARGE` scales the same 8x8 glyphs as `FONT_NORMAL` by two at draw time.
- The `g2d_put()` helper applies blend modes to drawing operations.
- Tweening uses integer arithmetic without floating point.

