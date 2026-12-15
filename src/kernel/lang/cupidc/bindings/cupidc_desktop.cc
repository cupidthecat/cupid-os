/**
 * @file cupidc_desktop.cc
 * @brief Expose desktop and drawing functions to CupidC programs.
 *
 * Window, graphics and input adapters live alongside their registrations.
 * The editor passes filenames through the two Notepad buffers. The icon
 * drawer keeps its callback signature in the compiler state.
 */

#include "cupidc_bindings.h"
#include "ansi.h"
#include "bmp.h"
#include "clipboard.h"
#include "ctxt_image_worker.h"
#include "deflate.h"
#include "desktop.h"
#include "ed.h"
#include "fontsys.h"
#include "gfx2d.h"
#include "gfx2d_assets.h"
#include "gfx2d_effects.h"
#include "gfx2d_icons.h"
#include "gfx2d_transform.h"
#include "graphics.h"
#include "gui.h"
#include "gui_containers.h"
#include "gui_events.h"
#include "gui_menus.h"
#include "gui_themes.h"
#include "gui_widgets.h"
#include "jpeg.h"
#include "keyboard.h"
#include "mouse.h"
#include "png.h"
#include "shell.h"
#include "vfs.h"
#include "vfs_helpers.h"

char cc_notepad_open_path[256];
char cc_notepad_save_path[256];

/* Open a file in GUI notepad from CupidC apps. */
static void cc_notepad_open_file(const char *path) {
    if (!path || path[0] == '\0')
        return;
    desktop_notepad_launch_with_file(path, path);
}

static void cc_clipboard_set(const char *ptr, int len) {
    clipboard_copy(ptr, len);
}

static int cc_clipboard_get(void) {
    const char *d = clipboard_get_data();
    return (int)(uint32_t)d;
}

static int cc_clipboard_len(void) {
    return clipboard_get_length();
}

static void cc_notepad_get_open_path(char *out, char *out_save) {
    int i = 0;
    while (cc_notepad_open_path[i] && i < 255) {
        out[i] = cc_notepad_open_path[i];
        i++;
    }
    out[i] = '\0';
    cc_notepad_open_path[0] = '\0';
    i = 0;
    while (cc_notepad_save_path[i] && i < 255) {
        out_save[i] = cc_notepad_save_path[i];
        i++;
    }
    out_save[i] = '\0';
    cc_notepad_save_path[0] = '\0';
}

/* is_gui_mode - wrapper for shell_get_output_mode() */
static uint32_t cc_is_gui_mode(void) {
    return (shell_get_output_mode() == SHELL_OUTPUT_GUI) ? 1 : 0;
}

/* 16.16 Fixed-Point Math Helpers for CupidC */

static int cc_fp_mul(int a, int b) {
    /* Use 64-bit multiply (no libgcc needed for multiply, only divide) */
    return (int)(((int64_t)a * (int64_t)b) >> 16);
}

static int cc_fp_div(int a, int b) {
    /* 16.16 fixed-point division using 32-bit math only
     * Result = (a << 16) / b, but we can't do 64-bit division
     * Use iterative approach: divide in parts to avoid overflow*/
    if (b == 0)
        return 0;

    int sign = 1;
    if (a < 0) {
        a = -a;
        sign = -sign;
    }
    if (b < 0) {
        b = -b;
        sign = -sign;
    }

    /* Integer part: a / b */
    int int_part = a / b;
    int remainder = a % b;

    /* Fractional part: (remainder << 16) / b, done in steps to avoid overflow */
    int frac = 0;
    for (int i = 15; i >= 0; i--) {
        remainder <<= 1;
        frac <<= 1;
        if (remainder >= b) {
            remainder -= b;
            frac |= 1;
        }
    }

    int result = (int_part << 16) | frac;
    return sign < 0 ? -result : result;
}

static int cc_fp_from_int(int a) {
    return a << 16;
}

static int cc_fp_to_int(int a) {
    return a >> 16;
}

static int cc_fp_frac(int a) {
    return a & 0xFFFF;
}

static int cc_fp_one(void) {
    return 65536;
} /* FP_ONE = 1.0 in 16.16 */

/* Mouse Input Accessors for CupidC */

static int cc_mouse_x(void) {
    return (int)mouse.x;
}

static int cc_mouse_y(void) {
    return (int)mouse.y;
}

static int cc_mouse_buttons(void) {
    return (int)mouse.buttons;
}

static int cc_key_shift_held(void) {
    return keyboard_get_shift() ? 1 : 0;
}

static int cc_keyboard_ctrl_held(void) {
    return keyboard_get_ctrl() ? 1 : 0;
}

static void cc_terminal_window_redraw(window_t *win) {
    if (!win)
        return;

    int16_t content_x = (int16_t)(win->x + 2);
    int16_t content_y = (int16_t)(win->y + TITLEBAR_H + WINDOW_CONTENT_TOP_PAD);
    uint16_t content_w = (uint16_t)(win->width - 4);
    uint16_t content_h = (uint16_t)(win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER);

    int cell = 8;
    int cols = (int)content_w / cell;
    int rows = (int)content_h / cell;
    if (cols > SHELL_COLS)
        cols = SHELL_COLS;
    if (rows > SHELL_ROWS)
        rows = SHELL_ROWS;
    if (rows < 1)
        rows = 1;

    gfx_fill_rect(content_x, content_y, content_w, content_h, 0x001E1E1Eu);

    const char *buf = shell_get_buffer();
    const shell_color_t *colors = shell_get_color_buffer();
    int shell_cx = shell_get_cursor_x();
    int shell_cy = shell_get_cursor_y();

    int first_row = shell_cy - rows + 1;
    if (first_row < 0)
        first_row = 0;

    for (int r = 0; r < rows; r++) {
        int src_row = first_row + r;
        if (src_row < 0 || src_row >= SHELL_ROWS)
            continue;
        int py = content_y + r * cell;
        for (int c = 0; c < cols; c++) {
            int idx = src_row * SHELL_COLS + c;
            int px = content_x + c * cell;
            uint8_t fg = colors[idx].fg;
            uint8_t bg = colors[idx].bg;
            char ch = buf[idx];

            if (bg != 0) {
                gfx_fill_rect((int16_t)px, (int16_t)py, (uint16_t)cell, (uint16_t)cell,
                              ansi_vga_to_palette(bg));
            }
            if (ch != 0 && ch != ' ') {
                gfx_draw_char((int16_t)px, (int16_t)py, ch, ansi_vga_to_palette(fg));
            }
        }
    }

    int vis_cursor_row = shell_cy - first_row;
    if (vis_cursor_row >= 0 && vis_cursor_row < rows && shell_cx >= 0 && shell_cx < cols) {
        int cx = content_x + shell_cx * cell;
        int cy = content_y + vis_cursor_row * cell;
        gfx_fill_rect((int16_t)cx, (int16_t)cy, 2, (uint16_t)cell, ansi_vga_to_palette(7));
    }
}

/* GUI window wrappers for CupidC terminal process */
static int cc_gui_win_create(const char *title, int x, int y, int w, int h) {
    static int terminal_wid = -1;
    if (title && strcmp(title, "Terminal") == 0) {
        if (terminal_wid >= 0 && gui_get_window(terminal_wid))
            return -1;
    }

    int wid = gui_create_window((int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h, title);
    if (wid >= 0 && title && strcmp(title, "Terminal") == 0) {
        terminal_wid = wid;
        window_t *win = gui_get_window(wid);
        if (win) {
            win->redraw = cc_terminal_window_redraw;
        }
    }
    return wid;
}

static void cc_gui_win_close(int win_id) {
    (void)gui_destroy_window(win_id);
}

static int cc_gui_win_is_open(int win_id) {
    return gui_get_window(win_id) ? 1 : 0;
}

static int cc_gui_win_content_x(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return 0;
    return (int)win->x + 1;
}

static int cc_gui_win_content_y(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return 0;
    return (int)win->y + TITLEBAR_H + WINDOW_CONTENT_TOP_PAD;
}

static int cc_gui_win_content_w(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return 0;
    return (int)win->width - 2;
}

static int cc_gui_win_content_h(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return 0;
    return (int)win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER;
}

static int cc_gui_win_poll_key(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return -1;
    if (win->key_head == win->key_tail)
        return -1;
    int key = win->key_queue[win->key_head];
    win->key_head = (win->key_head + 1) % GUI_KEY_QUEUE_SIZE;
    return key;
}

static int cc_gui_win_begin_paint(int win_id) {
    return gui_begin_window_paint(win_id);
}

static int cc_gui_win_end_paint(int win_id) {
    return gui_end_window_paint(win_id);
}

static int cc_gui_win_invalidate(int win_id) {
    return gui_invalidate_window(win_id);
}

static int cc_gui_win_invalidate_rect(int win_id, int x, int y, int w, int h) {
    return gui_invalidate_window_rect(win_id, x, y, w, h);
}

static int cc_gui_win_present(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return GUI_ERR_INVALID_ID;
    if (gui_is_minimized(win_id))
        return GUI_OK;
    return gui_present_windows();
}

static void cc_gui_win_flip(int win_id) {
    (void)gui_end_legacy_frame(win_id);
}

static int cc_gui_win_can_draw(int win_id) {
    window_t *focused = gui_get_focused_window();
    window_t *win = gui_get_window(win_id);
    if (!win || gui_is_minimized(win_id))
        return 0;
    if (focused && (int)focused->id == win_id)
        return 1;
    return (win->flags & WINDOW_FLAG_DIRTY) ? 1 : 0;
}

static int cc_gui_win_focus(int win_id) {
    return gui_set_focus(win_id);
}

static int cc_gui_win_draw_frame(int win_id) {
    window_t *focused = gui_get_focused_window();
    if (!focused)
        return -1;
    if ((int)focused->id != win_id)
        return 0;
    return gui_begin_legacy_frame(win_id);
}

/* Shell buffer wrappers */
static int cc_shell_buf_rows(void) {
    return SHELL_ROWS;
}

static int cc_shell_buf_cols(void) {
    return SHELL_COLS;
}

static int cc_shell_buf_char(int row, int col) {
    if (row < 0 || row >= SHELL_ROWS || col < 0 || col >= SHELL_COLS)
        return 0;
    const char *buf = shell_get_buffer();
    return (int)(unsigned char)buf[row * SHELL_COLS + col];
}

static int cc_shell_buf_color(int row, int col) {
    if (row < 0 || row >= SHELL_ROWS || col < 0 || col >= SHELL_COLS)
        return 0x07;
    const shell_color_t *colors = shell_get_color_buffer();
    const shell_color_t cell = colors[row * SHELL_COLS + col];
    return (int)(cell.fg | (uint8_t)(cell.bg << 4));
}

static int cc_shell_cursor_x(void) {
    return shell_get_cursor_x();
}

static int cc_shell_cursor_y(void) {
    return shell_get_cursor_y();
}

static void cc_shell_send_key(int scancode, int ch) {
    shell_gui_handle_key((uint8_t)scancode, (char)ch);
}

/* Text glyph wrappers */
static void cc_gfx2d_char(int x, int y, int ch, int color) {
    gfx_draw_char((int16_t)x, (int16_t)y, (char)ch, (uint32_t)color);
}

static void cc_gfx2d_char_scaled(int x, int y, int ch, int color, int scale) {
    if (scale < 1)
        scale = 1;
    if (scale > 3)
        scale = 3;
    gfx_draw_char_scaled((int16_t)x, (int16_t)y, (char)ch, (uint32_t)color, scale);
}

static void cc_gfx2d_text_simple(int x, int y, const char *str, int color) {
    gfx_draw_text((int16_t)x, (int16_t)y, str, (uint32_t)color);
}

static uint32_t cc_ansi_color(int idx) {
    if (idx < 0 || idx > 15)
        idx = ANSI_DEFAULT_FG;
    return ansi_vga_to_palette((uint8_t)idx);
}

static const ui_theme_t *cc_ui_theme_windows95(void) {
    return &UI_THEME_WINDOWS95;
}

static const ui_theme_t *cc_ui_theme_dark_mode(void) {
    return &UI_THEME_DARK_MODE;
}

static const ui_theme_t *cc_ui_theme_pastel_dream(void) {
    return &UI_THEME_PASTEL_DREAM;
}

int cc_register_desktop_bindings(cc_state_t *cc) {
    /* Ed line editor */
    void (*p_ed_run)(const char *) = ed_run;
    BIND("ed_run", p_ed_run, 1);

    /* Notepad integration */
    void (*p_notepad_open_file)(const char *) = cc_notepad_open_file;
    BIND("notepad_open_file", p_notepad_open_file, 1);

    void (*p_ctxt_image_worker_start)(void) = ctxt_image_worker_start;
    BIND("ctxt_image_worker_start", p_ctxt_image_worker_start, 0);

    void (*p_shell_execute_line)(const char *) = shell_execute_line;
    BIND("shell_execute_line", p_shell_execute_line, 1);

    void (*p_shell_set_output_mode)(int) = (void (*)(int))shell_set_output_mode;
    BIND("shell_set_output_mode", p_shell_set_output_mode, 1);

    void (*p_shell_gui_reset_input)(void) = shell_gui_reset_input;
    BIND("shell_gui_reset_input", p_shell_gui_reset_input, 0);

    void (*p_shell_gui_execute_line)(const char *) = shell_gui_execute_line;
    BIND("shell_gui_execute_line", p_shell_gui_execute_line, 1);

    void (*p_shell_jit_program_suspend)(void) = shell_jit_program_suspend;
    BIND("shell_jit_program_suspend", p_shell_jit_program_suspend, 0);

    void (*p_shell_jit_program_resume)(void) = shell_jit_program_resume;
    BIND("shell_jit_program_resume", p_shell_jit_program_resume, 0);

    int (*p_repl_eval)(const char *) = repl_eval;
    BIND_T("repl_eval", p_repl_eval, 1, TYPE_INT);

    int (*p_repl_consume_prompt_result)(int32_t *, int *, uint32_t *) = repl_consume_prompt_result;
    BIND_T("repl_consume_prompt_result", p_repl_consume_prompt_result, 3, TYPE_INT);

    /* GUI mode query */
    uint32_t (*p_is_gui)(void) = cc_is_gui_mode;
    BIND_T("is_gui_mode", p_is_gui, 0, TYPE_UINT);

    /* VFS mount count */
    int (*p_vfs_mount_count)(void) = vfs_mount_count;
    BIND_T("vfs_mount_count", p_vfs_mount_count, 0, TYPE_INT);

    /* Keyboard input */
    char (*p_getchar)(void) = getchar;
    BIND_T("getchar", p_getchar, 0, TYPE_INT);

    /* Non-blocking keyboard poll */
    char (*p_poll_key)(void) = shell_jit_program_pollchar;
    BIND_T("poll_key", p_poll_key, 0, TYPE_INT);

    /* Keyboard modifier state */
    int (*p_key_shift_held)(void) = cc_key_shift_held;
    BIND_T("key_shift_held", p_key_shift_held, 0, TYPE_INT);

    /* Mouse input */
    int (*p_mouse_x)(void) = cc_mouse_x;
    BIND_T("mouse_x", p_mouse_x, 0, TYPE_INT);

    int (*p_mouse_y)(void) = cc_mouse_y;
    BIND_T("mouse_y", p_mouse_y, 0, TYPE_INT);

    int (*p_mouse_buttons)(void) = cc_mouse_buttons;
    BIND_T("mouse_buttons", p_mouse_buttons, 0, TYPE_INT);

    int (*p_mouse_scroll)(void) = gui_take_mouse_scroll;
    BIND_T("mouse_scroll", p_mouse_scroll, 0, TYPE_INT);

    int (*p_keyboard_ctrl_held)(void) = cc_keyboard_ctrl_held;
    BIND_T("keyboard_ctrl_held", p_keyboard_ctrl_held, 0, TYPE_INT);

    int (*p_gui_win_create)(const char *, int, int, int, int) = cc_gui_win_create;
    BIND_T("gui_win_create", p_gui_win_create, 5, TYPE_INT);

    void (*p_gui_win_close)(int) = cc_gui_win_close;
    BIND("gui_win_close", p_gui_win_close, 1);

    int (*p_gui_win_is_open)(int) = cc_gui_win_is_open;
    BIND_T("gui_win_is_open", p_gui_win_is_open, 1, TYPE_INT);

    int (*p_gui_win_content_x)(int) = cc_gui_win_content_x;
    BIND_T("gui_win_content_x", p_gui_win_content_x, 1, TYPE_INT);

    int (*p_gui_win_content_y)(int) = cc_gui_win_content_y;
    BIND_T("gui_win_content_y", p_gui_win_content_y, 1, TYPE_INT);

    int (*p_gui_win_content_w)(int) = cc_gui_win_content_w;
    BIND_T("gui_win_content_w", p_gui_win_content_w, 1, TYPE_INT);

    int (*p_gui_win_content_h)(int) = cc_gui_win_content_h;
    BIND_T("gui_win_content_h", p_gui_win_content_h, 1, TYPE_INT);

    int (*p_gui_win_poll_key)(int) = cc_gui_win_poll_key;
    BIND_T("gui_win_poll_key", p_gui_win_poll_key, 1, TYPE_INT);

    int (*p_gui_win_begin_paint)(int) = cc_gui_win_begin_paint;
    BIND_T("gui_win_begin_paint", p_gui_win_begin_paint, 1, TYPE_INT);

    int (*p_gui_win_end_paint)(int) = cc_gui_win_end_paint;
    BIND_T("gui_win_end_paint", p_gui_win_end_paint, 1, TYPE_INT);

    int (*p_gui_win_invalidate)(int) = cc_gui_win_invalidate;
    BIND_T("gui_win_invalidate", p_gui_win_invalidate, 1, TYPE_INT);

    int (*p_gui_win_invalidate_rect)(int, int, int, int, int) = cc_gui_win_invalidate_rect;
    BIND_T("gui_win_invalidate_rect", p_gui_win_invalidate_rect, 5, TYPE_INT);

    int (*p_gui_win_present)(int) = cc_gui_win_present;
    BIND_T("gui_win_present", p_gui_win_present, 1, TYPE_INT);

    void (*p_gui_win_flip)(int) = cc_gui_win_flip;
    BIND("gui_win_flip", p_gui_win_flip, 1);

    int (*p_gui_win_can_draw)(int) = cc_gui_win_can_draw;
    BIND_T("gui_win_can_draw", p_gui_win_can_draw, 1, TYPE_INT);

    int (*p_gui_win_focus)(int) = cc_gui_win_focus;
    BIND_T("gui_win_focus", p_gui_win_focus, 1, TYPE_INT);

    int (*p_gui_win_draw_frame)(int) = cc_gui_win_draw_frame;
    BIND_T("gui_win_draw_frame", p_gui_win_draw_frame, 1, TYPE_INT);

    int (*p_shell_buf_rows)(void) = cc_shell_buf_rows;
    BIND_T("shell_buf_rows", p_shell_buf_rows, 0, TYPE_INT);

    int (*p_shell_buf_cols)(void) = cc_shell_buf_cols;
    BIND_T("shell_buf_cols", p_shell_buf_cols, 0, TYPE_INT);

    int (*p_shell_buf_char)(int, int) = cc_shell_buf_char;
    BIND_T("shell_buf_char", p_shell_buf_char, 2, TYPE_INT);

    int (*p_shell_buf_color)(int, int) = cc_shell_buf_color;
    BIND_T("shell_buf_color", p_shell_buf_color, 2, TYPE_INT);

    int (*p_shell_cursor_x)(void) = cc_shell_cursor_x;
    BIND_T("shell_cursor_x", p_shell_cursor_x, 0, TYPE_INT);

    int (*p_shell_cursor_y)(void) = cc_shell_cursor_y;
    BIND_T("shell_cursor_y", p_shell_cursor_y, 0, TYPE_INT);

    void (*p_shell_send_key)(int, int) = cc_shell_send_key;
    BIND("shell_send_key", p_shell_send_key, 2);

    void (*p_gfx2d_char)(int, int, int, int) = cc_gfx2d_char;
    BIND("gfx2d_char", p_gfx2d_char, 4);

    void (*p_gfx2d_char_scaled)(int, int, int, int, int) = cc_gfx2d_char_scaled;
    BIND("gfx2d_char_scaled", p_gfx2d_char_scaled, 5);

    void (*p_gfx2d_text_simple)(int, int, const char *, int) = cc_gfx2d_text_simple;
    BIND("gfx2d_text_simple", p_gfx2d_text_simple, 4);

    uint32_t (*p_ansi_color)(int) = cc_ansi_color;
    BIND_T("ansi_color", p_ansi_color, 1, TYPE_UINT);

    /* String operations - extended */

    char *(*p_strcpy)(char *, const char *) = strcpy;
    BIND_T("strcpy", p_strcpy, 2, TYPE_CHAR_PTR);

    char *(*p_strncpy)(char *, const char *, size_t) = strncpy;
    BIND_T("strncpy", p_strncpy, 3, TYPE_CHAR_PTR);

    char *(*p_strcat)(char *, const char *) = strcat;
    BIND_T("strcat", p_strcat, 2, TYPE_CHAR_PTR);

    char *(*p_strchr)(const char *, int) = strchr;
    BIND_T("strchr", p_strchr, 2, TYPE_CHAR_PTR);

    char *(*p_strstr)(const char *, const char *) = strstr;
    BIND_T("strstr", p_strstr, 2, TYPE_CHAR_PTR);

    int (*p_memcmp)(const void *, const void *, size_t) = memcmp;
    BIND_T("memcmp", p_memcmp, 3, TYPE_INT);

    /* gfx2d - 2D graphics library */
    void (*p_gfx2d_init)(void) = gfx2d_init;
    BIND("gfx2d_init", p_gfx2d_init, 0);

    void (*p_gfx2d_clear)(uint32_t) = gfx2d_clear;
    BIND("gfx2d_clear", p_gfx2d_clear, 1);

    void (*p_gfx2d_flip)(void) = gfx2d_flip;
    BIND("gfx2d_flip", p_gfx2d_flip, 0);

    int (*p_gfx2d_width)(void) = gfx2d_width;
    BIND_T("gfx2d_width", p_gfx2d_width, 0, TYPE_INT);

    int (*p_gfx2d_height)(void) = gfx2d_height;
    BIND_T("gfx2d_height", p_gfx2d_height, 0, TYPE_INT);

    void (*p_gfx2d_pixel)(int, int, uint32_t) = gfx2d_pixel;
    BIND("gfx2d_pixel", p_gfx2d_pixel, 3);

    uint32_t (*p_gfx2d_getpixel)(int, int) = gfx2d_getpixel;
    BIND_T("gfx2d_getpixel", p_gfx2d_getpixel, 2, TYPE_UINT);

    void (*p_gfx2d_pixel_alpha)(int, int, uint32_t) = gfx2d_pixel_alpha;
    BIND("gfx2d_pixel_alpha", p_gfx2d_pixel_alpha, 3);

    void (*p_gfx2d_line)(int, int, int, int, uint32_t) = gfx2d_line;
    BIND("gfx2d_line", p_gfx2d_line, 5);

    void (*p_gfx2d_hline)(int, int, int, uint32_t) = gfx2d_hline;
    BIND("gfx2d_hline", p_gfx2d_hline, 4);

    void (*p_gfx2d_vline)(int, int, int, uint32_t) = gfx2d_vline;
    BIND("gfx2d_vline", p_gfx2d_vline, 4);

    void (*p_gfx2d_rect)(int, int, int, int, uint32_t) = gfx2d_rect;
    BIND("gfx2d_rect", p_gfx2d_rect, 5);

    void (*p_gfx2d_rect_fill)(int, int, int, int, uint32_t) = gfx2d_rect_fill;
    BIND("gfx2d_rect_fill", p_gfx2d_rect_fill, 5);

    void (*p_gfx2d_rect_round)(int, int, int, int, int, uint32_t) = gfx2d_rect_round;
    BIND("gfx2d_rect_round", p_gfx2d_rect_round, 6);

    void (*p_gfx2d_rect_round_fill)(int, int, int, int, int, uint32_t) = gfx2d_rect_round_fill;
    BIND("gfx2d_rect_round_fill", p_gfx2d_rect_round_fill, 6);

    void (*p_gfx2d_circle)(int, int, int, uint32_t) = gfx2d_circle;
    BIND("gfx2d_circle", p_gfx2d_circle, 4);

    void (*p_gfx2d_circle_fill)(int, int, int, uint32_t) = gfx2d_circle_fill;
    BIND("gfx2d_circle_fill", p_gfx2d_circle_fill, 4);

    void (*p_gfx2d_ellipse)(int, int, int, int, uint32_t) = gfx2d_ellipse;
    BIND("gfx2d_ellipse", p_gfx2d_ellipse, 5);

    void (*p_gfx2d_ellipse_fill)(int, int, int, int, uint32_t) = gfx2d_ellipse_fill;
    BIND("gfx2d_ellipse_fill", p_gfx2d_ellipse_fill, 5);

    void (*p_gfx2d_rect_fill_alpha)(int, int, int, int, uint32_t) = gfx2d_rect_fill_alpha;
    BIND("gfx2d_rect_fill_alpha", p_gfx2d_rect_fill_alpha, 5);

    void (*p_gfx2d_gradient_h)(int, int, int, int, uint32_t, uint32_t) = gfx2d_gradient_h;
    BIND("gfx2d_gradient_h", p_gfx2d_gradient_h, 6);

    void (*p_gfx2d_gradient_v)(int, int, int, int, uint32_t, uint32_t) = gfx2d_gradient_v;
    BIND("gfx2d_gradient_v", p_gfx2d_gradient_v, 6);

    void (*p_gfx2d_gradient_h_round)(int, int, int, int, int, uint32_t, uint32_t) =
        gfx2d_gradient_h_round;
    BIND("gfx2d_gradient_h_round", p_gfx2d_gradient_h_round, 7);

    void (*p_gfx2d_gradient_v_round)(int, int, int, int, int, uint32_t, uint32_t) =
        gfx2d_gradient_v_round;
    BIND("gfx2d_gradient_v_round", p_gfx2d_gradient_v_round, 7);

    void (*p_gfx2d_gradient_radial)(int, int, int, int, uint32_t, uint32_t) = gfx2d_gradient_radial;
    BIND("gfx2d_gradient_radial", p_gfx2d_gradient_radial, 6);

    uint32_t (*p_gfx2d_color_hsv)(int, int, int) = gfx2d_color_hsv;
    BIND_T("gfx2d_color_hsv", p_gfx2d_color_hsv, 3, TYPE_UINT);

    void (*p_gfx2d_color_picker_draw_sv)(int, int, int, int, int, int, int) =
        gfx2d_color_picker_draw_sv;
    BIND("gfx2d_color_picker_draw_sv", p_gfx2d_color_picker_draw_sv, 7);

    void (*p_gfx2d_color_picker_draw_hue)(int, int, int, int, int) = gfx2d_color_picker_draw_hue;
    BIND("gfx2d_color_picker_draw_hue", p_gfx2d_color_picker_draw_hue, 5);

    int (*p_gfx2d_color_picker_pick_hue)(int, int, int, int, int, int) =
        gfx2d_color_picker_pick_hue;
    BIND_T("gfx2d_color_picker_pick_hue", p_gfx2d_color_picker_pick_hue, 6, TYPE_INT);

    int (*p_gfx2d_color_picker_pick_sat)(int, int, int, int, int, int) =
        gfx2d_color_picker_pick_sat;
    BIND_T("gfx2d_color_picker_pick_sat", p_gfx2d_color_picker_pick_sat, 6, TYPE_INT);

    int (*p_gfx2d_color_picker_pick_val)(int, int, int, int, int, int) =
        gfx2d_color_picker_pick_val;
    BIND_T("gfx2d_color_picker_pick_val", p_gfx2d_color_picker_pick_val, 6, TYPE_INT);

    void (*p_gfx2d_shadow)(int, int, int, int, int, uint32_t) = gfx2d_shadow;
    BIND("gfx2d_shadow", p_gfx2d_shadow, 6);

    void (*p_gfx2d_dither_rect)(int, int, int, int, uint32_t, uint32_t, int) = gfx2d_dither_rect;
    BIND("gfx2d_dither_rect", p_gfx2d_dither_rect, 7);

    void (*p_gfx2d_scanlines)(int, int, int, int, int) = gfx2d_scanlines;
    BIND("gfx2d_scanlines", p_gfx2d_scanlines, 5);

    void (*p_gfx2d_clip_set)(int, int, int, int) = gfx2d_clip_set;
    BIND("gfx2d_clip_set", p_gfx2d_clip_set, 4);

    void (*p_gfx2d_clip_clear)(void) = gfx2d_clip_clear;
    BIND("gfx2d_clip_clear", p_gfx2d_clip_clear, 0);

    int (*p_gfx2d_image_load)(const char *) = gfx2d_image_load;
    BIND_T("gfx2d_image_load", p_gfx2d_image_load, 1, TYPE_INT);

    int (*p_gfx2d_image_load_mem)(const uint8_t *, uint32_t) = gfx2d_image_load_mem;
    BIND_T("gfx2d_image_load_mem", p_gfx2d_image_load_mem, 2, TYPE_INT);

    int (*p_kdeflate_raw)(const uint8_t *, uint32_t, uint8_t *, uint32_t) = kdeflate_raw;
    BIND_T("kdeflate_raw", p_kdeflate_raw, 4, TYPE_INT);

    int (*p_png_decode_mem)(const uint8_t *, uint32_t, uint32_t **, int *, int *) = png_decode_mem;
    BIND_T("png_decode_mem", p_png_decode_mem, 5, TYPE_INT);
    int (*p_jpeg_decode_mem)(const uint8_t *, uint32_t, uint32_t **, int *, int *) =
        jpeg_decode_mem;
    BIND_T("jpeg_decode_mem", p_jpeg_decode_mem, 5, TYPE_INT);

    void (*p_gfx2d_image_free)(int) = gfx2d_image_free;
    BIND("gfx2d_image_free", p_gfx2d_image_free, 1);

    void (*p_gfx2d_image_draw)(int, int, int) = gfx2d_image_draw;
    BIND("gfx2d_image_draw", p_gfx2d_image_draw, 3);

    void (*p_gfx2d_image_draw_scaled)(int, int, int, int, int) = gfx2d_image_draw_scaled;
    BIND("gfx2d_image_draw_scaled", p_gfx2d_image_draw_scaled, 5);

    void (*p_gfx2d_image_draw_region)(int, int, int, int, int, int, int) = gfx2d_image_draw_region;
    BIND("gfx2d_image_draw_region", p_gfx2d_image_draw_region, 7);

    int (*p_gfx2d_image_width)(int) = gfx2d_image_width;
    BIND_T("gfx2d_image_width", p_gfx2d_image_width, 1, TYPE_INT);

    int (*p_gfx2d_image_height)(int) = gfx2d_image_height;
    BIND_T("gfx2d_image_height", p_gfx2d_image_height, 1, TYPE_INT);

    uint32_t (*p_gfx2d_image_get_pixel)(int, int, int) = gfx2d_image_get_pixel;
    BIND_T("gfx2d_image_get_pixel", p_gfx2d_image_get_pixel, 3, TYPE_UINT);

    void (*p_gfx2d_image_draw_transformed)(int, int, int) = gfx2d_image_draw_transformed;
    BIND("gfx2d_image_draw_transformed", p_gfx2d_image_draw_transformed, 3);

    int (*p_gfx2d_sprite_load)(const char *) = gfx2d_sprite_load;
    BIND_T("gfx2d_sprite_load", p_gfx2d_sprite_load, 1, TYPE_INT);

    void (*p_gfx2d_sprite_free)(int) = gfx2d_sprite_free;
    BIND("gfx2d_sprite_free", p_gfx2d_sprite_free, 1);

    void (*p_gfx2d_sprite_draw)(int, int, int) = gfx2d_sprite_draw;
    BIND("gfx2d_sprite_draw", p_gfx2d_sprite_draw, 3);

    void (*p_gfx2d_sprite_draw_alpha)(int, int, int) = gfx2d_sprite_draw_alpha;
    BIND("gfx2d_sprite_draw_alpha", p_gfx2d_sprite_draw_alpha, 3);

    void (*p_gfx2d_sprite_draw_scaled)(int, int, int, int, int) = gfx2d_sprite_draw_scaled;
    BIND("gfx2d_sprite_draw_scaled", p_gfx2d_sprite_draw_scaled, 5);

    int (*p_gfx2d_sprite_width)(int) = gfx2d_sprite_width;
    BIND_T("gfx2d_sprite_width", p_gfx2d_sprite_width, 1, TYPE_INT);

    int (*p_gfx2d_sprite_height)(int) = gfx2d_sprite_height;
    BIND_T("gfx2d_sprite_height", p_gfx2d_sprite_height, 1, TYPE_INT);

    void (*p_gfx2d_text)(int, int, const char *, uint32_t, int) = gfx2d_text;
    BIND("gfx2d_text", p_gfx2d_text, 5);

    void (*p_gfx2d_text_shadow)(int, int, const char *, uint32_t, uint32_t, int) =
        gfx2d_text_shadow;
    BIND("gfx2d_text_shadow", p_gfx2d_text_shadow, 6);

    void (*p_gfx2d_text_outline)(int, int, const char *, uint32_t, uint32_t, int) =
        gfx2d_text_outline;
    BIND("gfx2d_text_outline", p_gfx2d_text_outline, 6);

    void (*p_gfx2d_text_wrap)(int, int, int, const char *, uint32_t, int) = gfx2d_text_wrap;
    BIND("gfx2d_text_wrap", p_gfx2d_text_wrap, 6);

    int (*p_gfx2d_text_width)(const char *, int) = gfx2d_text_width;
    BIND_T("gfx2d_text_width", p_gfx2d_text_width, 2, TYPE_INT);

    int (*p_gfx2d_text_height)(int) = gfx2d_text_height;
    BIND_T("gfx2d_text_height", p_gfx2d_text_height, 1, TYPE_INT);

    /* gfx2d filters and post-processing */
    void (*p_gfx2d_effects_init)(void) = gfx2d_effects_init;
    BIND("gfx2d_effects_init", p_gfx2d_effects_init, 0);

    void (*p_gfx2d_blur_box)(int, int, int, int, int) = gfx2d_blur_box;
    BIND("gfx2d_blur_box", p_gfx2d_blur_box, 5);

    void (*p_gfx2d_blur_box_surface)(int, int) = gfx2d_blur_box_surface;
    BIND("gfx2d_blur_box_surface", p_gfx2d_blur_box_surface, 2);

    void (*p_gfx2d_blur_gaussian)(int, int, int, int, int) = gfx2d_blur_gaussian;
    BIND("gfx2d_blur_gaussian", p_gfx2d_blur_gaussian, 5);

    void (*p_gfx2d_blur_motion)(int, int, int, int, int, int) = gfx2d_blur_motion;
    BIND("gfx2d_blur_motion", p_gfx2d_blur_motion, 6);

    void (*p_gfx2d_brightness)(int, int, int, int, int) = gfx2d_brightness;
    BIND("gfx2d_brightness", p_gfx2d_brightness, 5);

    void (*p_gfx2d_contrast)(int, int, int, int, int) = gfx2d_contrast;
    BIND("gfx2d_contrast", p_gfx2d_contrast, 5);

    void (*p_gfx2d_saturation)(int, int, int, int, int) = gfx2d_saturation;
    BIND("gfx2d_saturation", p_gfx2d_saturation, 5);

    void (*p_gfx2d_hue_shift)(int, int, int, int, int) = gfx2d_hue_shift;
    BIND("gfx2d_hue_shift", p_gfx2d_hue_shift, 5);

    void (*p_gfx2d_tint_ex)(int, int, int, int, uint32_t, int, int) = gfx2d_tint_ex;
    BIND("gfx2d_tint_ex", p_gfx2d_tint_ex, 7);

    void (*p_gfx2d_edges)(int, int, int, int, uint32_t) = gfx2d_edges;
    BIND("gfx2d_edges", p_gfx2d_edges, 5);

    void (*p_gfx2d_emboss)(int, int, int, int, int) = gfx2d_emboss;
    BIND("gfx2d_emboss", p_gfx2d_emboss, 5);

    void (*p_gfx2d_posterize)(int, int, int, int, int) = gfx2d_posterize;
    BIND("gfx2d_posterize", p_gfx2d_posterize, 5);

    void (*p_gfx2d_convolve_3x3)(int, int, int, int, int *, int) = gfx2d_convolve_3x3;
    BIND("gfx2d_convolve_3x3", p_gfx2d_convolve_3x3, 6);

    void (*p_gfx2d_convolve_5x5)(int, int, int, int, int *, int) = gfx2d_convolve_5x5;
    BIND("gfx2d_convolve_5x5", p_gfx2d_convolve_5x5, 6);

    void (*p_gfx2d_chromatic_aberration)(int, int, int, int, int) = gfx2d_chromatic_aberration;
    BIND("gfx2d_chromatic_aberration", p_gfx2d_chromatic_aberration, 5);

    void (*p_gfx2d_scanlines_ex)(int, int, int, int, int, int) = gfx2d_scanlines_ex;
    BIND("gfx2d_scanlines_ex", p_gfx2d_scanlines_ex, 6);

    void (*p_gfx2d_noise)(int, int, int, int, int, uint32_t) = gfx2d_noise;
    BIND("gfx2d_noise", p_gfx2d_noise, 6);

    /* gfx2d assets and bitmap fonts */
    void (*p_gfx2d_assets_init)(void) = gfx2d_assets_init;
    BIND("gfx2d_assets_init", p_gfx2d_assets_init, 0);

    int (*p_gfx2d_font_load)(const char *) = gfx2d_font_load;
    BIND_T("gfx2d_font_load", p_gfx2d_font_load, 1, TYPE_INT);

    void (*p_gfx2d_font_set_default)(int) = gfx2d_font_set_default;
    BIND("gfx2d_font_set_default", p_gfx2d_font_set_default, 1);

    void (*p_gfx2d_text_ex)(int, int, const char *, uint32_t, int, int) = gfx2d_text_ex;
    BIND("gfx2d_text_ex", p_gfx2d_text_ex, 6);

    void (*p_gfx2d_font_free)(int) = gfx2d_font_free;
    BIND("gfx2d_font_free", p_gfx2d_font_free, 1);

    /* gfx2d affine transforms */
    void (*p_gfx2d_transform_init)(void) = gfx2d_transform_init;
    BIND("gfx2d_transform_init", p_gfx2d_transform_init, 0);

    void (*p_gfx2d_push_transform)(void) = gfx2d_push_transform;
    BIND("gfx2d_push_transform", p_gfx2d_push_transform, 0);

    void (*p_gfx2d_pop_transform)(void) = gfx2d_pop_transform;
    BIND("gfx2d_pop_transform", p_gfx2d_pop_transform, 0);

    void (*p_gfx2d_reset_transform)(void) = gfx2d_reset_transform;
    BIND("gfx2d_reset_transform", p_gfx2d_reset_transform, 0);

    void (*p_gfx2d_translate)(int, int) = gfx2d_translate;
    BIND("gfx2d_translate", p_gfx2d_translate, 2);

    void (*p_gfx2d_rotate)(int) = gfx2d_rotate;
    BIND("gfx2d_rotate", p_gfx2d_rotate, 1);

    void (*p_gfx2d_scale)(int, int) = gfx2d_scale;
    BIND("gfx2d_scale", p_gfx2d_scale, 2);

    void (*p_gfx2d_set_matrix)(int *) = gfx2d_set_matrix;
    BIND("gfx2d_set_matrix", p_gfx2d_set_matrix, 1);

    void (*p_gfx2d_get_matrix)(int *) = gfx2d_get_matrix;
    BIND("gfx2d_get_matrix", p_gfx2d_get_matrix, 1);

    void (*p_gfx2d_transform_point)(int, int, int *, int *) = gfx2d_transform_point;
    BIND("gfx2d_transform_point", p_gfx2d_transform_point, 4);

    void (*p_gfx2d_text_transformed)(int, int, const char *, uint32_t, int) =
        gfx2d_text_transformed;
    BIND("gfx2d_text_transformed", p_gfx2d_text_transformed, 5);

    /* GUI module initialization */
    void (*p_gui_widgets_init)(void) = gui_widgets_init;
    BIND("gui_widgets_init", p_gui_widgets_init, 0);

    void (*p_gui_containers_init)(void) = gui_containers_init;
    BIND("gui_containers_init", p_gui_containers_init, 0);

    void (*p_gui_menus_init)(void) = gui_menus_init;
    BIND("gui_menus_init", p_gui_menus_init, 0);

    void (*p_gui_events_init)(void) = gui_events_init;
    BIND("gui_events_init", p_gui_events_init, 0);

    /* GUI themes */
    void (*p_gui_themes_init)(void) = gui_themes_init;
    BIND("gui_themes_init", p_gui_themes_init, 0);

    void (*p_ui_theme_set)(const ui_theme_t *) = ui_theme_set;
    BIND("ui_theme_set", p_ui_theme_set, 1);

    void (*p_ui_theme_reset_default)(void) = ui_theme_reset_default;
    BIND("ui_theme_reset_default", p_ui_theme_reset_default, 0);

    int (*p_ui_theme_load)(const char *) = ui_theme_load;
    BIND_T("ui_theme_load", p_ui_theme_load, 1, TYPE_INT);

    int (*p_ui_theme_save)(const char *) = ui_theme_save;
    BIND_T("ui_theme_save", p_ui_theme_save, 1, TYPE_INT);

    const ui_theme_t *(*p_ui_theme_windows95)(void) = cc_ui_theme_windows95;
    BIND_T("ui_theme_windows95", p_ui_theme_windows95, 0, TYPE_PTR);

    const ui_theme_t *(*p_ui_theme_dark_mode)(void) = cc_ui_theme_dark_mode;
    BIND_T("ui_theme_dark_mode", p_ui_theme_dark_mode, 0, TYPE_PTR);

    const ui_theme_t *(*p_ui_theme_pastel_dream)(void) = cc_ui_theme_pastel_dream;
    BIND_T("ui_theme_pastel_dream", p_ui_theme_pastel_dream, 0, TYPE_PTR);

    /* fontsys: TTF font system bindings (kernel-side JIT). */
    int (*p_fontsys_match)(const char *, int, int, int) = fontsys_match;
    BIND_T("fontsys_match", p_fontsys_match, 4, TYPE_INT);

    void (*p_fontsys_set_os_default)(int, int) = fontsys_set_os_default;
    BIND("fontsys_set_os_default", p_fontsys_set_os_default, 2);

    int (*p_fontsys_get_os_default_face)(void) = fontsys_get_os_default_face;
    BIND_T("fontsys_get_os_default_face", p_fontsys_get_os_default_face, 0, TYPE_INT);

    int (*p_fontsys_get_os_default_size)(void) = fontsys_get_os_default_size;
    BIND_T("fontsys_get_os_default_size", p_fontsys_get_os_default_size, 0, TYPE_INT);

    int (*p_fontsys_face_count)(void) = fontsys_face_count;
    BIND_T("fontsys_face_count", p_fontsys_face_count, 0, TYPE_INT);

    const char *(*p_fontsys_face_family)(int) = fontsys_face_family;
    BIND_T("fontsys_face_family", p_fontsys_face_family, 1, TYPE_CHAR_PTR);

    int (*p_fontsys_face_weight)(int) = fontsys_face_weight;
    BIND_T("fontsys_face_weight", p_fontsys_face_weight, 1, TYPE_INT);

    int (*p_fontsys_face_italic)(int) = fontsys_face_italic;
    BIND_T("fontsys_face_italic", p_fontsys_face_italic, 1, TYPE_INT);

    int (*p_fontsys_register_file)(const char *) = fontsys_register_file;
    BIND_T("fontsys_register_file", p_fontsys_register_file, 1, TYPE_INT);

    int (*p_fontsys_register_blob)(const char *, int, int) = fontsys_register_blob;
    BIND_T("fontsys_register_blob", p_fontsys_register_blob, 3, TYPE_INT);

    int (*p_fontsys_unregister)(int) = fontsys_unregister;
    BIND_T("fontsys_unregister", p_fontsys_unregister, 1, TYPE_INT);

    int (*p_fontsys_face_has_cp)(int, int) = fontsys_face_has_cp;
    BIND_T("fontsys_face_has_cp", p_fontsys_face_has_cp, 2, TYPE_INT);

    int (*p_fontsys_find_face_with_cp)(int) = fontsys_find_face_with_cp;
    BIND_T("fontsys_find_face_with_cp", p_fontsys_find_face_with_cp, 1, TYPE_INT);

    int (*p_fontsys_run_width)(int, int, const char *, int) = fontsys_run_width;
    BIND_T("fontsys_run_width", p_fontsys_run_width, 4, TYPE_INT);

    int (*p_fontsys_advance)(int, int, int) = fontsys_advance;
    BIND_T("fontsys_advance", p_fontsys_advance, 3, TYPE_INT);

    void (*p_fontsys_draw_run_styled)(int, int, int, int, const char *, int, uint32_t, int, int) =
        fontsys_draw_run_styled;
    BIND("fontsys_draw_run_styled", p_fontsys_draw_run_styled, 9);

    int (*p_fontsys_ascent)(int, int) = fontsys_ascent;
    BIND_T("fontsys_ascent", p_fontsys_ascent, 2, TYPE_INT);

    int (*p_fontsys_italic_extra)(int) = fontsys_italic_extra;
    BIND_T("fontsys_italic_extra", p_fontsys_italic_extra, 1, TYPE_INT);

    int (*p_fontsys_line_height)(int, int) = fontsys_line_height;
    BIND_T("fontsys_line_height", p_fontsys_line_height, 2, TYPE_INT);

    int (*p_gfx2d_glyph_advance)(char, int) = gfx2d_glyph_advance;
    BIND_T("gfx2d_glyph_advance", p_gfx2d_glyph_advance, 2, TYPE_INT);

    int (*p_gfx2d_text_width_n)(const char *, int, int) = gfx2d_text_width_n;
    BIND_T("gfx2d_text_width_n", p_gfx2d_text_width_n, 3, TYPE_INT);

    void (*p_gfx2d_text_n)(int, int, const char *, int, uint32_t, int) = gfx2d_text_n;
    BIND("gfx2d_text_n", p_gfx2d_text_n, 6);

    void (*p_gfx2d_vignette)(int) = gfx2d_vignette;
    BIND("gfx2d_vignette", p_gfx2d_vignette, 1);

    void (*p_gfx2d_pixelate)(int, int, int, int, int) = gfx2d_pixelate;
    BIND("gfx2d_pixelate", p_gfx2d_pixelate, 5);

    void (*p_gfx2d_invert)(int, int, int, int) = gfx2d_invert;
    BIND("gfx2d_invert", p_gfx2d_invert, 4);

    void (*p_gfx2d_tint)(int, int, int, int, uint32_t, int) = gfx2d_tint;
    BIND("gfx2d_tint", p_gfx2d_tint, 6);

    void (*p_gfx2d_bevel)(int, int, int, int, int) = gfx2d_bevel;
    BIND("gfx2d_bevel", p_gfx2d_bevel, 5);

    void (*p_gfx2d_panel)(int, int, int, int) = gfx2d_panel;
    BIND("gfx2d_panel", p_gfx2d_panel, 4);

    void (*p_gfx2d_titlebar)(int, int, int, int, uint32_t, uint32_t) = gfx2d_titlebar;
    BIND("gfx2d_titlebar", p_gfx2d_titlebar, 6);

    void (*p_gfx2d_copper_bars)(int, int, int, int *) = gfx2d_copper_bars;
    BIND("gfx2d_copper_bars", p_gfx2d_copper_bars, 4);

    void (*p_gfx2d_plasma)(int, int, int, int, int) = gfx2d_plasma;
    BIND("gfx2d_plasma", p_gfx2d_plasma, 5);

    void (*p_gfx2d_checkerboard)(int, int, int, int, int, uint32_t, uint32_t) = gfx2d_checkerboard;
    BIND("gfx2d_checkerboard", p_gfx2d_checkerboard, 7);

    /* gfx2d - blend modes */
    void (*p_gfx2d_blend_mode)(int) = gfx2d_blend_mode;
    BIND("gfx2d_blend_mode", p_gfx2d_blend_mode, 1);

    /* gfx2d - surfaces */
    int (*p_gfx2d_surface_alloc)(int, int) = gfx2d_surface_alloc;
    BIND_T("gfx2d_surface_alloc", p_gfx2d_surface_alloc, 2, TYPE_INT);

    void (*p_gfx2d_surface_free)(int) = gfx2d_surface_free;
    BIND("gfx2d_surface_free", p_gfx2d_surface_free, 1);

    void (*p_gfx2d_surface_fill)(int, uint32_t) = gfx2d_surface_fill;
    BIND("gfx2d_surface_fill", p_gfx2d_surface_fill, 2);

    void (*p_gfx2d_surface_set_active)(int) = gfx2d_surface_set_active;
    BIND("gfx2d_surface_set_active", p_gfx2d_surface_set_active, 1);

    void (*p_gfx2d_surface_unset_active)(void) = gfx2d_surface_unset_active;
    BIND("gfx2d_surface_unset_active", p_gfx2d_surface_unset_active, 0);

    void (*p_gfx2d_surface_blit)(int, int, int) = gfx2d_surface_blit;
    BIND("gfx2d_surface_blit", p_gfx2d_surface_blit, 3);

    void (*p_gfx2d_surface_blit_alpha)(int, int, int, int) = gfx2d_surface_blit_alpha;
    BIND("gfx2d_surface_blit_alpha", p_gfx2d_surface_blit_alpha, 4);

    void (*p_gfx2d_surface_blit_scaled)(int, int, int, int, int) = gfx2d_surface_blit_scaled;
    BIND("gfx2d_surface_blit_scaled", p_gfx2d_surface_blit_scaled, 5);

    void (*p_gfx2d_capture_screen_to_surface)(int) = gfx2d_capture_screen_to_surface;
    BIND("gfx2d_capture_screen_to_surface", p_gfx2d_capture_screen_to_surface, 1);

    /* gfx2d - tweening */
    int (*p_gfx2d_tween_linear)(int, int, int, int) = gfx2d_tween_linear;
    BIND_T("gfx2d_tween_linear", p_gfx2d_tween_linear, 4, TYPE_INT);

    int (*p_gfx2d_tween_ease_in_out)(int, int, int, int) = gfx2d_tween_ease_in_out;
    BIND_T("gfx2d_tween_ease_in_out", p_gfx2d_tween_ease_in_out, 4, TYPE_INT);

    int (*p_gfx2d_tween_bounce)(int, int, int, int) = gfx2d_tween_bounce;
    BIND_T("gfx2d_tween_bounce", p_gfx2d_tween_bounce, 4, TYPE_INT);

    int (*p_gfx2d_tween_elastic)(int, int, int, int) = gfx2d_tween_elastic;
    BIND_T("gfx2d_tween_elastic", p_gfx2d_tween_elastic, 4, TYPE_INT);

    /* gfx2d - particles */
    int (*p_gfx2d_particles_create)(void) = gfx2d_particles_create;
    BIND_T("gfx2d_particles_create", p_gfx2d_particles_create, 0, TYPE_INT);

    void (*p_gfx2d_particles_free)(int) = gfx2d_particles_free;
    BIND("gfx2d_particles_free", p_gfx2d_particles_free, 1);

    void (*p_gfx2d_particle_emit)(int, int, int, int, int, uint32_t, int) = gfx2d_particle_emit;
    BIND("gfx2d_particle_emit", p_gfx2d_particle_emit, 7);

    void (*p_gfx2d_particles_update)(int, int) = gfx2d_particles_update;
    BIND("gfx2d_particles_update", p_gfx2d_particles_update, 2);

    void (*p_gfx2d_particles_draw)(int) = gfx2d_particles_draw;
    BIND("gfx2d_particles_draw", p_gfx2d_particles_draw, 1);

    int (*p_gfx2d_particles_alive)(int) = gfx2d_particles_alive;
    BIND_T("gfx2d_particles_alive", p_gfx2d_particles_alive, 1, TYPE_INT);

    /* gfx2d - drawing tools */
    void (*p_gfx2d_tri)(int, int, int, int, int, int, uint32_t) = gfx2d_tri;
    BIND("gfx2d_tri", p_gfx2d_tri, 7);

    void (*p_gfx2d_bezier)(int, int, int, int, int, int, uint32_t) = gfx2d_bezier;
    BIND("gfx2d_bezier", p_gfx2d_bezier, 7);

    void (*p_gfx2d_tri_fill)(int, int, int, int, int, int, uint32_t) = gfx2d_tri_fill;
    BIND("gfx2d_tri_fill", p_gfx2d_tri_fill, 7);

    void (*p_gfx2d_tri_fill_gradient)(int, int, uint32_t, int, int, uint32_t, int, int, uint32_t) =
        gfx2d_tri_fill_gradient;
    BIND("gfx2d_tri_fill_gradient", p_gfx2d_tri_fill_gradient, 9);

    void (*p_gfx2d_line_thick)(int, int, int, int, int, uint32_t) = gfx2d_line_thick;
    BIND("gfx2d_line_thick", p_gfx2d_line_thick, 6);

    void (*p_gfx2d_circle_thick)(int, int, int, int, uint32_t) = gfx2d_circle_thick;
    BIND("gfx2d_circle_thick", p_gfx2d_circle_thick, 5);

    void (*p_gfx2d_line_aa)(int, int, int, int, uint32_t) = gfx2d_line_aa;
    BIND("gfx2d_line_aa", p_gfx2d_line_aa, 5);

    void (*p_gfx2d_flood_fill)(int, int, uint32_t) = gfx2d_flood_fill;
    BIND("gfx2d_flood_fill", p_gfx2d_flood_fill, 3);

    /* gfx2d - fullscreen mode */
    void (*p_gfx2d_fullscreen_enter)(void) = gfx2d_fullscreen_enter;
    BIND("gfx2d_fullscreen_enter", p_gfx2d_fullscreen_enter, 0);

    void (*p_gfx2d_fullscreen_exit)(void) = gfx2d_fullscreen_exit;
    BIND("gfx2d_fullscreen_exit", p_gfx2d_fullscreen_exit, 0);

    void (*p_gfx2d_window_reset)(int, int, int, int) = gfx2d_window_reset;
    BIND("gfx2d_window_reset", p_gfx2d_window_reset, 4);

    int (*p_gfx2d_window_frame)(const char *, int, int, int, int) = gfx2d_window_frame;
    BIND_T("gfx2d_window_frame", p_gfx2d_window_frame, 5, TYPE_INT);

    int (*p_gfx2d_window_x)(void) = gfx2d_window_x;
    BIND_T("gfx2d_window_x", p_gfx2d_window_x, 0, TYPE_INT);

    int (*p_gfx2d_window_y)(void) = gfx2d_window_y;
    BIND_T("gfx2d_window_y", p_gfx2d_window_y, 0, TYPE_INT);

    int (*p_gfx2d_window_w)(void) = gfx2d_window_w;
    BIND_T("gfx2d_window_w", p_gfx2d_window_w, 0, TYPE_INT);

    int (*p_gfx2d_window_h)(void) = gfx2d_window_h;
    BIND_T("gfx2d_window_h", p_gfx2d_window_h, 0, TYPE_INT);

    int (*p_gfx2d_window_content_x)(void) = gfx2d_window_content_x;
    BIND_T("gfx2d_window_content_x", p_gfx2d_window_content_x, 0, TYPE_INT);

    int (*p_gfx2d_window_content_y)(void) = gfx2d_window_content_y;
    BIND_T("gfx2d_window_content_y", p_gfx2d_window_content_y, 0, TYPE_INT);

    int (*p_gfx2d_window_content_w)(void) = gfx2d_window_content_w;
    BIND_T("gfx2d_window_content_w", p_gfx2d_window_content_w, 0, TYPE_INT);

    int (*p_gfx2d_window_content_h)(void) = gfx2d_window_content_h;
    BIND_T("gfx2d_window_content_h", p_gfx2d_window_content_h, 0, TYPE_INT);

    int (*p_gfx2d_app_toolbar)(const char *, int, int, int) = gfx2d_app_toolbar;
    BIND_T("gfx2d_app_toolbar", p_gfx2d_app_toolbar, 4, TYPE_INT);

    void (*p_gfx2d_minimize)(const char *) = gfx2d_minimize;
    BIND("gfx2d_minimize", p_gfx2d_minimize, 1);
    int (*p_gfx2d_should_quit)(void) = gfx2d_should_quit;
    BIND_T("gfx2d_should_quit", p_gfx2d_should_quit, 0, TYPE_INT);

    void (*p_gfx2d_draw_cursor)(void) = gfx2d_draw_cursor;
    BIND("gfx2d_draw_cursor", p_gfx2d_draw_cursor, 0);

    void (*p_gfx2d_begin_update)(int, int, int, int) = gfx2d_begin_update;
    BIND("gfx2d_begin_update", p_gfx2d_begin_update, 4);

    void (*p_gfx2d_move_cursor)(void) = gfx2d_move_cursor;
    BIND("gfx2d_move_cursor", p_gfx2d_move_cursor, 0);

    void (*p_gfx2d_cursor_hide)(void) = gfx2d_cursor_hide;
    BIND("gfx2d_cursor_hide", p_gfx2d_cursor_hide, 0);

    void (*p_desktop_bg_set_mode_anim)(void) = desktop_bg_set_mode_anim;
    BIND("desktop_bg_set_mode_anim", p_desktop_bg_set_mode_anim, 0);

    void (*p_desktop_bg_set_mode_solid)(uint32_t) = desktop_bg_set_mode_solid;
    BIND("desktop_bg_set_mode_solid", p_desktop_bg_set_mode_solid, 1);

    void (*p_desktop_bg_set_mode_gradient)(uint32_t, uint32_t) = desktop_bg_set_mode_gradient;
    BIND("desktop_bg_set_mode_gradient", p_desktop_bg_set_mode_gradient, 2);

    void (*p_desktop_bg_set_mode_tiled_pattern)(int, uint32_t, uint32_t) =
        desktop_bg_set_mode_tiled_pattern;
    BIND("desktop_bg_set_mode_tiled_pattern", p_desktop_bg_set_mode_tiled_pattern, 3);

    int (*p_desktop_bg_set_mode_tiled_bmp)(const char *) = desktop_bg_set_mode_tiled_bmp;
    BIND_T("desktop_bg_set_mode_tiled_bmp", p_desktop_bg_set_mode_tiled_bmp, 1, TYPE_INT);

    int (*p_desktop_bg_set_mode_bmp)(const char *) = desktop_bg_set_mode_bmp;
    BIND_T("desktop_bg_set_mode_bmp", p_desktop_bg_set_mode_bmp, 1, TYPE_INT);

    int (*p_desktop_bg_get_mode)(void) = desktop_bg_get_mode;
    BIND_T("desktop_bg_get_mode", p_desktop_bg_get_mode, 0, TYPE_INT);

    uint32_t (*p_desktop_bg_get_solid_color)(void) = desktop_bg_get_solid_color;
    BIND_T("desktop_bg_get_solid_color", p_desktop_bg_get_solid_color, 0, TYPE_UINT);

    void (*p_desktop_bg_set_anim_theme)(int) = desktop_bg_set_anim_theme;
    BIND("desktop_bg_set_anim_theme", p_desktop_bg_set_anim_theme, 1);

    int (*p_desktop_bg_get_anim_theme)(void) = desktop_bg_get_anim_theme;
    BIND_T("desktop_bg_get_anim_theme", p_desktop_bg_get_anim_theme, 0, TYPE_INT);

    int (*p_desktop_bg_get_tiled_pattern)(void) = desktop_bg_get_tiled_pattern;
    BIND_T("desktop_bg_get_tiled_pattern", p_desktop_bg_get_tiled_pattern, 0, TYPE_INT);

    int (*p_desktop_bg_get_tiled_use_bmp)(void) = desktop_bg_get_tiled_use_bmp;
    BIND_T("desktop_bg_get_tiled_use_bmp", p_desktop_bg_get_tiled_use_bmp, 0, TYPE_INT);

    /* Fixed-point math (16.16) */

    int (*p_fp_mul)(int, int) = cc_fp_mul;
    BIND_T("fp_mul", p_fp_mul, 2, TYPE_INT);

    int (*p_fp_div)(int, int) = cc_fp_div;
    BIND_T("fp_div", p_fp_div, 2, TYPE_INT);

    int (*p_fp_from_int)(int) = cc_fp_from_int;
    BIND_T("fp_from_int", p_fp_from_int, 1, TYPE_INT);

    int (*p_fp_to_int)(int) = cc_fp_to_int;
    BIND_T("fp_to_int", p_fp_to_int, 1, TYPE_INT);

    int (*p_fp_frac)(int) = cc_fp_frac;
    BIND_T("fp_frac", p_fp_frac, 1, TYPE_INT);

    int (*p_fp_one)(void) = cc_fp_one;
    BIND_T("FP_ONE", p_fp_one, 0, TYPE_INT);

    /* BMP image encoding/decoding */

    int (*p_bmp_get_info)(const char *, bmp_info_t *) = bmp_get_info;
    BIND_T("bmp_get_info", p_bmp_get_info, 2, TYPE_INT);

    int (*p_bmp_decode)(const char *, uint32_t *, uint32_t) = bmp_decode;
    BIND_T("bmp_decode", p_bmp_decode, 3, TYPE_INT);

    int (*p_bmp_encode)(const char *, const uint32_t *, uint32_t, uint32_t) = bmp_encode;
    BIND_T("bmp_encode", p_bmp_encode, 4, TYPE_INT);

    int (*p_bmp_decode_to_fb)(const char *, int, int) = bmp_decode_to_fb;
    BIND_T("bmp_decode_to_fb", p_bmp_decode_to_fb, 3, TYPE_INT);

    int (*p_bmp_decode_to_surface_fit)(const char *, int, int, int) = bmp_decode_to_surface_fit;
    BIND_T("bmp_decode_to_surface_fit", p_bmp_decode_to_surface_fit, 4, TYPE_INT);

    /* File dialogs */

    int (*p_file_dlg_open)(const char *, char *, const char *) = gfx2d_file_dialog_open;
    BIND_T("file_dialog_open", p_file_dlg_open, 3, TYPE_INT);

    int (*p_file_dlg_save)(const char *, const char *, char *, const char *) =
        gfx2d_file_dialog_save;
    BIND_T("file_dialog_save", p_file_dlg_save, 4, TYPE_INT);

    /* VFS helpers */

    int (*p_vfs_read_all)(const char *, void *, uint32_t) = vfs_read_all;
    BIND_T("vfs_read_all", p_vfs_read_all, 3, TYPE_INT);

    int (*p_vfs_write_all)(const char *, const void *, uint32_t) = vfs_write_all;
    BIND_T("vfs_write_all", p_vfs_write_all, 3, TYPE_INT);

    int (*p_vfs_replace)(const char *, const void *, uint32_t) = vfs_replace;
    BIND_T("vfs_replace", p_vfs_replace, 3, TYPE_INT);

    int (*p_vfs_read_text)(const char *, char *, uint32_t) = vfs_read_text;
    BIND_T("vfs_read_text", p_vfs_read_text, 3, TYPE_INT);

    int (*p_vfs_write_text)(const char *, const char *) = vfs_write_text;
    BIND_T("vfs_write_text", p_vfs_write_text, 2, TYPE_INT);

    int (*p_vfs_copy_file)(const char *, const char *) = vfs_copy_file;
    BIND_T("vfs_copy_file", p_vfs_copy_file, 2, TYPE_INT);

    /* String extras */

    char *(*p_strrchr)(const char *, int) = strrchr;
    BIND_T("strrchr", p_strrchr, 2, TYPE_CHAR_PTR);

    /* Dialog helpers */

    int (*p_confirm_dlg)(const char *) = gfx2d_confirm_dialog;
    BIND_T("confirm_dialog", p_confirm_dlg, 1, TYPE_INT);

    int (*p_input_dlg)(const char *, char *, int) = gfx2d_input_dialog;
    BIND_T("input_dialog", p_input_dlg, 3, TYPE_INT);

    void (*p_message_dlg)(const char *) = gfx2d_message_dialog;
    BIND("message_dialog", p_message_dlg, 1);

    int (*p_popup_menu)(int, int, const char **, int) = gfx2d_popup_menu;
    BIND_T("popup_menu", p_popup_menu, 4, TYPE_INT);

    /* Desktop icon system */
    int (*p_icon_register)(const char *, const char *, int, int) = gfx2d_icon_register;
    BIND_T("register_desktop_icon", p_icon_register, 4, TYPE_INT);

    void (*p_icon_set_desc)(int, const char *) = gfx2d_icon_set_desc;
    BIND("set_icon_desc", p_icon_set_desc, 2);

    void (*p_icon_set_type)(int, int) = gfx2d_icon_set_type;
    BIND("set_icon_type", p_icon_set_type, 2);

    void (*p_icon_set_color)(int, uint32_t) = gfx2d_icon_set_color;
    BIND("set_icon_color", p_icon_set_color, 2);

    void (*p_icon_set_drawer)(int, void (*)(int, int)) = gfx2d_icon_set_custom_drawer;
    {
        cc_function_pointer_signature_t drawer_signature;
        cc_function_pointer_signature_t setter_signature;
        int drawer_signature_handle;
        memset(&drawer_signature, 0, sizeof(drawer_signature));
        memset(drawer_signature.param_struct_indices, -1,
               sizeof(drawer_signature.param_struct_indices));
        drawer_signature.return_type = TYPE_VOID;
        drawer_signature.return_struct_index = -1;
        drawer_signature.param_count = 2;
        drawer_signature.param_types[0] = TYPE_INT;
        drawer_signature.param_types[1] = TYPE_INT;
        drawer_signature.has_param_types = 1;
        drawer_signature_handle =
            cc_retain_kernel_binding_callback_signature(cc, &drawer_signature);
        if (drawer_signature_handle < 0)
            return 0;

        memset(&setter_signature, 0, sizeof(setter_signature));
        memset(setter_signature.param_struct_indices, -1,
               sizeof(setter_signature.param_struct_indices));
        setter_signature.return_type = TYPE_VOID;
        setter_signature.return_struct_index = -1;
        setter_signature.param_count = 2;
        setter_signature.param_types[0] = TYPE_INT;
        setter_signature.param_types[1] = TYPE_FUNC_PTR;
        setter_signature.param_struct_indices[1] = (int8_t)drawer_signature_handle;
        setter_signature.has_param_types = 1;
        BIND_RETAINED("set_icon_drawer", p_icon_set_drawer, 2, TYPE_VOID, setter_signature);
    }

    void (*p_icon_draw_named)(const char *, int, int, uint32_t) = gfx2d_icon_draw_named;
    BIND("gfx2d_icon_draw_named", p_icon_draw_named, 4);

    int (*p_icon_find)(const char *) = gfx2d_icon_find_by_path;
    BIND_T("get_my_icon_handle", p_icon_find, 1, TYPE_INT);

    void (*p_icon_set_pos)(int, int, int) = gfx2d_icon_set_pos;
    BIND("set_icon_pos", p_icon_set_pos, 3);

    const char *(*p_icon_get_label)(int) = gfx2d_icon_get_label;
    BIND_T("get_icon_label", p_icon_get_label, 1, TYPE_CHAR_PTR);

    const char *(*p_icon_get_path)(int) = gfx2d_icon_get_path;
    BIND_T("get_icon_path", p_icon_get_path, 1, TYPE_CHAR_PTR);

    int (*p_icon_at_pos)(int, int) = gfx2d_icon_at_pos;
    BIND_T("icon_at_pos", p_icon_at_pos, 2, TYPE_INT);

    int (*p_icon_count)(void) = gfx2d_icon_count;
    BIND_T("icon_count", p_icon_count, 0, TYPE_INT);

    void (*p_icons_save)(void) = gfx2d_icons_save;
    BIND("icons_save", p_icons_save, 0);

    void (*p_cbset)(const char *, int) = cc_clipboard_set;
    BIND_FIXED("clipboard_set", p_cbset, 2, TYPE_VOID, TYPE_CHAR_PTR, TYPE_INT);

    int (*p_cbget)(void) = cc_clipboard_get;
    BIND_T("clipboard_get", p_cbget, 0, TYPE_INT);

    int (*p_cblen)(void) = cc_clipboard_len;
    BIND_T("clipboard_len", p_cblen, 0, TYPE_INT);

    void (*p_nop_get_path)(char *, char *) = cc_notepad_get_open_path;
    BIND_FIXED("notepad_get_open_path", p_nop_get_path, 2, TYPE_VOID, TYPE_CHAR_PTR, TYPE_CHAR_PTR);

    return 1;
}
