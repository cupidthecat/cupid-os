/**
 * @file shell.cc
 * @brief Handle terminal input, screen output and nested JIT sessions.
 *
 * Text and graphical terminals share history and command dispatch. A nested
 * JIT program saves the active program's memory and restores it on return.
 */

#include "shell_internal.h"
#include "ansi.h"
#include "assert.h"
#include "bkl.h"
#include "blockcache.h"
#include "calendar.h"
#include "cupidc.h"
#include "cupidscript.h"
#include "fat16.h"
#include "gfx2d.h"
#include "gfx2d_icons.h"
#include "gui.h"
#include "kernel.h"
#include "keyboard.h"
#include "memory.h"
#include "percpu.h"
#include "ports.h"
#include "process.h"
#include "rtc.h"
#include "serial.h"
#include "smp.h"
#include "string.h"
#include "terminal_app.h"
#include "timer.h"
#include "vfs.h"

#define HISTORY_SIZE 16


/*
 *  GUI output mode support
 */
static shell_output_mode_t output_mode = SHELL_OUTPUT_TEXT;
static terminal_color_state_t shell_ansi_state;
static int gui_cursor_x = 0;
static int gui_cursor_y = 0;
static int gui_saved_cursor_x = 0;
static int gui_saved_cursor_y = 0;
static int gui_last_was_cr = 0;
static int gui_visible_cols = SHELL_COLS; /* actual visible column width */
static int gui_visible_rows = 25;
static int gui_scroll_top = 0;
static int gui_scroll_bottom = 24;
static int gui_alt_screen = 0;
static int gui_saved_main_cursor_x = 0;
static int gui_saved_main_cursor_y = 0;
static int gui_terminal_cursor_visible = 1;
static int gui_app_cursor_keys = 0;
static int gui_wrap_enabled = 1;
static int gui_origin_mode = 0;
static ansi_cell_decoder_t gui_decoder;
static char gui_last_print_char = ' ';
static int gui_input_origin_x = 0;
static int gui_input_origin_y = 0;

/* JIT program input routing (for GUI mode) */
#define JIT_INPUT_BUFFER_SIZE 256
static char jit_input_buffer[JIT_INPUT_BUFFER_SIZE];
static int jit_input_read_pos = 0;
static int jit_input_write_pos = 0;
static int jit_program_running = 0;
static int jit_program_interrupted = 0;
static int jit_program_killed = 0;
static char jit_program_name[64] = {0};

/* Stack for nested JIT programs (e.g. minimized app + user runs ps) */
#define JIT_STACK_MAX 4

static struct {
    char name[64];
    int running;
    int killed;
    void *saved_code;
    void *saved_data;
    uint32_t code_address;
    uint32_t code_bytes;
    uint32_t data_address;
    uint32_t data_bytes;
    uint32_t owner_pid; /* PID that was blocked when this entry was pushed */
} jit_stack[JIT_STACK_MAX];

static int jit_stack_depth = 0;
static uint32_t jit_owner_pid = 0;
/* While the old owner's CPU switches out, the requester temporarily drops
 * the BKL. Both slots are cleared on exit or reap before either PID is reused. */
static uint32_t jit_requester_pid = 0;
static uint32_t jit_parking_pid = 0;
static uint32_t jit_code_address = 0;
static uint32_t jit_code_bytes = 0;
static uint32_t jit_data_address = 0;
static uint32_t jit_data_bytes = 0;
static int jit_regions_active = 0;
static char shell_repl_pending[SHELL_REPL_PENDING_MAX];
static uint32_t shell_repl_pending_len = 0;
static int shell_repl_brace_depth = 0;
static char gui_repl_pending[SHELL_REPL_PENDING_MAX];
static uint32_t gui_repl_pending_len = 0;
static int gui_repl_brace_depth = 0;

static void shell_gui_putchar(char c);
static void shell_gui_print(const char *s);
static void shell_gui_print_int(uint32_t num);
static void gui_exec_command(const char *input);

static int gui_ssh_debug = 1;

static void shell_jit_clear_active_regions(void) {
    jit_code_address = 0u;
    jit_code_bytes = 0u;
    jit_data_address = 0u;
    jit_data_bytes = 0u;
    jit_regions_active = 0;
}

static int shell_ssh_debug_active(void) {
    return gui_ssh_debug && jit_program_running && strcmp(jit_program_name, "ssh") == 0;
}

static int shell_jit_input_queued(void) {
    if (jit_input_write_pos >= jit_input_read_pos)
        return jit_input_write_pos - jit_input_read_pos;
    return JIT_INPUT_BUFFER_SIZE - jit_input_read_pos + jit_input_write_pos;
}

static void shell_debug_dump_bytes(const char *tag, const char *buf, int len) {
    if (!shell_ssh_debug_active())
        return;
    serial_printf("[ssh-input] %s len=%d bytes=", tag, len);
    for (int i = 0; i < len; i++) {
        unsigned char b = (unsigned char)buf[i];
        if (b == 0)
            serial_printf("<NUL>");
        else if (b == 7)
            serial_printf("<BEL>");
        else if (b == 8)
            serial_printf("<BS>");
        else if (b == 9)
            serial_printf("<TAB>");
        else if (b == 10)
            serial_printf("<LF>");
        else if (b == 13)
            serial_printf("<CR>");
        else if (b == 27)
            serial_printf("<ESC>");
        else if (b >= 32 && b <= 126) {
            char one[2];
            one[0] = (char)b;
            one[1] = '\0';
            serial_printf("%s", one);
        } else {
            serial_printf("<0x%x>", b);
        }
    }
    serial_printf("\n");
}

static void shell_print_u32_padded(uint32_t value, int width) {
    char buf[16];
    int pos = 0;

    do {
        buf[pos++] = (char)('0' + (value % 10u));
        value /= 10u;
    } while (value && pos < (int)sizeof(buf));

    while (pos < width && pos < (int)sizeof(buf))
        buf[pos++] = '0';
    while (pos-- > 0)
        shell_putchar(buf[pos]);
}

static void shell_gui_print_u32_padded(uint32_t value, int width) {
    char buf[16];
    int pos = 0;

    do {
        buf[pos++] = (char)('0' + (value % 10u));
        value /= 10u;
    } while (value && pos < (int)sizeof(buf));

    while (pos < width && pos < (int)sizeof(buf))
        buf[pos++] = '0';
    while (pos-- > 0)
        shell_gui_putchar(buf[pos]);
}

static void shell_print_repl_result_prefix(void) {
    int32_t value = 0;
    int has_value = 0;
    uint32_t elapsed_ms = 0;

    if (!repl_consume_prompt_result(&value, &has_value, &elapsed_ms))
        return;

    print_int(elapsed_ms / 1000u);
    shell_putchar('.');
    shell_print_u32_padded(elapsed_ms % 1000u, 3);
    shell_print("s");
    if (has_value) {
        shell_print(" ans=0x");
        print_hex((uint32_t)value);
        shell_putchar('=');
        if (value < 0) {
            shell_putchar('-');
            print_int((uint32_t)(-(int64_t)value));
        } else {
            print_int((uint32_t)value);
        }
    }
    shell_putchar('\n');
}

static void shell_gui_print_repl_result_prefix(void) {
    int32_t value = 0;
    int has_value = 0;
    uint32_t elapsed_ms = 0;

    if (!repl_consume_prompt_result(&value, &has_value, &elapsed_ms))
        return;

    print_int(elapsed_ms / 1000u);
    shell_gui_putchar('.');
    shell_gui_print_u32_padded(elapsed_ms % 1000u, 3);
    shell_gui_print("s");
    if (has_value) {
        shell_gui_print(" ans=0x");
        print_hex((uint32_t)value);
        shell_gui_putchar('=');
        if (value < 0) {
            shell_gui_putchar('-');
            print_int((uint32_t)(-(int64_t)value));
        } else {
            print_int((uint32_t)value);
        }
    }
    shell_gui_putchar('\n');
}

static void shell_print_prompt(void) {
    shell_print_repl_result_prefix();
    if (shell_repl_brace_depth > 0) {
        shell_print("..> ");
    } else {
        shell_print(shell_get_cwd());
        shell_print("> ");
    }
}

static void shell_gui_print_prompt(void) {
    shell_gui_print_repl_result_prefix();
    if (gui_repl_brace_depth > 0) {
        shell_gui_print("..> ");
    } else {
        shell_gui_print(shell_get_cwd());
        shell_gui_print("> ");
    }
    gui_input_origin_x = gui_cursor_x;
    gui_input_origin_y = gui_cursor_y;
}

void shell_redraw_prompt(char *input, int pos) {
    shell_putchar('\n');
    if (output_mode == SHELL_OUTPUT_GUI)
        shell_gui_print_prompt();
    else
        shell_print_prompt();
    for (int i = 0; i < pos; i++)
        shell_putchar(input[i]);
}

void shell_set_script_output(void) {
    /* Set up CupidScript output routing */
    if (output_mode == SHELL_OUTPUT_GUI) {
        cupidscript_set_output(shell_gui_print, shell_gui_putchar, shell_gui_print_int);
    } else {
        cupidscript_set_output(shell_print, shell_putchar, shell_print_int);
    }
}

void shell_set_output_mode(shell_output_mode_t mode) {
    if (output_mode == mode) {
        return;
    }

    output_mode = mode;
    if (mode == SHELL_OUTPUT_GUI) {
        terminal_clear_screen();
        ansi_init(&shell_ansi_state);
        gui_cursor_x = 0;
        gui_cursor_y = 0;
        gui_saved_cursor_x = 0;
        gui_saved_cursor_y = 0;
        gui_last_was_cr = 0;
        gui_scroll_top = 0;
        gui_scroll_bottom = gui_visible_rows - 1;
        gui_alt_screen = 0;
        gui_terminal_cursor_visible = 1;
        gui_app_cursor_keys = 0;
        gui_wrap_enabled = 1;
        gui_origin_mode = 0;
        memset(&gui_decoder, 0, sizeof(gui_decoder));
        gui_last_print_char = ' ';
        gui_repl_pending_len = 0;
        gui_repl_pending[0] = '\0';
        gui_repl_brace_depth = 0;
        shell_gui_print("cupid-os shell\n");
        shell_gui_print_prompt();
        /* Configure all subsystems to use GUI output */
        fat16_set_output(shell_gui_print, shell_gui_putchar, shell_gui_print_int);
        memory_set_output(shell_gui_print, shell_gui_print_int);
        panic_set_output(shell_gui_print, shell_gui_putchar);
        blockcache_set_output(shell_gui_print, shell_gui_print_int);
    } else {
        /* Reset all subsystems to use kernel output */
        fat16_set_output(print, putchar, print_int);
        memory_set_output(print, print_int);
        panic_set_output(print, putchar);
        blockcache_set_output(print, print_int);
    }
}

shell_output_mode_t shell_get_output_mode(void) {
    return output_mode;
}

void shell_set_visible_cols(int cols) {
    if (cols > 0 && cols <= SHELL_COLS) {
        gui_visible_cols = cols;
        if (gui_cursor_x >= gui_visible_cols)
            gui_cursor_x = gui_visible_cols - 1;
    }
}

void shell_set_visible_rows(int rows) {
    if (rows > 0 && rows <= SHELL_ROWS) {
        gui_visible_rows = rows;
        if (gui_scroll_bottom < gui_scroll_top || gui_scroll_bottom >= gui_visible_rows) {
            gui_scroll_top = 0;
            gui_scroll_bottom = gui_visible_rows - 1;
        }
        if (gui_alt_screen && gui_cursor_y >= gui_visible_rows)
            gui_cursor_y = gui_visible_rows - 1;
    }
}

int shell_get_cursor_x(void) {
    return gui_cursor_x;
}

int shell_get_cursor_y(void) {
    return gui_cursor_y;
}

int shell_get_terminal_cursor_visible(void) {
    return gui_terminal_cursor_visible;
}

int shell_get_terminal_alt_screen(void) {
    return gui_alt_screen;
}

int shell_get_terminal_app_cursor_keys(void) {
    return gui_app_cursor_keys;
}

static void shell_clamp_cursor(void) {
    int max_row = gui_alt_screen ? gui_visible_rows : SHELL_ROWS;
    if (max_row < 1)
        max_row = 1;
    if (gui_cursor_x < 0)
        gui_cursor_x = 0;
    if (gui_cursor_y < 0)
        gui_cursor_y = 0;
    if (gui_cursor_x >= gui_visible_cols)
        gui_cursor_x = gui_visible_cols - 1;
    if (gui_cursor_x >= SHELL_COLS)
        gui_cursor_x = SHELL_COLS - 1;
    if (gui_cursor_y >= max_row)
        gui_cursor_y = max_row - 1;
}

static void shell_clear_line_range_current(int row, int first_col, int last_col) {
    terminal_fill(row, first_col, last_col, 0, ansi_get_fg(&shell_ansi_state),
                  ansi_get_bg(&shell_ansi_state));
}

static void shell_clear_rows_current(int first_row, int last_row) {
    uint8_t fg = ansi_get_fg(&shell_ansi_state);
    uint8_t bg = ansi_get_bg(&shell_ansi_state);
    for (int row = first_row; row <= last_row; row++)
        terminal_fill(row, 0, SHELL_COLS - 1, 0, fg, bg);
}

static void shell_enter_alt_screen(void) {
    if (gui_alt_screen)
        return;

    terminal_save_screen();
    gui_saved_main_cursor_x = gui_cursor_x;
    gui_saved_main_cursor_y = gui_cursor_y;

    terminal_clear_screen();
    gui_alt_screen = 1;
    gui_cursor_x = 0;
    gui_cursor_y = 0;
    gui_saved_cursor_x = 0;
    gui_saved_cursor_y = 0;
    gui_scroll_top = 0;
    gui_scroll_bottom = gui_visible_rows - 1;
    gui_last_was_cr = 0;
}

static void shell_leave_alt_screen(void) {
    if (!gui_alt_screen)
        return;

    terminal_restore_screen();
    gui_alt_screen = 0;
    gui_cursor_x = gui_saved_main_cursor_x;
    gui_cursor_y = gui_saved_main_cursor_y;
    gui_scroll_top = 0;
    gui_scroll_bottom = gui_visible_rows - 1;
    gui_terminal_cursor_visible = 1;
    gui_app_cursor_keys = 0;
    gui_wrap_enabled = 1;
    gui_origin_mode = 0;
    gui_last_was_cr = 0;
    shell_clamp_cursor();
}

static void shell_scroll_region(int delta) {
    if (gui_alt_screen)
        terminal_scroll(gui_scroll_top, gui_scroll_bottom, delta);
    else
        terminal_scroll(0, SHELL_ROWS - 1, delta);
}

static void shell_linefeed(void) {
    int bottom = gui_alt_screen ? gui_scroll_bottom : SHELL_ROWS - 1;
    if (gui_cursor_y >= bottom) {
        shell_scroll_region(-1);
        gui_cursor_y = bottom;
    } else {
        gui_cursor_y++;
    }
}

static void shell_set_terminal_mode(int mode, int private_mode, int enabled) {
    if (private_mode) {
        if (mode == 25) {
            gui_terminal_cursor_visible = enabled ? 1 : 0;
        } else if (mode == 1) {
            gui_app_cursor_keys = enabled ? 1 : 0;
        } else if (mode == 7) {
            gui_wrap_enabled = enabled ? 1 : 0;
        } else if (mode == 6) {
            gui_origin_mode = enabled ? 1 : 0;
            gui_cursor_x = 0;
            gui_cursor_y = gui_origin_mode ? gui_scroll_top : 0;
            shell_clamp_cursor();
        } else if (mode == 47 || mode == 1047 || mode == 1049) {
            if (enabled)
                shell_enter_alt_screen();
            else
                shell_leave_alt_screen();
        }
    }
}

/* Put a character into the GUI buffer with ANSI escape processing */
static void shell_gui_putchar(char c) {

    ansi_result_t result = ansi_process_cell(&shell_ansi_state, &gui_decoder, &c);
    if (shell_ssh_debug_active() && result != ANSI_RESULT_SKIP && result != ANSI_RESULT_PRINT) {
        serial_printf("[ssh-render] ansi result=%d byte=0x%x p1=%d p2=%d cursor=%d,%d scroll=%d-%d "
                      "alt=%d origin=%d wrap=%d app_cursor=%d\n",
                      result, (unsigned char)c, shell_ansi_state.param1, shell_ansi_state.param2,
                      gui_cursor_x, gui_cursor_y, gui_scroll_top, gui_scroll_bottom, gui_alt_screen,
                      gui_origin_mode, gui_wrap_enabled, gui_app_cursor_keys);
    }

    switch (result) {
        case ANSI_RESULT_SKIP:
            /* Escape sequence in progress or color code processed - nothing to display
             */
            return;

        case ANSI_RESULT_CLEAR:
            /* ESC[2J - clear entire screen */
            terminal_clear_screen();
            gui_cursor_x = 0;
            gui_cursor_y = 0;
            return;

        case ANSI_RESULT_HOME:
            /* ESC[H - cursor home */
            gui_cursor_x = 0;
            gui_cursor_y = 0;
            return;

        case ANSI_RESULT_CURSOR_POS:
            gui_cursor_y = shell_ansi_state.param1 + (gui_origin_mode ? gui_scroll_top : 0);
            gui_cursor_x = shell_ansi_state.param2;
            shell_clamp_cursor();
            return;

        case ANSI_RESULT_CURSOR_UP:
            gui_cursor_y -= shell_ansi_state.param1;
            if (shell_ansi_state.param2 == 1)
                gui_cursor_x = 0;
            shell_clamp_cursor();
            return;

        case ANSI_RESULT_CURSOR_DOWN:
            gui_cursor_y += shell_ansi_state.param1;
            if (shell_ansi_state.param2 == 1)
                gui_cursor_x = 0;
            shell_clamp_cursor();
            return;

        case ANSI_RESULT_CURSOR_FORWARD:
            gui_cursor_x += shell_ansi_state.param1;
            shell_clamp_cursor();
            return;

        case ANSI_RESULT_CURSOR_BACK:
            gui_cursor_x -= shell_ansi_state.param1;
            shell_clamp_cursor();
            return;

        case ANSI_RESULT_CURSOR_COL:
            gui_cursor_x = shell_ansi_state.param1;
            shell_clamp_cursor();
            return;

        case ANSI_RESULT_ERASE_LINE:
            if (shell_ansi_state.param1 == 1) {
                shell_clear_line_range_current(gui_cursor_y, 0, gui_cursor_x);
            } else if (shell_ansi_state.param1 == 2) {
                shell_clear_line_range_current(gui_cursor_y, 0, SHELL_COLS - 1);
            } else {
                shell_clear_line_range_current(gui_cursor_y, gui_cursor_x, SHELL_COLS - 1);
            }
            return;

        case ANSI_RESULT_ERASE_DISPLAY:
            if (shell_ansi_state.param1 == 1) {
                shell_clear_rows_current(0, gui_cursor_y - 1);
                shell_clear_line_range_current(gui_cursor_y, 0, gui_cursor_x);
            } else {
                shell_clear_line_range_current(gui_cursor_y, gui_cursor_x, SHELL_COLS - 1);
                shell_clear_rows_current(gui_cursor_y + 1, SHELL_ROWS - 1);
            }
            return;

        case ANSI_RESULT_SAVE_CURSOR:
            gui_saved_cursor_x = gui_cursor_x;
            gui_saved_cursor_y = gui_cursor_y;
            return;

        case ANSI_RESULT_RESTORE_CURSOR:
            gui_cursor_x = gui_saved_cursor_x;
            gui_cursor_y = gui_saved_cursor_y;
            shell_clamp_cursor();
            return;

        case ANSI_RESULT_SCROLL_UP:
            shell_scroll_region(-shell_ansi_state.param1);
            return;

        case ANSI_RESULT_SCROLL_DOWN:
            shell_scroll_region(shell_ansi_state.param1);
            return;

        case ANSI_RESULT_SET_MODE:
            shell_set_terminal_mode(shell_ansi_state.param1, shell_ansi_state.param2, 1);
            return;

        case ANSI_RESULT_RESET_MODE:
            shell_set_terminal_mode(shell_ansi_state.param1, shell_ansi_state.param2, 0);
            return;

        case ANSI_RESULT_SET_SCROLL_REGION:
            gui_scroll_top = shell_ansi_state.param1;
            gui_scroll_bottom =
                shell_ansi_state.param2 >= 0 ? shell_ansi_state.param2 : gui_visible_rows - 1;
            if (gui_scroll_top < 0)
                gui_scroll_top = 0;
            if (gui_scroll_bottom >= gui_visible_rows)
                gui_scroll_bottom = gui_visible_rows - 1;
            if (gui_scroll_top >= gui_scroll_bottom) {
                gui_scroll_top = 0;
                gui_scroll_bottom = gui_visible_rows - 1;
            }
            gui_cursor_x = 0;
            gui_cursor_y = gui_origin_mode ? gui_scroll_top : 0;
            return;

        case ANSI_RESULT_CURSOR_ROW:
            gui_cursor_y = shell_ansi_state.param1 + (gui_origin_mode ? gui_scroll_top : 0);
            shell_clamp_cursor();
            return;

        case ANSI_RESULT_INSERT_LINE:
        case ANSI_RESULT_DELETE_LINE:
            if (gui_cursor_y >= gui_scroll_top && gui_cursor_y <= gui_scroll_bottom)
                terminal_scroll(gui_cursor_y, gui_scroll_bottom,
                                result == ANSI_RESULT_INSERT_LINE ? shell_ansi_state.param1
                                                                  : -shell_ansi_state.param1);
            return;

        case ANSI_RESULT_INSERT_CHARS:
        case ANSI_RESULT_DELETE_CHARS:
            terminal_shift(gui_cursor_y, gui_cursor_x, gui_visible_cols - 1,
                           result == ANSI_RESULT_INSERT_CHARS ? shell_ansi_state.param1
                                                              : -shell_ansi_state.param1,
                           ansi_get_fg(&shell_ansi_state), ansi_get_bg(&shell_ansi_state));
            return;

        case ANSI_RESULT_ERASE_CHARS:
            shell_clear_line_range_current(gui_cursor_y, gui_cursor_x,
                                           gui_cursor_x + shell_ansi_state.param1 - 1);
            return;

        case ANSI_RESULT_REPEAT_CHAR:
            for (int i = 0; i < shell_ansi_state.param1; i++) {
                shell_gui_putchar(gui_last_print_char);
            }
            return;

        case ANSI_RESULT_PRINT:
            break; /* fall through to normal character handling */
    }

    /* Normal character handling */
    if (c == '\n') {
        if (shell_ssh_debug_active()) {
            serial_printf("[ssh-render] LF cursor_before=%d,%d last_cr=%d\n", gui_cursor_x,
                          gui_cursor_y, gui_last_was_cr);
        }
        if (!gui_last_was_cr) {
            /* Local shell output uses bare LF as newline, so keep that behavior.
             * Remote PTYs send CRLF; in that case CR already moved to column 0 and
             * clearing here would erase the line that was just printed.*/
            terminal_fill(gui_cursor_y, gui_cursor_x, SHELL_COLS - 1, 0,
                          ANSI_DEFAULT_FG, ANSI_DEFAULT_BG);
            gui_cursor_x = 0;
        }
        shell_linefeed();
        gui_last_was_cr = 0;
    } else if (c == '\r') {
        if (shell_ssh_debug_active()) {
            serial_printf("[ssh-render] CR cursor_before=%d,%d\n", gui_cursor_x, gui_cursor_y);
        }
        /* Carriage return: cursor to col 0. Standard CRLF handling so HTTP
         * bodies (e.g. from /bin/curl.cc) don't render \r as a CP437 glyph
         * (â™ª at byte 0x0D) on each header line.*/
        gui_cursor_x = 0;
        gui_last_was_cr = 1;
    } else if (c == '\b') {
        if (gui_cursor_x > 0) {
            gui_cursor_x--;
        }
        gui_last_was_cr = 0;
    } else if ((unsigned char)c < 32 && c != '\t') {
        /* Drop other control bytes - never render as glyphs.
         * (Order matters: \b/\n/\r/\t are handled above.)*/
        gui_last_was_cr = 0;
        return;
    } else {
        /* Tab = 4 spaces, clipped at the right margin. */
        int next = gui_cursor_x + (c == '\t' ? 4 : 1);
        if (next > gui_visible_cols)
            next = gui_visible_cols;
        terminal_fill(gui_cursor_y, gui_cursor_x, next - 1, c == '\t' ? ' ' : c,
                      ansi_get_fg(&shell_ansi_state), ansi_get_bg(&shell_ansi_state));
        gui_cursor_x = next;
        if (c != '\t')
            gui_last_print_char = c;
        gui_last_was_cr = 0;
    }

    /* Wrap at visible column width */
    if (gui_cursor_x >= gui_visible_cols) {
        if (!gui_wrap_enabled) {
            gui_cursor_x = gui_visible_cols - 1;
        } else {
            gui_cursor_x = 0;
            shell_linefeed();
        }
    }

    if (output_mode == SHELL_OUTPUT_GUI)
        terminal_mark_dirty();
}

/* Print a string into the GUI buffer */
static void shell_gui_print(const char *s) {
    while (*s) {
        shell_gui_putchar(*s);
        s++;
    }
}

/* Print an integer into the GUI buffer */
static void shell_gui_print_int(uint32_t num) {
    char buf[12];
    int i = 0;
    if (num == 0) {
        shell_gui_putchar('0');
        return;
    }
    while (num > 0) {
        buf[i++] = (char)((num % 10) + (uint32_t)'0');
        num /= 10;
    }
    while (i > 0) {
        char c = buf[--i];
        shell_gui_putchar(c);
    }
}

/*
 *  Output wrappers that route to GUI or text mode
 */
static void shell_route_print(const char *s, int mirror_gui_to_serial) {
    if (!s)
        return;
    if (shell_output_write_current(s, (uint32_t)strlen(s)))
        return;
    if (output_mode == SHELL_OUTPUT_GUI) {
        shell_gui_print(s);
        if (mirror_gui_to_serial)
            serial_write_string(s);
    } else {
        print(s);
    }
}

void shell_print(const char *s) {
    shell_route_print(s, 0);
}

void shell_dis_print(const char *s) {
    shell_route_print(s, 1);
}

void shell_putchar(char c) {
    if (shell_output_putchar_current(c))
        return;
    if (output_mode == SHELL_OUTPUT_GUI) {
        shell_gui_putchar(c);
    } else {
        putchar(c);
    }
}

void shell_print_int(uint32_t num) {
    if (output_mode == SHELL_OUTPUT_GUI)
        shell_gui_print_int_ext(num);
    else
        print_int(num);
}

/* External-linkage wrappers for kernel.c routing */
void shell_gui_putchar_ext(char c) {
    if (shell_output_putchar_current(c))
        return;
    shell_gui_putchar(c);
}

void shell_gui_print_ext(const char *s) {
    if (s && shell_output_write_current(s, (uint32_t)strlen(s)))
        return;
    shell_gui_print(s);
}

void shell_gui_print_int_ext(uint32_t num) {
    if (shell_output_write_current("", 0u)) {
        char tmp[16];
        int i = 0;
        if (num == 0) {
            shell_output_putchar_current('0');
            return;
        }
        while (num > 0 && i < (int)sizeof(tmp)) {
            tmp[i++] = (char)('0' + (num % 10u));
            num /= 10u;
        }
        while (i > 0)
            shell_output_putchar_current(tmp[--i]);
        return;
    }
    shell_gui_print_int(num);
}

// Scancodes for extended keys we care about
#define SCANCODE_ARROW_UP 0x48
#define SCANCODE_ARROW_DOWN 0x50
#define SCANCODE_ARROW_LEFT 0x4B
#define SCANCODE_ARROW_RIGHT 0x4D
#define SCANCODE_F7 0x41

static char history[HISTORY_SIZE][MAX_INPUT_LEN + 1];
static int history_count = 0;
static int history_next = 0;  // Next insert slot
static int history_view = -1; // -1 when not browsing history


static void history_record(const char *line) {
    if (!line || line[0] == '\0') {
        return;
    }

    size_t len = strlen(line);
    // The REPL adds a newline. A recalled entry must still fit in the editor.
    if (line[len - 1] == '\n')
        len--;
    if (!len || len > MAX_INPUT_LEN)
        return;

    for (size_t i = 0; i < len; i++) {
        history[history_next][i] = line[i];
    }
    history[history_next][len] = '\0';

    history_next = (history_next + 1) % HISTORY_SIZE;
    if (history_count < HISTORY_SIZE) {
        history_count++;
    }
}

// Fetch entry offset from newest (0 = most recent)
static const char *history_get_from_newest(int offset) {
    if (offset < 0 || offset >= history_count) {
        return NULL;
    }

    int idx = history_next - 1 - offset;
    while (idx < 0) {
        idx += HISTORY_SIZE;
    }
    return history[idx];
}

int shell_get_history_count(void) {
    return history_count;
}

const char *shell_get_history_entry(int index) {
    return history_get_from_newest(index);
}

static void replace_input(const char *new_text, char *input, int *pos, int *cursor) {
    // Erase current buffer from screen: move cursor to end, then erase all
    while (*cursor < *pos) {
        shell_putchar(input[*cursor]);
        (*cursor)++;
    }
    while (*pos > 0) {
        shell_print("\b \b");
        (*pos)--;
    }
    *cursor = 0;

    // Load new text
    int i = 0;
    if (new_text) {
        while (new_text[i] && i < MAX_INPUT_LEN) {
            input[i] = new_text[i];
            shell_putchar(new_text[i]);
            i++;
        }
    }
    input[i] = '\0';
    *pos = i;
    *cursor = i;
}
// Main shell loop
// A pasted command can overflow just before a redirect. Discard the
// rest through Enter or Ctrl+C so the prefix can never run on its own.
static bool discard_overlong_key(bool *overflow, int length, char c) {
    if (c == '\n' || c == 3)
        return false;
    if (length >= MAX_INPUT_LEN && c && c != '\t' && c != '\b')
        *overflow = true;
    return *overflow;
}

void shell_run(void) {
    char input[MAX_INPUT_LEN + 1];
    char full_input[SHELL_REPL_PENDING_MAX];
    int pos = 0;    // length of input
    int cursor = 0; // cursor position within input
    bool overflow = false;

    repl_init();
    shell_print("cupid-os shell\n");
    shell_repl_pending_len = 0;
    shell_repl_pending[0] = '\0';
    shell_repl_brace_depth = 0;
    shell_print_prompt();

    while (1) {
        key_event_t event;
        if (!keyboard_read_event(&event)) {
            process_yield();
            continue;
        }
        char c = event.character;
        if (discard_overlong_key(&overflow, pos, c))
            continue;

        // History navigation with up/down arrows
        if (event.character == 0 && event.scancode == SCANCODE_F7) {
            shell_putchar('\n');
            shell_dispatch("godspeak");
            pos = 0;
            cursor = 0;
            history_view = -1;
            memset(input, 0, sizeof(input));
            shell_print_prompt();
            continue;
        }

        if (event.character == 0 && event.scancode == SCANCODE_ARROW_UP) {
            if (history_count > 0 && history_view < history_count - 1) {
                history_view++;
                const char *entry = history_get_from_newest(history_view);
                replace_input(entry, input, &pos, &cursor);
            }
            continue;
        } else if (event.character == 0 && event.scancode == SCANCODE_ARROW_DOWN) {
            if (history_count > 0) {
                if (history_view > 0) {
                    history_view--;
                    const char *entry = history_get_from_newest(history_view);
                    replace_input(entry, input, &pos, &cursor);
                } else if (history_view == 0) {
                    history_view = -1;
                    replace_input("", input, &pos, &cursor);
                }
            }
            continue;
        }

        // Left arrow: move cursor left
        if (event.character == 0 && event.scancode == SCANCODE_ARROW_LEFT) {
            if (cursor > 0) {
                cursor--;
                shell_putchar('\b');
            }
            continue;
        }

        // Right arrow: move cursor right
        if (event.character == 0 && event.scancode == SCANCODE_ARROW_RIGHT) {
            if (cursor < pos) {
                shell_putchar(input[cursor]);
                cursor++;
            }
            continue;
        }

        if (c == '\t') {
            // Move cursor to end before tab completion
            while (cursor < pos) {
                shell_putchar(input[cursor]);
                cursor++;
            }
            shell_complete(input, &pos);
            cursor = pos;
            continue;
        }

        if (c == 3 || overflow) {
            shell_print(c == 3 ? "^C\n" : "\nshell: line too long\n");
            overflow = false;
            pos = 0;
            cursor = 0;
            memset(input, 0, sizeof(input));
            history_view = -1;
            shell_repl_pending_len = 0;
            shell_repl_pending[0] = '\0';
            shell_repl_brace_depth = 0;
            shell_print_prompt();
            continue;
        }

        if (c == '\n') {
            input[pos] = 0; // Ensure null termination
            shell_putchar('\n');
            {
                int repl_ready = shell_repl_stage_line(shell_repl_pending, &shell_repl_pending_len,
                                                       &shell_repl_brace_depth, input, full_input,
                                                       sizeof(full_input));
                if (repl_ready > 0) {
                    history_record(full_input);
                    shell_dispatch(full_input);
                }
            }
            pos = 0;
            cursor = 0;
            history_view = -1;
            memset(input, 0, sizeof(input)); // Clear buffer
            shell_print_prompt();
        } else if (c == '\b') {
            if (cursor > 0) {
                // Delete character before cursor
                cursor--;
                // Shift characters left
                for (int i = cursor; i < pos - 1; i++) {
                    input[i] = input[i + 1];
                }
                pos--;
                input[pos] = '\0';
                // Move screen cursor back
                shell_putchar('\b');
                // Re-render from cursor to end
                for (int i = cursor; i < pos; i++) {
                    shell_putchar(input[i]);
                }
                shell_putchar(' '); // Erase trailing character
                // Move cursor back to correct position
                for (int i = 0; i < pos - cursor + 1; i++) {
                    shell_putchar('\b');
                }
            }
            history_view = -1; // Stop browsing when editing
        } else if (c && pos < MAX_INPUT_LEN) {
            if (cursor == pos) {
                // Append at end (fast path)
                input[pos++] = c;
                input[pos] = '\0';
                cursor++;
                shell_putchar(c);
            } else {
                // Insert in middle: shift characters right
                for (int i = pos; i > cursor; i--) {
                    input[i] = input[i - 1];
                }
                input[cursor] = c;
                pos++;
                input[pos] = '\0';
                // Print from cursor to end
                for (int i = cursor; i < pos; i++) {
                    shell_putchar(input[i]);
                }
                cursor++;
                // Move cursor back to correct position
                for (int i = 0; i < pos - cursor; i++) {
                    shell_putchar('\b');
                }
            }
            history_view = -1; // Stop browsing when typing
        }
    }
}

/*
 *  GUI-mode shell key handler
 *
 *  Called from terminal_app.cc when a key is pressed while the
 *  terminal window is focused.  Mirrors the text-mode shell_run()
 *  logic but writes to the GUI buffer instead of VGA text memory.
 */

static char gui_input[MAX_INPUT_LEN + 1];
static int gui_input_pos = 0;    // length of input
static int gui_input_cursor = 0; // cursor position within input
static int gui_history_view = -1;
static bool gui_input_overflow = false;
static char gui_pending_command[SHELL_REPL_PENDING_MAX];
static int gui_pending_command_state = 0; /* 0 idle, 1 queued, 2 running */
static bool gui_repl_reading;

void shell_gui_repl_input(bool active) {
    if (active) {
        jit_input_read_pos = 0;
        jit_input_write_pos = 0;
        jit_program_interrupted = 0;
    }
    gui_repl_reading = active;
}

void shell_gui_terminal_closed(void) {
    gui_repl_reading = false;
    gui_pending_command_state = 0;
    gui_pending_command[0] = 0;
    shell_gui_reset_input();
}

static void shell_gui_queue_command(const char *input) {
    int i = 0;

    if (!input)
        return;
    if (gui_pending_command_state != 0) {
        shell_gui_print("terminal: command already running\n");
        return;
    }

    while (input[i] && i < SHELL_REPL_PENDING_MAX - 1) {
        gui_pending_command[i] = input[i];
        i++;
    }
    gui_pending_command[i] = '\0';
    gui_pending_command_state = 1;
}

void shell_gui_insert_text(const char *text) {
    if (!text || output_mode != SHELL_OUTPUT_GUI)
        return;
    while (*text) {
        shell_gui_putchar(*text);
        text++;
    }
}

void shell_gui_reset_input(void) {
    gui_input_overflow = false;
    gui_input_pos = 0;
    gui_input_cursor = 0;
    gui_history_view = -1;
    gui_input[0] = '\0';
    gui_repl_pending_len = 0;
    gui_repl_pending[0] = '\0';
    gui_repl_brace_depth = 0;
}

static void gui_seek_input_cursor(int offset) {
    int cols = gui_visible_cols;
    int x;
    int y;

    if (cols <= 0 || cols > SHELL_COLS)
        cols = SHELL_COLS;
    if (offset < 0)
        offset = 0;

    x = gui_input_origin_x + offset;
    y = gui_input_origin_y;
    while (x >= cols) {
        x -= cols;
        y++;
    }

    gui_cursor_x = x;
    gui_cursor_y = y;
    shell_clamp_cursor();
}

static void gui_clear_input_display(int len) {
    int cols = gui_visible_cols;
    int row = gui_input_origin_y;
    int col = gui_input_origin_x;

    if (cols <= 0 || cols > SHELL_COLS)
        cols = SHELL_COLS;
    if (len <= 0)
        return;
    while (col >= cols) {
        col -= cols;
        row++;
    }

    while (len > 0 && row < SHELL_ROWS) {
        int count = cols - col;
        if (count <= 0)
            break;
        if (count > len)
            count = len;
        shell_clear_line_range_current(row, col, col + count - 1);
        len -= count;
        row++;
        col = 0;
    }
}

void shell_gui_execute_line(const char *line) {
    char gui_full_input[SHELL_REPL_PENDING_MAX];

    if (output_mode != SHELL_OUTPUT_GUI || !line)
        return;

    shell_gui_insert_text(line);
    shell_gui_putchar('\n');

    if (line[0] || gui_repl_pending_len > 0) {
        int repl_ready =
            shell_repl_stage_line(gui_repl_pending, &gui_repl_pending_len, &gui_repl_brace_depth,
                                  line, gui_full_input, sizeof(gui_full_input));
        if (repl_ready > 0) {
            history_record(gui_full_input);
            shell_gui_queue_command(gui_full_input);
        }
    }

    shell_gui_reset_input();
    if (gui_pending_command_state == 0)
        shell_gui_print_prompt();
}

/* GUI-mode wrappers (print/putchar go to GUI buffer) */
static void gui_replace_input(const char *new_text) {
    int old_len = gui_input_pos;
    int i = 0;

    gui_seek_input_cursor(0);
    gui_clear_input_display(old_len);

    if (new_text) {
        while (new_text[i] && i < MAX_INPUT_LEN) {
            gui_input[i] = new_text[i];
            shell_gui_putchar(new_text[i]);
            i++;
        }
    }
    gui_input[i] = '\0';
    gui_input_pos = i;
    gui_input_cursor = i;
    gui_seek_input_cursor(gui_input_cursor);
    terminal_mark_dirty();
}

static void gui_exec_command(const char *input) {
    shell_dispatch(input);
}

int shell_gui_run_pending_command(void) {
    if (gui_pending_command_state != 1)
        return 0;

    gui_pending_command_state = 2;

    gui_exec_command(gui_pending_command);

    gui_pending_command[0] = '\0';
    gui_pending_command_state = 0;
    shell_gui_print_prompt();
    serial_printf("[terminal] command complete\n");
    return 1;
}

/*
 *  JIT Program Input Routing (GUI Mode)
 */

void shell_jit_program_input(char c) {

    /* Check for Ctrl+C (ASCII 3) to interrupt program */
    if (c == 3) {
        jit_program_interrupted = 1;
        return;
    }

    /* Add to circular buffer */
    int next_write = (jit_input_write_pos + 1) % JIT_INPUT_BUFFER_SIZE;
    if (next_write != jit_input_read_pos) {
        jit_input_buffer[jit_input_write_pos] = c;
        jit_input_write_pos = next_write;
    } else {
        if (shell_ssh_debug_active()) {
            serial_printf("[ssh-input] JIT input drop byte=0x%x queued=%d cap=%d\n",
                          (unsigned char)c, shell_jit_input_queued(), JIT_INPUT_BUFFER_SIZE);
        }
    }
}

static void shell_jit_program_input_seq(const char *seq) {
    while (*seq) {
        shell_jit_program_input(*seq);
        seq++;
    }
}

static void shell_jit_program_input_seq_debug(const char *name, const char *seq) {
    int len = 0;
    while (seq[len])
        len++;
    if (shell_ssh_debug_active()) {
        serial_printf("[ssh-input] gui special %s queued_before=%d app_cursor=%d\n", name,
                      shell_jit_input_queued(), gui_app_cursor_keys);
        shell_debug_dump_bytes("gui queued special", seq, len);
    }
    shell_jit_program_input_seq(seq);
}

char shell_jit_program_getchar(void) {

    /* Wait for input. Desktop process owns GUI redraw/input dispatch. */
    while (jit_input_read_pos == jit_input_write_pos && !jit_program_interrupted) {
        process_yield();
    }

    /* Check if interrupted */
    if (jit_program_interrupted) {
        return 0; /* Return null to signal interruption */
    }

    /* Read from buffer */
    char c = jit_input_buffer[jit_input_read_pos];
    jit_input_read_pos = (jit_input_read_pos + 1) % JIT_INPUT_BUFFER_SIZE;

    return c;
}

char shell_jit_program_pollchar(void) {
    if (jit_input_read_pos == jit_input_write_pos)
        return 0; /* No key available */
    char c = jit_input_buffer[jit_input_read_pos];
    jit_input_read_pos = (jit_input_read_pos + 1) % JIT_INPUT_BUFFER_SIZE;
    return c;
}

static bool jit_region_overlaps(uint32_t address, uint32_t size, uint32_t start, uint32_t end) {
    return size != 0u && address < end && start < address + size;
}

bool shell_jit_uses_region(uint32_t start, uint32_t end) {
    if (jit_regions_active &&
        (jit_region_overlaps(jit_code_address, jit_code_bytes, start, end) ||
         jit_region_overlaps(jit_data_address, jit_data_bytes, start, end)))
        return true;
    for (int i = 0; i < jit_stack_depth; i++) {
        if (jit_region_overlaps(jit_stack[i].code_address, jit_stack[i].code_bytes, start, end) ||
            jit_region_overlaps(jit_stack[i].data_address, jit_stack[i].data_bytes, start, end))
            return true;
    }
    return false;
}

static void shell_jit_cancel_park(void) {
    if (jit_parking_pid != 0)
        process_unblock(jit_parking_pid);
    jit_parking_pid = 0;
    jit_requester_pid = 0;
}

/* Enter and return with the BKL held. Only a detached owner can be copied.
 * It cannot install new callbacks while we check its existing graphics state. */
static bool shell_jit_park_owner(uint32_t requester) {
    uint32_t owner = jit_owner_pid;
    if (requester == 0 || owner == 0 || this_cpu()->bkl_depth != 1u ||
        percpu_in_interrupt(this_cpu()))
        return false;
    jit_requester_pid = requester;
    jit_parking_pid = owner;
    process_park_result_t state = process_park_jit_owner(owner);
    uint32_t start_ms = timer_get_uptime_ms();
    while (state == PROCESS_PARK_PENDING && timer_get_uptime_ms() - start_ms < 1000u) {
        bkl_unlock();
        process_yield();
        bkl_lock();
        if (jit_requester_pid != requester || jit_parking_pid != owner)
            return false;
        state = process_park_jit_owner(owner);
    }
    while (state == PROCESS_PARK_DETACHED) {
        /* The parked task could hold the graphics writer gate. It cannot
         * release the gate while we wait, so all queries must be nonblocking. */
        int graphics = gfx2d_try_process_owns_render_state(owner);
        if (graphics == 0)
            graphics = gfx2d_icons_try_process_owns_callbacks(owner);
        if (graphics == 0)
            return true;
        if (graphics > 0 || timer_get_uptime_ms() - start_ms >= 1000u)
            break;
        bkl_unlock();
        process_yield();
        bkl_lock();
        if (jit_requester_pid != requester || jit_parking_pid != owner)
            return false;
        state = process_park_jit_owner(owner);
    }
    shell_jit_cancel_park();
    return false;
}

int shell_jit_program_start_regions(const char *name, uint32_t code_address, uint32_t code_bytes,
                                    uint32_t data_address, uint32_t data_bytes) {
    uint32_t code_end;
    uint32_t data_end;
    uint32_t current_pid = process_get_current_pid();
    if (code_address == 0u || code_bytes == 0u || data_address == 0u || data_bytes == 0u ||
        code_address > 0xffffffffu - code_bytes || data_address > 0xffffffffu - data_bytes) {
        serial_printf("[shell] JIT start rejected invalid memory regions\n");
        return 0;
    }
    code_end = code_address + code_bytes;
    data_end = data_address + data_bytes;
    if (code_address < data_end && data_address < code_end) {
        serial_printf("[shell] JIT start rejected overlapping memory regions\n");
        return 0;
    }
    bkl_lock();
    if (jit_regions_active && jit_owner_pid == current_pid && jit_requester_pid == 0) {
        /* These queries may wait for a callback. Drop the scheduler lock. */
        bkl_unlock();
        bool owns_graphics = gfx2d_process_owns_render_state(current_pid) ||
                             gfx2d_icons_process_owns_callbacks(current_pid);
        bkl_lock();
        if (jit_regions_active && jit_owner_pid == current_pid && owns_graphics) {
            bkl_unlock();
            serial_printf("[shell] JIT start rejected nested graphics owner\n");
            return 0;
        }
    }
    if (jit_requester_pid != 0) {
        bkl_unlock();
        return 0;
    }

    /* If a JIT program is already loaded, push its state onto the stack */
    if (jit_regions_active) {
        if (jit_stack_depth >= JIT_STACK_MAX) {
            bkl_unlock();
            serial_printf("[shell] JIT stack push failed: maximum depth reached\n");
            return 0;
        }
        if (jit_owner_pid != current_pid && !shell_jit_park_owner(current_pid)) {
            bkl_unlock();
            serial_printf("[shell] JIT owner is unavailable for a snapshot\n");
            return 0;
        }
    }
    if (process_runtime_image_busy(code_address, code_end) ||
        process_runtime_image_busy(data_address, data_end)) {
        shell_jit_cancel_park();
        bkl_unlock();
        serial_printf("[shell] JIT start rejected busy executable arena\n");
        return 0;
    }
    if (jit_regions_active) {
        int d = jit_stack_depth;
        int j = 0;
        while (jit_program_name[j]) {
            jit_stack[d].name[j] = jit_program_name[j];
            j++;
        }
        jit_stack[d].name[j] = '\0';
        jit_stack[d].running = jit_program_running;
        jit_stack[d].killed = jit_program_killed;

        /* Save the current tool's regions so cross-tool nesting is lossless. */
        jit_stack[d].code_address = jit_code_address;
        jit_stack[d].code_bytes = jit_code_bytes;
        jit_stack[d].data_address = jit_data_address;
        jit_stack[d].data_bytes = jit_data_bytes;
        jit_stack[d].saved_code = kmalloc(jit_code_bytes);
        jit_stack[d].saved_data = kmalloc(jit_data_bytes);
        if (!jit_stack[d].saved_code || !jit_stack[d].saved_data) {
            if (jit_stack[d].saved_code) {
                kfree(jit_stack[d].saved_code);
                jit_stack[d].saved_code = NULL;
            }
            if (jit_stack[d].saved_data) {
                kfree(jit_stack[d].saved_data);
                jit_stack[d].saved_data = NULL;
            }
            shell_jit_cancel_park();
            bkl_unlock();
            serial_printf("[shell] JIT stack push failed: insufficient memory to snapshot %s\n",
                          jit_program_name);
            return 0;
        }
        memcpy(jit_stack[d].saved_code, (void *)jit_code_address, jit_code_bytes);
        memcpy(jit_stack[d].saved_data, (void *)jit_data_address, jit_data_bytes);

        jit_stack[d].owner_pid = jit_owner_pid;
        /* The saved frame now owns the pause until it is restored or reaped. */
        jit_requester_pid = 0;
        jit_parking_pid = 0;
        jit_stack_depth++;
        serial_printf("[shell] JIT stack push depth=%d saved %s (blocked PID %u)\n",
                      jit_stack_depth, jit_stack[d].name, jit_owner_pid);
    }

    /* Current process now owns the JIT region */
    jit_owner_pid = current_pid;
    jit_code_address = code_address;
    jit_code_bytes = code_bytes;
    jit_data_address = data_address;
    jit_data_bytes = data_bytes;
    jit_regions_active = 1;

    jit_program_running = 1;
    jit_program_interrupted = 0;
    jit_program_killed = 0;
    jit_input_read_pos = 0;
    jit_input_write_pos = 0;

    /* Store the program name for ps listing */
    int i = 0;
    if (name) {
        /* Extract basename: skip path prefix */
        const char *base = name;
        for (const char *p = name; *p; p++) {
            if (*p == '/')
                base = p + 1;
        }
        /* Copy basename, strip .cc extension */
        while (base[i] && i < 62) {
            if (base[i] == '.' && base[i + 1] == 'c' && base[i + 2] == 'c' && base[i + 3] == '\0')
                break;
            jit_program_name[i] = base[i];
            i++;
        }
    }
    jit_program_name[i] = '\0';
    bkl_unlock();
    return 1;
}

int shell_jit_program_start(const char *name) {
    return shell_jit_program_start_regions(name, CC_JIT_CODE_BASE, CC_MAX_CODE, CC_JIT_DATA_BASE,
                                           CC_MAX_DATA);
}

static void shell_jit_restore_previous(void) {
    /* Pop previous JIT state if we nested */
    if (jit_stack_depth > 0) {
        jit_stack_depth--;
        int d = jit_stack_depth;
        int j = 0;
        while (jit_stack[d].name[j]) {
            jit_program_name[j] = jit_stack[d].name[j];
            j++;
        }
        jit_program_name[j] = '\0';
        jit_program_running = jit_stack[d].running;
        jit_program_killed = jit_stack[d].killed;
        jit_program_interrupted = 0;

        /* Restore the saved JIT code+data regions */
        if (jit_stack[d].saved_code) {
            memcpy((void *)jit_stack[d].code_address, jit_stack[d].saved_code,
                   jit_stack[d].code_bytes);
            kfree(jit_stack[d].saved_code);
            jit_stack[d].saved_code = NULL;
        }
        if (jit_stack[d].saved_data) {
            memcpy((void *)jit_stack[d].data_address, jit_stack[d].saved_data,
                   jit_stack[d].data_bytes);
            kfree(jit_stack[d].saved_data);
            jit_stack[d].saved_data = NULL;
        }

        jit_code_address = jit_stack[d].code_address;
        jit_code_bytes = jit_stack[d].code_bytes;
        jit_data_address = jit_stack[d].data_address;
        jit_data_bytes = jit_stack[d].data_bytes;
        jit_regions_active = 1;

        /* The previous owner's code is now back in the JIT region - safe
         * to let the scheduler dispatch it again.*/
        uint32_t prev_owner = jit_stack[d].owner_pid;
        jit_owner_pid = prev_owner;
        if (prev_owner != 0) {
            process_unblock(prev_owner);
        }

        serial_printf("[shell] JIT stack pop depth=%d restored %s (unblocked PID %u)\n",
                      jit_stack_depth, jit_program_name, prev_owner);
    } else {
        jit_owner_pid = 0;
        shell_jit_clear_active_regions();
        jit_program_running = 0;
        jit_program_interrupted = 0;
        jit_program_killed = 0;
        jit_program_name[0] = '\0';
    }
}

void shell_jit_program_end(void) {
    /* Callback pointers can refer into the JIT arena. Make them unreachable
     * before a nested pop restores different code into that arena. */
    gfx2d_icons_release_process_callbacks(process_get_current_pid());

    bkl_lock();
    if (jit_parking_pid != 0 && jit_owner_pid == jit_parking_pid)
        shell_jit_cancel_park();
    shell_jit_restore_previous();

    bkl_unlock();

    /* A JIT can bypass both paint and fullscreen teardown on return. */
    gui_release_process_paint(process_get_current_pid());
    gfx2d_release_process_ownership(process_get_current_pid());
}

void shell_jit_program_suspend(void) {
    jit_program_running = 0;
}

void shell_jit_program_resume(void) {
    jit_program_running = 1;
}

int shell_jit_program_is_running(void) {
    if (!jit_program_running)
        return 0;
    if (jit_program_name[0] == '\0')
        return 0;
    if (strcmp(jit_program_name, "terminal") == 0)
        return 0;
    return 1;
}

const char *shell_jit_program_get_name(void) {
    return jit_program_name;
}

void shell_jit_program_kill(void) {
    /* Kill the suspended (minimized) JIT program, not the active one */
    if (jit_stack_depth > 0) {
        jit_stack[jit_stack_depth - 1].killed = 1;
    } else {
        jit_program_killed = 1;
        jit_program_interrupted = 1;
    }
}

void shell_jit_program_kill_at(int index) {
    bkl_lock();
    if (index >= 0 && index < jit_stack_depth) {
        uint32_t owner_pid = jit_stack[index].owner_pid;

        if (jit_stack[index].saved_code) {
            kfree(jit_stack[index].saved_code);
            jit_stack[index].saved_code = NULL;
        }
        if (jit_stack[index].saved_data) {
            kfree(jit_stack[index].saved_data);
            jit_stack[index].saved_data = NULL;
        }

        for (int i = index; i < jit_stack_depth - 1; i++) {
            jit_stack[i] = jit_stack[i + 1];
        }
        jit_stack_depth--;

        if (owner_pid != 0) {
            process_kill(owner_pid);
        }
    } else if (index == jit_stack_depth) {
        /* The active (topmost) JIT program */
        jit_program_killed = 1;
        jit_program_interrupted = 1;
    }
    bkl_unlock();
}

int shell_jit_program_was_killed(void) {
    return jit_program_killed;
}

int shell_jit_suspended_count(void) {
    return jit_stack_depth;
}

const char *shell_jit_suspended_get_name(int index) {
    if (index >= 0 && index < jit_stack_depth)
        return jit_stack[index].name;
    return "";
}

void shell_jit_discard_by_owner(uint32_t pid) {
    if (pid == 0)
        return;

    shell_discard_redirects(pid);
    if (pid == jit_requester_pid || pid == jit_parking_pid)
        shell_jit_cancel_park();
    for (int i = 0; i < jit_stack_depth;) {
        if (jit_stack[i].owner_pid == pid) {
            if (jit_stack[i].saved_code) {
                kfree(jit_stack[i].saved_code);
                jit_stack[i].saved_code = NULL;
            }
            if (jit_stack[i].saved_data) {
                kfree(jit_stack[i].saved_data);
                jit_stack[i].saved_data = NULL;
            }

            for (int j = i; j < jit_stack_depth - 1; j++) {
                jit_stack[j] = jit_stack[j + 1];
            }
            jit_stack_depth--;
            continue;
        }
        i++;
    }

    if (jit_owner_pid == pid)
        shell_jit_restore_previous();
}

void shell_gui_handle_key(uint8_t scancode, char character) {
    static char gui_full_input[SHELL_REPL_PENDING_MAX];

    if (output_mode != SHELL_OUTPUT_GUI)
        return;

    window_t *focused = gui_get_focused_window();
    int terminal_focused = (focused && strcmp(focused->title, "Terminal") == 0) ? 1 : 0;

    /* If a JIT program is running in the focused terminal, route input to it
     * instead of treating password/shell data as new shell commands.*/
    if (terminal_focused && (gui_repl_reading || shell_jit_program_is_running())) {
        if (shell_ssh_debug_active()) {
            serial_printf("[ssh-input] gui key sc=0x%x ch=0x%x focused=%d queued=%d app_cursor=%d "
                          "alt=%d origin=%d wrap=%d\n",
                          scancode, (unsigned char)character, terminal_focused,
                          shell_jit_input_queued(), gui_app_cursor_keys, gui_alt_screen,
                          gui_origin_mode, gui_wrap_enabled);
        }
        if (character != 0) {
            if (shell_ssh_debug_active()) {
                char one[1];
                one[0] = character;
                shell_debug_dump_bytes("gui queued char", one, 1);
            }
            shell_jit_program_input(character);
            return;
        }
        if (scancode == SCANCODE_ARROW_UP) {
            shell_jit_program_input_seq_debug("up", gui_app_cursor_keys ? "\033OA" : "\033[A");
        } else if (scancode == SCANCODE_ARROW_DOWN) {
            shell_jit_program_input_seq_debug("down", gui_app_cursor_keys ? "\033OB" : "\033[B");
        } else if (scancode == SCANCODE_ARROW_RIGHT) {
            shell_jit_program_input_seq_debug("right", gui_app_cursor_keys ? "\033OC" : "\033[C");
        } else if (scancode == SCANCODE_ARROW_LEFT) {
            shell_jit_program_input_seq_debug("left", gui_app_cursor_keys ? "\033OD" : "\033[D");
        } else if (scancode == 0x47) {
            shell_jit_program_input_seq_debug("home", gui_app_cursor_keys ? "\033OH" : "\033[H");
        } else if (scancode == 0x4F) {
            shell_jit_program_input_seq_debug("end", gui_app_cursor_keys ? "\033OF" : "\033[F");
        } else if (scancode == 0x49) {
            shell_jit_program_input_seq_debug("page-up", "\033[5~");
        } else if (scancode == 0x51) {
            shell_jit_program_input_seq_debug("page-down", "\033[6~");
        } else if (scancode == 0x53) {
            shell_jit_program_input_seq_debug("delete", "\033[3~");
        } else if (shell_ssh_debug_active()) {
            serial_printf("[ssh-input] gui key unmapped sc=0x%x ch=0x%x\n", scancode,
                          (unsigned char)character);
        }
        return;
    }

    if (discard_overlong_key(&gui_input_overflow, gui_input_pos, character))
        return;

    /* History navigation */
    if (character == 0 && scancode == SCANCODE_F7) {
        shell_gui_putchar('\n');
        shell_dispatch("godspeak");
        gui_input_pos = 0;
        gui_input_cursor = 0;
        gui_history_view = -1;
        memset(gui_input, 0, sizeof(gui_input));
        shell_gui_print_prompt();
        return;
    }

    if (character == 0 && scancode == SCANCODE_ARROW_UP) {
        if (history_count > 0 && gui_history_view < history_count - 1) {
            gui_history_view++;
            const char *entry = history_get_from_newest(gui_history_view);
            gui_replace_input(entry);
        }
        return;
    }
    if (character == 0 && scancode == SCANCODE_ARROW_DOWN) {
        if (history_count > 0) {
            if (gui_history_view > 0) {
                gui_history_view--;
                const char *entry = history_get_from_newest(gui_history_view);
                gui_replace_input(entry);
            } else if (gui_history_view == 0) {
                gui_history_view = -1;
                gui_replace_input("");
            }
        }
        return;
    }

    /* Left arrow: move cursor left */
    if (character == 0 && scancode == SCANCODE_ARROW_LEFT) {
        if (gui_input_cursor > 0) {
            gui_input_cursor--;
            shell_gui_putchar('\b');
        }
        return;
    }

    /* Right arrow: move cursor right */
    if (character == 0 && scancode == SCANCODE_ARROW_RIGHT) {
        if (gui_input_cursor < gui_input_pos) {
            shell_gui_putchar(gui_input[gui_input_cursor]);
            gui_input_cursor++;
        }
        return;
    }

    /* Tab completion */
    if (character == '\t') {
        /* Move cursor to end before tab completion */
        while (gui_input_cursor < gui_input_pos) {
            shell_gui_putchar(gui_input[gui_input_cursor]);
            gui_input_cursor++;
        }
        shell_complete(gui_input, &gui_input_pos);
        gui_input_cursor = gui_input_pos;
        gui_history_view = -1;
        return;
    }

    /* Ctrl+C: cancel current line */
    if (character == 3 || gui_input_overflow) {
        shell_gui_print(character == 3 ? "^C\n" : "\nshell: line too long\n");
        shell_gui_reset_input();
        shell_gui_print_prompt();
        return;
    }

    if (character == '\n') {
        int queued_command = 0;
        gui_input[gui_input_pos] = '\0';
        shell_gui_putchar('\n');

        if (gui_input_pos > 0 || gui_repl_pending_len > 0) {
            int repl_ready = shell_repl_stage_line(gui_repl_pending, &gui_repl_pending_len,
                                                   &gui_repl_brace_depth, gui_input, gui_full_input,
                                                   sizeof(gui_full_input));
            if (repl_ready > 0) {
                history_record(gui_full_input);
                shell_gui_queue_command(gui_full_input);
                queued_command = 1;
            }
        }

        gui_input_pos = 0;
        gui_input_cursor = 0;
        gui_history_view = -1;
        memset(gui_input, 0, sizeof(gui_input));
        if (!queued_command)
            shell_gui_print_prompt();
    } else if (character == '\b') {
        if (gui_input_cursor > 0) {
            gui_input_cursor--;
            /* Shift characters left */
            for (int i = gui_input_cursor; i < gui_input_pos - 1; i++) {
                gui_input[i] = gui_input[i + 1];
            }
            gui_input_pos--;
            gui_input[gui_input_pos] = '\0';
            /* Move screen cursor back */
            shell_gui_putchar('\b');
            /* Re-render from cursor to end */
            for (int i = gui_input_cursor; i < gui_input_pos; i++) {
                shell_gui_putchar(gui_input[i]);
            }
            shell_gui_putchar(' '); /* Erase trailing char */
            /* Move cursor back to correct position */
            for (int i = 0; i < gui_input_pos - gui_input_cursor + 1; i++) {
                shell_gui_putchar('\b');
            }
        }
        gui_history_view = -1;
    } else if (character && gui_input_pos < MAX_INPUT_LEN) {
        if (gui_input_cursor == gui_input_pos) {
            /* Append at end (fast path) */
            gui_input[gui_input_pos++] = character;
            gui_input[gui_input_pos] = '\0';
            gui_input_cursor++;
            shell_gui_putchar(character);
        } else {
            /* Insert in middle: shift characters right */
            for (int i = gui_input_pos; i > gui_input_cursor; i--) {
                gui_input[i] = gui_input[i - 1];
            }
            gui_input[gui_input_cursor] = character;
            gui_input_pos++;
            gui_input[gui_input_pos] = '\0';
            /* Print from cursor to end */
            for (int i = gui_input_cursor; i < gui_input_pos; i++) {
                shell_gui_putchar(gui_input[i]);
            }
            gui_input_cursor++;
            /* Move cursor back to correct position */
            for (int i = 0; i < gui_input_pos - gui_input_cursor; i++) {
                shell_gui_putchar('\b');
            }
        }
        gui_history_view = -1;
    }
}
