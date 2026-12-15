"""Link the real terminal and ANSI objects against a recording desktop."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from tests.checkout import include_flags, source_file
from tests.private_cupidc.emitter import compiler_command as _compiler_command


ROOT = Path(__file__).resolve().parents[1]
DRIVER = r"""
#include "ansi.h"
#include "terminal_app.h"
#include "shell.h"
#include "serial.h"

#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (0)
static window_t window;
static int cols, rows, draws, scale, backgrounds, paint_order;
static char glyph;

int gui_create_window(int16_t x, int16_t y, uint16_t w, uint16_t h, const char *title) {
    window.width = w;
    window.height = h;
    return 7;
}
window_t *gui_get_window(int id) { return id == 7 ? &window : NULL; }
int gui_set_focus(int id) { return 0; }
void kernel_check_reschedule(void) {}
void process_yield(void) {}
void process_kill(uint32_t pid) {}
uint32_t process_create(void (*entry)(void), const char *name, uint32_t bytes) { return 2; }
void klog(log_level_t level, const char *fmt, ...) {}
bool keyboard_get_ctrl(void) { return true; }
bool keyboard_get_key_state(uint8_t key) { return false; }
uint32_t timer_get_uptime_ms(void) { return 0; }
int shell_get_cursor_x(void) { return 0; }
int shell_get_cursor_y(void) { return 0; }
int shell_get_terminal_alt_screen(void) { return 0; }
int shell_get_terminal_cursor_visible(void) { return 0; }
int shell_gui_run_pending_command(void) { return 0; }
void shell_gui_terminal_closed(void) {}
int shell_jit_program_is_running(void) { return 0; }
void shell_set_output_mode(shell_output_mode_t mode) {}
void shell_set_visible_cols(int n) { cols = n; }
void shell_set_visible_rows(int n) { rows = n; }
void shell_gui_handle_key(uint8_t code, char c) {}
void gfx_draw_vline(int16_t x, int16_t y, uint16_t h, uint32_t color) {}
void gfx_fill_rect(int16_t x, int16_t y, uint16_t w, uint16_t h, uint32_t color) {
    if (color == ansi_vga_to_palette(4)) backgrounds++;
}
void gfx_draw_char(int16_t x, int16_t y, char c, uint32_t color) {
    glyph = c;
    draws++;
    paint_order = backgrounds;
    scale = 1;
}
void gfx_draw_char_scaled(int16_t x, int16_t y, char c, uint32_t color, int n) {
    gfx_draw_char(x, y, c, color);
    scale = n;
}

static int decode(const char *input, const char *expected) {
    terminal_color_state_t state;
    ansi_cell_decoder_t decoder = {0};
    ansi_init(&state);
    while (*input) {
        char ch = *input++;
        ansi_result_t result = ansi_process_cell(&state, &decoder, &ch);
        if (result == ANSI_RESULT_SKIP) continue;
        if (result != ANSI_RESULT_PRINT || !*expected || *expected++ != ch) return 0;
    }
    return !*expected && !decoder.remaining;
}

int main(void) {
    CHECK(decode("a\033[31mb\033[m\033(0lqx\033(Bq", "ab+-|q"));
    CHECK(decode("\xe2\x86\x92\xe2\x94\x80\xc2\xb0\xf0\x9f\x98\x80", ">+o?"));
    CHECK(decode("\xff\xe2!ok", "??ok"));
    CHECK(decode("\033]0;ignored\007ok", "ok"));
    terminal_color_state_t state;
    ansi_cell_decoder_t decoder = {0};
    ansi_init(&state);
    const char *esc = "\033[2;5";
    while (*esc) {
        char ch = *esc++;
        CHECK(ansi_process_cell(&state, &decoder, &ch) == ANSI_RESULT_SKIP);
    }
    char final = 'H';
    CHECK(ansi_process_cell(&state, &decoder, &final) == ANSI_RESULT_CURSOR_POS);
    CHECK(state.param1 == 1 && state.param2 == 4);

    const char *text = shell_get_buffer();
    const shell_color_t *color = shell_get_color_buffer();
    int r = SHELL_COLS;
    terminal_clear_screen();
    terminal_fill(1, 0, 1, 'A', 2, 3);
    terminal_fill(1, 2, 3, 'B', 4, 5);
    terminal_fill(1, 4, 4, 'C', 6, 7);
    terminal_shift(1, 1, 3, 1, 10, 11);
    CHECK(text[r] == 'A' && !text[r+1] && text[r+2] == 'A' && text[r+3] == 'B');
    CHECK(color[r+1].bg == 11 && color[r+2].fg == 2 && text[r+4] == 'C');
    terminal_shift(1, 1, 3, -1, 12, 13);
    CHECK(text[r+1] == 'A' && text[r+2] == 'B' && !text[r+3] && color[r+3].fg == 12);
    terminal_fill(2, 0, 0, 'D', 8, 9);
    terminal_fill(4, 0, 0, 'E', 9, 2);
    terminal_scroll(1, 3, 1);
    CHECK(!text[r] && color[r].fg == ANSI_DEFAULT_FG && color[r].bg == ANSI_DEFAULT_BG);
    CHECK(text[2*r] == 'A' && text[3*r] == 'D' && color[3*r].bg == 9);
    terminal_scroll(1, 3, -1);
    CHECK(text[r] == 'A' && text[2*r] == 'D' && !text[3*r] && text[4*r] == 'E');
    terminal_save_screen();
    terminal_scroll(1, 3, 2147483647);
    CHECK(!text[r] && !text[2*r] && text[4*r] == 'E');
    terminal_fill(-1, 0, 0, 'X', 0, 0);
    terminal_shift(4, 0, SHELL_COLS, 1, 0, 0);
    CHECK(text[4*r] == 'E');
    terminal_clear_screen();
    terminal_restore_screen();
    CHECK(text[r] == 'A' && color[r].fg == 2 && color[2*r].bg == 9);

    terminal_clear_screen();
    terminal_launch();
    CHECK(cols == 69 && rows == 38);
    terminal_fill(0, 0, 0, 'X', 10, 4);
    terminal_mark_dirty();
    CHECK(window.flags & WINDOW_FLAG_DIRTY);
    terminal_redraw(&window);
    CHECK(draws == 1 && glyph == 'X' && scale == 1 && paint_order == 1);
    terminal_handle_key(0, '+');
    CHECK(cols == 34 && rows == 19);
    terminal_redraw(&window);
    CHECK(draws == 2 && scale == 2 && paint_order == 2);
    terminal_handle_key(0, '-');
    CHECK(cols == 69 && rows == 38);
    window.width = 1024;
    terminal_get_size(&cols, &rows);
    CHECK(cols == SHELL_COLS && rows == 38);
    return 0;
}
"""


class TerminalGridTests(unittest.TestCase):
    def test_decode_scroll_edit_and_redraw(self):
        compiler = _compiler_command()
        if not compiler:
            self.skipTest("native C compiler unavailable")
        # The Windows compiler predefines a 64-bit size_t. Keep the kernel typedef local.
        if os.name == "nt":
            compiler = [*compiler, "-Dsize_t=kernel_size_t"]
        includes = [flag for folder in ("kernel/core", "kernel/cpu", "kernel/gui",
                                         "kernel/lang", "kernel/gfx", "drivers")
                    for flag in include_flags(ROOT, folder)]
        sources = [source_file(ROOT, f"src/kernel/gui/terminal/{name}.cc")
                   for name in ("ansi", "terminal_app")]
        with tempfile.TemporaryDirectory(prefix="cupid-grid-") as tmp:
            driver = Path(tmp) / "grid.c"
            exe = Path(tmp) / ("grid.exe" if os.name == "nt" else "grid")
            driver.write_text(DRIVER, encoding="ascii")
            subprocess.run([*compiler, "-x", "c", "-std=c11", "-O2", "-fno-builtin",
                            *includes, *sources, driver, "-o", exe], check=True, cwd=tmp)
            result = subprocess.run([exe], timeout=10)
            self.assertEqual(result.returncode, 0, f"grid.c line {result.returncode}")
