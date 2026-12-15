/**
 * @file shell.h
 * @brief Declare the shell, terminal and JIT execution interfaces.
 *
 * Terminal callers supply keystrokes and read the display buffer. Programs
 * can query the working directory and arguments. Output sinks route text
 * by process, including remote sessions and redirected commands.
 */

#ifndef SHELL_H
#define SHELL_H

#include "types.h"

typedef enum {
    SHELL_OUTPUT_TEXT,   /* Direct VGA text mode (default) */
    SHELL_OUTPUT_GUI     /* Write to buffer for GUI terminal */
} shell_output_mode_t;

typedef struct {
    uint8_t fg;   /* VGA color index 0-15 */
    uint8_t bg;   /* VGA color index 0-15 */
} shell_color_t;

typedef void (*shell_output_sink_t)(const char *buf, uint32_t len, void *ctx);

#define SHELL_COLS 80
#define SHELL_ROWS 500


/* Original text-mode shell loop (blocking) */
void shell_run(void);

/* Set output mode (text or GUI) */
void shell_set_output_mode(shell_output_mode_t mode);

/* Get current output mode */
shell_output_mode_t shell_get_output_mode(void);

/* Get current working directory */
const char *shell_get_cwd(void);

/* Set current working directory (used by CupidC cd command) */
void shell_set_cwd(const char *path);

/* Resolve a relative path against CWD into an absolute path */
void shell_resolve_path(const char *input, char *out);

/* History access for CupidC programs */
int shell_get_history_count(void);
const char *shell_get_history_entry(int index);

/* GUI mode: get the character buffer */
const char *shell_get_buffer(void);

/* GUI mode: get the color buffer (parallel to char buffer) */
const shell_color_t *shell_get_color_buffer(void);

/* GUI mode: get cursor position */
int shell_get_cursor_x(void);
int shell_get_cursor_y(void);
int shell_get_terminal_cursor_visible(void);
int shell_get_terminal_alt_screen(void);
int shell_get_terminal_app_cursor_keys(void);

/* GUI mode: handle a keypress (called from terminal_app) */
void shell_gui_handle_key(uint8_t scancode, char character);

/* GUI mode: insert a full text snippet at the current cursor. */
void shell_gui_insert_text(const char *text);

/* GUI mode: clear the in-progress input line/editor state. */
void shell_gui_reset_input(void);

/* GUI mode: submit a line, execute it, and print the next prompt. */
void shell_gui_execute_line(const char *line);

/* GUI mode: run one queued command from the terminal process. */
int shell_gui_run_pending_command(void);

/* The interactive cc reader runs inside the terminal command worker. */
void shell_gui_repl_input(bool active);
void shell_gui_terminal_closed(void);

/* GUI mode: set the visible column width (called from terminal_app) */
void shell_set_visible_cols(int cols);
void shell_set_visible_rows(int rows);


/**
 * Deliver a character to the running JIT program's input buffer.
 * Called by terminal when a program is running.
*/
void shell_jit_program_input(char c);

/**
 * Read a character from the JIT program input buffer (blocking).
 * Called by getchar() when running in GUI mode.
 * Returns the character, or 0 if interrupted.
*/
char shell_jit_program_getchar(void);

/**
 * Non-blocking poll for a character from the JIT program input buffer.
 * Returns 0 if no key is available, otherwise the character.
*/
char shell_jit_program_pollchar(void);

/**
 * Mark that a JIT program is about to start execution.
 * Switches keyboard input routing to the program.
 * @param name  The file path of the program (basename is stored for ps).
 * @return 1 on success, 0 on failure (e.g., unable to snapshot nested JIT state).
*/
int shell_jit_program_start(const char *name);
/* Called under the BKL before an ELF loader writes to a reserved region. */
bool shell_jit_uses_region(uint32_t start, uint32_t end);

/**
 * Mark that a JIT program with explicitly placed code/data regions is about
 * to start.  Nested programs snapshot the regions owned by the current JIT
 * program, which allows CupidC and CupidASM to use distinct fixed addresses.
 */
int shell_jit_program_start_regions(const char *name,
                                    uint32_t code_address,
                                    uint32_t code_bytes,
                                    uint32_t data_address,
                                    uint32_t data_bytes);

/**
 * Mark that a JIT program has finished execution.
 * Switches keyboard input routing back to the shell.
*/
void shell_jit_program_end(void);

/**
 * Temporarily suspend JIT program input routing (e.g. when minimized).
 * Keys will go to the shell/desktop instead of the JIT program.
*/
void shell_jit_program_suspend(void);

/**
 * Resume JIT program input routing after a suspend.
*/
void shell_jit_program_resume(void);

/**
 * Check if a JIT program is currently loaded (running or minimized).
*/
int shell_jit_program_is_running(void);

/**
 * Get the name of the currently loaded JIT program.
*/
const char *shell_jit_program_get_name(void);

/**
 * Signal a running JIT program to terminate (used by kill command).
*/
void shell_jit_program_kill(void);

/**
 * Kill a specific JIT program by stack index.
 * Index 0 = oldest suspended, jit_stack_depth = active.
*/
void shell_jit_program_kill_at(int index);

/**
 * Check if the JIT program was killed (for gfx2d_should_quit).
*/
int shell_jit_program_was_killed(void);

/**
 * Get the number of suspended (minimized) JIT programs on the stack.
*/
int shell_jit_suspended_count(void);

/**
 * Get the name of a suspended JIT program by stack index.
*/
const char *shell_jit_suspended_get_name(int index);

/**
 * Remove suspended JIT stack entries owned by a process PID.
 * Used when a process is killed/reaped so stale suspended entries
 * do not remain visible in ps output.
*/
void shell_jit_discard_by_owner(uint32_t pid);

/* GUI mode: direct output to GUI buffer (used by kernel print routing) */
void shell_gui_putchar_ext(char c);
void shell_gui_print_ext(const char *s);
void shell_gui_print_int_ext(uint32_t num);

/* Execute a command line string (used by CupidScript) */
void shell_execute_line(const char *line);

/* Optional output sink used by remote shells. When set for the current
 * PID, kernel print/putchar and shell command output are routed to the
 * sink instead of the local console. PID 0 is a scoped fallback sink.*/
void shell_set_process_output_sink(uint32_t pid,
                                   shell_output_sink_t sink,
                                   void *ctx);
void shell_clear_process_output_sink(uint32_t pid);
int shell_output_write_current(const char *buf, uint32_t len);
int shell_output_putchar_current(char c);


/**
 * Set the arguments for the next CupidC program invocation.
 * Called by the shell before JIT-compiling or exec'ing a /bin program.
 * The CupidC program retrieves these via get_args().
*/
void shell_set_program_args(const char *args);

/**
 * Get the current program arguments string.
 * CupidC programs call this as get_args() to receive their CLI args.
*/
const char *shell_get_program_args(void);

#endif
