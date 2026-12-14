/**
 * @file ansi.h
 * @brief Declare the escape parser and terminal cell decoder.
 *
 * Keep one parser and one decoder per stream. The parser reports cursor
 * and display operations. The decoder holds a partial UTF-8 character
 * between calls without changing the parser's public state.
 */
#ifndef ANSI_H
#define ANSI_H

#include "types.h"

#define ANSI_COLOR_BLACK 0
#define ANSI_COLOR_BLUE 1
#define ANSI_COLOR_GREEN 2
#define ANSI_COLOR_CYAN 3
#define ANSI_COLOR_RED 4
#define ANSI_COLOR_MAGENTA 5
#define ANSI_COLOR_BROWN 6
#define ANSI_COLOR_LIGHT_GRAY 7
#define ANSI_COLOR_DARK_GRAY 8
#define ANSI_COLOR_LIGHT_BLUE 9
#define ANSI_COLOR_LIGHT_GREEN 10
#define ANSI_COLOR_LIGHT_CYAN 11
#define ANSI_COLOR_LIGHT_RED 12
#define ANSI_COLOR_LIGHT_MAGENTA 13
#define ANSI_COLOR_YELLOW 14
#define ANSI_COLOR_WHITE 15

#define ANSI_DEFAULT_FG ANSI_COLOR_LIGHT_GRAY
#define ANSI_DEFAULT_BG ANSI_COLOR_BLACK

#define ANSI_ESC_BUF_SIZE 96

typedef struct {
  uint8_t fg_color;
  uint8_t bg_color;
  bool bold;
  bool inverse;
  bool g0_alt_charset;
  int param1;
  int param2;
  char esc_buf[ANSI_ESC_BUF_SIZE];
  int esc_len;
  bool in_escape;
  bool in_csi;
  bool in_osc;
  bool osc_esc;
  bool in_charset_select;
} terminal_color_state_t;

typedef enum {
  ANSI_RESULT_PRINT,
  ANSI_RESULT_SKIP,
  ANSI_RESULT_CLEAR,
  ANSI_RESULT_HOME,
  ANSI_RESULT_CURSOR_POS,
  ANSI_RESULT_CURSOR_UP,
  ANSI_RESULT_CURSOR_DOWN,
  ANSI_RESULT_CURSOR_FORWARD,
  ANSI_RESULT_CURSOR_BACK,
  ANSI_RESULT_CURSOR_COL,
  ANSI_RESULT_ERASE_DISPLAY,
  ANSI_RESULT_ERASE_LINE,
  ANSI_RESULT_SAVE_CURSOR,
  ANSI_RESULT_RESTORE_CURSOR,
  ANSI_RESULT_SCROLL_UP,
  ANSI_RESULT_SCROLL_DOWN,
  ANSI_RESULT_SET_MODE,
  ANSI_RESULT_RESET_MODE,
  ANSI_RESULT_SET_SCROLL_REGION,
  ANSI_RESULT_CURSOR_ROW,
  ANSI_RESULT_INSERT_LINE,
  ANSI_RESULT_DELETE_LINE,
  ANSI_RESULT_INSERT_CHARS,
  ANSI_RESULT_DELETE_CHARS,
  ANSI_RESULT_ERASE_CHARS,
  ANSI_RESULT_REPEAT_CHAR
} ansi_result_t;

typedef struct {
  int remaining;
  uint32_t codepoint;
} ansi_cell_decoder_t;

/* Start with a zeroed decoder. On PRINT, cell holds the display byte. */
ansi_result_t ansi_process_cell(terminal_color_state_t *state,
                                ansi_cell_decoder_t *decoder, char *cell);

void ansi_init(terminal_color_state_t *state);
ansi_result_t ansi_process_char(terminal_color_state_t *state, char c);
uint8_t ansi_get_fg(const terminal_color_state_t *state);
uint8_t ansi_get_bg(const terminal_color_state_t *state);
void ansi_reset(terminal_color_state_t *state);
uint32_t ansi_vga_to_palette(uint8_t vga_color);

#endif
