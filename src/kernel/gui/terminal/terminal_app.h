/**
 * @file terminal_app.h
 * @brief Declare the desktop terminal window and its event handlers.
 *
 * The shell writes to the terminal grid. The desktop sends key,
 * scroll and timer events to the window that displays it.
 */

#ifndef TERMINAL_APP_H
#define TERMINAL_APP_H

#include "gui.h"

/* The terminal keeps text and color together across edits and scrolls.
 * All bounds are inclusive. Positive shifts move right or down. */
void terminal_clear_screen(void);
void terminal_save_screen(void);
void terminal_restore_screen(void);
void terminal_fill(int row, int first, int last, char ch, uint8_t fg, uint8_t bg);
void terminal_shift(int row, int first, int last, int delta, uint8_t fg, uint8_t bg);
void terminal_scroll(int top, int bottom, int delta);

/* Launch a new terminal window */
void terminal_launch(void);

/* Redraw callback for the terminal window */
void terminal_redraw(window_t *win);

/* Forward a key event to the terminal's shell */
void terminal_handle_key(uint8_t scancode, char character);

/* Call periodically from the desktop loop to animate cursor blink */
void terminal_tick(void);

/* Mark the terminal window dirty so it gets repainted */
void terminal_mark_dirty(void);

/* Scroll the terminal by delta lines (negative=up, positive=down) */
void terminal_handle_scroll(int delta);

/* Return the active GUI terminal's PTY geometry. */
void terminal_get_size(int *cols, int *rows);

#endif
