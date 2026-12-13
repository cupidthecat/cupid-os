/**
 * @file shell_dispatch.cc
 * @brief Resolve command lines and route their output.
 *
 * Path completion and execution share the working directory and built-in
 * names. Redirection saves the caller's output sink for nested commands.
 */

#include "shell_internal.h"
#include "app_launch.h"
#include "as.h"
#include "cupidc.h"
#include "exec.h"
#include "kernel.h"
#include "memory.h"
#include "process.h"
#include "serial.h"
#include "string.h"
#include "vfs.h"

/* Current working directory */
static char shell_cwd[VFS_MAX_PATH] = "/";

/* Program argument passing (TempleOS-style) */
#define SHELL_ARGS_MAX 256
static char shell_program_args[SHELL_ARGS_MAX] = "";

static shell_output_sink_t process_output_sinks[MAX_PROCESSES + 1];
static void *process_output_sink_ctx[MAX_PROCESSES + 1];

void shell_set_process_output_sink(uint32_t pid, shell_output_sink_t sink, void *ctx) {
    if (pid > MAX_PROCESSES)
        return;
    process_output_sinks[pid] = sink;
    process_output_sink_ctx[pid] = ctx;
}

void shell_clear_process_output_sink(uint32_t pid) {
    if (pid > MAX_PROCESSES)
        return;
    process_output_sinks[pid] = NULL;
    process_output_sink_ctx[pid] = NULL;
}

int shell_output_write_current(const char *buf, uint32_t len) {
    uint32_t pid;
    if (!process_is_active()) {
        if (!process_output_sinks[0])
            return 0;
        process_output_sinks[0](buf, len, process_output_sink_ctx[0]);
        return 1;
    }

    pid = process_get_current_pid();
    if (pid <= MAX_PROCESSES && process_output_sinks[pid]) {
        process_output_sinks[pid](buf, len, process_output_sink_ctx[pid]);
        return 1;
    }

    if (!process_output_sinks[0])
        return 0;
    process_output_sinks[0](buf, len, process_output_sink_ctx[0]);
    return 1;
}

int shell_output_putchar_current(char c) {
    return shell_output_write_current(&c, 1u);
}

/* Redirect the same output path used by kernel print and JIT programs.
 * Keep the previous sink so nested commands can restore their caller. */
typedef struct {
    shell_output_sink_t previous;
    void *previous_ctx;
    char *data;
    uint32_t length;
    uint32_t capacity;
    bool failed;
} shell_redirect_t;

static void shell_redirect_write(const char *buf, uint32_t len, void *ctx) {
    shell_redirect_t *redirect = ctx;
    if (!len || redirect->failed)
        return;
    if (len > 0x7fffffffu - redirect->length) {
        redirect->failed = true;
        return;
    }
    uint32_t needed = redirect->length + len;
    if (needed > redirect->capacity) {
        uint32_t capacity = redirect->capacity ? redirect->capacity * 2u : 4096u;
        if (capacity < needed || capacity > 0x7fffffffu)
            capacity = needed;
        char *data = kmalloc(capacity);
        if (!data) {
            redirect->failed = true;
            return;
        }
        if (redirect->data) {
            memcpy(data, redirect->data, redirect->length);
            kfree(redirect->data);
        }
        redirect->data = data;
        redirect->capacity = capacity;
    }
    memcpy(redirect->data + redirect->length, buf, len);
    redirect->length = needed;
}

static bool shell_redirect_begin(uint32_t pid) {
    if (pid > MAX_PROCESSES)
        return false;
    shell_redirect_t *redirect = kmalloc(sizeof(*redirect));
    if (!redirect)
        return false;
    memset(redirect, 0, sizeof(*redirect));
    redirect->previous = process_output_sinks[pid];
    redirect->previous_ctx = process_output_sink_ctx[pid];
    shell_set_process_output_sink(pid, shell_redirect_write, redirect);
    return true;
}

/* A terminated JIT owner drops pending captures without writing partial files. */
static void shell_redirect_end(uint32_t pid, const char *file, bool append) {
    shell_redirect_t *redirect = process_output_sink_ctx[pid];
    shell_set_process_output_sink(pid, redirect->previous, redirect->previous_ctx);
    if (file && redirect->failed) {
        shell_print("shell: cannot buffer redirected output\n");
    } else if (file) {
        char path[VFS_MAX_PATH];
        shell_resolve_path(file, path);
        int fd = vfs_open(path, O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC));
        if (fd < 0) {
            shell_print("shell: cannot open ");
            shell_print(path);
            shell_print("\n");
        } else {
            uint32_t written = 0;
            while (written < redirect->length) {
                int count = vfs_write(fd, redirect->data + written, redirect->length - written);
                if (count <= 0)
                    break;
                written += (uint32_t)count;
            }
            if (vfs_close(fd) < 0 || written != redirect->length)
                shell_print("shell: redirected write failed\n");
        }
    }
    if (redirect->data)
        kfree(redirect->data);
    kfree(redirect);
}

void shell_discard_redirects(uint32_t pid) {
    while (pid <= MAX_PROCESSES && process_output_sinks[pid] == shell_redirect_write)
        shell_redirect_end(pid, NULL, false);
}

void shell_set_program_args(const char *args) {
    int i = 0;
    if (args) {
        while (args[i] && i < SHELL_ARGS_MAX - 1) {
            shell_program_args[i] = args[i];
            i++;
        }
    }
    shell_program_args[i] = '\0';
}

const char *shell_get_program_args(void) {
    return shell_program_args;
}

const char *shell_get_cwd(void) {
    return shell_cwd;
}

void shell_set_cwd(const char *path) {
    int i = 0;
    while (path[i] && i < VFS_MAX_PATH - 1) {
        shell_cwd[i] = path[i];
        i++;
    }
    shell_cwd[i] = '\0';
}

/**
 * Resolve a possibly-relative path against the CWD.
 * Result written to `out` (must be VFS_MAX_PATH bytes).
 *   - Absolute paths (starting with '/') are copied as-is.
 *   - Relative paths are joined with CWD.
 *   - ".." and "." components are resolved.
 */
void shell_resolve_path(const char *input, char *out) {
    char tmp[VFS_MAX_PATH];
    int ti = 0;

    if (!input || input[0] == '\0') {
        /* No input => CWD */
        int i = 0;
        while (shell_cwd[i] && i < VFS_MAX_PATH - 1) {
            out[i] = shell_cwd[i];
            i++;
        }
        out[i] = '\0';
        return;
    }

    /* Find length, stripping trailing whitespace */
    int input_len = 0;
    while (input[input_len])
        input_len++;
    while (input_len > 0 && (input[input_len - 1] == ' ' || input[input_len - 1] == '\t'))
        input_len--;

    if (input_len == 0) {
        int i = 0;
        while (shell_cwd[i] && i < VFS_MAX_PATH - 1) {
            out[i] = shell_cwd[i];
            i++;
        }
        out[i] = '\0';
        return;
    }

    if (input[0] == '/') {
        /* Absolute path */
        int i = 0;
        while (i < input_len && i < VFS_MAX_PATH - 1) {
            tmp[i] = input[i];
            i++;
        }
        tmp[i] = '\0';
        ti = i;
    } else {
        /* Relative path: prepend CWD */
        int i = 0;
        while (shell_cwd[i] && ti < VFS_MAX_PATH - 1) {
            tmp[ti++] = shell_cwd[i++];
        }
        if (ti > 0 && tmp[ti - 1] != '/' && ti < VFS_MAX_PATH - 1) {
            tmp[ti++] = '/';
        }
        i = 0;
        while (i < input_len && ti < VFS_MAX_PATH - 1) {
            tmp[ti++] = input[i++];
        }
        tmp[ti] = '\0';
    }

    /* Now normalize: split on '/' and resolve . and .. */
    /* Use `out` as a stack of path components */
    int oi = 0;
    out[oi++] = '/'; /* Always starts with / */

    const char *p = tmp;
    while (*p) {
        while (*p == '/')
            p++; /* skip slashes */
        if (*p == '\0')
            break;

        /* Find end of component */
        const char *end = p;
        while (*end && *end != '/')
            end++;
        int len = (int)(end - p);

        if (len == 1 && p[0] == '.') {
            /* "." => skip */
        } else if (len == 2 && p[0] == '.' && p[1] == '.') {
            /* ".." => go up one level */
            if (oi > 1) {
                oi--; /* remove trailing slash or char */
                while (oi > 1 && out[oi - 1] != '/')
                    oi--;
            }
        } else {
            /* Normal component */
            if (oi > 1 && out[oi - 1] != '/') {
                out[oi++] = '/';
            }
            for (int j = 0; j < len && oi < VFS_MAX_PATH - 1; j++) {
                out[oi++] = p[j];
            }
        }
        p = end;
    }

    /* Remove trailing slash (unless root) */
    if (oi > 1 && out[oi - 1] == '/')
        oi--;
    out[oi] = '\0';
}

int shell_ends_with(const char *str, const char *suffix) {
    int slen = 0, xlen = 0;
    while (str[slen])
        slen++;
    while (suffix[xlen])
        xlen++;
    if (xlen > slen)
        return 0;
    return strcmp(str + slen - xlen, suffix) == 0;
}


#define TAB_MAX_MATCHES 64
#define TAB_MAX_NAME VFS_MAX_NAME

static char tab_matches[TAB_MAX_MATCHES][TAB_MAX_NAME];
static char tab_suffix[TAB_MAX_MATCHES];

static int tab_is_blank(char c) {
    return c == ' ' || c == '\t';
}

static void tab_copy_range(char *out, int out_cap, const char *in, int start, int end) {
    int n = 0;
    while (start < end && n < out_cap - 1) {
        out[n++] = in[start++];
    }
    out[n] = '\0';
}

static int tab_match_exists(const char *name, char suffix, int count) {
    for (int i = 0; i < count; i++) {
        if (tab_suffix[i] == suffix && strcmp(tab_matches[i], name) == 0)
            return 1;
    }
    return 0;
}

static void tab_add_match(const char *name, char suffix, int *count) {
    int n = 0;
    if (*count >= TAB_MAX_MATCHES)
        return;
    if (tab_match_exists(name, suffix, *count))
        return;
    while (name[n] && n < TAB_MAX_NAME - 1) {
        tab_matches[*count][n] = name[n];
        n++;
    }
    tab_matches[*count][n] = '\0';
    tab_suffix[*count] = suffix;
    (*count)++;
}

static int tab_common_prefix_len(int count) {
    int common = TAB_MAX_NAME - 1;
    if (count <= 0)
        return 0;
    for (int m = 1; m < count; m++) {
        int n = 0;
        while (n < common && tab_matches[0][n] && tab_matches[m][n] &&
               tab_matches[0][n] == tab_matches[m][n])
            n++;
        common = n;
    }
    if (count == 1) {
        common = 0;
        while (tab_matches[0][common] && common < TAB_MAX_NAME - 1)
            common++;
    }
    return common;
}

static void tab_list_matches(char *input, int pos, int count) {
    shell_putchar('\n');
    for (int i = 0; i < count; i++) {
        shell_print(tab_matches[i]);
        if (tab_suffix[i])
            shell_putchar(tab_suffix[i]);
        shell_print("  ");
    }
    shell_redraw_prompt(input, pos);
}

static void tab_append_char(char *input, int *pos, char c) {
    if (*pos >= MAX_INPUT_LEN)
        return;
    input[*pos] = c;
    shell_putchar(c);
    (*pos)++;
    input[*pos] = '\0';
}

static int tab_apply_matches(char *input, int *pos, int token_prefix_len, int match_count,
                             int add_space_for_single) {
    int common_len;

    if (match_count <= 0)
        return 0;

    if (match_count == 1) {
        int i = token_prefix_len;
        while (tab_matches[0][i] && *pos < MAX_INPUT_LEN) {
            input[*pos] = tab_matches[0][i];
            shell_putchar(tab_matches[0][i]);
            (*pos)++;
            i++;
        }
        input[*pos] = '\0';
        if (tab_suffix[0])
            tab_append_char(input, pos, tab_suffix[0]);
        else if (add_space_for_single)
            tab_append_char(input, pos, ' ');
        return 1;
    }

    common_len = tab_common_prefix_len(match_count);
    if (common_len > token_prefix_len) {
        for (int i = token_prefix_len; i < common_len && *pos < MAX_INPUT_LEN; i++) {
            input[*pos] = tab_matches[0][i];
            shell_putchar(tab_matches[0][i]);
            (*pos)++;
        }
        input[*pos] = '\0';
        return 1;
    }

    tab_list_matches(input, *pos, match_count);
    return 1;
}

static int tab_file_allowed(const char *cmd, const char *prev_token, const vfs_dirent_t *ent) {
    if (ent->type == VFS_TYPE_DIR)
        return 1;
    if (strcmp(cmd, "cd") == 0)
        return 0;
    if ((strcmp(cmd, "as") == 0 || strcmp(cmd, "cupidasm") == 0) && strcmp(prev_token, "-o") != 0)
        return shell_ends_with(ent->name, ".asm");
    if ((strcmp(cmd, "cc") == 0 || strcmp(cmd, "cupidc") == 0 || strcmp(cmd, "ccc") == 0) &&
        strcmp(prev_token, "-o") != 0)
        return shell_ends_with(ent->name, ".cc");
    if (strcmp(cmd, "cupid") == 0)
        return shell_ends_with(ent->name, ".cup");
    return 1;
}

static int tab_complete_words(char *input, int *pos, int token_start, const char *token,
                              const char **words) {
    int count = 0;
    int prefix_len = (int)strlen(token);
    for (int i = 0; words[i]; i++) {
        if (strncmp(words[i], token, (size_t)prefix_len) == 0)
            tab_add_match(words[i], ' ', &count);
    }
    return tab_apply_matches(input, pos, *pos - token_start, count, 1);
}

static int tab_complete_command_words(char *input, int *pos, int token_start, const char *cmd,
                                      const char *prev_token, const char *token, int arg_index) {
    static const char *sshd_words[] = {"start", "stop", "status", "passwd", NULL};
    static const char *theme_words[] = {"win95", "pastel", "dark",   "contrast",
                                        "amber", "vapor",  "temple", NULL};
    static const char *usb_words[] = {"hubs", "hc", NULL};
    static const char *smp_words[] = {"info", NULL};
    static const char *mount_words[] = {"fat16", "ramfs", "devfs", "iso9660", NULL};
    static const char *asm_words[] = {"-o", NULL};

    if ((strcmp(cmd, "as") == 0 || strcmp(cmd, "cupidasm") == 0 || strcmp(cmd, "ccc") == 0) &&
        token[0] == '-')
        return tab_complete_words(input, pos, token_start, token, asm_words);
    if (strcmp(prev_token, "-o") == 0)
        return 0;
    if (arg_index == 0 && strcmp(cmd, "sshd") == 0)
        return tab_complete_words(input, pos, token_start, token, sshd_words);
    if (arg_index == 0 && strcmp(cmd, "theme") == 0)
        return tab_complete_words(input, pos, token_start, token, theme_words);
    if (arg_index == 0 && strcmp(cmd, "usb") == 0)
        return tab_complete_words(input, pos, token_start, token, usb_words);
    if (arg_index == 0 && strcmp(cmd, "smp") == 0)
        return tab_complete_words(input, pos, token_start, token, smp_words);
    if (arg_index == 2 && strcmp(cmd, "mount") == 0)
        return tab_complete_words(input, pos, token_start, token, mount_words);
    return 0;
}

static void tab_resolve_dir_token(const char *token, int token_len, char *dir_path,
                                  char *name_prefix, int *name_prefix_len) {
    char dir_token[VFS_MAX_PATH];
    int last_slash = -1;

    for (int i = 0; i < token_len; i++) {
        if (token[i] == '/')
            last_slash = i;
    }

    if (last_slash >= 0) {
        if (last_slash == 0) {
            dir_token[0] = '/';
            dir_token[1] = '\0';
        } else {
            tab_copy_range(dir_token, VFS_MAX_PATH, token, 0, last_slash);
        }
        *name_prefix_len = token_len - last_slash - 1;
        tab_copy_range(name_prefix, VFS_MAX_NAME, token, last_slash + 1, token_len);
    } else {
        dir_token[0] = '.';
        dir_token[1] = '\0';
        *name_prefix_len = token_len;
        tab_copy_range(name_prefix, VFS_MAX_NAME, token, 0, token_len);
    }

    shell_resolve_path(dir_token, dir_path);
}

static int tab_complete_path(char *input, int *pos, int token_start, const char *cmd,
                             const char *prev_token, int command_position) {
    char token[VFS_MAX_PATH];
    char dir_path[VFS_MAX_PATH];
    char name_prefix[VFS_MAX_NAME];
    int name_prefix_len = 0;
    int token_len = *pos - token_start;
    int fd;
    int count = 0;
    vfs_dirent_t ent;

    if (token_len >= VFS_MAX_PATH)
        token_len = VFS_MAX_PATH - 1;
    tab_copy_range(token, VFS_MAX_PATH, input, token_start, token_start + token_len);
    tab_resolve_dir_token(token, token_len, dir_path, name_prefix, &name_prefix_len);

    fd = vfs_open(dir_path, O_RDONLY);
    if (fd < 0)
        return 0;

    while (vfs_readdir(fd, &ent) > 0 && count < TAB_MAX_MATCHES) {
        if (strncmp(ent.name, name_prefix, (size_t)name_prefix_len) != 0)
            continue;
        if (!command_position && !tab_file_allowed(cmd, prev_token, &ent))
            continue;
        tab_add_match(ent.name, ent.type == VFS_TYPE_DIR ? '/' : ' ', &count);
    }
    vfs_close(fd);

    return tab_apply_matches(input, pos, name_prefix_len, count, 0);
}

static void tab_add_bin_commands(const char *dir, const char *prefix, int prefix_len, int *count) {
    int fd = vfs_open(dir, O_RDONLY);
    vfs_dirent_t ent;
    if (fd < 0)
        return;

    while (vfs_readdir(fd, &ent) > 0 && *count < TAB_MAX_MATCHES) {
        char base[TAB_MAX_NAME];
        int n = 0;
        int base_len;

        if (ent.type != VFS_TYPE_FILE)
            continue;
        while (ent.name[n] && n < TAB_MAX_NAME - 1) {
            base[n] = ent.name[n];
            n++;
        }
        base[n] = '\0';
        base_len = n;
        if (shell_ends_with(base, ".cc")) {
            base_len -= 3;
            base[base_len] = '\0';
        }
        if (base_len <= 0)
            continue;
        if (strncmp(base, prefix, (size_t)prefix_len) == 0)
            tab_add_match(base, ' ', count);
    }
    vfs_close(fd);
}

static void tab_complete_command(char *input, int *pos, int token_start) {
    char prefix[MAX_INPUT_LEN + 1];
    int prefix_len = *pos - token_start;
    int count = 0;

    if (prefix_len >= MAX_INPUT_LEN)
        prefix_len = MAX_INPUT_LEN;
    tab_copy_range(prefix, sizeof(prefix), input, token_start, token_start + prefix_len);

    for (int i = 0; ; i++) {
        const char *name = shell_builtin_name(i);
        if (!name)
            break;
        if (strncmp(name, prefix, (size_t)prefix_len) == 0)
            tab_add_match(name, ' ', &count);
    }

    tab_add_bin_commands("/bin", prefix, prefix_len, &count);
    tab_add_bin_commands("/home/bin", prefix, prefix_len, &count);

    if (count > 0)
        tab_apply_matches(input, pos, prefix_len, count, 1);
    else
        tab_complete_path(input, pos, token_start, "", "", 1);
}

void shell_complete(char *input, int *pos) {
    int cmd_start = 0;
    int cmd_end;
    int token_start;
    int arg_index = -1;
    char cmd[MAX_INPUT_LEN + 1];
    char token[VFS_MAX_PATH];
    char prev_token[VFS_MAX_PATH];

    input[*pos] = '\0';
    while (cmd_start < *pos && tab_is_blank(input[cmd_start]))
        cmd_start++;

    token_start = *pos;
    while (token_start > cmd_start && !tab_is_blank(input[token_start - 1]))
        token_start--;

    cmd_end = cmd_start;
    while (cmd_end < *pos && !tab_is_blank(input[cmd_end]))
        cmd_end++;

    if (token_start <= cmd_start && *pos <= cmd_end) {
        tab_complete_command(input, pos, token_start);
        return;
    }

    tab_copy_range(cmd, sizeof(cmd), input, cmd_start, cmd_end);
    tab_copy_range(token, sizeof(token), input, token_start, *pos);
    prev_token[0] = '\0';

    {
        int scan = cmd_end;
        int last_start = -1;
        int last_end = -1;
        while (scan < token_start) {
            while (scan < token_start && tab_is_blank(input[scan]))
                scan++;
            if (scan >= token_start)
                break;
            last_start = scan;
            while (scan < token_start && !tab_is_blank(input[scan]))
                scan++;
            last_end = scan;
            arg_index++;
        }
        if (last_start >= 0)
            tab_copy_range(prev_token, sizeof(prev_token), input, last_start, last_end);
        else
            arg_index = 0;
    }

    if (tab_complete_command_words(input, pos, token_start, cmd, prev_token, token, arg_index))
        return;

    tab_complete_path(input, pos, token_start, cmd, prev_token, 0);
}

static void execute_command_inner(const char *input, int try_repl);

void shell_execute_line(const char *line) {
    if (!line || line[0] == '\0')
        return;
    execute_command_inner(line, 0);
}

static int shell_program_path_exists(const char *path) {
    vfs_stat_t st;
    return (vfs_stat(path, &st) >= 0 && st.type == VFS_TYPE_FILE) ? 1 : 0;
}

static void shell_make_bin_candidate(char *out, const char *prefix, const char *cmd,
                                     const char *suffix) {
    int oi = 0;
    int ci = 0;
    int si = 0;

    while (prefix[oi] && oi < VFS_MAX_PATH - 1) {
        out[oi] = prefix[oi];
        oi++;
    }
    while (cmd[ci] && oi < VFS_MAX_PATH - 1) {
        out[oi++] = cmd[ci++];
    }
    while (suffix && suffix[si] && oi < VFS_MAX_PATH - 1) {
        out[oi++] = suffix[si++];
    }
    out[oi] = '\0';
}

static int shell_should_try_repl(const char *input) {
    char cmd[MAX_INPUT_LEN];
    char path[VFS_MAX_PATH];
    int i = 0;

    while (input[i] && input[i] != ' ' && input[i] != '\t' && i < MAX_INPUT_LEN - 1) {
        cmd[i] = input[i];
        i++;
    }
    cmd[i] = '\0';
    if (cmd[0] == '\0')
        return 0;

    if (shell_find_builtin(cmd))
        return 0;

    shell_resolve_path(cmd, path);
    if (shell_program_path_exists(path))
        return 0;

    shell_make_bin_candidate(path, "/bin/", cmd, "");
    if (shell_program_path_exists(path))
        return 0;
    shell_make_bin_candidate(path, "/bin/", cmd, ".cc");
    if (shell_program_path_exists(path))
        return 0;
    shell_make_bin_candidate(path, "/home/bin/", cmd, "");
    if (shell_program_path_exists(path))
        return 0;
    shell_make_bin_candidate(path, "/home/bin/", cmd, ".cc");
    if (shell_program_path_exists(path))
        return 0;

    return 1;
}

// Find and execute a command
void shell_dispatch(const char *input) {
    execute_command_inner(input, 1);
}

static void execute_command_inner(const char *input, int try_repl) {
    char normalized_input[SHELL_REPL_PENDING_MAX];
    int ni = 0;
    int start = 0;
    int end = 0;

    // Skip empty input
    if (!input || input[0] == '\0') {
        return;
    }

    while (input[start] == ' ' || input[start] == '\t' || input[start] == '\n' ||
           input[start] == '\r') {
        start++;
    }

    end = start;
    while (input[end]) {
        end++;
    }
    while (end > start && (input[end - 1] == ' ' || input[end - 1] == '\t' ||
                           input[end - 1] == '\n' || input[end - 1] == '\r')) {
        end--;
    }

    while (start < end && ni < SHELL_REPL_PENDING_MAX - 1) {
        normalized_input[ni++] = input[start++];
    }
    normalized_input[ni] = '\0';
    input = normalized_input;

    if (input[0] == '\0') {
        return;
    }

    /* Check for output redirection (> or >>) */
    char redir_file[VFS_MAX_PATH];
    bool do_redir = false;
    bool do_append = false;
    redir_file[0] = '\0';

    {
        int len = 0;
        while (input[len])
            len++;

        /* Scan for unquoted > */
        bool in_squote = false;
        bool in_dquote = false;
        int rpos = -1;
        for (int k = 0; k < len; k++) {
            if (input[k] == '\'' && !in_dquote)
                in_squote = !in_squote;
            else if (input[k] == '"' && !in_squote)
                in_dquote = !in_dquote;
            else if (input[k] == '>' && !in_squote && !in_dquote) {
                rpos = k;
                break;
            }
        }

        if (rpos >= 0) {
            do_redir = true;
            int fstart = rpos + 1;
            if (fstart < len && input[fstart] == '>') {
                do_append = true;
                fstart++;
            }
            /* Skip spaces after > / >> */
            while (fstart < len && input[fstart] == ' ')
                fstart++;

            /* Extract filename */
            int fi = 0;
            while (fstart < len && input[fstart] != ' ' && fi < VFS_MAX_PATH - 1) {
                redir_file[fi++] = input[fstart++];
            }
            redir_file[fi] = '\0';

            if (input[fstart] && input[fstart] != ' ') {
                shell_print("shell: redirect filename too long\n");
                return;
            }
            while (rpos > 0 && (input[rpos - 1] == ' ' || input[rpos - 1] == '\t'))
                rpos--;
            normalized_input[rpos] = '\0';
        }
    }

    uint32_t redirect_pid = 0;
    if (do_redir) {
        if (!redir_file[0]) {
            shell_print("shell: missing redirect filename\n");
            return;
        }
        redirect_pid = process_is_active() ? process_get_current_pid() : 0u;
        if (!shell_redirect_begin(redirect_pid)) {
            shell_print("shell: out of memory for redirect\n");
            return;
        }
    }

    if (try_repl && shell_should_try_repl(input) && repl_eval(input) == 0)
        goto redir_done;

    char cmd[MAX_INPUT_LEN];
    const char *args = 0;

    // Split input into command and arguments
    int i = 0;
    while (input[i] && input[i] != ' ') {
        if (i >= MAX_INPUT_LEN - 1) {
            shell_print("shell: command name too long\n");
            goto redir_done;
        }
        cmd[i] = input[i];
        i++;
    }
    cmd[i] = 0;

    if (input[i] == ' ') {
        args = &input[i + 1];
    }

    // Find and execute the command
    shell_builtin_fn builtin = shell_find_builtin(cmd);
    if (builtin) {
        builtin(args);
        goto redir_done;
    }

    if (app_launch_by_name(cmd, args))
        goto redir_done;

    /* Handle /bin/<app> execution - resolve the path first */
    {
        char resolved[VFS_MAX_PATH];
        shell_resolve_path(cmd, resolved);
        if (shell_try_bin_dispatch(resolved, args))
            goto redir_done;
    }

    /*
     *  TempleOS-style auto-discovery: check /bin/ and /home/bin/
     *  for programs matching the command name.  This lets CupidC
     *  programs be added to the OS without recompiling the kernel.
     *
     *  Search order:
     *    1. /bin/<cmd>        - ELF/CUPD binary (ramfs)
     *    2. /bin/<cmd>.cc     - CupidC source   (ramfs)
     *    3. /home/bin/<cmd>   - ELF/CUPD binary (disk)
     *    4. /home/bin/<cmd>.cc - CupidC source  (disk, persistent)
     */
    {
        char bin_path[VFS_MAX_PATH];
        vfs_stat_t bin_st;

        /* 1. /bin/<cmd> (ELF binary in ramfs) */
        {
            int bp = 0;
            const char *pfx = "/bin/";
            while (*pfx)
                bin_path[bp++] = *pfx++;
            int ci = 0;
            while (cmd[ci] && bp < VFS_MAX_PATH - 1)
                bin_path[bp++] = cmd[ci++];
            bin_path[bp] = '\0';
        }
        if (vfs_stat(bin_path, &bin_st) >= 0 && bin_st.type == VFS_TYPE_FILE) {
            /* Check if it's a .cc source (JIT) or binary (exec) */
            if (shell_ends_with(bin_path, ".cc")) {
                shell_set_program_args(args ? args : "");
                cupidc_jit(bin_path);
                goto redir_done;
            } else {
                shell_set_program_args(args ? args : "");
                int r = exec(bin_path, cmd);
                if (r >= 0) {
                    shell_print("Started process PID ");
                    shell_print_int((uint32_t)r);
                    shell_print("\n");
                    goto redir_done;
                }
                /* Not an ELF - might be a stub file, continue to try .cc version */
            }
        }

        /* /bin/<cmd>.cc (CupidC source in ramfs) */
        {
            int bp = 0;
            const char *pfx = "/bin/";
            while (*pfx)
                bin_path[bp++] = *pfx++;
            int ci = 0;
            while (cmd[ci] && bp < VFS_MAX_PATH - 4)
                bin_path[bp++] = cmd[ci++];
            bin_path[bp++] = '.';
            bin_path[bp++] = 'c';
            bin_path[bp++] = 'c';
            bin_path[bp] = '\0';
        }
        if (vfs_stat(bin_path, &bin_st) >= 0 && bin_st.type == VFS_TYPE_FILE) {
            shell_set_program_args(args ? args : "");
            cupidc_jit(bin_path);
            goto redir_done;
        }

        /* /home/bin/<cmd> (ELF binary on disk) */
        {
            int bp = 0;
            const char *pfx = "/home/bin/";
            while (*pfx)
                bin_path[bp++] = *pfx++;
            int ci = 0;
            while (cmd[ci] && bp < VFS_MAX_PATH - 1)
                bin_path[bp++] = cmd[ci++];
            bin_path[bp] = '\0';
        }
        if (vfs_stat(bin_path, &bin_st) >= 0 && bin_st.type == VFS_TYPE_FILE) {
            shell_set_program_args(args ? args : "");
            if (shell_ends_with(bin_path, ".cc")) {
                cupidc_jit(bin_path);
                goto redir_done;
            } else {
                int r = exec(bin_path, cmd);
                if (r >= 0) {
                    shell_print("Started process PID ");
                    shell_print_int((uint32_t)r);
                    shell_print("\n");
                    goto redir_done;
                }
                /* Not a valid binary, continue to try .cc version */
            }
        }

        /* /home/bin/<cmd>.cc (CupidC source on disk) */
        {
            int bp = 0;
            const char *pfx = "/home/bin/";
            while (*pfx)
                bin_path[bp++] = *pfx++;
            int ci = 0;
            while (cmd[ci] && bp < VFS_MAX_PATH - 4)
                bin_path[bp++] = cmd[ci++];
            bin_path[bp++] = '.';
            bin_path[bp++] = 'c';
            bin_path[bp++] = 'c';
            bin_path[bp] = '\0';
        }
        if (vfs_stat(bin_path, &bin_st) >= 0 && bin_st.type == VFS_TYPE_FILE) {
            shell_set_program_args(args ? args : "");
            cupidc_jit(bin_path);
            goto redir_done;
        }
    }

    /* Handle ./program execution */
    if (cmd[0] == '.' && cmd[1] == '/') {
        char run_path[VFS_MAX_PATH];
        shell_resolve_path(cmd + 2, run_path);
        shell_set_program_args(args ? args : "");

        if (shell_ends_with(run_path, ".cup")) {
            shell_cupid(args ? input + 2 : cmd + 2);
            goto redir_done;
        }
        if (shell_ends_with(run_path, ".cc")) {
            cupidc_jit(run_path);
            goto redir_done;
        }
        if (shell_ends_with(run_path, ".asm")) {
            as_jit(run_path);
            goto redir_done;
        }
        /* Try as ELF/CUPD binary */
        vfs_stat_t dot_st;
        if (vfs_stat(run_path, &dot_st) >= 0 && dot_st.type == VFS_TYPE_FILE) {
            int r = exec(run_path, cmd + 2);
            if (r >= 0) {
                shell_print("Started process PID ");
                shell_print_int((uint32_t)r);
                shell_print("\n");
            } else {
                shell_print(run_path);
                shell_print(": exec failed\n");
            }
            goto redir_done;
        }
        shell_print(run_path);
        shell_print(": not found\n");
        goto redir_done;
    }

    /* Handle bare .cup files: script.cup -> cupid script.cup */
    if (shell_ends_with(cmd, ".cup")) {
        shell_cupid(input);
        goto redir_done;
    }

    /* Handle bare .cc files: program.cc -> cupidc program.cc */
    if (shell_ends_with(cmd, ".cc")) {
        char cc_path[VFS_MAX_PATH];
        shell_resolve_path(cmd, cc_path);
        cupidc_jit(cc_path);
        goto redir_done;
    }

    /* Handle bare .asm files: program.asm -> as program.asm */
    if (shell_ends_with(cmd, ".asm")) {
        char asm_path[VFS_MAX_PATH];
        shell_resolve_path(cmd, asm_path);
        as_jit(asm_path);
        goto redir_done;
    }

    // Handle unknown command
    shell_print("Unknown command: ");
    shell_print(cmd);
    shell_print("\n");

redir_done:
    if (do_redir)
        shell_redirect_end(redirect_pid, redir_file, do_append);
}
