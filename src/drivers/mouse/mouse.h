/**
 * @file mouse.h
 * @brief Report pointer movement, button changes and wheel input.
 *
 * PS/2 and USB events update the same pointer. Relative input preserves
 * movement before clipping, while cursor drawing uses screen coordinates.
 */

#ifndef MOUSE_H
#define MOUSE_H

#include "types.h"
#include "isr.h"

/* Mouse button masks */
#define MOUSE_LEFT   0x01
#define MOUSE_RIGHT  0x02
#define MOUSE_MIDDLE 0x04

/* Clamp helper */
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))

/* Mouse state (shared by IRQ12 and USB input) */
typedef struct {
    int16_t  x, y;           /* Cursor position within the VGA framebuffer */
    int8_t   scroll_z;       /* Scroll wheel delta (neg=up, pos=down) */
    uint8_t  buttons;        /* Current button state */
    uint8_t  prev_buttons;   /* Previous button state */
    bool     updated;        /* New data available */
} mouse_state_t;

extern mouse_state_t mouse;

typedef struct {
    int16_t dx, dy;   /* Positive right and down, before pointer clipping. */
    uint8_t buttons;
} mouse_relative_input_t;

bool mouse_begin_relative_input(void);
void mouse_end_relative_input(void);
bool mouse_read_relative_input(mouse_relative_input_t *input);

/* Initialize PS/2 mouse and install IRQ12 handler */
void mouse_init(void);

/* IRQ12 handler (registered automatically by mouse_init) */
void mouse_irq_handler(struct registers *r);

/* Draw / erase the mouse cursor on the back buffer */
void mouse_draw_cursor(void);
void mouse_save_under_cursor(void);
void mouse_restore_under_cursor(void);
void mouse_mark_cursor_dirty(void); /* mark dirty rect covering old+new cursor */

/* Fast path: restore old cursor and draw new cursor directly on the
 * displayed LFB page - no memcpy/flip needed.*/
void mouse_update_cursor_direct(void);

/* Inject a 3-byte HID-boot-style mouse event. Updates global mouse state
 * the same way IRQ12 would.*/
void mouse_inject_event(uint8_t buttons, int8_t dx, int8_t dy);

/* Inject a scroll-wheel delta (positive = scroll up). Used by USB HID
 * mouse driver when reading 4-byte (Intellimouse-style) reports.*/
void mouse_inject_wheel(int8_t dz);

#endif
