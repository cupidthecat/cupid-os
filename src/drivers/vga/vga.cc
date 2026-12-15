/**
 * @file vga.cc
 * @brief Present a 640 by 480 software back buffer on VBE page zero.
 *
 * The bootloader supplies the linear framebuffer address at 0x0500.
 * Drawing uses aligned heap memory. A flip copies the full screen or
 * the changed rectangles to the visible page.
 */

#include "vga.h"
#include "memory.h"
#include "ports.h"
#include "simd.h"
#include "string.h"
#include "timer.h"
#include "types.h"

/* Bochs VBE I/O */
#define VBE_PORT_INDEX 0x01CE
#define VBE_PORT_DATA 0x01CF
#define VBE_IDX_VIRT_HEIGHT 7
#define VBE_IDX_Y_OFFSET 9

static inline void vbe_write(uint16_t idx, uint16_t val) {
    outw(VBE_PORT_INDEX, idx);
    outw(VBE_PORT_DATA, val);
}

/* LFB base (identity-mapped, uncached VRAM) */
static uint32_t *lfb_ptr = NULL;

/* Heap back buffer - all rendering goes here (fast cached RAM).
 * raw_back_buffer keeps the original kmalloc pointer, while back_buffer is
 * 16-byte aligned for SSE2 streaming stores.*/
static uint32_t *raw_back_buffer = NULL;
static uint32_t *back_buffer = NULL;
/* VSync wait disabled - we use single-buffer rendering which avoids both
 * the Y_OFFSET flip overhead and the VSync busy-wait latency.*/
static bool vga_wait_vsync = false;

/* Frame-rate cap: timestamp of the last vga_flip() call (ms). */
static uint32_t last_flip_ms = 0;

/* Returns true if at least ~16ms have passed since the last flip (≈60 fps cap).
 * Use this before expensive render work to skip frames that would overshoot
 * the display refresh budget.*/
bool vga_flip_ready(void) {
    uint32_t now = timer_get_uptime_ms();
    return (now - last_flip_ms) >= 16u;
}

/* Keep distant changes separate. Mouse movement and a taskbar update
 * should not make a small edit copy the entire screen. */
#define VGA_DIRTY_LIMIT 12
typedef struct {
    int x0, y0, x1, y1;
} vga_region_t;
static vga_region_t regions[VGA_DIRTY_LIMIT];
static int region_count;
static bool dirty_full = true;

void vga_mark_dirty(int x, int y, int w, int h) {
    int x0, y0, x1, y1;

    if (dirty_full)
        return;
    if (w <= 0 || h <= 0)
        return;

    x0 = x;
    y0 = y;
    x1 = x + w;
    y1 = y + h;

    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > VGA_GFX_WIDTH)
        x1 = VGA_GFX_WIDTH;
    if (y1 > VGA_GFX_HEIGHT)
        y1 = VGA_GFX_HEIGHT;
    if (x1 <= x0 || y1 <= y0)
        return;

    for (int i = 0; i < region_count; i++) {
        vga_region_t *r = &regions[i];
        int left = x0 < r->x0 ? x0 : r->x0;
        int top = y0 < r->y0 ? y0 : r->y0;
        int right = x1 > r->x1 ? x1 : r->x1;
        int bottom = y1 > r->y1 ? y1 : r->y1;
        int pixels = (x1 - x0) * (y1 - y0) + (r->x1 - r->x0) * (r->y1 - r->y0);
        if ((right - left) * (bottom - top) <= pixels) {
            *r = (vga_region_t){left, top, right, bottom};
            return;
        }
    }
    if (region_count == VGA_DIRTY_LIMIT) {
        vga_mark_dirty_full();
        return;
    }
    regions[region_count++] = (vga_region_t){x0, y0, x1, y1};
}

void vga_mark_dirty_full(void) {
    dirty_full = true;
    region_count = 0;
}

void vga_init_vbe(void) {
    uint32_t addr = *(volatile uint32_t *)0x0500U;
    if (addr == 0U)
        addr = 0xA0000U;
    lfb_ptr = (uint32_t *)addr;

    /* Single-buffer mode: use only page 0, Y_OFFSET stays at 0 forever.
     * This avoids Y_OFFSET port-I/O flips which trigger full QEMU display
     * re-renders (including expensive software scaling in fullscreen).*/
    vbe_write(VBE_IDX_Y_OFFSET, 0);

    /* Allocate heap back buffer for fast rendering */
    if (!back_buffer) {
        uint32_t aligned_addr;
        raw_back_buffer = (uint32_t *)kmalloc(VGA_GFX_SIZE + 15u);
        aligned_addr = (uint32_t)raw_back_buffer;
        aligned_addr = (aligned_addr + 15u) & ~15u;
        back_buffer = (uint32_t *)aligned_addr;
    }

    vga_clear_screen(COLOR_BLACK);
    vga_mark_dirty_full();
}

uint32_t *vga_get_framebuffer(void) {
    return back_buffer ? back_buffer : lfb_ptr;
}

void vga_clear_screen(uint32_t color) {
    uint32_t *dst = back_buffer ? back_buffer : lfb_ptr;
    simd_memset32(dst, color, (uint32_t)VGA_GFX_PIXELS);
    vga_mark_dirty_full();
    /* NOTE: Do NOT write directly to LFB pages here!
     * That would cause the clear color to flash on screen
     * before the frame is fully drawn. The back_buffer
     * gets copied to the LFB during vga_flip().*/
}

uint32_t *vga_get_display_buffer(void) {
    /* Single-buffer: the display buffer is always page 0. */
    return lfb_ptr;
}

void vga_flip(void) {
    if (!back_buffer)
        return;

    /* Single-buffer present: copy back_buffer -> page 0 (always displayed).
     * No Y_OFFSET flip - eliminates the port I/O that triggers a full QEMU
     * display re-render on every frame, including expensive software scaling
     * in QEMU fullscreen mode.*/
    uint32_t *page0 = lfb_ptr;

    if (dirty_full || region_count == 0) {
        simd_memcpy(page0, back_buffer, (uint32_t)VGA_GFX_SIZE);
    } else {
        for (int i = 0; i < region_count; i++) {
            vga_region_t *r = &regions[i];
            uint32_t offset = (uint32_t)r->y0 * VGA_GFX_WIDTH + (uint32_t)r->x0;
            uint32_t width = (uint32_t)(r->x1 - r->x0);
            uint32_t height = (uint32_t)(r->y1 - r->y0);
            if (width == VGA_GFX_WIDTH) {
                simd_memcpy(page0 + offset, back_buffer + offset, width * height * sizeof(*page0));
            } else {
                simd_blit_rect(page0 + offset, back_buffer + offset, VGA_GFX_WIDTH,
                               VGA_GFX_WIDTH, width, height);
            }
        }
    }
    region_count = 0;
    dirty_full = false;
    last_flip_ms = timer_get_uptime_ms();
}

void vga_set_vsync_wait(bool enabled) {
    vga_wait_vsync = enabled;
}
