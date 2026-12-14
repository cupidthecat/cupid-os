/**
 * @file mouse.cc
 * @brief Decode PS/2 and USB input and draw the pointer.
 *
 * IRQ12 handles three-byte packets and the optional fourth wheel byte.
 * Relative reports preserve movement before screen clipping. The cursor
 * can be drawn in the back buffer or directly on the displayed page.
 */

#include "mouse.h"
#include "bkl.h"
#include "graphics.h"
#include "isr.h"
#include "pic.h"
#include "ports.h"
#include "serial.h"
#include "string.h"
#include "vga.h"

mouse_state_t mouse = {320, 240, 0, 0, 0, false};
static bool has_scroll_wheel = false;
#define MOUSE_RELATIVE_REPORTS 16u

static bool relative_input_active;
static unsigned int relative_input_head;
static unsigned int relative_input_count;
static uint8_t relative_buttons;
static mouse_relative_input_t relative_reports[MOUSE_RELATIVE_REPORTS];

bool mouse_begin_relative_input(void) {
    bkl_lock();
    bool available = !relative_input_active;
    if (available) {
        relative_input_head = 0;
        relative_input_count = 0;
        relative_buttons = 0;
        relative_input_active = true;
    }
    bkl_unlock();
    return available;
}

void mouse_end_relative_input(void) {
    bkl_lock();
    relative_input_active = false;
    relative_input_count = 0;
    bkl_unlock();
}

bool mouse_read_relative_input(mouse_relative_input_t *input) {
    bkl_lock();
    bool ready = input && relative_input_active && relative_input_count != 0u;
    if (ready) {
        *input = relative_reports[relative_input_head];
        relative_input_head = (relative_input_head + 1u) % MOUSE_RELATIVE_REPORTS;
        relative_input_count--;
    }
    bkl_unlock();
    return ready;
}

static void mouse_capture_packet(uint8_t buttons, int dx, int dy) {
    if (!relative_input_active || (!dx && !dy && relative_buttons == buttons)) {
        return;
    }
    bool append = relative_input_count == 0u ||
                  (relative_buttons != buttons && relative_input_count < MOUSE_RELATIVE_REPORTS);
    unsigned int index = relative_input_head + relative_input_count;
    if (append) {
        relative_input_count++;
    } else {
        index--;
    }
    mouse_relative_input_t *report = &relative_reports[index % MOUSE_RELATIVE_REPORTS];
    if (append) {
        report->dx = 0;
        report->dy = 0;
    }
    /* Keep the final button state if the consumer falls behind. */
    report->dx = (int16_t)CLAMP((int)report->dx + dx, -32768, 32767);
    report->dy = (int16_t)CLAMP((int)report->dy + dy, -32768, 32767);
    report->buttons = buttons;
    relative_buttons = buttons;
}

static void mouse_update_packet(uint8_t buttons, int dx, int dy, int wheel) {
    bkl_lock();
    buttons &= 0x07u;
    mouse_capture_packet(buttons, dx, dy);
    mouse.prev_buttons = mouse.buttons;
    mouse.buttons = buttons;
    mouse.x = (int16_t)CLAMP(mouse.x + dx, 0, VGA_GFX_WIDTH - 1);
    mouse.y = (int16_t)CLAMP(mouse.y + dy, 0, VGA_GFX_HEIGHT - 1);
    if (wheel) {
        mouse.scroll_z += wheel;
    }
    mouse.updated = true;
    bkl_unlock();
}

#define CURSOR_W 8
#define CURSOR_H 10

static const uint8_t cursor_bitmap[CURSOR_H] = {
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

/* Outline mask for visibility */
static const uint8_t cursor_outline[CURSOR_H] = {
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

/* Save-under buffer (32bpp pixels) */
static uint32_t under_cursor[CURSOR_W * CURSOR_H];
static int16_t saved_x = -1, saved_y = -1;

static void mouse_wait_write(void) {
    int timeout = 100000;
    while (timeout-- > 0) {
        if (!(inb(0x64) & 0x02))
            return;
    }
}

static void mouse_wait_read(void) {
    int timeout = 100000;
    while (timeout-- > 0) {
        if (inb(0x64) & 0x01)
            return;
    }
}

static void mouse_cmd(uint8_t cmd) {
    mouse_wait_write();
    outb(0x64, 0xD4); /* Tell controller: next byte goes to mouse */
    mouse_wait_write();
    outb(0x60, cmd);
    mouse_wait_read();
    (void)inb(0x60); /* Read ACK (0xFA) */
}

void mouse_irq_handler(struct registers *r) {
    (void)r;
    static uint8_t packet[4];
    static int pkt_idx = 0;
    int pkt_size = has_scroll_wheel ? 4 : 3;

    uint8_t status = inb(0x64);
    if (!(status & 0x20))
        return; /* Not from aux device */

    uint8_t data = inb(0x60);

    /* Byte 0 must have bit 3 set (always-1 bit in PS/2 protocol) */
    if (pkt_idx == 0 && !(data & 0x08))
        return;

    packet[pkt_idx++] = data;

    if (pkt_idx == pkt_size) {
        pkt_idx = 0;

        /* Discard packets with overflow bits */
        if (packet[0] & 0xC0)
            return;

        int16_t dx = (int16_t)packet[1];
        int16_t dy = (int16_t)packet[2];

        /* Sign-extend using bits 4 and 5 of byte 0 */
        if (packet[0] & 0x10)
            dx = (int16_t)(dx | (int16_t)0xFF00);
        if (packet[0] & 0x20)
            dy = (int16_t)(dy | (int16_t)0xFF00);

        /* Accumulate scroll wheel delta from 4th byte (Intellimouse).
         * We add rather than overwrite so multiple scroll ticks
         * between desktop-loop iterations are not lost.*/
        mouse_update_packet(packet[0], dx, -dy, has_scroll_wheel ? (int8_t)packet[3] : 0);
    }
}

static void mouse_set_sample_rate(uint8_t rate) {
    mouse_cmd(0xF3); /* Set sample rate command */
    mouse_cmd(rate); /* Desired rate */
}

static void mouse_enable_scroll_wheel(void) {
    /* Intellimouse magic sequence: set sample rate 200, 100, 80 */
    mouse_set_sample_rate(200);
    mouse_set_sample_rate(100);
    mouse_set_sample_rate(80);

    /* Read device ID - if it's 3, scroll wheel is active */
    mouse_wait_write();
    outb(0x64, 0xD4);
    mouse_wait_write();
    outb(0x60, 0xF2); /* Get device ID */
    mouse_wait_read();
    (void)inb(0x60); /* ACK */
    mouse_wait_read();
    uint8_t id = inb(0x60);

    if (id == 3) {
        has_scroll_wheel = true;
    }
}

void mouse_init(void) {
    uint8_t status_byte;

    if (inb(0x64) == 0xFFu) {
        KINFO("PS/2 mouse unavailable; USB input remains available");
        return;
    }

    /* 1. Enable auxiliary PS/2 device */
    mouse_wait_write();
    outb(0x64, 0xA8);

    /* 2. Enable IRQ12 in the controller configuration byte */
    mouse_wait_write();
    outb(0x64, 0x20); /* Read controller config */
    mouse_wait_read();
    status_byte = inb(0x60);
    status_byte |= 0x02;           /* Set bit 1 (aux interrupt enable) */
    status_byte &= (uint8_t)~0x20; /* Clear bit 5 (disable aux clock = 0) */
    mouse_wait_write();
    outb(0x64, 0x60); /* Write controller config */
    mouse_wait_write();
    outb(0x60, status_byte);

    /* 3. Reset and configure mouse */
    mouse_cmd(0xFF); /* Reset */
    mouse_wait_read();
    (void)inb(0x60); /* Read extra bytes from reset */
    mouse_wait_read();
    (void)inb(0x60);

    mouse_cmd(0xF6); /* Set defaults */

    /* Try to enable Intellimouse scroll wheel (4-byte packets) */
    mouse_enable_scroll_wheel();

    mouse_cmd(0xF4); /* Enable data reporting */

    /* 4. Install IRQ12 handler; irq_install_handler unmasks the IOAPIC GSI.
     * DO NOT unmask 8259 - P5 disables the 8259 fully; if re-enabled it
     * duplicate-delivers IRQ12 and then wedges because EOI now goes to
     * LAPIC (not 8259).*/
    irq_install_handler(12, mouse_irq_handler);

    KINFO("PS/2 mouse initialized");
}

/* Mark the dirty region covering both the OLD cursor position (saved_x/y)
 * and the NEW position (mouse.x/y).  Call this BEFORE restore+save+draw
 * so the caller can skip vga_mark_dirty_full() for cursor-only updates.*/
void mouse_mark_cursor_dirty(void) {
    /* Compute bounding box of old and new cursor positions */
    int x0 = (saved_x >= 0) ? (int)saved_x : (int)mouse.x;
    int y0 = (saved_x >= 0) ? (int)saved_y : (int)mouse.y;
    int x1 = (int)mouse.x;
    int y1 = (int)mouse.y;
    /* Union */
    if (x1 < x0) {
        int t = x0;
        x0 = x1;
        x1 = t;
    }
    if (y1 < y0) {
        int t = y0;
        y0 = y1;
        y1 = t;
    }
    /* Add cursor dimensions and 1-pixel margin */
    vga_mark_dirty(x0 - 1, y0 - 1, (x1 - x0) + CURSOR_W + 2, (y1 - y0) + CURSOR_H + 2);
}

void mouse_save_under_cursor(void) {
    uint32_t *framebuf = vga_get_framebuffer();
    saved_x = mouse.x;
    saved_y = mouse.y;

    /* Fast path: cursor fully within screen bounds - no per-pixel check */
    if (saved_x >= 0 && (int)saved_x + CURSOR_W <= VGA_GFX_WIDTH && saved_y >= 0 &&
        (int)saved_y + CURSOR_H <= VGA_GFX_HEIGHT) {
        uint32_t *src = framebuf + (int32_t)saved_y * VGA_GFX_WIDTH + (int32_t)saved_x;
        for (int row = 0; row < CURSOR_H; row++) {
            memcpy(&under_cursor[row * CURSOR_W], src + row * VGA_GFX_WIDTH,
                   CURSOR_W * sizeof(uint32_t));
        }
        return;
    }

    /* Slow path: cursor near screen edge */
    for (int row = 0; row < CURSOR_H; row++) {
        for (int col = 0; col < CURSOR_W; col++) {
            int16_t px = (int16_t)(saved_x + (int16_t)col);
            int16_t py = (int16_t)(saved_y + (int16_t)row);
            if (px >= 0 && px < VGA_GFX_WIDTH && py >= 0 && py < VGA_GFX_HEIGHT) {
                under_cursor[row * CURSOR_W + col] =
                    framebuf[(int32_t)py * VGA_GFX_WIDTH + (int32_t)px];
            }
        }
    }
}

void mouse_restore_under_cursor(void) {
    if (saved_x < 0)
        return;
    uint32_t *framebuf = vga_get_framebuffer();

    /* Fast path: cursor fully within screen bounds - no per-pixel check */
    if (saved_x >= 0 && (int)saved_x + CURSOR_W <= VGA_GFX_WIDTH && saved_y >= 0 &&
        (int)saved_y + CURSOR_H <= VGA_GFX_HEIGHT) {
        uint32_t *dst = framebuf + (int32_t)saved_y * VGA_GFX_WIDTH + (int32_t)saved_x;
        for (int row = 0; row < CURSOR_H; row++) {
            memcpy(dst + row * VGA_GFX_WIDTH, &under_cursor[row * CURSOR_W],
                   CURSOR_W * sizeof(uint32_t));
        }
        return;
    }

    /* Slow path: cursor near screen edge */
    for (int row = 0; row < CURSOR_H; row++) {
        for (int col = 0; col < CURSOR_W; col++) {
            int16_t px = (int16_t)(saved_x + (int16_t)col);
            int16_t py = (int16_t)(saved_y + (int16_t)row);
            if (px >= 0 && px < VGA_GFX_WIDTH && py >= 0 && py < VGA_GFX_HEIGHT) {
                framebuf[(int32_t)py * VGA_GFX_WIDTH + (int32_t)px] =
                    under_cursor[row * CURSOR_W + col];
            }
        }
    }
}

void mouse_draw_cursor(void) {
    uint32_t *framebuf = vga_get_framebuffer();

    /* Fast path: cursor fully within screen bounds - skip per-pixel bounds check */
    if (mouse.x >= 0 && (int)mouse.x + CURSOR_W <= VGA_GFX_WIDTH && mouse.y >= 0 &&
        (int)mouse.y + CURSOR_H <= VGA_GFX_HEIGHT) {
        uint32_t *row_ptr = framebuf + (int32_t)mouse.y * VGA_GFX_WIDTH + (int32_t)mouse.x;
        for (int row = 0; row < CURSOR_H; row++) {
            uint8_t outline = cursor_outline[row];
            uint8_t fill = cursor_bitmap[row];
            for (int col = 0; col < CURSOR_W; col++) {
                uint8_t mask = (uint8_t)(0x80U >> (unsigned)col);
                if (fill & mask) {
                    row_ptr[col] = COLOR_CURSOR;
                } else if (outline & mask) {
                    row_ptr[col] = COLOR_CURSOR_OUTLINE;
                }
            }
            row_ptr += VGA_GFX_WIDTH;
        }
        return;
    }

    /* Slow path: cursor near screen edge */
    for (int row = 0; row < CURSOR_H; row++) {
        uint8_t outline = cursor_outline[row];
        uint8_t fill = cursor_bitmap[row];
        for (int col = 0; col < CURSOR_W; col++) {
            int16_t px = (int16_t)(mouse.x + (int16_t)col);
            int16_t py = (int16_t)(mouse.y + (int16_t)row);
            if (px >= 0 && px < VGA_GFX_WIDTH && py >= 0 && py < VGA_GFX_HEIGHT) {
                uint8_t mask = (uint8_t)(0x80U >> (unsigned)col);
                if (fill & mask) {
                    framebuf[(int32_t)py * VGA_GFX_WIDTH + (int32_t)px] = COLOR_CURSOR;
                } else if (outline & mask) {
                    framebuf[(int32_t)py * VGA_GFX_WIDTH + (int32_t)px] = COLOR_CURSOR_OUTLINE;
                }
            }
        }
    }
}

void mouse_inject_event(uint8_t buttons, int8_t dx, int8_t dy) {
    mouse_update_packet(buttons, dx, dy, 0);
}

void mouse_inject_wheel(int8_t dz) {
    if (dz == 0)
        return;
    /* USB HID Intellimouse: positive Z = scroll DOWN, negative = UP.
     * Our scroll convention (matches PS/2 Intellimouse): positive = UP.
     * So invert sign on the way in.*/
    bkl_lock();
    mouse.scroll_z += (int)(-dz);
    mouse.updated = true;
    bkl_unlock();
}

void mouse_update_cursor_direct(void) {
    /* Skip if no cursor was ever saved (before first full render) */
    if (saved_x < 0)
        return;

    uint32_t *disp = vga_get_display_buffer();
    if (!disp)
        return;

    /* Erase old cursor by restoring saved pixels onto the display buffer */
    {
        int row, col;
        for (row = 0; row < CURSOR_H; row++) {
            for (col = 0; col < CURSOR_W; col++) {
                int16_t px = (int16_t)(saved_x + (int16_t)col);
                int16_t py = (int16_t)(saved_y + (int16_t)row);
                if (px >= 0 && px < VGA_GFX_WIDTH && py >= 0 && py < VGA_GFX_HEIGHT) {
                    disp[(int32_t)py * VGA_GFX_WIDTH + (int32_t)px] =
                        under_cursor[row * CURSOR_W + col];
                }
            }
        }
    }

    /* Save new cursor area and draw cursor at new position */
    saved_x = mouse.x;
    saved_y = mouse.y;
    {
        int row, col;
        for (row = 0; row < CURSOR_H; row++) {
            uint8_t outline = cursor_outline[row];
            uint8_t fill = cursor_bitmap[row];
            for (col = 0; col < CURSOR_W; col++) {
                int16_t px = (int16_t)(saved_x + (int16_t)col);
                int16_t py = (int16_t)(saved_y + (int16_t)row);
                if (px >= 0 && px < VGA_GFX_WIDTH && py >= 0 && py < VGA_GFX_HEIGHT) {
                    uint8_t mask = (uint8_t)(0x80U >> (unsigned)col);
                    under_cursor[row * CURSOR_W + col] =
                        disp[(int32_t)py * VGA_GFX_WIDTH + (int32_t)px];
                    if (fill & mask) {
                        disp[(int32_t)py * VGA_GFX_WIDTH + (int32_t)px] = COLOR_CURSOR;
                    } else if (outline & mask) {
                        disp[(int32_t)py * VGA_GFX_WIDTH + (int32_t)px] = COLOR_CURSOR_OUTLINE;
                    }
                }
            }
        }
    }
}
