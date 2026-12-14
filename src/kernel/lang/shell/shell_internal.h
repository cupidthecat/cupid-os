/**
 * @file shell_internal.h
 * @brief Connect the shell input loop, command lookup and built-ins.
 *
 * Interactive input may fall back to the REPL. Scripts use shell_execute_line
 * from shell.h to run commands without that fallback.
 */

#ifndef SHELL_INTERNAL_H
#define SHELL_INTERNAL_H

#include "shell.h"

#define MAX_INPUT_LEN 255
#define SHELL_REPL_PENDING_MAX (64 * 1024)

void shell_print(const char *s);
void shell_dis_print(const char *s);
void shell_putchar(char c);
void shell_print_int(uint32_t num);
void shell_set_script_output(void);
void shell_redraw_prompt(char *input, int pos);

void shell_dispatch(const char *input);
void shell_complete(char *input, int *pos);
void shell_discard_redirects(uint32_t pid);
int shell_ends_with(const char *str, const char *suffix);

void shell_cupid(const char *args);
bool shell_try_bin_dispatch(const char *resolved, const char *extra_args);
const char *shell_builtin_name(int index);
typedef void (*shell_builtin_fn)(const char *args);
shell_builtin_fn shell_find_builtin(const char *name);
int shell_repl_stage_line(char *pending_buf, uint32_t *pending_len, int *brace_depth,
                          const char *line, char *full_buf, uint32_t full_buf_size);

#endif
