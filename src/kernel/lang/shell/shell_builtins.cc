/**
 * @file shell_builtins.cc
 * @brief Register and run the shell built-ins.
 *
 * Completion reads command names in registration order. Typed commands
 * and explicit /bin paths use the same handlers.
 */

#include "shell_internal.h"
#include "app_launch.h"
#include "arp.h"
#include "as.h"
#include "as_elf.h"
#include "bkl.h"
#include "blockcache.h"
#include "cupidc.h"
#include "cupidscript.h"
#include "desktop.h"
#include "dis.h"
#include "dns.h"
#include "exec.h"
#include "fat16.h"
#include "fs.h"
#include "gfx2d.h"
#include "gfx2d_icons.h"
#include "gui.h"
#include "gui_themes.h"
#include "icmp.h"
#include "ip.h"
#include "kernel.h"
#include "keyboard.h"
#include "math.h"
#include "memory.h"
#include "net_if.h"
#include "pci.h"
#include "process.h"
#include "serial.h"
#include "smp.h"
#include "socket.h"
#include "sshd.h"
#include "string.h"
#include "swap.h"
#include "timer.h"
#include "usb.h"
#include "vfs.h"

struct shell_command {
    const char *name;
    const char *description;
    shell_builtin_fn func;
};

// Forward declarations for commands
static void shell_exec_cmd(const char *args);
static void shell_notepad_cmd(const char *args);
static void shell_terminal_cmd(const char *args);
static void shell_ps_cmd(const char *args);
static void shell_cupidc_cmd(const char *args);
static void shell_cc_cmd(const char *args);
static void shell_ccc_cmd(const char *args);
static void shell_reset_cmd(const char *args);
static void shell_asm_cmd(const char *args);
static void shell_cupidasm_cmd(const char *args);
static void shell_dis_cmd(const char *args);
static void shell_theme_cmd(const char *args);
static void shell_temple_cmd(const char *args);
static void shell_adam_cmd(const char *args);
static void shell_mount_cmd(const char *args);
static void shell_umount_cmd(const char *args);
static void shell_swapinit_cmd(const char *args);
static void shell_swapstats_cmd(const char *args);
static void shell_usb_cmd(const char *args);
static void shell_pci_cmd(const char *args);
static void shell_smp_cmd(const char *args);
static void shell_ifconfig_cmd(const char *args);
static void shell_ping_cmd(const char *args);
static void shell_netstat_cmd(const char *args);
static void shell_arp_cmd(const char *args);
static void shell_resolve_cmd(const char *args);
static void shell_doom_cmd(const char *args);
static void shell_sshd_cmd(const char *args);

// List of supported commands
static const struct shell_command commands[] = {
    {"cupid", "Run a CupidScript (.cup) file", shell_cupid},
    {"exec", "Run a binary (ELF or CUPD)", shell_exec_cmd},
    {"notepad", "Open Notepad", shell_notepad_cmd},
    {"terminal", "Open a Terminal window", shell_terminal_cmd},
    {"ps", "List running processes", shell_ps_cmd},
    {"cc", "Interactive CupidC REPL (or run a .cc file)", shell_cc_cmd},
    {"cupidc", "Compile and run CupidC (.cc) file", shell_cupidc_cmd},
    {"ccc", "Compile CupidC to ELF binary", shell_ccc_cmd},
    {"reset", "Reset the CupidC REPL state", shell_reset_cmd},
    {"as", "Assemble and run .asm file", shell_asm_cmd},
    {"cupidasm", "Assemble .asm to ELF binary", shell_cupidasm_cmd},
    {"dis", "Disassemble ELF, .cc, or explicitly mapped raw files", shell_dis_cmd},
    {"theme", "Set GUI theme (win95|pastel|dark|contrast|amber|vapor|temple)", shell_theme_cmd},
    {"temple", "Invoke TempleOS look: red/yellow/white on black", shell_temple_cmd},
    {"adam", "TempleOS-style task tree under Adam (PID 1)", shell_adam_cmd},
    {"holyc", "Alias for cc: interactive HolyC-style REPL", shell_cc_cmd},
    {"mount", "Mount a filesystem: mount <src> <target> [<type>]", shell_mount_cmd},
    {"umount", "Unmount a filesystem: umount <target>", shell_umount_cmd},
    {"swapinit", "swapinit [pool_kb] - init opt-in swap", shell_swapinit_cmd},
    {"swapstats", "swapstats - print swap usage", shell_swapstats_cmd},
    {"usb", "List USB devices (usb | usb hubs | usb hc)", shell_usb_cmd},
    {"pci", "List PCI devices (bus:dev.fn vid:did class irq)", shell_pci_cmd},
    {"smp", "List CPUs (smp | smp info)", shell_smp_cmd},
    {"ifconfig", "Show or set network interface", shell_ifconfig_cmd},
    {"ping", "Send ICMP echo (ping <host> [count])", shell_ping_cmd},
    {"netstat", "List sockets", shell_netstat_cmd},
    {"arp", "Dump ARP cache", shell_arp_cmd},
    {"resolve", "DNS resolve (resolve <host>)", shell_resolve_cmd},
    {"sshd", "SSH server (sshd [start|stop|status|passwd])", shell_sshd_cmd},
    {"doom", "Run DOOM (doom [-iwad <path>])", shell_doom_cmd},
    {0, 0, 0} // Null terminator
};

const char *shell_builtin_name(int index) {
    if (index < 0 || (size_t)index >= sizeof(commands) / sizeof(commands[0]))
        return NULL;
    return commands[index].name;
}

shell_builtin_fn shell_find_builtin(const char *name) {
    for (int i = 0; commands[i].name; i++) {
        if (strcmp(name, commands[i].name) == 0)
            return commands[i].func;
    }
    return NULL;
}

void shell_cupid(const char *args) {
    if (!args || args[0] == '\0') {
        shell_print("Usage: cupid <script.cup> [args...]\n");
        return;
    }

    /* Split filename from arguments */
    char filename[MAX_INPUT_LEN + 1];
    const char *script_args = NULL;
    int i = 0;
    while (args[i] && args[i] != ' ' && i < MAX_INPUT_LEN) {
        filename[i] = args[i];
        i++;
    }
    filename[i] = '\0';
    if (args[i] == ' ') {
        script_args = &args[i + 1];
    }

    shell_set_script_output();

    cupidscript_run_file(filename, script_args);
}

/* Return true when a /bin path was handled, including a failed launch. */
bool shell_try_bin_dispatch(const char *resolved, const char *extra_args) {
    if (resolved[0] != '/' || resolved[1] != 'b' || resolved[2] != 'i' || resolved[3] != 'n' ||
        resolved[4] != '/') {
        return false;
    }

    const char *app = resolved + 5;
    serial_printf("[try_bin_dispatch] resolved='%s' app='%s'\n", resolved, app);
    {
        char app_name[VFS_MAX_NAME];
        int i = 0;
        while (app[i] && app[i] != '.' && i < VFS_MAX_NAME - 1) {
            app_name[i] = app[i];
            i++;
        }
        app_name[i] = '\0';
        if (app_launch_by_name(app_name, extra_args) || app_launch_by_path(resolved, extra_args)) {
            return true;
        }
    }

    if (strcmp(app, "cupid") == 0) {
        shell_cupid(extra_args);
    } else if (strcmp(app, "shell") == 0) {
        shell_print("Shell is already running.\n");
    } else {
        /* Try it as a regular command name */
        shell_builtin_fn builtin = shell_find_builtin(app);
        if (builtin) {
            builtin(extra_args);
            return true;
        }
        /* Check if it's a .cc source file - JIT compile it */
        if (shell_ends_with(resolved, ".cc")) {
            shell_set_program_args(extra_args ? extra_args : "");
            cupidc_jit(resolved);
            return true;
        }
        /* Try as CUPD/ELF binary */
        int r = exec(resolved, app);
        if (r >= 0) {
            shell_print("Started process PID ");
            shell_print_int((uint32_t)r);
            shell_print("\n");
        } else {
            shell_print("Unknown binary: /bin/");
            shell_print(app);
            shell_print("\n");
        }
    }
    return true;
}

static void shell_exec_cmd(const char *args) {
    if (!args || args[0] == '\0') {
        shell_print("Usage: exec <path> [args...]\n");
        return;
    }

    /* exec -d <file> : disassemble instead of execute */
    if (args[0] == '-' && args[1] == 'd' && args[2] == ' ') {
        char rpath[VFS_MAX_PATH];
        const char *file = args + 3;
        shell_resolve_path(file, rpath);
        if (shell_ends_with(rpath, ".cc")) {
            cupidc_dis(rpath, shell_dis_print);
        } else {
            (void)dis_elf(rpath, shell_dis_print);
        }
        return;
    }

    /* Split first word (program path) from remaining arguments */
    char prog[VFS_MAX_PATH];
    int pi = 0;
    int ai = 0;
    while (args[ai] == ' ')
        ai++; /* skip leading spaces */
    while (args[ai] && args[ai] != ' ' && pi < VFS_MAX_PATH - 1) {
        prog[pi++] = args[ai++];
    }
    prog[pi] = '\0';
    while (args[ai] == ' ')
        ai++;                          /* skip spaces before args */
    const char *prog_args = &args[ai]; /* remaining args (may be empty) */

    char rpath[VFS_MAX_PATH];
    shell_resolve_path(prog, rpath);
    serial_printf("[shell_exec_cmd] prog='%s' rpath='%s' args='%s'\n", prog, rpath, prog_args);

    /* Set program arguments before dispatch */
    shell_set_program_args(prog_args);

    /* Check for /bin/ built-in dispatch first */
    if (shell_try_bin_dispatch(rpath, prog_args))
        return;

    /* Check if it's a .cc source file - JIT compile it */
    if (shell_ends_with(rpath, ".cc")) {
        cupidc_jit(rpath);
        return;
    }

    int r = exec(rpath, prog);
    if (r < 0) {
        shell_print("exec: failed to load ");
        shell_print(prog);
        shell_print("\n");
    } else {
        shell_print("Started process PID ");
        shell_print_int((uint32_t)r);
        shell_print("\n");
    }
}

static void shell_notepad_cmd(const char *args) {
    if (args && args[0]) {
        char path[VFS_MAX_PATH];
        shell_resolve_path(args, path);
        if (strlen(path) >= 256u) {
            shell_print("notepad: path too long\n");
            return;
        }
        desktop_notepad_launch_with_file(path, path);
        return;
    }
    (void)app_launch_by_name("notepad", args);
}

static void shell_terminal_cmd(const char *args) {
    (void)app_launch_by_name("terminal", args);
}

static void shell_ps_cmd(const char *args) {
    (void)args;
    process_list();
}

static int shell_readline_cc_repl(char *buf, int max_len) {
    int pos = 0;
    for (;;) {
        bool graphical = shell_get_output_mode() == SHELL_OUTPUT_GUI;
        char c = graphical ? shell_jit_program_getchar() : getchar();
        if (graphical && !c) /* Ctrl+C interrupts the terminal reader. */
            return -1;

        if (c == 4) { /* Ctrl+D */
            if (pos == 0) {
                return -1;
            }
            continue;
        }

        if (c == '\r') {
            continue;
        }

        if (c == '\n') {
            buf[pos] = '\0';
            shell_putchar('\n');
            return pos;
        }

        if (c == '\b') {
            if (pos > 0) {
                pos--;
                shell_print("\b \b");
            }
            continue;
        }

        if (c && pos < max_len - 1) {
            buf[pos++] = c;
            shell_putchar(c);
        }
    }
}

static int shell_write_text_file(const char *path, const char *text) {
    int fd = vfs_open(path, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0)
        return -1;

    uint32_t len = (uint32_t)strlen(text);
    uint32_t written = 0;
    while (written < len) {
        int w = vfs_write(fd, text + written, len - written);
        if (w <= 0) {
            vfs_close(fd);
            return -1;
        }
        written += (uint32_t)w;
    }

    vfs_close(fd);
    return 0;
}

static int shell_cc_line_brace_delta(const char *line) {
    int delta = 0;
    int in_string = 0;
    int in_char = 0;
    int escape = 0;

    for (int i = 0; line[i]; i++) {
        char c = line[i];

        if (escape) {
            escape = 0;
            continue;
        }

        if (c == '\\') {
            escape = 1;
            continue;
        }

        if (!in_char && c == '"') {
            in_string = !in_string;
            continue;
        }

        if (!in_string && c == '\'') {
            in_char = !in_char;
            continue;
        }

        if (in_string || in_char)
            continue;

        if (c == '{')
            delta++;
        else if (c == '}')
            delta--;
    }

    return delta;
}

int shell_repl_stage_line(char *pending_buf, uint32_t *pending_len, int *brace_depth,
                                 const char *line, char *full_buf, uint32_t full_buf_size) {
    uint32_t line_len = (uint32_t)strlen(line);

    if (line_len == 0 && *pending_len == 0)
        return 0;

    if (*pending_len + line_len + 2u >= SHELL_REPL_PENDING_MAX) {
        shell_print("shell: REPL input too large\n");
        *pending_len = 0;
        pending_buf[0] = '\0';
        *brace_depth = 0;
        return -1;
    }

    memcpy(pending_buf + *pending_len, line, line_len);
    *pending_len += line_len;
    pending_buf[(*pending_len)++] = '\n';
    pending_buf[*pending_len] = '\0';

    *brace_depth += shell_cc_line_brace_delta(line);
    if (*brace_depth < 0)
        *brace_depth = 0;
    if (*brace_depth > 0)
        return 0;

    if (*pending_len + 1u > full_buf_size) {
        shell_print("shell: REPL input too large\n");
        *pending_len = 0;
        pending_buf[0] = '\0';
        *brace_depth = 0;
        return -1;
    }

    memcpy(full_buf, pending_buf, *pending_len);
    full_buf[*pending_len] = '\0';
    *pending_len = 0;
    pending_buf[0] = '\0';
    *brace_depth = 0;
    return 1;
}

static void shell_cc_repl(void) {
    enum { CC_REPL_LINE_MAX = 512, CC_REPL_SRC_MAX = 64 * 1024 };

    const char *tmp_path = "/cc_repl_tmp.cc";
    char *session_src = kmalloc(CC_REPL_SRC_MAX);
    char *pending_src = kmalloc(CC_REPL_SRC_MAX);
    char *candidate_src = kmalloc(CC_REPL_SRC_MAX);
    char line[CC_REPL_LINE_MAX];
    uint32_t src_len = 0;
    uint32_t pending_len = 0;
    int brace_depth = 0;

    if (!session_src || !pending_src || !candidate_src) {
        shell_print("cc: out of memory\n");
        if (session_src)
            kfree(session_src);
        if (pending_src)
            kfree(pending_src);
        if (candidate_src)
            kfree(candidate_src);
        return;
    }
    session_src[0] = '\0';
    pending_src[0] = '\0';
    candidate_src[0] = '\0';

    shell_print("CupidC v2 - Enter runs when blocks are complete. Ctrl+D to exit.\n");

    bool graphical = shell_get_output_mode() == SHELL_OUTPUT_GUI;
    if (graphical)
        shell_gui_repl_input(true);
    for (;;) {
        shell_print(brace_depth > 0 ? "..> " : "cc> ");
        int n = shell_readline_cc_repl(line, CC_REPL_LINE_MAX);
        if (n < 0) {
            shell_print("\n");
            break;
        }

        if (n == 0) {
            continue;
        }

        if (strcmp(line, ".exit") == 0 || strcmp(line, "exit") == 0) {
            break;
        }

        /* Stage line in pending snippet. */
        {
            uint32_t add_len = (uint32_t)n;
            if (pending_len + add_len + 2u >= CC_REPL_SRC_MAX) {
                shell_print("cc: session too large\n");
                continue;
            }
            memcpy(pending_src + pending_len, line, add_len);
            pending_len += add_len;
            pending_src[pending_len++] = '\n';
            pending_src[pending_len] = '\0';
        }

        brace_depth += shell_cc_line_brace_delta(line);
        if (brace_depth < 0)
            brace_depth = 0;

        if (brace_depth > 0) {
            continue;
        }

        /* Build candidate = committed session + pending snippet. */
        if (src_len + pending_len + 1u >= CC_REPL_SRC_MAX) {
            shell_print("cc: session too large\n");
            pending_len = 0;
            pending_src[0] = '\0';
            brace_depth = 0;
            continue;
        }
        memcpy(candidate_src, session_src, src_len);
        memcpy(candidate_src + src_len, pending_src, pending_len);
        candidate_src[src_len + pending_len] = '\0';

        if (shell_write_text_file(tmp_path, candidate_src) < 0) {
            shell_print("cc: failed to write temp source\n");
            continue;
        }

        if (cupidc_jit_status(tmp_path) == 0) {
            memcpy(session_src + src_len, pending_src, pending_len);
            src_len += pending_len;
            session_src[src_len] = '\0';
        }

        pending_len = 0;
        pending_src[0] = '\0';
        brace_depth = 0;
    }

    if (graphical)
        shell_gui_repl_input(false);
    kfree(session_src);
    kfree(pending_src);
    kfree(candidate_src);
}

/*  *  CupidC Compiler Commands
 **/

/* cupidc <file.cc> - JIT compile and run */
static void shell_cupidc_cmd(const char *args) {
    if (!args || args[0] == '\0') {
        shell_print("Usage: cupidc <file.cc>\n");
        shell_print("  Compile and run a CupidC source file\n");
        return;
    }
    char rpath[VFS_MAX_PATH];
    shell_resolve_path(args, rpath);
    cupidc_jit(rpath);
}

/* cc [file.cc] - interactive CupidC REPL or file JIT */
static void shell_cc_cmd(const char *args) {
    if (!args || args[0] == '\0') {
        shell_cc_repl();
        return;
    }

    if (args[0] == '-' && args[1] == 'd' && args[2] == ' ') {
        char rpath[VFS_MAX_PATH];
        const char *file = args + 3;
        shell_resolve_path(file, rpath);
        cupidc_dis(rpath, shell_dis_print);
        return;
    }

    /* cc <file.cc> behaves like cupidc <file.cc> */
    char rpath[VFS_MAX_PATH];
    shell_resolve_path(args, rpath);
    cupidc_jit(rpath);
}

static void shell_reset_cmd(const char *args) {
    (void)args;
    repl_reset();
    shell_print("REPL state reset\n");
}

/* ccc <file.cc> -o <output> - AOT compile to ELF binary */
static void shell_ccc_cmd(const char *args) {
    if (!args || args[0] == '\0') {
        shell_print("Usage: ccc <file.cc> -o <output>\n");
        shell_print("  Compile CupidC source to ELF binary\n");
        return;
    }

    /* Parse: src_file -o out_file */
    char src[VFS_MAX_PATH];
    char out[VFS_MAX_PATH];
    int si = 0, ai = 0;

    /* Extract source file */
    while (args[ai] && args[ai] != ' ' && si < VFS_MAX_PATH - 1) {
        src[si++] = args[ai++];
    }
    src[si] = '\0';

    /* Skip whitespace */
    while (args[ai] == ' ')
        ai++;

    /* Check for -o flag */
    if (args[ai] == '-' && args[ai + 1] == 'o') {
        ai += 2;
        while (args[ai] == ' ')
            ai++;

        int oi = 0;
        while (args[ai] && args[ai] != ' ' && oi < VFS_MAX_PATH - 1) {
            out[oi++] = args[ai++];
        }
        out[oi] = '\0';
    } else {
        /* Default output name: replace .cc with nothing, or append .elf */
        int slen = 0;
        while (src[slen])
            slen++;

        int oi = 0;
        /* Copy up to .cc extension */
        if (slen > 3 && src[slen - 3] == '.' && src[slen - 2] == 'c' && src[slen - 1] == 'c') {
            for (int k = 0; k < slen - 3 && oi < VFS_MAX_PATH - 1; k++) {
                out[oi++] = src[k];
            }
        } else {
            for (int k = 0; k < slen && oi < VFS_MAX_PATH - 1; k++) {
                out[oi++] = src[k];
            }
        }
        out[oi] = '\0';
    }

    /* Resolve paths */
    char rsrc[VFS_MAX_PATH];
    char rout[VFS_MAX_PATH];
    shell_resolve_path(src, rsrc);
    shell_resolve_path(out, rout);

    cupidc_aot(rsrc, rout);
}

/*
 *  CupidASM Assembler Commands
 */

static void shell_asm_usage(const char *name) {
    shell_print("Usage: ");
    shell_print(name);
    shell_print(" <file.asm>\n");
    shell_print("       ");
    shell_print(name);
    shell_print(" -f bin --map <map> -o <output> <file.asm>\n");
    shell_print("       ");
    shell_print(name);
    shell_print(" -f elf32|exec -o <output> <file.asm>\n");
    shell_print("  The older -o form still writes a linked executable.\n");
}

static int shell_tool_copy_path(ctool_string_t token, char *output) {
    ctool_u32 index;
    if (token.data == (const char *)0 || token.size == 0u || token.size >= VFS_MAX_PATH) {
        return 0;
    }
    for (index = 0u; index < token.size; index++) {
        output[index] = token.data[index];
    }
    output[token.size] = '\0';
    return 1;
}

static int shell_asm_default_output(const char *source, char *output) {
    int source_size = 0;
    int output_size = 0;
    while (source[source_size] != '\0')
        source_size++;
    if (source_size >= VFS_MAX_PATH)
        return 0;
    if (source_size > 4 && source[source_size - 4] == '.' && source[source_size - 3] == 'a' &&
        source[source_size - 2] == 's' && source[source_size - 1] == 'm') {
        source_size -= 4;
    }
    while (output_size < source_size) {
        output[output_size] = source[output_size];
        output_size++;
    }
    output[output_size] = '\0';
    return output_size != 0;
}

static void shell_asm_dispatch(const char *name, as_command_frontend_t frontend, const char *args) {
    as_command_t command;
    char source[VFS_MAX_PATH];
    char output[VFS_MAX_PATH];
    char map[VFS_MAX_PATH];
    char resolved_source[VFS_MAX_PATH];
    char resolved_output[VFS_MAX_PATH];
    char resolved_map[VFS_MAX_PATH];
    const char *map_path = (const char *)0;
    ctool_status_t status;
    if (args == (const char *)0)
        args = "";
    status = as_command_parse(frontend, ctool_string(args), &command);
    if (status != CTOOL_OK || !shell_tool_copy_path(command.source, source)) {
        shell_asm_usage(name);
        return;
    }
    shell_resolve_path(source, resolved_source);
    if (command.kind == AS_COMMAND_JIT) {
        as_jit(resolved_source);
        return;
    }
    if (command.output.size != 0u) {
        if (!shell_tool_copy_path(command.output, output)) {
            shell_asm_usage(name);
            return;
        }
    } else if (!shell_asm_default_output(source, output)) {
        shell_asm_usage(name);
        return;
    }
    shell_resolve_path(output, resolved_output);
    if (command.map.size != 0u) {
        if (!shell_tool_copy_path(command.map, map)) {
            shell_asm_usage(name);
            return;
        }
        shell_resolve_path(map, resolved_map);
        map_path = resolved_map;
    }
    as_write_artifact(resolved_source, resolved_output, map_path, (uint32_t)command.format);
}

/* as <file.asm> assembles and runs a JIT program. */
static void shell_asm_cmd(const char *args) {
    shell_asm_dispatch("as", AS_COMMAND_AS, args);
}

/* cupidasm writes an artifact and keeps its historical executable default. */
static void shell_cupidasm_cmd(const char *args) {
    shell_asm_dispatch("cupidasm", AS_COMMAND_CUPIDASM, args);
}

static void shell_dis_usage(void) {
    shell_print("Usage: dis <file.elf|file.cc>\n");
    shell_print("       dis --raw --mode 16|32 --base <address> [--require-known] <file>\n");
    shell_print("       dis --raw --range-map <map> [--require-known] <file>\n");
}

static int shell_dis_resolve_path(const char *path, char *resolved) {
    uint32_t prefix = 0u;
    uint32_t path_size = strlen(path);
    if (path[0] != '/') {
        const char *cwd = shell_get_cwd();
        prefix = strlen(cwd);
        if (prefix != 0u && cwd[prefix - 1u] != '/')
            prefix++;
    }
    if (path_size >= VFS_MAX_PATH || prefix >= VFS_MAX_PATH - path_size) {
        shell_print("dis: path is too long\n");
        return 0;
    }
    shell_resolve_path(path, resolved);
    return 1;
}

static void shell_dis_cmd(const char *args) {
    dis_command_t command;
    char path[VFS_MAX_PATH];
    char rpath[VFS_MAX_PATH];
    char map[VFS_MAX_PATH];
    char rmap[VFS_MAX_PATH];
    int len;
    if (args == (const char *)0)
        args = "";
    if (dis_command_parse(ctool_string(args), &command) != CTOOL_OK ||
        !shell_tool_copy_path(command.input, path)) {
        shell_dis_usage();
        return;
    }
    if (command.raw != CTOOL_FALSE) {
        dis_raw_file_request_t request;
        if (!shell_dis_resolve_path(path, rpath))
            return;
        request.mode = command.mode;
        request.base_address = command.base_address;
        request.range_map_path = (const char *)0;
        request.require_known = command.require_known;
        if (command.range_map.size != 0u) {
            if (!shell_tool_copy_path(command.range_map, map)) {
                shell_dis_usage();
                return;
            }
            if (!shell_dis_resolve_path(map, rmap))
                return;
            request.range_map_path = rmap;
        }
        (void)dis_raw_file(rpath, &request, shell_dis_print);
        return;
    }
    shell_resolve_path(path, rpath);
    len = (int)strlen(rpath);
    if (len >= 3 && rpath[len - 3] == '.' && rpath[len - 2] == 'c' && rpath[len - 1] == 'c') {
        cupidc_dis(rpath, shell_dis_print);
    } else {
        (void)dis_elf(rpath, shell_dis_print);
    }
}

static void shell_theme_cmd(const char *args) {
    const ui_theme_t *t = NULL;
    if (!args || !args[0]) {
        shell_print("Themes: win95 pastel dark contrast amber vapor temple\n");
        return;
    }
    while (*args == ' ')
        args++;
    if (strcmp(args, "win95") == 0)
        t = &UI_THEME_WINDOWS95;
    else if (strcmp(args, "pastel") == 0)
        t = &UI_THEME_PASTEL_DREAM;
    else if (strcmp(args, "dark") == 0)
        t = &UI_THEME_DARK_MODE;
    else if (strcmp(args, "contrast") == 0)
        t = &UI_THEME_HIGH_CONTRAST;
    else if (strcmp(args, "amber") == 0)
        t = &UI_THEME_RETRO_AMBER;
    else if (strcmp(args, "vapor") == 0)
        t = &UI_THEME_VAPORWAVE;
    else if (strcmp(args, "temple") == 0)
        t = &UI_THEME_TEMPLE;
    if (!t) {
        shell_print("theme: unknown name\n");
        return;
    }
    ui_theme_set(t);
    shell_print("theme set. redraw windows to see it.\n");
}

static void shell_temple_cmd(const char *args) {
    (void)args;
    ui_theme_set(&UI_THEME_TEMPLE);
    shell_print("+++ In nomine Patris +++\n");
    shell_print("TempleOS theme active. HolyC lives on.\n");
}

static void shell_adam_cmd(const char *args) {
    (void)args;
    process_list_adam();
}

/*
 *  mount [<src> <target> [<type>]]
 *
 *  With no args: list currently mounted filesystems.
 *  With args:    mount <src> at <target>, optionally with <type>.
 *                If <type> is omitted and <src> ends in ".iso"
 *                (case-insensitive), default to "iso9660".
 */
static void shell_mount_cmd(const char *args) {
    /* Skip leading whitespace (treat NULL as empty). */
    const char *p = args ? args : "";
    while (*p == ' ' || *p == '\t')
        p++;

    /* No args: list mounts (mirrors /bin/mount.cc behaviour). */
    if (*p == '\0') {
        int count = vfs_mount_count();
        if (count <= 0) {
            shell_print("No filesystems mounted.\n");
            return;
        }
        for (int i = 0; i < count; i++) {
            const vfs_mount_t *m = vfs_get_mount(i);
            if (!m)
                continue;
            const char *name = (m->ops && m->ops->name) ? m->ops->name : "?";
            shell_print(name);
            shell_print(" on ");
            shell_print(m->path);
            shell_print("\n");
        }
        return;
    }

    /* Parse: <src> <target> [<type>] */
    char src[VFS_MAX_PATH];
    char target[VFS_MAX_PATH];
    char type_buf[32];
    int si = 0, ti = 0, yi = 0;

    while (*p && *p != ' ' && *p != '\t' && si < (int)sizeof(src) - 1) {
        src[si++] = *p++;
    }
    src[si] = '\0';

    while (*p == ' ' || *p == '\t')
        p++;

    while (*p && *p != ' ' && *p != '\t' && ti < (int)sizeof(target) - 1) {
        target[ti++] = *p++;
    }
    target[ti] = '\0';

    while (*p == ' ' || *p == '\t')
        p++;

    while (*p && *p != ' ' && *p != '\t' && yi < (int)sizeof(type_buf) - 1) {
        type_buf[yi++] = *p++;
    }
    type_buf[yi] = '\0';

    if (src[0] == '\0' || target[0] == '\0') {
        shell_print("usage: mount <src> <target> [<type>]\n");
        return;
    }

    const char *type = type_buf[0] ? type_buf : NULL;

    /* Auto-detect .iso extension if fstype was not specified. */
    if (!type || type[0] == '\0') {
        size_t sn = strlen(src);
        if (sn >= 4 && (src[sn - 4] == '.') && (src[sn - 3] == 'i' || src[sn - 3] == 'I') &&
            (src[sn - 2] == 's' || src[sn - 2] == 'S') &&
            (src[sn - 1] == 'o' || src[sn - 1] == 'O')) {
            type = "iso9660";
        }
    }

    if (!type || type[0] == '\0') {
        shell_print("mount: unable to infer fstype; specify explicitly\n");
        return;
    }

    int rc = vfs_mount(src, target, type);
    if (rc == 0) {
        shell_print("mount: ok\n");
    } else {
        shell_print("mount: failed (");
        /* rc may be negative; shell_print_int takes uint32_t, so just print
         * the raw unsigned representation which is sufficient for diagnostics.*/
        shell_print_int((uint32_t)rc);
        shell_print(")\n");
    }
}

/*
 *  umount <target>
 */
static void shell_umount_cmd(const char *args) {
    const char *p = args ? args : "";
    while (*p == ' ' || *p == '\t')
        p++;
    if (!*p) {
        shell_print("usage: umount <target>\n");
        return;
    }

    /* Extract target (single word). */
    char target[VFS_MAX_PATH];
    int ti = 0;
    while (*p && *p != ' ' && *p != '\t' && ti < (int)sizeof(target) - 1) {
        target[ti++] = *p++;
    }
    target[ti] = '\0';

    int rc = vfs_umount(target);
    if (rc == 0) {
        shell_print("umount: ok\n");
    } else {
        shell_print("umount: failed (");
        shell_print_int((uint32_t)rc);
        shell_print(")\n");
    }
}

/*
 *  swapinit [pool_kb]
 */
static uint32_t swap_shell_parse_uint_or(const char *s, uint32_t dflt) {
    if (!s)
        return dflt;
    while (*s == ' ' || *s == '\t')
        s++;
    if (!*s)
        return dflt;
    uint32_t v = 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10u + (uint32_t)(*s - '0');
        s++;
    }
    return v;
}

static void shell_swapinit_cmd(const char *args) {
    uint32_t pool_kb = swap_shell_parse_uint_or(args, 4096); /* default 4 MB */
    uint32_t pool_bytes = pool_kb * 1024u;
    int rc = swap_init("/disk/swap.bin", pool_bytes);
    if (rc == 0) {
        shell_print("swapinit: ok\n");
    } else {
        shell_print("swapinit: failed rc=");
        shell_print_int((uint32_t)(rc < 0 ? -rc : rc));
        shell_print("\n");
    }
}

static void shell_swapstats_cmd(const char *args) {
    (void)args;
    swap_stats_t s;
    swap_stats(&s);
    shell_print("handles in use: ");
    shell_print_int(s.handles_in_use);
    shell_print(" / ");
    shell_print_int(s.handles_total);
    shell_print("\npinned:         ");
    shell_print_int(s.pinned_count);
    shell_print("\nevictions:      ");
    shell_print_int(s.evictions);
    shell_print("\nclass 0 (1K):   disk ");
    shell_print_int(s.disk_alloc[0]);
    shell_print("/");
    shell_print_int(s.disk_cap[0]);
    shell_print("  ram ");
    shell_print_int(s.ram_alloc[0]);
    shell_print("/");
    shell_print_int(s.ram_cap[0]);
    shell_print("\nclass 1 (4K):   disk ");
    shell_print_int(s.disk_alloc[1]);
    shell_print("/");
    shell_print_int(s.disk_cap[1]);
    shell_print("  ram ");
    shell_print_int(s.ram_alloc[1]);
    shell_print("/");
    shell_print_int(s.ram_cap[1]);
    shell_print("\nclass 2 (16K):  disk ");
    shell_print_int(s.disk_alloc[2]);
    shell_print("/");
    shell_print_int(s.disk_cap[2]);
    shell_print("  ram ");
    shell_print_int(s.ram_alloc[2]);
    shell_print("/");
    shell_print_int(s.ram_cap[2]);
    shell_print("\nclass 3 (64K):  disk ");
    shell_print_int(s.disk_alloc[3]);
    shell_print("/");
    shell_print_int(s.disk_cap[3]);
    shell_print("  ram ");
    shell_print_int(s.ram_alloc[3]);
    shell_print("/");
    shell_print_int(s.ram_cap[3]);
    shell_print("\n");
}

static const char *usb_class_name(uint8_t cls, uint8_t sub, uint8_t proto) {
    switch (cls) {
        case 0x00:
            return "(per-interface)";
        case 0x01:
            return "Audio";
        case 0x02:
            return "CDC/Communications";
        case 0x03:
            if (sub == 0x01 && proto == 0x01)
                return "HID Keyboard";
            if (sub == 0x01 && proto == 0x02)
                return "HID Mouse";
            return "HID";
        case 0x05:
            return "Physical";
        case 0x06:
            return "Image";
        case 0x07:
            return "Printer";
        case 0x08:
            return "Mass Storage";
        case 0x09:
            return "Hub";
        case 0x0A:
            return "CDC Data";
        case 0x0B:
            return "Smart Card";
        case 0x0D:
            return "Content Security";
        case 0x0E:
            return "Video";
        case 0x0F:
            return "Personal Healthcare";
        case 0x10:
            return "Audio/Video";
        case 0xDC:
            return "Diagnostic";
        case 0xE0:
            return "Wireless Controller";
        case 0xEF:
            return "Miscellaneous";
        case 0xFE:
            return "Application-specific";
        case 0xFF:
            return "Vendor-specific";
        default:
            return "unknown";
    }
}

static const char *usb_speed_name(uint8_t s) {
    return (s == 1) ? "LS" : (s == 2) ? "FS" : (s == 3) ? "HS" : "?";
}

static void shell_usb_cmd(const char *args) {
    /* Skip whitespace */
    while (args && *args == ' ')
        args++;

    if (!args || *args == 0) {
        /* Default: list devices */
        int any = 0;
        for (int i = 0;; i++) {
            usb_device_t *d = usb_get_device(i);
            if (!d)
                break;
            any = 1;
            shell_print("[");
            shell_print_int(d->address);
            shell_print("] ");
            shell_print(usb_speed_name(d->speed));
            shell_print(" vid=");
            shell_print_int((uint32_t)d->vendor_id);
            shell_print(" pid=");
            shell_print_int((uint32_t)d->product_id);
            shell_print(" ");
            shell_print(usb_class_name(d->class_code, d->subclass, d->protocol));
            if (d->driver && d->driver->name) {
                shell_print(" [");
                shell_print(d->driver->name);
                shell_print("]");
            }
            if (d->parent_hub) {
                shell_print(" parent=");
                shell_print_int(d->parent_hub->address);
                shell_print(":");
                shell_print_int(d->parent_port);
            }
            shell_print("\n");
        }
        if (!any)
            shell_print("no USB devices\n");
        return;
    }

    if (args[0] == 'h' && args[1] == 'u' && args[2] == 'b' && args[3] == 's') {
        int any = 0;
        for (int i = 0;; i++) {
            usb_device_t *d = usb_get_device(i);
            if (!d)
                break;
            if (d->class_code != 0x09)
                continue;
            any = 1;
            for (uint8_t p = 0; p < d->hub_depth; p++)
                shell_print("  ");
            shell_print("hub addr=");
            shell_print_int(d->address);
            shell_print(" depth=");
            shell_print_int(d->hub_depth);
            shell_print("\n");
        }
        if (!any)
            shell_print("no hubs\n");
        return;
    }

    if (args[0] == 'h' && args[1] == 'c') {
        shell_print("(see boot log for HC init messages)\n");
        return;
    }

    shell_print("usage: usb | usb hubs | usb hc\n");
}

static void shell_pci_cmd(const char *args) {
    (void)args;
    int n = pci_device_count();
    if (n == 0) {
        shell_print("no PCI devices\n");
        return;
    }
    for (int i = 0; i < n; i++) {
        pci_device_t *p = pci_get_device(i);
        if (!p)
            break;
        shell_print("[");
        shell_print_int((uint32_t)i);
        shell_print("] ");
        shell_print_int(p->bus);
        shell_print(":");
        shell_print_int(p->device);
        shell_print(".");
        shell_print_int(p->function);
        shell_print(" vid=");
        shell_print_int(p->vendor_id);
        shell_print(" did=");
        shell_print_int(p->device_id);
        shell_print(" class=");
        shell_print_int(p->class_code);
        shell_print(":");
        shell_print_int(p->subclass);
        shell_print(":");
        shell_print_int(p->prog_if);
        shell_print(" irq=");
        shell_print_int(p->irq_line);
        /* USB controller hint: class 0x0C subclass 0x03 */
        if (p->class_code == 0x0C && p->subclass == 0x03) {
            shell_print(p->prog_if == 0x00   ? " [UHCI]"
                        : p->prog_if == 0x10 ? " [OHCI unsupported]"
                        : p->prog_if == 0x20 ? " [EHCI]"
                        : p->prog_if == 0x30 ? " [xHCI unsupported]"
                                             : " [USB ?]");
        }
        shell_print("\n");
    }
}

static void shell_smp_cmd(const char *args) {
    while (args && *args == ' ')
        args++;

    if (args && args[0] == 'i' && args[1] == 'n' && args[2] == 'f' && args[3] == 'o') {
        shell_print("bkl: ");
        shell_print(bkl_held_by_this_cpu() ? "held\n" : "free\n");
        shell_print("cpus: ");
        shell_print_int((uint32_t)smp_cpu_count());
        shell_print("\nme: ");
        shell_print_int((uint32_t)smp_current_cpu());
        shell_print("\n");
        return;
    }

    int n = smp_cpu_count();
    for (int i = 0; i < n; i++) {
        shell_print("[");
        shell_print_int((uint32_t)i);
        shell_print("] apic=");
        shell_print_int(cpus[i].apic_id);
        shell_print(" online=");
        shell_print_int(cpus[i].online);
        shell_print(" preempts=");
        shell_print_int((uint32_t)cpus[i].preempt_count);
        shell_print(" current_pid=");
        shell_print_int(cpus[i].current_pid);
        shell_print("\n");
    }
}

static void shell_ifconfig_cmd(const char *args) {
    (void)args;
    net_if_t *nif = net_if_primary();
    if (!nif) {
        shell_print("no NIC\n");
        return;
    }
    shell_print(nif->name);
    shell_print(" mac=");
    for (int i = 0; i < 6; i++) {
        shell_print_int(nif->mac[i]);
        if (i < 5)
            shell_print(":");
    }
    shell_print("\n ip=");
    uint8_t *p = (uint8_t *)&nif->ipv4_addr;
    shell_print_int(p[0]);
    shell_print(".");
    shell_print_int(p[1]);
    shell_print(".");
    shell_print_int(p[2]);
    shell_print(".");
    shell_print_int(p[3]);
    shell_print(" rx=");
    shell_print_int((uint32_t)nif->rx_packets);
    shell_print(" tx=");
    shell_print_int((uint32_t)nif->tx_packets);
    shell_print("\n");
}

static void shell_ping_cmd(const char *args) {
    char host[64];
    int hi = 0;
    int count = 4;
    uint32_t ip = 0;
    uint16_t id;
    int sent = 0, recvd = 0;
    int i;

    while (args && *args == ' ')
        args++;
    if (!args || !*args) {
        shell_print("usage: ping <host> [count]\n");
        return;
    }

    while (*args && *args != ' ' && hi < 63)
        host[hi++] = *args++;
    host[hi] = 0;
    while (*args == ' ')
        args++;
    if (*args) {
        int v = 0;
        while (*args >= '0' && *args <= '9') {
            v = v * 10 + (*args - '0');
            args++;
        }
        if (v > 0 && v <= 64)
            count = v;
    }

    if (ip_parse(host, &ip) != 0 && dns_resolve(host, &ip) != 0) {
        shell_print("resolve failed\n");
        return;
    }
    {
        uint8_t *p = (uint8_t *)&ip;
        shell_print("PING ");
        shell_print(host);
        shell_print(" (");
        shell_print_int(p[0]);
        shell_print(".");
        shell_print_int(p[1]);
        shell_print(".");
        shell_print_int(p[2]);
        shell_print(".");
        shell_print_int(p[3]);
        shell_print(")\n");
    }

    id = (uint16_t)(timer_get_uptime_ms() & 0xFFFFu);
    for (i = 0; i < count; i++) {
        uint16_t seq = (uint16_t)(i + 1);
        int rtt;
        if (icmp_send_echo(ip, id, seq, 32u) < 0) {
            shell_print("send failed\n");
            continue;
        }
        sent++;
        rtt = icmp_wait_reply(ip, id, seq, 3000u);
        if (rtt >= 0) {
            recvd++;
            shell_print("seq=");
            shell_print_int((uint32_t)seq);
            shell_print(" rtt_ms=");
            shell_print_int((uint32_t)rtt);
            shell_print("\n");
        } else {
            shell_print("seq=");
            shell_print_int((uint32_t)seq);
            shell_print(" timeout\n");
        }
        if (i < count - 1) {
            /* 1 second between pings, via TSC (works with IF=0). */
            int k;
            for (k = 0; k < 1000; k++)
                timer_delay_us(1000u);
        }
    }
    shell_print("sent=");
    shell_print_int((uint32_t)sent);
    shell_print(" recv=");
    shell_print_int((uint32_t)recvd);
    shell_print("\n");
}

static void shell_netstat_cmd(const char *args) {
    (void)args;
    for (int i = 0; i < SOCKET_MAX; i++) {
        if (!sockets[i].in_use)
            continue;
        shell_print("[");
        shell_print_int((uint32_t)i);
        shell_print("] ");
        shell_print(sockets[i].type == SOCK_TYPE_UDP   ? "UDP"
                    : sockets[i].type == SOCK_TYPE_TCP ? "TCP"
                                                       : "UNK");
        shell_print(" state=");
        shell_print_int((uint32_t)sockets[i].tcp_state);
        shell_print(" lport=");
        shell_print_int(sockets[i].local_port);
        shell_print(" rport=");
        shell_print_int(sockets[i].remote_port);
        shell_print("\n");
    }
}

static void shell_arp_cmd(const char *args) {
    uint32_t ips[16];
    uint8_t macs[16][6];
    int n, i, j;
    (void)args;
    n = arp_get_entries(ips, macs, 16);
    if (n == 0) {
        shell_print("(empty)\n");
        return;
    }
    for (i = 0; i < n; i++) {
        uint8_t *p = (uint8_t *)&ips[i];
        shell_print_int(p[0]);
        shell_print(".");
        shell_print_int(p[1]);
        shell_print(".");
        shell_print_int(p[2]);
        shell_print(".");
        shell_print_int(p[3]);
        shell_print(" -> ");
        for (j = 0; j < 6; j++) {
            shell_print_int((uint32_t)macs[i][j]);
            if (j < 5)
                shell_print(":");
        }
        shell_print("\n");
    }
}

static void shell_resolve_cmd(const char *args) {
    while (args && *args == ' ')
        args++;
    if (!args || !*args) {
        shell_print("usage: resolve <host>\n");
        return;
    }
    uint32_t ip = 0;
    if (ip_parse(args, &ip) != 0 && dns_resolve(args, &ip) != 0) {
        shell_print("resolve failed\n");
        return;
    }
    uint8_t *p = (uint8_t *)&ip;
    shell_print_int(p[0]);
    shell_print(".");
    shell_print_int(p[1]);
    shell_print(".");
    shell_print_int(p[2]);
    shell_print(".");
    shell_print_int(p[3]);
    shell_print("\n");
}

static int shell_parse_u16_arg(const char *s, uint16_t *out) {
    uint32_t v = 0;
    if (!s || !*s)
        return -1;
    while (*s == ' ' || *s == '\t')
        s++;
    while (*s >= '0' && *s <= '9') {
        v = v * 10u + (uint32_t)(*s - '0');
        if (v > 65535u)
            return -1;
        s++;
    }
    while (*s == ' ' || *s == '\t')
        s++;
    if (*s != '\0' || v == 0u)
        return -1;
    *out = (uint16_t)v;
    return 0;
}

static void shell_sshd_cmd(const char *args) {
    if (!args || !*args || strcmp(args, "start") == 0) {
        if (sshd_start(22u) == 0) {
            shell_print("sshd: listening on port 22\n");
        } else {
            shell_print("sshd: start failed\n");
        }
        return;
    }
    if (strcmp(args, "stop") == 0) {
        sshd_stop();
        shell_print("sshd: stopped\n");
        return;
    }
    if (strcmp(args, "status") == 0) {
        shell_print("sshd: ");
        if (sshd_is_running()) {
            shell_print("running port ");
            shell_print_int((uint32_t)sshd_port());
            shell_print("\n");
        } else {
            shell_print("stopped\n");
        }
        return;
    }
    if (strncmp(args, "start ", 6u) == 0) {
        uint16_t port;
        if (shell_parse_u16_arg(args + 6, &port) != 0) {
            shell_print("usage: sshd start [port]\n");
            return;
        }
        if (sshd_start(port) == 0) {
            shell_print("sshd: listening on port ");
            shell_print_int((uint32_t)port);
            shell_print("\n");
        } else {
            shell_print("sshd: start failed\n");
        }
        return;
    }
    if (strncmp(args, "passwd ", 7u) == 0) {
        const char *pw = args + 7;
        if (!*pw) {
            shell_print("usage: sshd passwd <password>\n");
            return;
        }
        if (sshd_set_password(pw) == 0) {
            shell_print("sshd: password updated for root\n");
        } else {
            shell_print("sshd: password update failed\n");
        }
        return;
    }
    shell_print("usage: sshd [start [port]|stop|status|passwd <password>]\n");
}

/* doom shell builtin - calls into the platform shim's doom_main(). */
extern int doom_main(int argc, char **argv);

#define DOOM_ARGV_MAX 16
#define DOOM_ARG_BUF 256

static void shell_doom_cmd(const char *args) {
    static char doom_arg_buf[DOOM_ARG_BUF];
    static char doom_argv0[] = "doom";
    static char *doom_argv[DOOM_ARGV_MAX];
    int doom_argc = 0;
    char *p;

    /* argv[0] = "doom" */
    doom_argv[doom_argc++] = doom_argv0;

    /* Tokenise the args string */
    if (args && *args) {
        /* Copy into mutable buffer so we can place NUL terminators */
        int i = 0;
        while (args[i] && i < DOOM_ARG_BUF - 1) {
            doom_arg_buf[i] = args[i];
            i++;
        }
        doom_arg_buf[i] = '\0';

        p = doom_arg_buf;
        while (*p && doom_argc < DOOM_ARGV_MAX - 1) {
            /* Skip whitespace */
            while (*p == ' ' || *p == '\t') {
                p++;
            }
            if (!*p) {
                break;
            }
            doom_argv[doom_argc++] = p;
            /* Advance to end of token */
            while (*p && *p != ' ' && *p != '\t') {
                p++;
            }
            if (*p) {
                *p++ = '\0';
            }
        }
    }

    doom_main(doom_argc, doom_argv);
}
