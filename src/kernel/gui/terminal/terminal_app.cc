/**
 * @file terminal_app.cc
 * @brief Run the shell in a desktop terminal window.
 *
 * The window owns the text and color buffers, including the saved main
 * screen. It forwards keys to the shell and draws the visible rows.
 */

#include "terminal_app.h"
#include "font_8x8.h"
#include "graphics.h"
#include "gui.h"
#include "kernel.h"
#include "keyboard.h"
#include "process.h"
#include "serial.h"
#include "shell.h"
#include "string.h"
#include "terminal_ansi.h"
#include "timer.h"
#include "vga.h"

#define TERM_WIN_W 560
#define TERM_WIN_H 320
#define CURSOR_BLINK_MS 500 /* Toggle cursor every 500 ms */

/* Scancodes for zoom keys (US keyboard layout) */
#define SC_KEY_EQUALS 0x0D /* =/+ key */
#define SC_KEY_MINUS 0x0C  /* -/_ key */
#define SC_LCTRL 0x1D

static int terminal_wid = -1;          /* Window ID of the terminal */
static int terminal_scroll_offset = 0; /* Manual scroll offset (lines from bottom) */
static bool cursor_visible = true;     /* Current blink state */
static uint32_t last_blink_ms = 0;     /* Last time cursor toggled */
static uint32_t terminal_pid = 0;      /* PID of the terminal process */
static int terminal_font_scale = 1;    /* Font zoom: 1 = normal, 2 = 2x, 3 = 3x */

static char gui_buffer[SHELL_ROWS * SHELL_COLS];
static shell_color_t gui_color_buffer[SHELL_ROWS * SHELL_COLS];
static char gui_saved_buffer[SHELL_ROWS * SHELL_COLS];
static shell_color_t gui_saved_color_buffer[SHELL_ROWS * SHELL_COLS];

const char *shell_get_buffer(void) {
    return gui_buffer;
}

const shell_color_t *shell_get_color_buffer(void) {
    return gui_color_buffer;
}

static void fill_cells(int start, int count, char ch, uint8_t fg, uint8_t bg) {
    for (int i = start; i < start + count; i++) {
        gui_buffer[i] = ch;
        gui_color_buffer[i].fg = fg;
        gui_color_buffer[i].bg = bg;
    }
}

void terminal_clear_screen(void) {
    fill_cells(0, SHELL_ROWS * SHELL_COLS, 0, ANSI_DEFAULT_FG, ANSI_DEFAULT_BG);
}

void terminal_save_screen(void) {
    memcpy(gui_saved_buffer, gui_buffer, sizeof(gui_buffer));
    memcpy(gui_saved_color_buffer, gui_color_buffer, sizeof(gui_color_buffer));
}

void terminal_restore_screen(void) {
    memcpy(gui_buffer, gui_saved_buffer, sizeof(gui_buffer));
    memcpy(gui_color_buffer, gui_saved_color_buffer, sizeof(gui_color_buffer));
}

void terminal_fill(int row, int first, int last, char ch, uint8_t fg, uint8_t bg) {
    if (row < 0 || row >= SHELL_ROWS)
        return;
    if (first < 0)
        first = 0;
    if (last >= SHELL_COLS)
        last = SHELL_COLS - 1;
    if (first <= last)
        fill_cells(row * SHELL_COLS + first, last - first + 1, ch, fg, bg);
}

/* The source and destination may overlap. Start at the far end of the move. */
static void shift_cells(int start, int count, int delta, uint8_t fg, uint8_t bg) {
    if (delta >= count || delta <= -count) {
        fill_cells(start, count, 0, fg, bg);
    } else if (delta > 0) {
        for (int i = start + count - 1; i >= start + delta; i--) {
            gui_buffer[i] = gui_buffer[i - delta];
            gui_color_buffer[i] = gui_color_buffer[i - delta];
        }
        fill_cells(start, delta, 0, fg, bg);
    } else if (delta < 0) {
        for (int i = start; i < start + count + delta; i++) {
            gui_buffer[i] = gui_buffer[i - delta];
            gui_color_buffer[i] = gui_color_buffer[i - delta];
        }
        fill_cells(start + count + delta, -delta, 0, fg, bg);
    }
}

void terminal_shift(int row, int first, int last, int delta, uint8_t fg, uint8_t bg) {
    if (row < 0 || row >= SHELL_ROWS || first < 0 || last >= SHELL_COLS || first > last)
        return;
    shift_cells(row * SHELL_COLS + first, last - first + 1, delta, fg, bg);
}

void terminal_scroll(int top, int bottom, int delta) {
    if (top < 0)
        top = 0;
    if (bottom >= SHELL_ROWS)
        bottom = SHELL_ROWS - 1;
    if (top > bottom)
        return;
    int height = bottom - top + 1;
    if (delta >= height || delta <= -height)
        delta = height;
    shift_cells(top * SHELL_COLS, height * SHELL_COLS, delta * SHELL_COLS,
                ANSI_DEFAULT_FG, ANSI_DEFAULT_BG);
}

/* Terminal process entry point - runs as its own process */
static void terminal_process_entry(void) {
    /* This process stays alive as long as the terminal window exists.
     * The actual key handling is event-driven via the desktop loop
     * calling terminal_handle_key(). Run queued commands here so a blocking
     * shell command does not stall the desktop. */
    while (1) {
        /* Check if our window was closed */
        if (terminal_wid < 0 || !gui_get_window(terminal_wid)) {
            terminal_wid = -1;
            terminal_pid = 0;
            break;
        }

        /* Perform deferred reschedule check */
        kernel_check_reschedule();

        if (shell_gui_run_pending_command()) {
            continue;
        }

        /* Yield until next time slice */
        process_yield();
    }
    /* Returning to the entry trampoline exits the terminal process. */
}

static void terminal_on_close(window_t *win) {
    (void)win;
    uint32_t pid = terminal_pid;
    terminal_wid = -1;
    terminal_pid = 0;
    if (pid > 1) {
        process_kill(pid);
    }
    shell_gui_terminal_closed();
}

static void terminal_update_grid(const window_t *win, int *cols, int *rows) {
    int width = (win->width - 4) / (FONT_W * terminal_font_scale);
    int height = (win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER) / (FONT_H * terminal_font_scale);
    if (width < 1)
        width = 1;
    if (width > SHELL_COLS)
        width = SHELL_COLS;
    if (height < 1)
        height = 1;
    if (height > SHELL_ROWS)
        height = SHELL_ROWS;
    shell_set_visible_cols(width);
    shell_set_visible_rows(height);
    if (cols)
        *cols = width;
    if (rows)
        *rows = height;
}

void terminal_launch(void) {
    /* Don't open a second terminal if one already exists */
    if (terminal_wid >= 0 && gui_get_window(terminal_wid))
        return;

    terminal_wid = gui_create_window(5, 10, TERM_WIN_W, TERM_WIN_H, "Terminal");
    if (terminal_wid < 0) {
        KERROR("terminal_launch: failed to create window");
        return;
    }

    window_t *win = gui_get_window(terminal_wid);
    if (win) {
        win->redraw = terminal_redraw;
        win->on_close = terminal_on_close;
        terminal_update_grid(win, NULL, NULL);
    }

    shell_set_output_mode(SHELL_OUTPUT_GUI);

    gui_set_focus(terminal_wid);

    /* Spawn the terminal as its own process */
    /* Terminal runs shell commands and CupidC compilation inline in its process. */
    terminal_pid = process_create(terminal_process_entry, "terminal", CUPIDC_RUNTIME_STACK_SIZE);
    if (terminal_pid == 0) {
        KWARN("terminal_launch: failed to create terminal process");
    }

    KINFO("Terminal launched (wid=%d, pid=%u)", terminal_wid, terminal_pid);
}

void terminal_get_size(int *cols, int *rows) {
    window_t *win = terminal_wid < 0 ? NULL : gui_get_window(terminal_wid);
    if (win) {
        terminal_update_grid(win, cols, rows);
        return;
    }
    if (cols)
        *cols = 80;
    if (rows)
        *rows = 25;
}

void terminal_redraw(window_t *win) {
    int16_t content_x = (int16_t)(win->x + 2);
    int16_t content_y = (int16_t)(win->y + TITLEBAR_H + WINDOW_CONTENT_TOP_PAD);
    uint16_t content_w = (uint16_t)(win->width - 4);
    uint16_t content_h = (uint16_t)(win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER);

    int chars_per_row;
    int visible_rows;
    terminal_update_grid(win, &chars_per_row, &visible_rows);

    /* Dark terminal background */
    gfx_fill_rect(content_x, content_y, content_w, content_h, COLOR_TERM_BG);

    int scale = terminal_font_scale;
    int char_w = FONT_W * scale;
    int char_h = FONT_H * scale;

    if (char_w > content_w || char_h > content_h)
        return;

    /* Get shell buffer */
    const char *buf = shell_get_buffer();
    const shell_color_t *colors = shell_get_color_buffer();
    int scx = shell_get_cursor_x();
    int scy = shell_get_cursor_y();

    /* Determine scroll: auto-follow cursor to keep it visible */
    int scroll_row = 0;
    if (shell_get_terminal_alt_screen()) {
        terminal_scroll_offset = 0;
        scroll_row = 0;
    } else if (scy >= visible_rows) {
        scroll_row = scy - visible_rows + 1;
    }

    /* Apply manual scroll offset (user scrolling with mouse wheel) */
    scroll_row -= terminal_scroll_offset;
    if (scroll_row < 0)
        scroll_row = 0;
    /* Don't scroll past the cursor row */
    if (!shell_get_terminal_alt_screen() && scroll_row > scy)
        scroll_row = scy;

    /* Render characters - clip to content area */
    for (int row = 0; row < visible_rows; row++) {
        int src_row = row + scroll_row;
        if (src_row >= SHELL_ROWS)
            break;
        int16_t py = (int16_t)(content_y + row * char_h);
        /* Skip row if it would extend past content area */
        if (py + char_h > content_y + (int16_t)content_h)
            break;
        for (int col = 0; col < chars_per_row; col++) {
            int idx = src_row * SHELL_COLS + col;
            char c = buf[idx];
            if ((!c || c == ' ') && colors[idx].bg == ANSI_COLOR_BLACK)
                continue;
            int16_t px = (int16_t)(content_x + col * char_w);
            if (colors[idx].bg != ANSI_COLOR_BLACK) {
                uint32_t bg_pal = ansi_vga_to_palette(colors[idx].bg);
                gfx_fill_rect(px, py, (uint16_t)char_w, (uint16_t)char_h, bg_pal);
            }
            if (c && c != ' ') {
                uint32_t fg_pal = ansi_vga_to_palette(colors[idx].fg);
                if (scale == 1)
                    gfx_draw_char(px, py, c, fg_pal);
                else
                    gfx_draw_char_scaled(px, py, c, fg_pal, scale);
            }
        }
    }

    /* Draw blinking cursor - only when visible and fits in content area */
    if (cursor_visible && shell_get_terminal_cursor_visible()) {
        int cursor_screen_row = scy - scroll_row;
        if (cursor_screen_row >= 0 && cursor_screen_row < visible_rows) {
            int16_t cx = (int16_t)(content_x + scx * char_w);
            int16_t cy_top = (int16_t)(content_y + cursor_screen_row * char_h);
            int16_t cy_bot = (int16_t)(cy_top + char_h - 1);
            if (cy_bot < content_y + (int16_t)content_h) {
                /* Draw a thin vertical bar cursor */
                gfx_draw_vline(cx, cy_top, (uint16_t)char_h, COLOR_CURSOR);
            }
        }
    }
}

void terminal_handle_key(uint8_t scancode, char character) {
    if (terminal_wid < 0)
        return;
    window_t *win = gui_get_window(terminal_wid);
    if (!win)
        return;

    /* Ctrl+Plus / Ctrl+Minus: zoom text */
    bool ctrl_held = keyboard_get_key_state(SC_LCTRL) || keyboard_get_ctrl();
    if (ctrl_held && (scancode == SC_KEY_EQUALS || character == '=' || character == '+')) {
        if (terminal_font_scale < 3) {
            terminal_font_scale++;
            terminal_update_grid(win, NULL, NULL);
            win->flags |= WINDOW_FLAG_DIRTY;
        }
        return;
    }
    if (ctrl_held && (scancode == SC_KEY_MINUS || character == '-' || character == '_')) {
        if (terminal_font_scale > 1) {
            terminal_font_scale--;
            terminal_update_grid(win, NULL, NULL);
            win->flags |= WINDOW_FLAG_DIRTY;
        }
        return;
    }

    if (shell_jit_program_is_running()) {
        terminal_scroll_offset = 0;
        cursor_visible = true;
        last_blink_ms = timer_get_uptime_ms();
        shell_gui_handle_key(scancode, character);
        win->flags |= WINDOW_FLAG_DIRTY;
        return;
    }

/* Page Up/Down for scrolling */
#define SCANCODE_PAGE_UP 0x49
#define SCANCODE_PAGE_DOWN 0x51

    if (character == 0 && scancode == SCANCODE_PAGE_UP) {
        terminal_scroll_offset += 10; /* Scroll up 10 lines per PgUp */
        if (terminal_scroll_offset > SHELL_ROWS) {
            terminal_scroll_offset = SHELL_ROWS;
        }
        win->flags |= WINDOW_FLAG_DIRTY;
        return;
    }
    if (character == 0 && scancode == 0x47) { /* Home: scroll to top */
        terminal_scroll_offset = SHELL_ROWS;
        win->flags |= WINDOW_FLAG_DIRTY;
        return;
    }
    if (character == 0 && scancode == 0x4F) { /* End: scroll to bottom */
        terminal_scroll_offset = 0;
        win->flags |= WINDOW_FLAG_DIRTY;
        return;
    }
    if (character == 0 && scancode == SCANCODE_PAGE_DOWN) {
        terminal_scroll_offset -= 10;

        if (terminal_scroll_offset < 0) {
            terminal_scroll_offset = 0;
        }
        win->flags |= WINDOW_FLAG_DIRTY;
        return;
    }

    /* Reset scroll to bottom only on Enter/Return - typing characters
     * elsewhere doesn't kick the user out of their scrolled-back view.
     * (Hitting return commits a command and we want to see its output.)*/
    if (character == '\n' || character == '\r') {
        terminal_scroll_offset = 0;
    }

    /* Reset cursor blink so it's visible right after typing */
    cursor_visible = true;
    last_blink_ms = timer_get_uptime_ms();

    shell_gui_handle_key(scancode, character);
    win->flags |= WINDOW_FLAG_DIRTY;
}

void terminal_mark_dirty(void) {
    if (terminal_wid < 0)
        return;
    window_t *win = gui_get_window(terminal_wid);
    if (win) {
        win->flags |= WINDOW_FLAG_DIRTY;
    }
}

void terminal_tick(void) {
    if (terminal_wid < 0)
        return;
    window_t *win = gui_get_window(terminal_wid);
    if (!win)
        return;
    if (!(win->flags & WINDOW_FLAG_FOCUSED))
        return;

    uint32_t now = timer_get_uptime_ms();
    if (now - last_blink_ms >= CURSOR_BLINK_MS) {
        cursor_visible = !cursor_visible;
        last_blink_ms = now;
        win->flags |= WINDOW_FLAG_DIRTY;
    }
}

void terminal_handle_scroll(int delta) {
    if (terminal_wid < 0)
        return;
    window_t *win = gui_get_window(terminal_wid);
    if (!win)
        return;
    if (shell_get_terminal_alt_screen()) {
        terminal_scroll_offset = 0;
        win->flags |= WINDOW_FLAG_DIRTY;
        return;
    }
    /* No focus check - caller (desktop wheel routing) already verified
     * Terminal is focused. Removing the gate so scroll never silently
     * vanishes if the FOCUSED flag is briefly cleared between mouse
     * events and our handler running.*/
    terminal_scroll_offset += delta;

    /* Clamp to valid range */
    int max_scroll = shell_get_cursor_y();
    if (terminal_scroll_offset > max_scroll) {
        terminal_scroll_offset = max_scroll;
    }
    if (terminal_scroll_offset < 0) {
        terminal_scroll_offset = 0;
    }

    win->flags |= WINDOW_FLAG_DIRTY;
}
