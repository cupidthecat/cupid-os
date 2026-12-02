// icon: "Notepad"
// icon_desc: "CupidC Text Editor"
// icon_x: 200
// icon_y: 250
// icon_type: app
// icon_color: 0xFFFFAA

#include "ctxt.cc"

int win;

char empty_text[1];
int first_line[1];
char *file_buf;
int file_size;
int *line_starts;
int line_count;
int longest_line;

int cursor_line;
int cursor_col;
int scroll_y;
int scroll_x;
int font_scale;

int sel_active;
int sel_sl;
int sel_sc;
int sel_el;
int sel_ec;

char *undo_text;
int *undo_starts;
int undo_size;
int undo_count;
int undo_longest;
int undo_cl;
int undo_cc;

int active_menu;
int cursor_on;
int blink_ms;
int modified;

char filename[256];

int is_ctxt;
int render_mode;
int ctxt_sy;
int ctxt_sx;
int console_open;
int console_focus;
int console_scroll;
char console_input[128];
int console_input_len;
char ctxt_status[128];
char ctxt_status_detail[192];
int ctxt_status_until;

int prev_buttons;
int drag_sel;
int should_close;
int mouse_lmb_latch;
int sb_dragging;
int sb_drag_off;
int hb_dragging;
int hb_drag_off;

int NOTEPAD_CONSOLE_H;

char gs_vocab[65536];
int gs_vocab_len;
int gs_vocab_loaded;
int gs_seed;
int gs_phrase_active;

int COL_BG;
int COL_TEXT;
int COL_CURSOR;
int COL_SEL_BG;
int COL_MENUBAR;
int COL_MENU_TEXT;
int COL_MENU_HOV;
int COL_STATUSBAR;
int COL_STATUS_TEXT;
int COL_SCROLLBAR;
int COL_THUMB;

int np_gs_rand() {
    gs_seed = gs_seed * 1103515245 + 12345;
    return (gs_seed >> 1) & 0x7FFFFFFF;
}

void np_gs_seed_once() {
    if (gs_seed == 0) {
        int t = uptime_ms();
        gs_seed = t ^ 0x5EEDC0DE;
        if (gs_seed == 0)
            gs_seed = 1;
    }
}

int np_gs_load_vocab() {
    if (gs_vocab_loaded)
        return gs_vocab_len > 0;
    gs_vocab_len = vfs_read_text("/god/Vocab.DD", gs_vocab, 65535);
    if (gs_vocab_len <= 0) {
        gs_vocab_loaded = 1;
        gs_vocab_len = 0;
        return 0;
    }
    gs_vocab[gs_vocab_len] = 0;
    gs_vocab_loaded = 1;
    return 1;
}

int np_gs_pick_word(char *out, int out_max) {
    int i = 0;
    int seen = 0;
    int pick_start = -1;
    int pick_len = 0;

    if (out_max < 2)
        return 0;
    if (!np_gs_load_vocab())
        return 0;

    while (i < gs_vocab_len) {
        int ls = i;
        int le = i;

        while (le < gs_vocab_len && gs_vocab[le] != 10 && gs_vocab[le] != 13) {
            le = le + 1;
        }

        if (le > ls) {
            seen = seen + 1;
            if ((np_gs_rand() % seen) == 0) {
                pick_start = ls;
                pick_len = le - ls;
            }
        }

        i = le;
        while (i < gs_vocab_len && (gs_vocab[i] == 10 || gs_vocab[i] == 13)) {
            i = i + 1;
        }
    }

    if (pick_start < 0 || pick_len <= 0)
        return 0;
    if (pick_len > out_max - 1)
        pick_len = out_max - 1;

    i = 0;
    while (i < pick_len) {
        out[i] = gs_vocab[pick_start + i];
        i = i + 1;
    }
    out[pick_len] = 0;
    return 1;
}

void np_gs_insert_word() {
    char word[128];
    char phrase[160];
    np_gs_seed_once();
    if (!np_gs_pick_word(word, 128))
        return;
    phrase[0] = 0;
    if (!gs_phrase_active)
        np_strcpy(phrase, "Cupid says: ", 160);
    np_strcat(phrase, word, 160);
    np_strcat(phrase, " ", 160);
    if (np_insert(phrase, strlen(phrase)))
        gs_phrase_active = 1;
}

void np_gs_reset_phrase() {
    gs_phrase_active = 0;
}

void np_strcpy(char *dst, char *src, int max) {
    int i = 0;
    while (src[i] && i < max - 1) {
        dst[i] = src[i];
        i = i + 1;
    }
    dst[i] = 0;
}

void np_strcat(char *dst, char *src, int max) {
    int d = 0;
    int s = 0;
    while (dst[d] && d < max - 1)
        d = d + 1;
    while (src[s] && d < max - 1) {
        dst[d] = src[s];
        d = d + 1;
        s = s + 1;
    }
    dst[d] = 0;
}

int np_strlen(char *s) {
    int n = 0;
    while (s[n])
        n = n + 1;
    return n;
}

int np_clamp(int v, int lo, int hi) {
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

int np_strcmp(char *a, char *b) {
    int i = 0;
    while (a[i] && b[i] && a[i] == b[i])
        i = i + 1;
    return a[i] - b[i];
}

int np_tolower(int ch) {
    if (ch >= 65 && ch <= 90)
        return ch + 32;
    return ch;
}

int np_is_space(int ch) {
    return ch == 32 || ch == 9 || ch == 10 || ch == 13;
}

void np_to_lower_str(char *src, char *dst, int max) {
    int i = 0;
    if (max < 1)
        return;
    while (src[i] && i < max - 1) {
        dst[i] = np_tolower(src[i]);
        i = i + 1;
    }
    dst[i] = 0;
}

int np_readable_file(char *path) {
    if (path == 0 || path[0] == 0)
        return 0;
    int fd = vfs_open(path, 0);
    if (fd < 0)
        return 0;
    vfs_close(fd);
    return 1;
}

int np_swap_txt_to_ctxt(char *src, char *dst, int max) {
    int n = np_strlen(src);
    if (n < 5 || max < 6)
        return 0;
    np_strcpy(dst, src, max);
    if (src[n - 4] == 46 && np_tolower(src[n - 3]) == 't' && np_tolower(src[n - 2]) == 'x' &&
        np_tolower(src[n - 1]) == 't') {
        dst[n - 3] = 'C';
        dst[n - 2] = 'T';
        dst[n - 1] = 'X';
        dst[n] = 'T';
        dst[n + 1] = 0;
        return 1;
    }
    if (src[n - 5] == 46 && np_tolower(src[n - 4]) == 't' && np_tolower(src[n - 3]) == 'x' &&
        np_tolower(src[n - 2]) == 't' && np_tolower(src[n - 1]) == 'x') {
        dst[n - 4] = 'C';
        dst[n - 3] = 'T';
        dst[n - 2] = 'X';
        dst[n - 1] = 'T';
        dst[n] = 0;
        return 1;
    }
    return 0;
}

void np_ext_to_lower(char *src, char *dst, int max) {
    int n = np_strlen(src);
    int dot = -1;
    int i = 0;
    np_strcpy(dst, src, max);
    while (src[i]) {
        if (src[i] == 46)
            dot = i;
        i = i + 1;
    }
    if (dot < 0)
        return;
    i = dot + 1;
    while (dst[i]) {
        dst[i] = np_tolower(dst[i]);
        i = i + 1;
    }
    (void)n;
}

void np_path_join(char *base, char *name, char *out, int max) {
    int bi = 0;
    int oi = 0;
    int need_slash = 0;
    if (max < 2)
        return;
    if (base == 0 || base[0] == 0) {
        np_strcpy(out, name, max);
        return;
    }
    while (base[bi] && oi < max - 1) {
        out[oi] = base[bi];
        oi = oi + 1;
        bi = bi + 1;
    }
    if (oi > 0 && out[oi - 1] != 47)
        need_slash = 1;
    if (need_slash && oi < max - 1) {
        out[oi] = 47;
        oi = oi + 1;
    }
    out[oi] = 0;
    np_strcpy(out + oi, name, max - oi);
}

void np_dirname(char *path, char *out, int max) {
    int slash = -1;
    int i = 0;
    if (max < 2)
        return;
    if (path == 0 || path[0] == 0) {
        out[0] = 47;
        out[1] = 0;
        return;
    }
    while (path[i]) {
        if (path[i] == 47)
            slash = i;
        i = i + 1;
    }
    if (slash <= 0) {
        out[0] = 47;
        out[1] = 0;
        return;
    }
    if (slash >= max)
        slash = max - 1;
    i = 0;
    while (i < slash) {
        out[i] = path[i];
        i = i + 1;
    }
    out[i] = 0;
}

void np_basename(char *path, char *out, int max) {
    int start = 0;
    int i = 0;
    if (max < 1)
        return;
    if (path == 0 || path[0] == 0) {
        out[0] = 0;
        return;
    }
    while (path[i]) {
        if (path[i] == 47)
            start = i + 1;
        i = i + 1;
    }
    np_strcpy(out, path + start, max);
}

void current_dialog_dir(char *out, int max) {
    if (filename[0]) {
        np_dirname(filename, out, max);
        return;
    }
    np_strcpy(out, "/home", max);
}

void current_dialog_name(char *out, int max) {
    if (filename[0]) {
        np_basename(filename, out, max);
        if (out[0])
            return;
    }
    np_strcpy(out, "untitled.txt", max);
}

int np_try_open_candidate(char *candidate) {
    char alt[256];
    char alt2[256];
    char low[256];
    char low2[256];
    alt[0] = 0;
    alt2[0] = 0;
    low[0] = 0;
    low2[0] = 0;
    serial_printf("[notepad.cc] link try: %s\n", candidate);
    if (np_readable_file(candidate)) {
        serial_printf("[notepad.cc] link open: %s\n", candidate);
        return load_file(candidate);
    }
    np_ext_to_lower(candidate, alt2, 256);
    if (alt2[0] && np_strcmp(alt2, candidate) != 0) {
        serial_printf("[notepad.cc] link try ext lowercase: %s\n", alt2);
        if (np_readable_file(alt2)) {
            serial_printf("[notepad.cc] link open ext lowercase: %s\n", alt2);
            return load_file(alt2);
        }
    }
    np_to_lower_str(candidate, low, 256);
    if (low[0]) {
        serial_printf("[notepad.cc] link try lowercase: %s\n", low);
        if (np_readable_file(low)) {
            serial_printf("[notepad.cc] link open lowercase: %s\n", low);
            return load_file(low);
        }
    }
    if (np_swap_txt_to_ctxt(candidate, alt, 256)) {
        serial_printf("[notepad.cc] link try fallback: %s\n", alt);
        if (np_readable_file(alt)) {
            serial_printf("[notepad.cc] link open fallback: %s\n", alt);
            return load_file(alt);
        }
        np_to_lower_str(alt, low2, 256);
        if (low2[0]) {
            serial_printf("[notepad.cc] link try fallback: %s\n", low2);
            if (np_readable_file(low2)) {
                serial_printf("[notepad.cc] link open fallback: %s\n", low2);
                return load_file(low2);
            }
        }
        np_ext_to_lower(alt, alt2, 256);
        if (alt2[0]) {
            serial_printf("[notepad.cc] link try fallback: %s\n", alt2);
            if (np_readable_file(alt2)) {
                serial_printf("[notepad.cc] link open fallback: %s\n", alt2);
                return load_file(alt2);
            }
        }
    }
    return 0;
}

int np_open_link_target(char *target) {
    char path[256];
    int i = 0;
    int slash = -1;
    if (target[0] == 0)
        return 0;
    if (ctxt_is_web_url(target)) {
        char cmd[640];
        np_strcpy(cmd, "browser ", 640);
        np_strcat(cmd, target, 640);
        shell_execute_line(cmd);
        return 1;
    }

    if (target[0] == 47) {
        if (np_try_open_candidate(target))
            return 1;
    } else {
        resolve_link_path(target, path, 256);
        if (path[0] && np_try_open_candidate(path))
            return 1;

        np_path_join("/docs", target, path, 256);
        if (np_try_open_candidate(path))
            return 1;

        np_path_join("/", target, path, 256);
        if (np_try_open_candidate(path))
            return 1;

        np_path_join("/home", target, path, 256);
        if (np_try_open_candidate(path))
            return 1;
    }

    while (filename[i]) {
        if (filename[i] == 47)
            slash = i;
        i = i + 1;
    }
    if (slash >= 0 && target[0] != 47) {
        path[0] = 0;
        i = 0;
        while (i <= slash && i < 255) {
            path[i] = filename[i];
            i = i + 1;
        }
        path[i] = 0;
        np_strcpy(path + i, target, 256 - i);
        if (np_try_open_candidate(path))
            return 1;
    }

    return 0;
}

void np_set_ctxt_status(char *msg) {
    np_strcpy(ctxt_status, msg, 128);
    ctxt_status_detail[0] = 0;
    ctxt_status_until = uptime_ms() + 5500;
}

void np_set_ctxt_status_ex(char *msg, char *detail) {
    np_strcpy(ctxt_status, msg, 128);
    if (detail)
        np_strcpy(ctxt_status_detail, detail, 192);
    else
        ctxt_status_detail[0] = 0;
    ctxt_status_until = uptime_ms() + 5500;
}

void np_format_elapsed(int elapsed_ms, char *out, int max) {
    int whole;
    int frac;
    char num[32];
    out[0] = 0;
    whole = elapsed_ms / 1000;
    frac = elapsed_ms % 1000;
    np_int_to_str(whole, out, max);
    np_strcat(out, ".", max);
    num[0] = 48 + ((frac / 100) % 10);
    num[1] = 48 + ((frac / 10) % 10);
    num[2] = 48 + (frac % 10);
    num[3] = 's';
    num[4] = 0;
    np_strcat(out, num, max);
}

void np_make_preview(char *src, char *dst, int max) {
    int i = 0;
    int d = 0;
    int gap = 0;
    if (max < 2)
        return;
    while (src[i] && d < max - 1) {
        int ch = src[i];
        if (np_is_space(ch)) {
            if (d > 0)
                gap = 1;
        } else {
            if (gap && d < max - 1) {
                dst[d] = ' ';
                d = d + 1;
            }
            dst[d] = ch;
            d = d + 1;
            gap = 0;
        }
        i = i + 1;
    }
    dst[d] = 0;
}

int np_has_block_syntax(char *src) {
    int i = 0;
    while (src[i]) {
        if (src[i] == '{' || src[i] == '}')
            return 1;
        i = i + 1;
    }
    return 0;
}

int np_trim_line_copy(char *src, int start, int end, char *dst, int max) {
    int i = 0;
    while (start < end && np_is_space(src[start]))
        start = start + 1;
    while (end > start && np_is_space(src[end - 1]))
        end = end - 1;
    while (start < end && i < max - 1) {
        dst[i] = src[start];
        i = i + 1;
        start = start + 1;
    }
    dst[i] = 0;
    return i;
}

int np_run_ctxt_repl(char *target, int *value, int *has_value, int *elapsed_ms, int *had_result) {
    int start = 0;
    int i = 0;
    int total_ms = 0;
    int last_value = 0;
    int last_has_value = 0;
    int saw_prompt = 0;
    int saw_line = 0;
    int local_value = 0;
    int local_has_value = 0;
    int local_ms = 0;
    char line[256];

    if (!target || !target[0])
        return 0;

    if (!np_has_block_syntax(target)) {
        while (1) {
            if (target[i] == 10 || target[i] == 13 || target[i] == 0) {
                int len = np_trim_line_copy(target, start, i, line, 256);
                if (len > 0) {
                    saw_line = 1;
                    if (repl_eval(line) != 0)
                        return 0;
                    if (repl_consume_prompt_result(&local_value, &local_has_value, &local_ms)) {
                        total_ms = total_ms + local_ms;
                        last_value = local_value;
                        last_has_value = local_has_value;
                        saw_prompt = 1;
                    }
                }
                if (target[i] == 13 && target[i + 1] == 10)
                    i = i + 1;
                if (target[i] == 0)
                    break;
                start = i + 1;
            }
            i = i + 1;
        }
        if (saw_line) {
            if (value)
                *value = last_value;
            if (has_value)
                *has_value = last_has_value;
            if (elapsed_ms)
                *elapsed_ms = total_ms;
            if (had_result)
                *had_result = saw_prompt;
            return 1;
        }
    }

    if (repl_eval(target) != 0)
        return 0;
    if (repl_consume_prompt_result(&local_value, &local_has_value, &local_ms)) {
        if (value)
            *value = local_value;
        if (has_value)
            *has_value = local_has_value;
        if (elapsed_ms)
            *elapsed_ms = local_ms;
        if (had_result)
            *had_result = 1;
    } else {
        if (value)
            *value = 0;
        if (has_value)
            *has_value = 0;
        if (elapsed_ms)
            *elapsed_ms = 0;
        if (had_result)
            *had_result = 0;
    }
    return 1;
}

int np_console_h() {
    if (!console_open)
        return 0;
    return NOTEPAD_CONSOLE_H;
}

void np_toggle_console() {
    console_open = 1 - console_open;
    if (!console_open) {
        console_focus = 0;
        console_scroll = 0;
        console_input[0] = 0;
        console_input_len = 0;
    }
}

void np_console_open_for_output() {
    shell_set_output_mode(1);
    shell_gui_reset_input();
    console_open = 1;
    console_focus = 1;
    console_scroll = 0;
}

void np_console_clear_input() {
    console_input[0] = 0;
    console_input_len = 0;
}

void np_console_submit() {
    shell_set_output_mode(1);
    shell_gui_execute_line(console_input);
    np_console_clear_input();
    console_scroll = 0;
}

void np_console_emit(char *prefix, char *msg) {
    if (prefix && prefix[0])
        print(prefix);
    if (msg && msg[0])
        print(msg);
    print("\n");
}

void np_console_rect(int cy, int ch_h, int *out_y, int *out_h) {
    int h = np_console_h();
    int y = cy + ch_h - 10 - h;
    if (out_y)
        *out_y = y;
    if (out_h)
        *out_h = h;
}

int np_console_visible_rows(int cw) {
    int cell = 8;
    int console_h = np_console_h();
    int inner_w = cw - 8;
    int inner_h = console_h - 16;
    int cols = inner_w / cell;
    int rows = inner_h / cell;
    if (cols > shell_buf_cols())
        cols = shell_buf_cols();
    if (rows > shell_buf_rows())
        rows = shell_buf_rows();
    if (rows < 1)
        rows = 1;
    return rows;
}

int np_console_first_row(int cw) {
    int cursor_row = shell_cursor_y();
    int rows = np_console_visible_rows(cw);
    int first = cursor_row - rows - console_scroll + 1;
    if (first < 0)
        first = 0;
    return first;
}

void np_console_clamp_scroll(int cw) {
    int max_scroll = shell_cursor_y();
    int rows = np_console_visible_rows(cw);
    if (rows > max_scroll)
        max_scroll = shell_cursor_y();
    console_scroll = np_clamp(console_scroll, 0, max_scroll);
}

void np_int_to_str(int v, char *out, int max) {
    char tmp[32];
    int n = 0;
    int i = 0;
    if (max < 2)
        return;
    if (v == 0) {
        out[0] = '0';
        out[1] = 0;
        return;
    }
    if (v < 0) {
        out[i] = '-';
        i = i + 1;
        v = -v;
    }
    while (v > 0 && n < 31) {
        tmp[n] = 48 + (v % 10);
        n = n + 1;
        v = v / 10;
    }
    while (n > 0 && i < max - 1) {
        n = n - 1;
        out[i] = tmp[n];
        i = i + 1;
    }
    out[i] = 0;
}

void np_run_ctxt_action(int action, int ref, char *target) {
    char detail[192];
    detail[0] = 0;
    np_make_preview(target, detail, 192);
    if (action == CTXT_ACT_TREE) {
        ctxt_toggle_tree(ref);
        return;
    }
    if (action == CTXT_ACT_OPEN) {
        if (!np_open_link_target(target))
            np_set_ctxt_status_ex("Open failed", detail);
        return;
    }
    if (action == CTXT_ACT_WEB) {
        if (np_open_link_target(target))
            np_set_ctxt_status_ex("Opening web link", detail);
        else
            np_set_ctxt_status_ex("Web link failed", detail);
        return;
    }
    if (action == CTXT_ACT_SHELL) {
        np_console_open_for_output();
        np_console_emit("shell> ", detail);
        shell_execute_line(target);
        np_set_ctxt_status_ex("Shell action executed", detail);
        return;
    }
    if (action == CTXT_ACT_REPL) {
        int value = 0;
        int has_value = 0;
        int elapsed_ms = 0;
        int had_result = 0;
        char elapsed[32];
        char num[32];
        char msg[128];
        np_console_open_for_output();
        np_console_emit("cupidc> ", detail);
        if (np_run_ctxt_repl(target, &value, &has_value, &elapsed_ms, &had_result)) {
            if (had_result) {
                np_format_elapsed(elapsed_ms, elapsed, 32);
                np_strcpy(msg, "CupidC ", 128);
                np_strcat(msg, elapsed, 128);
                if (has_value) {
                    np_strcat(msg, " ans=", 128);
                    np_int_to_str(value, num, 32);
                    np_strcat(msg, num, 128);
                }
                np_console_emit("", msg);
                np_set_ctxt_status_ex(msg, detail);
            } else {
                np_console_emit("", "CupidC executed");
                np_set_ctxt_status_ex("CupidC executed", detail);
            }
        } else {
            np_console_emit("", "CupidC failed");
            np_set_ctxt_status_ex("CupidC failed", detail);
        }
    }
}

void resolve_link_path(char *target, char *out, int max) {
    int i = 0;
    int slash = -1;
    if (max < 2)
        return;
    if (target[0] == 0) {
        out[0] = 0;
        return;
    }
    if (target[0] == 47 || filename[0] == 0) {
        np_strcpy(out, target, max);
        return;
    }
    while (filename[i]) {
        if (filename[i] == 47)
            slash = i;
        i = i + 1;
    }
    if (slash < 0) {
        out[0] = 47;
        out[1] = 0;
        np_strcpy(out + 1, target, max - 1);
        return;
    }
    i = 0;
    while (i <= slash && i < max - 1) {
        out[i] = filename[i];
        i = i + 1;
    }
    out[i] = 0;
    np_strcpy(out + i, target, max - i);
}

void init_colors() {
    COL_BG = 0x001E1E1E;
    COL_TEXT = 0x00D4D4D4;
    COL_CURSOR = 0x00FFFFFF;
    COL_SEL_BG = 0x00264F78;
    COL_MENUBAR = 0x002D2D2D;
    COL_MENU_TEXT = 0x00D4D4D4;
    COL_MENU_HOV = 0x00094771;
    COL_STATUSBAR = 0x00007ACC;
    COL_STATUS_TEXT = 0x00FFFFFF;
    COL_SCROLLBAR = 0x003C3C3C;
    COL_THUMB = 0x00686868;
}

void clear_sel() {
    sel_active = 0;
}

int get_cols(int width_px) {
    return width_px / (8 * font_scale);
}

int get_rows(int content_h) {
    int usable = content_h - 12 - 10 - 12 - np_console_h();
    if (usable < 8)
        usable = 8;
    return usable / (8 * font_scale);
}

int np_line_len(int row) {
    if (row + 1 == line_count)
        return file_size - line_starts[row];
    int stop = line_starts[row + 1] - 1;
    if (stop > line_starts[row] && file_buf[stop - 1] == 13)
        stop = stop - 1;
    return stop - line_starts[row];
}

void clamp_scroll_state(int ch_h, int cw) {
    int rows = get_rows(ch_h);
    int cols = get_cols(cw - 12);

    if (rows < 1)
        rows = 1;
    if (cols < 1)
        cols = 1;

    if (render_mode && is_ctxt) {
        int content = (ctxt_content_h() + 7) / 8;
        if (content < 1)
            content = 1;
        int max_top = content - rows;
        if (max_top < 0)
            max_top = 0;
        if (ctxt_sy < 0)
            ctxt_sy = 0;
        if (ctxt_sy > max_top * 8)
            ctxt_sy = max_top * 8;
        return;
    }

    {
        int max_top = line_count - rows;
        if (max_top < 0)
            max_top = 0;
        if (scroll_y < 0)
            scroll_y = 0;
        if (scroll_y > max_top)
            scroll_y = max_top;
    }

    {
        int max_x = longest_line - cols;
        if (max_x < 0)
            max_x = 0;
        if (scroll_x < 0)
            scroll_x = 0;
        if (scroll_x > max_x)
            scroll_x = max_x;
    }
}

void scrollbar_metrics(int ch_h, int cw, int *out_vx, int *out_vy, int *out_vh, int *out_thumb_y,
                       int *out_thumb_h, int *out_max_top) {
    int area_h = ch_h - 12 - 10;
    area_h = area_h - np_console_h();
    int vx = 0;
    int vy = 0;
    int vh = 0;
    int content = 1;
    int visible = get_rows(ch_h);
    int top = 0;
    int max_top = 0;
    int thumb_h = 8;
    int thumb_y = 0;

    if (visible < 1)
        visible = 1;

    vx = cw - 12;
    vy = 12;
    vh = area_h - 12;
    if (vh < 8)
        vh = 8;

    if (render_mode && is_ctxt) {
        content = (ctxt_content_h() + 7) / 8;
        top = ctxt_sy / 8;
    } else {
        content = line_count;
        top = scroll_y;
    }

    if (content < 1)
        content = 1;
    max_top = content - visible;
    if (max_top < 0)
        max_top = 0;
    if (top < 0)
        top = 0;
    if (top > max_top)
        top = max_top;

    thumb_h = (vh * visible) / content;
    if (thumb_h < 8)
        thumb_h = 8;
    if (thumb_h > vh)
        thumb_h = vh;

    if (max_top > 0 && vh > thumb_h) {
        thumb_y = vy + (top * (vh - thumb_h)) / max_top;
    } else {
        thumb_y = vy;
    }

    if (out_vx)
        *out_vx = vx;
    if (out_vy)
        *out_vy = vy;
    if (out_vh)
        *out_vh = vh;
    if (out_thumb_y)
        *out_thumb_y = thumb_y;
    if (out_thumb_h)
        *out_thumb_h = thumb_h;
    if (out_max_top)
        *out_max_top = max_top;
}

void set_scroll_top(int top_lines, int ch_h, int cw) {
    int rows = get_rows(ch_h);
    int content = 1;
    int max_top;
    if (rows < 1)
        rows = 1;

    if (render_mode && is_ctxt)
        content = (ctxt_content_h() + 7) / 8;
    else
        content = line_count;
    if (content < 1)
        content = 1;

    max_top = content - rows;
    if (max_top < 0)
        max_top = 0;

    if (top_lines < 0)
        top_lines = 0;
    if (top_lines > max_top)
        top_lines = max_top;

    if (render_mode && is_ctxt)
        ctxt_sy = top_lines * 8;
    else
        scroll_y = top_lines;

    clamp_scroll_state(ch_h, cw);
}

void hscrollbar_metrics(int ch_h, int cw, int *out_hx, int *out_hy, int *out_hw, int *out_thumb_x,
                        int *out_thumb_w, int *out_max_left) {
    int hx = 0;
    int hy = 0;
    int hw = 0;
    int content = 1;
    int visible = get_cols(cw - 12);
    int left = 0;
    int max_left = 0;
    int thumb_w = 8;
    int thumb_x = 0;

    if (visible < 1)
        visible = 1;

    hx = 0;
    hy = ch_h - 10 - 12;
    hy = hy - np_console_h();
    hw = cw - 12;
    if (hw < 8)
        hw = 8;

    if (render_mode && is_ctxt) {
        content = (ctxt_content_w() + 7) / 8;
        left = ctxt_sx / 8;
    } else {
        content = longest_line;
        left = scroll_x;
    }

    if (content < 1)
        content = 1;
    max_left = content - visible;
    if (max_left < 0)
        max_left = 0;
    if (left < 0)
        left = 0;
    if (left > max_left)
        left = max_left;

    thumb_w = (hw * visible) / content;
    if (thumb_w < 8)
        thumb_w = 8;
    if (thumb_w > hw)
        thumb_w = hw;

    if (max_left > 0 && hw > thumb_w) {
        thumb_x = hx + (left * (hw - thumb_w)) / max_left;
    } else {
        thumb_x = hx;
    }

    if (out_hx)
        *out_hx = hx;
    if (out_hy)
        *out_hy = hy;
    if (out_hw)
        *out_hw = hw;
    if (out_thumb_x)
        *out_thumb_x = thumb_x;
    if (out_thumb_w)
        *out_thumb_w = thumb_w;
    if (out_max_left)
        *out_max_left = max_left;
}

void set_scroll_left(int left_cols, int ch_h, int cw) {
    int cols = get_cols(cw - 12);
    int content = 1;
    int max_left;
    if (cols < 1)
        cols = 1;

    if (render_mode && is_ctxt)
        content = (ctxt_content_w() + 7) / 8;
    else
        content = longest_line;
    if (content < 1)
        content = 1;

    max_left = content - cols;
    if (max_left < 0)
        max_left = 0;

    if (left_cols < 0)
        left_cols = 0;
    if (left_cols > max_left)
        left_cols = max_left;

    if (render_mode && is_ctxt)
        ctxt_sx = left_cols * 8;
    else
        scroll_x = left_cols;

    clamp_scroll_state(ch_h, cw);
}

void ensure_cursor_visible(int rows, int cols) {
    if (cursor_line < scroll_y)
        scroll_y = cursor_line;
    if (cursor_line >= scroll_y + rows)
        scroll_y = cursor_line - rows + 1;
    if (cursor_col < scroll_x)
        scroll_x = cursor_col;
    if (cursor_col >= scroll_x + cols)
        scroll_x = cursor_col - cols + 1;
    if (scroll_y < 0)
        scroll_y = 0;
    if (scroll_x < 0)
        scroll_x = 0;
}

void np_release(char *text, int *starts) {
    if (text && text != empty_text)
        kfree(text);
    if (starts && starts != first_line)
        kfree(starts);
}

void free_undo() {
    np_release(undo_text, undo_starts);
    undo_text = 0;
    undo_starts = 0;
}

void init_buffer() {
    file_buf = empty_text;
    line_starts = first_line;
    file_size = 0;
    line_count = 1;
    longest_line = 0;
    cursor_line = 0;
    cursor_col = 0;
    scroll_y = 0;
    scroll_x = 0;
    modified = 0;
    filename[0] = 0;
    clear_sel();
}

/* Offsets point into the original bytes, including each LF or CRLF. */
int *np_index(char *text, int size, int *rows, int *width) {
    int count = 1;
    char *next = strchr(text, 10);
    while (next) {
        count = count + 1;
        next = strchr(next + 1, 10);
    }
    if (count > 536870911)
        return 0;
    int *starts = (int *)kmalloc(count * 4);
    if (!starts)
        return 0;
    int row = 0;
    int start = 0;
    int widest = 0;
    while (row < count) {
        starts[row] = start;
        int end = size;
        if (row + 1 < count) {
            next = strchr(text + start, 10);
            end = next - text;
        }
        int len = end - start;
        if (end < size && len > 0 && text[end - 1] == 13)
            len = len - 1;
        if (len > widest)
            widest = len;
        row = row + 1;
        start = end + 1;
    }
    *width = widest;
    *rows = count;
    return starts;
}

void do_undo() {
    if (!undo_text)
        return;
    np_release(file_buf, line_starts);
    file_buf = undo_text;
    line_starts = undo_starts;
    line_count = undo_count;
    longest_line = undo_longest;
    file_size = undo_size;
    cursor_line = undo_cl;
    cursor_col = undo_cc;
    undo_text = 0;
    undo_starts = 0;
    clear_sel();
    modified = 1;
}

int np_replace(int begin, int end, char *insert, int n) {
    int keep = file_size - (end - begin);
    if (begin == end && n == 0)
        return 0;
    if (n > 2147483646 - keep) {
        message_dialog("This edit exceeds available address space.");
        return 0;
    }
    int size = keep + n;
    char *text = (char *)kmalloc(size + 1);
    if (!text) {
        message_dialog("Out of memory. The document is still open.");
        return 0;
    }
    memcpy(text, file_buf, begin);
    if (n)
        memcpy(text + begin, insert, n);
    memcpy(text + begin + n, file_buf + end, file_size - end + 1);
    int count;
    int width;
    int *starts = np_index(text, size, &count, &width);
    if (!starts) {
        kfree(text);
        message_dialog("Out of memory. The document is still open.");
        return 0;
    }
    free_undo();
    undo_text = file_buf;
    undo_size = file_size;
    undo_starts = line_starts;
    undo_count = line_count;
    undo_longest = longest_line;
    undo_cl = cursor_line;
    undo_cc = cursor_col;
    file_buf = text;
    file_size = size;
    line_starts = starts;
    line_count = count;
    longest_line = width;
    int pos = begin + n;
    int lo = 0;
    int hi = count;
    while (lo + 1 < hi) {
        int mid = lo + (hi - lo) / 2;
        if (starts[mid] <= pos)
            lo = mid;
        else
            hi = mid;
    }
    cursor_line = lo;
    cursor_col = np_clamp(pos - starts[lo], 0, np_line_len(lo));
    modified = 1;
    clear_sel();
    return 1;
}

void np_selection(int *begin, int *end) {
    int sl;
    int sc;
    int el;
    int ec;
    normalize_sel(&sl, &sc, &el, &ec);
    *begin = line_starts[sl] + sc;
    *end = line_starts[el] + ec;
}

int np_insert(char *data, int length) {
    int begin = line_starts[cursor_line] + cursor_col;
    int end = begin;
    if (sel_active)
        np_selection(&begin, &end);
    return np_replace(begin, end, data, length);
}

void delete_char_at_cursor() {
    int pos = line_starts[cursor_line] + cursor_col;
    if (cursor_col < np_line_len(cursor_line))
        np_replace(pos, pos + 1, "", 0);
    else if (cursor_line + 1 < line_count)
        np_replace(pos, line_starts[cursor_line + 1], "", 0);
}

void do_backspace() {
    int pos = line_starts[cursor_line] + cursor_col;
    if (cursor_col > 0)
        np_replace(pos - 1, pos, "", 0);
    else if (cursor_line > 0)
        np_replace(line_starts[cursor_line - 1] + np_line_len(cursor_line - 1), pos, "", 0);
}

void insert_newline() {
    int row = cursor_line;
    if (sel_active)
        row = sel_sl < sel_el ? sel_sl : sel_el;
    if (row + 1 == line_count && row > 0)
        row = row - 1;
    if (row + 1 < line_count && line_starts[row + 1] - line_starts[row] - np_line_len(row) == 2)
        np_insert("\r\n", 2);
    else
        np_insert("\n", 1);
}

void select_all() {
    sel_active = 1;
    sel_sl = 0;
    sel_sc = 0;
    sel_el = line_count - 1;
    sel_ec = np_line_len(line_count - 1);
}

void normalize_sel(int *sl, int *sc, int *el, int *ec) {
    *sl = sel_sl;
    *sc = sel_sc;
    *el = sel_el;
    *ec = sel_ec;
    if (*sl > *el || (*sl == *el && *sc > *ec)) {
        int t;
        t = *sl;
        *sl = *el;
        *el = t;
        t = *sc;
        *sc = *ec;
        *ec = t;
    }
}

int copy_selection() {
    if (!sel_active)
        return 0;
    int begin;
    int end;
    np_selection(&begin, &end);
    if (end == begin)
        return 0;
    if (end - begin > 8191) {
        message_dialog("The clipboard holds up to 8191 bytes.");
        return 0;
    }
    clipboard_set(file_buf + begin, end - begin);
    return 1;
}

void delete_selection() {
    if (sel_active)
        np_insert("", 0);
}

void paste_clipboard() {
    char *data = (char *)clipboard_get();
    int n = clipboard_len();
    if (data && n > 0) {
        if (strlen(data) != n) {
            message_dialog("The clipboard contains binary data.");
            return;
        }
        np_insert(data, n);
    }
}

int ends_with_ctxt(char *path) {
    int n = np_strlen(path);
    if (n < 5)
        return 0;
    return path[n - 5] == 46 && np_tolower(path[n - 4]) == 99 && np_tolower(path[n - 3]) == 116 &&
           np_tolower(path[n - 2]) == 120 && np_tolower(path[n - 1]) == 116;
}

void do_new() {
    np_release(file_buf, line_starts);
    free_undo();
    init_buffer();
    filename[0] = 0;
    modified = 0;
    is_ctxt = 0;
    render_mode = 0;
    console_focus = 0;
    ctxt_sy = 0;
    ctxt_sx = 0;
    ctxt_status[0] = 0;
    ctxt_status_detail[0] = 0;
    ctxt_status_until = 0;
    np_console_clear_input();
}

void parse_ctxt_if_needed() {
    if (!is_ctxt)
        return;
    ctxt_parse(file_buf, file_size);
}

int load_file(char *path) {
    int st[2];
    st[1] = 0;
    if (vfs_stat(path, st) < 0 || st[1] != 0 || st[0] < 0 || st[0] > 2147483646) {
        message_dialog("Could not open this file.");
        return 0;
    }
    int size = st[0];
    char *text = (char *)kmalloc(size + 1);
    if (!text) {
        message_dialog("Out of memory opening this file.");
        return 0;
    }
    if (vfs_read_all(path, text, size) != size) {
        kfree(text);
        message_dialog("Could not read the complete file.");
        return 0;
    }
    text[size] = 0;
    if (strlen(text) != size) {
        kfree(text);
        message_dialog("This file contains binary data.");
        return 0;
    }
    int count;
    int width;
    int *starts = np_index(text, size, &count, &width);
    if (!starts) {
        kfree(text);
        message_dialog("Out of memory opening this file.");
        return 0;
    }
    np_release(file_buf, line_starts);
    free_undo();
    file_buf = text;
    file_size = size;
    line_starts = starts;
    line_count = count;
    longest_line = width;
    cursor_line = 0;
    cursor_col = 0;
    scroll_y = 0;
    scroll_x = 0;
    modified = 0;
    clear_sel();
    np_strcpy(filename, path, 256);
    is_ctxt = ends_with_ctxt(path);
    render_mode = is_ctxt;
    console_focus = 0;
    ctxt_sy = 0;
    ctxt_sx = 0;
    ctxt_status[0] = 0;
    ctxt_status_detail[0] = 0;
    ctxt_status_until = 0;
    np_console_clear_input();
    parse_ctxt_if_needed();
    serial_printf("[notepad.cc] opened %d bytes\n", file_size);
    return 1;
}

/* HomeFS rename publishes the new file only after the full write succeeds. */
int np_write_home(char *path) {
    char temp[96];
    char number[16];
    int st[2];
    int attempt = 0;
    while (attempt < 100) {
        np_strcpy(temp, "/home/.notepad-", 96);
        np_int_to_str(win, number, 16);
        np_strcat(temp, number, 96);
        np_strcat(temp, "-", 96);
        np_int_to_str(attempt, number, 16);
        np_strcat(temp, number, 96);
        if (np_strcmp(temp, path) != 0 && vfs_stat(temp, st) == -2) {
            if (vfs_write_all(temp, file_buf, file_size) == file_size && vfs_rename(temp, path) == 0)
                return 1;
            vfs_unlink(temp);
            return 0;
        }
        attempt = attempt + 1;
    }
    return 0;
}

void save_file(char *path) {
    int ok;
    if (strncmp(path, "/home/", 6) == 0)
        ok = np_write_home(path);
    else
        ok = vfs_write_all(path, file_buf, file_size) == file_size;
    if (!ok) {
        message_dialog("Save failed. The document is still open.");
        return;
    }
    np_strcpy(filename, path, 256);
    modified = 0;
    parse_ctxt_if_needed();
    serial_printf("[notepad.cc] saved %d bytes\n", file_size);
}

void do_open() {
    char start[256];
    char out[256];
    current_dialog_dir(start, 256);
    out[0] = 0;
    int ok = file_dialog_open(start, out, "");
    if (ok && out[0]) {
        load_file(out);
    }
}

void do_save() {
    if (filename[0] == 0) {
        char start[256];
        char suggest[256];
        char out[256];
        current_dialog_dir(start, 256);
        current_dialog_name(suggest, 256);
        out[0] = 0;
        int ok = file_dialog_save(start, suggest, out, "");
        if (!ok || !out[0])
            return;
        save_file(out);
        return;
    }
    save_file(filename);
}

void do_save_as() {
    char start[256];
    char suggest[256];
    char out[256];
    current_dialog_dir(start, 256);
    current_dialog_name(suggest, 256);
    out[0] = 0;
    int ok = file_dialog_save(start, suggest, out, "");
    if (!ok || !out[0])
        return;
    save_file(out);
}

void draw_menu(int cx, int cy, int cw) {
    int my = cy;
    int bar_bg = COL_MENUBAR;
    int menu_text = COL_MENU_TEXT;
    int menu_hov = COL_MENU_HOV;
    int menu_border = COL_THUMB;
    if (render_mode && is_ctxt) {
        bar_bg = ctxt_col_box_bg;
        menu_text = ctxt_col_box_text;
        menu_hov = ctxt_theme_light ? 0x00E7E0D2 : 0x00404A63;
        menu_border = ctxt_col_rule;
    }
    gfx2d_rect_fill(cx, my, cw, 12, bar_bg);
    if (active_menu == 0)
        gfx2d_rect_fill(cx, my, 36, 12, menu_hov);
    gfx2d_text(cx + 4, my + 2, "File", menu_text, 1);
    if (active_menu == 1)
        gfx2d_rect_fill(cx + 40, my, 36, 12, menu_hov);
    gfx2d_text(cx + 44, my + 2, "Edit", menu_text, 1);

    if (active_menu == 0) {
        int dx = cx;
        int dy = my + 12;
        gfx2d_rect_fill(dx, dy, 104, 72, bar_bg);
        gfx2d_rect(dx, dy, 104, 72, menu_border);
        gfx2d_text(dx + 4, dy + 2, "New", menu_text, 1);
        gfx2d_text(dx + 4, dy + 14, "Open", menu_text, 1);
        gfx2d_text(dx + 4, dy + 26, "Save", menu_text, 1);
        gfx2d_text(dx + 4, dy + 38, "Save As", menu_text, 1);
        if (console_open)
            gfx2d_text(dx + 4, dy + 50, "Hide Console", menu_text, 1);
        else
            gfx2d_text(dx + 4, dy + 50, "Show Console", menu_text, 1);
        gfx2d_text(dx + 4, dy + 62, "Exit", menu_text, 1);
    }

    if (active_menu == 1) {
        int dx = cx + 40;
        int dy = my + 12;
        gfx2d_rect_fill(dx, dy, 110, 72, bar_bg);
        gfx2d_rect(dx, dy, 110, 72, menu_border);
        gfx2d_text(dx + 4, dy + 2, "Undo", menu_text, 1);
        gfx2d_text(dx + 4, dy + 14, "Cut", menu_text, 1);
        gfx2d_text(dx + 4, dy + 26, "Copy", menu_text, 1);
        gfx2d_text(dx + 4, dy + 38, "Paste", menu_text, 1);
        gfx2d_text(dx + 4, dy + 50, "Sel All", menu_text, 1);
        gfx2d_text(dx + 4, dy + 62, "Render F2", menu_text, 1);
    }
}

void draw_status(int cx, int cy, int cw, int ch_h) {
    int y = cy + ch_h - 10;
    int status_bg = COL_STATUSBAR;
    int status_text = COL_STATUS_TEXT;
    if (render_mode && is_ctxt) {
        status_bg = ctxt_col_box_bg;
        status_text = ctxt_col_box_text;
    }
    gfx2d_rect_fill(cx, y, cw, 10, status_bg);
    if (render_mode && is_ctxt && ctxt_status[0] && uptime_ms() <= ctxt_status_until) {
        gfx2d_text(cx + 4, y + 1, ctxt_status, status_text, 1);
        return;
    }
    char buf[64];
    int i = 0;
    int v;
    buf[i] = 'L';
    i = i + 1;
    buf[i] = 'n';
    i = i + 1;
    buf[i] = ' ';
    i = i + 1;
    v = cursor_line + 1;
    if (v >= 1000) {
        buf[i] = 48 + (v / 1000);
        i = i + 1;
        v = v % 1000;
    }
    if (v >= 100) {
        buf[i] = 48 + (v / 100);
        i = i + 1;
        v = v % 100;
    }
    if (v >= 10) {
        buf[i] = 48 + (v / 10);
        i = i + 1;
        v = v % 10;
    }
    buf[i] = 48 + v;
    i = i + 1;
    buf[i] = ' ';
    i = i + 1;
    buf[i] = 'C';
    i = i + 1;
    buf[i] = 'o';
    i = i + 1;
    buf[i] = 'l';
    i = i + 1;
    buf[i] = ' ';
    i = i + 1;
    v = cursor_col + 1;
    if (v >= 1000) {
        buf[i] = 48 + (v / 1000);
        i = i + 1;
        v = v % 1000;
    }
    if (v >= 100) {
        buf[i] = 48 + (v / 100);
        i = i + 1;
        v = v % 100;
    }
    if (v >= 10) {
        buf[i] = 48 + (v / 10);
        i = i + 1;
        v = v % 10;
    }
    buf[i] = 48 + v;
    i = i + 1;
    buf[i] = 0;
    gfx2d_text(cx + 4, y + 1, buf, status_text, 1);
    if (modified) {
        int rx = cx + cw - 18;
        if (rx < cx + 4)
            rx = cx + 4;
        gfx2d_text(rx, y + 1, "*", status_text, 1);
    }
}

int sel_line_hit(int li) {
    if (!sel_active)
        return 0;
    int sl;
    int sc2;
    int el;
    int ec;
    normalize_sel(&sl, &sc2, &el, &ec);
    return li >= sl && li <= el;
}

int sel_span_for_line(int li, int len, int *out_sc, int *out_ec) {
    int sl;
    int sc2;
    int el;
    int ec;
    if (!sel_active)
        return 0;
    normalize_sel(&sl, &sc2, &el, &ec);
    if (li < sl || li > el)
        return 0;

    int start = 0;
    int end = len;
    if (sl == el) {
        start = sc2;
        end = ec;
    } else if (li == sl) {
        start = sc2;
        end = len;
    } else if (li == el) {
        start = 0;
        end = ec;
    }

    if (start < 0)
        start = 0;
    if (end < 0)
        end = 0;
    if (start > len)
        start = len;
    if (end > len)
        end = len;
    if (end <= start)
        return 0;

    *out_sc = start;
    *out_ec = end;
    return 1;
}

void draw_text_area(int cx, int cy, int cw, int ch_h) {
    int area_y = cy + 12;
    int area_h = ch_h - 12 - 10 - 12 - np_console_h();
    int area_w = cw - 12;
    int rows = get_rows(ch_h);
    int cols = get_cols(area_w);
    int cell = 8 * font_scale;

    int area_bg = (render_mode && is_ctxt) ? ctxt_col_bg : COL_BG;
    gfx2d_rect_fill(cx, area_y, area_w, area_h, area_bg);

    if (render_mode && is_ctxt) {
        int ctxt_top_pad = 8;
        int render_y = area_y + ctxt_top_pad;
        int render_h = area_h - ctxt_top_pad;
        if (render_h < 1)
            render_h = 1;
        ctxt_render(cx, render_y, area_w, render_h, ctxt_sy, ctxt_sx);
        if (ctxt_status[0] && uptime_ms() <= ctxt_status_until) {
            int toast_w = gfx2d_text_width(ctxt_status, 1) + 12;
            int toast_h = ctxt_status_detail[0] ? 22 : 12;
            int detail_w = 0;
            if (ctxt_status_detail[0])
                detail_w = gfx2d_text_width(ctxt_status_detail, 1) + 12;
            if (detail_w > toast_w)
                toast_w = detail_w;
            if (toast_w > area_w - 8)
                toast_w = area_w - 8;
            gfx2d_panel(cx + 4, area_y + 2, toast_w, toast_h, ctxt_col_box_bg);
            gfx2d_rect(cx + 4, area_y + 2, toast_w, toast_h, ctxt_col_rule);
            gfx2d_text(cx + 8, area_y + 4, ctxt_status, ctxt_col_box_text, 1);
            if (ctxt_status_detail[0]) {
                gfx2d_text(cx + 8, area_y + 13, ctxt_status_detail, ctxt_col_body, 1);
            }
        }
        return;
    }

    int r = 0;
    while (r < rows) {
        int li = scroll_y + r;
        if (li >= line_count)
            break;
        char *lp = file_buf + line_starts[li];
        int len = np_line_len(li);
        int py = area_y + r * cell;

        {
            int sel_sc2;
            int sel_ec2;
            if (sel_span_for_line(li, len, &sel_sc2, &sel_ec2)) {
                int vis_sc = sel_sc2;
                int vis_ec = sel_ec2;
                if (vis_sc < scroll_x)
                    vis_sc = scroll_x;
                if (vis_ec > scroll_x + cols)
                    vis_ec = scroll_x + cols;
                if (vis_ec > vis_sc) {
                    int sx = cx + (vis_sc - scroll_x) * cell;
                    int sw = (vis_ec - vis_sc) * cell;
                    if (sx < cx) {
                        sw = sw - (cx - sx);
                        sx = cx;
                    }
                    if (sx + sw > cx + area_w)
                        sw = (cx + area_w) - sx;
                    if (sw > 0)
                        gfx2d_rect_fill(sx, py, sw, cell, COL_SEL_BG);
                }
            }
        }

        int c = scroll_x;
        int px = cx;
        while (c < len && c < scroll_x + cols) {
            char ch2 = lp[c];
            if (ch2 >= 32)
                gfx2d_char_scaled(px, py, ch2, COL_TEXT, font_scale);
            px = px + cell;
            c = c + 1;
        }

        r = r + 1;
    }

    if (cursor_on && cursor_line >= scroll_y && cursor_line < scroll_y + rows) {
        int pr = cursor_line - scroll_y;
        int pc = cursor_col - scroll_x;
        if (pc >= 0 && pc < cols) {
            int px = cx + pc * cell;
            int py = area_y + pr * cell;
            if (px + 2 <= cx + area_w) {
                gfx2d_rect_fill(px, py, 2, cell, COL_CURSOR);
            }
        }
    }
}

void draw_console(int cx, int cy, int cw, int ch_h) {
    int console_h = np_console_h();
    int y;
    int h;
    int inner_x = cx + 4;
    int inner_y;
    int inner_w = cw - 8;
    int inner_h;
    int cell = 8;
    int cols;
    int rows;
    int shell_rows;
    int first_row;
    int cursor_row;
    int r = 0;
    int panel_bg = render_mode && is_ctxt ? ctxt_col_box_bg : 0x00181C24;
    int border = render_mode && is_ctxt ? ctxt_col_rule : 0x00404A63;
    int title = render_mode && is_ctxt ? ctxt_col_box_text : 0x00D4D4D4;

    if (console_h <= 0)
        return;

    np_console_rect(cy, ch_h, &y, &h);
    gfx2d_rect_fill(cx, y, cw, h, panel_bg);
    gfx2d_rect(cx, y, cw, h, border);
    gfx2d_text(cx + 4, y + 2, console_focus ? "Console Input" : "Console Output", title, 1);

    inner_y = y + 12;
    inner_h = h - 16;
    if (inner_h < 8)
        inner_h = 8;
    gfx2d_rect_fill(inner_x, inner_y, inner_w, inner_h, 0x001E1E1E);

    cols = inner_w / cell;
    rows = inner_h / cell;
    if (cols > shell_buf_cols())
        cols = shell_buf_cols();
    if (rows > shell_buf_rows())
        rows = shell_buf_rows();
    if (cols < 1)
        cols = 1;
    if (rows < 1)
        rows = 1;
    shell_rows = rows - 1;
    if (shell_rows < 1)
        shell_rows = 1;

    np_console_clamp_scroll(cw);
    cursor_row = shell_cursor_y();
    first_row = np_console_first_row(cw);

    while (r < shell_rows) {
        int buf_row = first_row + r;
        int c = 0;
        int py = inner_y + r * cell;
        if (buf_row >= 0 && buf_row < shell_buf_rows()) {
            while (c < cols) {
                int glyph = shell_buf_char(buf_row, c);
                int col = shell_buf_color(buf_row, c);
                int fg = col & 15;
                int bg = (col >> 4) & 15;
                int px = inner_x + c * cell;
                if (bg != 0)
                    gfx2d_rect_fill(px, py, cell, cell, ansi_color(bg));
                if (glyph != 0 && glyph != 32) {
                    int dfg = fg;
                    if (dfg == 0)
                        dfg = 7;
                    gfx2d_char_scaled(px, py, glyph, ansi_color(dfg), 1);
                }
                c = c + 1;
            }
        }
        r = r + 1;
    }

    {
        int input_y = inner_y + shell_rows * cell;
        int i = 0;
        if (input_y + cell <= inner_y + inner_h) {
            gfx2d_rect_fill(inner_x, input_y, inner_w, cell, 0x00242A3B);
            gfx2d_char_scaled(inner_x, input_y, '>', ansi_color(7), 1);
            gfx2d_char_scaled(inner_x + cell, input_y, ' ', ansi_color(7), 1);
            while (console_input[i] && i < cols - 2) {
                gfx2d_char_scaled(inner_x + (i + 2) * cell, input_y, console_input[i],
                                  ansi_color(7), 1);
                i = i + 1;
            }
            if (console_focus && cursor_on) {
                int px = inner_x + (console_input_len + 2) * cell;
                gfx2d_rect_fill(px, input_y, 2, cell, ansi_color(7));
            }
        }
    }
}

void draw_scrollbars(int cx, int cy, int cw, int ch_h) {
    int area_h = ch_h - 12 - 10 - np_console_h();
    int vx = cx + cw - 12;
    int vy = cy + 12;
    int vh = area_h - 12;
    int rel_vx;
    int rel_vy;
    int rel_vh;
    int thumb_y;
    int thumb_h;
    int max_top;
    int rel_hx;
    int rel_hy;
    int rel_hw;
    int thumb_x;
    int thumb_w;
    int max_left;
    int scroll_bg = COL_SCROLLBAR;
    int thumb_col = COL_THUMB;

    if (render_mode && is_ctxt) {
        scroll_bg = ctxt_col_box_bg;
        thumb_col = ctxt_col_rule;
    }

    scrollbar_metrics(ch_h, cw, &rel_vx, &rel_vy, &rel_vh, &thumb_y, &thumb_h, &max_top);

    vx = cx + rel_vx;
    vy = cy + rel_vy;
    vh = rel_vh;

    gfx2d_rect_fill(vx, vy, 12, vh, scroll_bg);
    gfx2d_rect_fill(vx + 2, cy + thumb_y, 8, thumb_h, thumb_col);

    int hy = cy + ch_h - 10 - 12 - np_console_h();
    hscrollbar_metrics(ch_h, cw, &rel_hx, &rel_hy, &rel_hw, &thumb_x, &thumb_w, &max_left);
    gfx2d_rect_fill(cx + rel_hx, cy + rel_hy, rel_hw, 12, scroll_bg);
    gfx2d_rect_fill(cx + thumb_x, cy + rel_hy + 2, thumb_w, 8, thumb_col);

    /* Bottom-right corner where vertical and horizontal bars meet */
    gfx2d_rect_fill(cx + cw - 12, cy + rel_hy, 12, 12, scroll_bg);
}

void handle_key(int sc, int ch) {
    int ctrl = keyboard_ctrl_held();
    int lo = np_tolower(ch);

    cursor_on = 1;
    blink_ms = uptime_ms();

    if (sc == 1) {
        np_gs_reset_phrase();
        active_menu = -1;
        clear_sel();
        return;
    }

    if (sc == 65) {
        np_gs_insert_word();
        return;
    }

    np_gs_reset_phrase();

    if (console_open && console_focus) {
        if (sc == 1) {
            console_focus = 0;
            return;
        }
        if (sc == 73) {
            console_scroll = console_scroll + 5;
            return;
        }
        if (sc == 81) {
            console_scroll = console_scroll - 5;
            if (console_scroll < 0)
                console_scroll = 0;
            return;
        }
        if (sc == 28) {
            np_console_submit();
            return;
        }
        if (sc == 14) {
            if (console_input_len > 0) {
                console_input_len = console_input_len - 1;
                console_input[console_input_len] = 0;
            }
            return;
        }
        if (ch >= 32 && ch < 127 && console_input_len < 127) {
            console_input[console_input_len] = ch;
            console_input_len = console_input_len + 1;
            console_input[console_input_len] = 0;
            return;
        }
        return;
    }

    if (ctrl) {
        int k_n = (lo == 'n' || sc == 49);
        int k_o = (lo == 'o' || sc == 24);
        int k_s = (lo == 's' || sc == 31);
        int k_q = (lo == 'q' || sc == 16);
        int k_z = (lo == 'z' || sc == 44);
        int k_x = (lo == 'x' || sc == 45);
        int k_c = (lo == 'c' || sc == 46);
        int k_v = (lo == 'v' || sc == 47);
        int k_a = (lo == 'a' || sc == 30);
        int k_r = (lo == 'r' || sc == 19);

        if (k_r && is_ctxt) {
            render_mode = 1 - render_mode;
            if (render_mode)
                parse_ctxt_if_needed();
            return;
        }
        if (k_n) {
            do_new();
            return;
        }
        if (k_o) {
            do_open();
            return;
        }
        if (k_s) {
            do_save();
            return;
        }
        if (k_q) {
            should_close = 1;
            return;
        }
        if (k_z) {
            do_undo();
            return;
        }
        if (k_x) {
            if (copy_selection())
                delete_selection();
            return;
        }
        if (k_c) {
            copy_selection();
            return;
        }
        if (k_v) {
            paste_clipboard();
            return;
        }
        if (k_a) {
            select_all();
            return;
        }
        if (ch == 43 || ch == 61) {
            if (font_scale < 3)
                font_scale = font_scale + 1;
            return;
        }
        if (ch == 45) {
            if (font_scale > 1)
                font_scale = font_scale - 1;
            return;
        }
        return;
    }

    if (render_mode && is_ctxt) {
        if (sc == 60) {
            render_mode = 0;
            return;
        }
        if (sc == 73 || sc == 72) {
            ctxt_sy = ctxt_sy - 20;
            if (ctxt_sy < 0)
                ctxt_sy = 0;
            return;
        }
        if (sc == 81 || sc == 80) {
            ctxt_sy = ctxt_sy + 20;
            return;
        }
        return;
    }

    if (sc == 60 && is_ctxt) {
        render_mode = 1 - render_mode;
        if (render_mode)
            parse_ctxt_if_needed();
        return;
    }

    if (sc == 72) {
        if (cursor_line > 0)
            cursor_line = cursor_line - 1;
        if (cursor_col > np_line_len(cursor_line))
            cursor_col = np_line_len(cursor_line);
        clear_sel();
        return;
    }
    if (sc == 80) {
        if (cursor_line < line_count - 1)
            cursor_line = cursor_line + 1;
        if (cursor_col > np_line_len(cursor_line))
            cursor_col = np_line_len(cursor_line);
        clear_sel();
        return;
    }
    if (sc == 75) {
        if (cursor_col > 0)
            cursor_col = cursor_col - 1;
        else if (cursor_line > 0) {
            cursor_line = cursor_line - 1;
            cursor_col = np_line_len(cursor_line);
        }
        clear_sel();
        return;
    }
    if (sc == 77) {
        if (cursor_col < np_line_len(cursor_line))
            cursor_col = cursor_col + 1;
        else if (cursor_line < line_count - 1) {
            cursor_line = cursor_line + 1;
            cursor_col = 0;
        }
        clear_sel();
        return;
    }
    if (sc == 71) {
        cursor_col = 0;
        clear_sel();
        return;
    }
    if (sc == 79) {
        cursor_col = np_line_len(cursor_line);
        clear_sel();
        return;
    }
    if (sc == 73) {
        cursor_line = cursor_line - 20;
        if (cursor_line < 0)
            cursor_line = 0;
        cursor_col = np_clamp(cursor_col, 0, np_line_len(cursor_line));
        clear_sel();
        return;
    }
    if (sc == 81) {
        cursor_line = cursor_line + 20;
        if (cursor_line >= line_count)
            cursor_line = line_count - 1;
        cursor_col = np_clamp(cursor_col, 0, np_line_len(cursor_line));
        clear_sel();
        return;
    }

    if (sc == 14) {
        if (sel_active)
            delete_selection();
        else
            do_backspace();
        return;
    }
    if (sc == 83) {
        if (sel_active)
            delete_selection();
        else
            delete_char_at_cursor();
        return;
    }
    if (sc == 28) {
        insert_newline();
        return;
    }
    if (sc == 15) {
        np_insert("    ", 4);
        return;
    }

    if (ch >= 32 && ch < 127) {
        char typed[1];
        typed[0] = ch;
        np_insert(typed, 1);
    }
}

void handle_mouse(int mx, int my, int buttons, int cx, int cy, int cw, int ch_h) {
    int left_clicked = 0;
    int left_held = 0;
    int left_released = 0;

    if (buttons & 1) {
        left_clicked = mouse_lmb_latch ? 0 : 1;
        mouse_lmb_latch = 1;
        left_held = 1;
    } else {
        left_released = mouse_lmb_latch;
        mouse_lmb_latch = 0;
        left_held = 0;
    }

    if (left_clicked || left_held) {
        cursor_on = 1;
        blink_ms = uptime_ms();
    }
    int menu_y = cy;

    if (left_released) {
        sb_dragging = 0;
        hb_dragging = 0;
    }

    {
        int rel_vx;
        int rel_vy;
        int rel_vh;
        int thumb_y;
        int thumb_h;
        int max_top;
        int vx;
        int vy;
        int vh;

        scrollbar_metrics(ch_h, cw, &rel_vx, &rel_vy, &rel_vh, &thumb_y, &thumb_h, &max_top);
        vx = cx + rel_vx;
        vy = cy + rel_vy;
        vh = rel_vh;
        thumb_y = cy + thumb_y;

        if (left_clicked && mx >= vx && mx < vx + 12 && my >= vy && my < vy + vh) {
            console_focus = 0;
            if (my >= thumb_y && my < thumb_y + thumb_h) {
                sb_dragging = 1;
                sb_drag_off = my - thumb_y;
            } else {
                int range = vh - thumb_h;
                int track = my - vy - (thumb_h / 2);
                int top = 0;
                if (track < 0)
                    track = 0;
                if (range > 0 && track > range)
                    track = range;
                if (range > 0 && max_top > 0)
                    top = (track * max_top) / range;
                set_scroll_top(top, ch_h, cw);
            }
            prev_buttons = buttons;
            return;
        }

        if (left_held && sb_dragging) {
            int range = vh - thumb_h;
            int track = my - vy - sb_drag_off;
            int top = 0;
            if (track < 0)
                track = 0;
            if (range > 0 && track > range)
                track = range;
            if (range > 0 && max_top > 0)
                top = (track * max_top) / range;
            set_scroll_top(top, ch_h, cw);
            prev_buttons = buttons;
            return;
        }

        {
            int rel_hx;
            int rel_hy;
            int rel_hw;
            int thumb_x;
            int thumb_w;
            int max_left;
            int hx;
            int hy;
            int hw;

            hscrollbar_metrics(ch_h, cw, &rel_hx, &rel_hy, &rel_hw, &thumb_x, &thumb_w, &max_left);
            hx = cx + rel_hx;
            hy = cy + rel_hy;
            hw = rel_hw;
            thumb_x = cx + thumb_x;

            if (left_clicked && mx >= hx && mx < hx + hw && my >= hy && my < hy + 12) {
                console_focus = 0;
                if (mx >= thumb_x && mx < thumb_x + thumb_w) {
                    hb_dragging = 1;
                    hb_drag_off = mx - thumb_x;
                } else {
                    int range = hw - thumb_w;
                    int track = mx - hx - (thumb_w / 2);
                    int left = 0;
                    if (track < 0)
                        track = 0;
                    if (range > 0 && track > range)
                        track = range;
                    if (range > 0 && max_left > 0)
                        left = (track * max_left) / range;
                    set_scroll_left(left, ch_h, cw);
                }
                prev_buttons = buttons;
                return;
            }

            if (left_held && hb_dragging) {
                int range = hw - thumb_w;
                int track = mx - hx - hb_drag_off;
                int left = 0;
                if (track < 0)
                    track = 0;
                if (range > 0 && track > range)
                    track = range;
                if (range > 0 && max_left > 0)
                    left = (track * max_left) / range;
                set_scroll_left(left, ch_h, cw);
                prev_buttons = buttons;
                return;
            }
        }
    }

    if (left_clicked) {
        if (active_menu == 0) {
            int dy = menu_y + 12;
            if (mx >= cx && mx < cx + 104 && my >= dy && my < dy + 72) {
                if (my < dy + 12)
                    do_new();
                else if (my < dy + 24)
                    do_open();
                else if (my < dy + 36)
                    do_save();
                else if (my < dy + 48)
                    do_save_as();
                else if (my < dy + 60)
                    np_toggle_console();
                else
                    should_close = 1;
                active_menu = -1;
                prev_buttons = buttons;
                return;
            }
        } else if (active_menu == 1) {
            int dx = cx + 40;
            int dy = menu_y + 12;
            if (mx >= dx && mx < dx + 110 && my >= dy && my < dy + 72) {
                if (my < dy + 12)
                    do_undo();
                else if (my < dy + 24) {
                    if (copy_selection())
                        delete_selection();
                } else if (my < dy + 36)
                    copy_selection();
                else if (my < dy + 48) {
                    paste_clipboard();
                } else if (my < dy + 60)
                    select_all();
                else if (is_ctxt)
                    render_mode = 1 - render_mode;
                active_menu = -1;
                prev_buttons = buttons;
                return;
            }
        }

        if (my >= menu_y && my < menu_y + 12) {
            if (mx >= cx && mx < cx + 36) {
                if (active_menu == 0)
                    active_menu = -1;
                else
                    active_menu = 0;
            } else if (mx >= cx + 40 && mx < cx + 76) {
                if (active_menu == 1)
                    active_menu = -1;
                else
                    active_menu = 1;
            } else {
                active_menu = -1;
            }
            prev_buttons = buttons;
            return;
        }

        active_menu = -1;
    }

    if (render_mode && is_ctxt) {
        if (left_clicked) {
            int console_y;
            int console_h;
            np_console_rect(cy, ch_h, &console_y, &console_h);
            if (console_h > 0 && my >= console_y && my < console_y + console_h) {
                shell_set_output_mode(1);
                shell_gui_reset_input();
                console_focus = 1;
                prev_buttons = buttons;
                return;
            }
            console_focus = 0;
            int lidx = ctxt_link_at(mx, my, ctxt_sy, ctxt_sx);
            if (lidx >= 0) {
                char target[512];
                int action = ctxt_get_link_action(lidx);
                int ref = ctxt_get_link_ref(lidx);
                target[0] = 0;
                ctxt_get_link(lidx, target, 512);
                np_run_ctxt_action(action, ref, target);
            }
        }
        prev_buttons = buttons;
        return;
    }

    int area_y = cy + 12;
    {
        int console_y;
        int console_h;
        np_console_rect(cy, ch_h, &console_y, &console_h);
        if (left_clicked && console_h > 0 && my >= console_y && my < console_y + console_h) {
            shell_set_output_mode(1);
            shell_gui_reset_input();
            console_focus = 1;
            prev_buttons = buttons;
            return;
        }
    }
    if (left_clicked)
        console_focus = 0;
    int cell = 8 * font_scale;
    int rows = get_rows(ch_h);
    int cols = get_cols(cw - 12);
    int in_area = (my >= area_y && my < area_y + rows * cell && mx >= cx && mx < cx + cols * cell);

    int row = scroll_y;
    int col = scroll_x;
    if (my < area_y)
        row = scroll_y;
    else if (my >= area_y + rows * cell)
        row = scroll_y + rows - 1;
    else
        row = scroll_y + (my - area_y) / cell;

    if (mx < cx)
        col = scroll_x;
    else if (mx >= cx + cols * cell)
        col = scroll_x + cols - 1;
    else
        col = scroll_x + (mx - cx) / cell;

    if (row < 0)
        row = 0;
    if (row >= line_count)
        row = line_count - 1;
    if (col < 0)
        col = 0;
    if (col > np_line_len(row))
        col = np_line_len(row);

    if (left_clicked && in_area) {
        cursor_line = row;
        cursor_col = col;
        sel_active = 0;
        sel_sl = row;
        sel_sc = col;
        sel_el = row;
        sel_ec = col;
        drag_sel = 1;
    } else if (left_held && drag_sel) {
        cursor_line = row;
        cursor_col = col;
        if (row != sel_sl || col != sel_sc) {
            sel_active = 1;
            sel_el = row;
            sel_ec = col;
        } else {
            sel_active = 0;
            sel_el = sel_sl;
            sel_ec = sel_sc;
        }
    }

    if (left_released) {
        drag_sel = 0;
        if (sel_active && sel_sl == sel_el && sel_sc == sel_ec)
            clear_sel();
    }

    prev_buttons = buttons;
}

void main() {
    serial_printf("[notepad.cc] main start\n");
    init_colors();
    ctxt_reset();

    win = gui_win_create("Notepad", 100, 50, 540, 350);
    if (win == -1) {
        serial_printf("[notepad.cc] gui_win_create failed\n");
        message_dialog("Notepad: failed to create window");
        return;
    }
    serial_printf("[notepad.cc] window created: %d\n", win);

    init_buffer();
    font_scale = 1;
    NOTEPAD_CONSOLE_H = 96;
    active_menu = -1;
    cursor_on = 1;
    blink_ms = uptime_ms();
    render_mode = 0;
    is_ctxt = 0;
    ctxt_sy = 0;
    ctxt_sx = 0;
    ctxt_status[0] = 0;
    ctxt_status_detail[0] = 0;
    ctxt_status_until = 0;
    console_open = 0;
    console_focus = 0;
    console_scroll = 0;
    np_console_clear_input();
    drag_sel = 0;
    prev_buttons = 0;
    mouse_lmb_latch = 0;
    sb_dragging = 0;
    sb_drag_off = 0;
    hb_dragging = 0;
    hb_drag_off = 0;
    should_close = 0;

    {
        char open_path[256];
        char save_path[256];
        open_path[0] = 0;
        save_path[0] = 0;
        notepad_get_open_path(open_path, save_path);

        int loaded = 0;
        if (save_path[0] && np_readable_file(save_path)) {
            loaded = load_file(save_path);
        } else if (open_path[0]) {
            loaded = load_file(open_path);
        }

        if (loaded && save_path[0]) {
            np_strcpy(filename, save_path, 256);
            is_ctxt = ends_with_ctxt(filename);
            if (render_mode && is_ctxt)
                parse_ctxt_if_needed();
        }
    }

    /* Force first paint so menu/text/status appear immediately on launch.
     * Without this, dirty=0 on first iter and the window stays blank until
     * the user types or moves the mouse.*/
    int first_paint = 1;

    while (gui_win_is_open(win)) {
        if (should_close) {
            gui_win_close(win);
            win = -1;
            break;
        }

        if (!gui_win_can_draw(win)) {
            yield();
            continue;
        }

        int screen_cx = gui_win_content_x(win);
        int screen_cy = gui_win_content_y(win);
        int cx = 0;
        int cy = 0;
        int cw = gui_win_content_w(win);
        int ch_h = gui_win_content_h(win);

        int dirty = first_paint;
        if (!first_paint && render_mode && is_ctxt && ctxt_pump_remote_images()) {
            dirty = 1;
        }

        int rows = get_rows(ch_h);
        int cols = get_cols(cw - 12);

        int key = gui_win_poll_key(win);
        int key_handled = 0;
        while (key != -1) {
            int sc = (key >> 8) & 255;
            int ch = key & 255;
            handle_key(sc, ch);
            key_handled = 1;
            dirty = 1;
            key = gui_win_poll_key(win);
        }
        /* Only follow cursor when the user moved it (typed/arrowed). Without
         * this gate every paint frame ran ensure_cursor_visible(), which
         * snapped scroll_y back to wherever the cursor was - making both the
         * scroll wheel and scrollbar drag look broken.*/
        if (key_handled)
            ensure_cursor_visible(rows, cols);

        {
            int delta = mouse_scroll();
            if (delta != 0) {
                cursor_on = 1;
                blink_ms = uptime_ms();
                dirty = 1;
                int use_x = key_shift_held();
                int local_mx = mouse_x() - screen_cx;
                int local_my = mouse_y() - screen_cy;
                int console_y;
                int console_h;
                np_console_rect(cy, ch_h, &console_y, &console_h);
                if (console_h > 0 && local_mx >= cx && local_mx < cx + cw &&
                    local_my >= console_y && local_my < console_y + console_h) {
                    console_scroll = console_scroll - delta;
                    if (console_scroll < 0)
                        console_scroll = 0;
                    np_console_clamp_scroll(cw);
                } else if (render_mode && is_ctxt) {
                    if (use_x) {
                        ctxt_sx = ctxt_sx - delta * 16;
                        if (ctxt_sx < 0)
                            ctxt_sx = 0;
                    } else {
                        ctxt_sy = ctxt_sy - delta * 8;
                        if (ctxt_sy < 0)
                            ctxt_sy = 0;
                    }
                } else {
                    if (use_x) {
                        scroll_x = scroll_x - delta * 2;
                        if (scroll_x < 0)
                            scroll_x = 0;
                    } else {
                        scroll_y = scroll_y - delta;
                        if (scroll_y < 0)
                            scroll_y = 0;
                    }
                }
            }
        }

        clamp_scroll_state(ch_h, cw);

        {
            int old_buttons = prev_buttons;
            handle_mouse(mouse_x() - screen_cx, mouse_y() - screen_cy, mouse_buttons(), cx, cy, cw,
                         ch_h);
            if (mouse_buttons() != old_buttons || drag_sel || sb_dragging || hb_dragging ||
                active_menu >= 0) {
                dirty = 1;
            }
        }

        /* Blink cursor BEFORE drawing so the rendered state is consistent */
        if (uptime_ms() - blink_ms > 500) {
            cursor_on = 1 - cursor_on;
            blink_ms = uptime_ms();
            dirty = 1;
        }

        if (!dirty) {
            yield();
            continue;
        }

        if (gui_win_begin_paint(win) != 0) {
            yield();
            continue;
        }

        clamp_scroll_state(ch_h, cw);
        draw_text_area(cx, cy, cw, ch_h);
        draw_scrollbars(cx, cy, cw, ch_h);
        draw_console(cx, cy, cw, ch_h);
        draw_status(cx, cy, cw, ch_h);
        draw_menu(cx, cy, cw);

        gui_win_end_paint(win);
        gui_win_present(win);
        first_paint = 0;
        if (render_mode && is_ctxt && ctxt_pump_remote_images()) {
            first_paint = 1;
        }
        yield();
    }

    np_release(file_buf, line_starts);
    free_undo();
    if (win != -1)
        gui_win_close(win);
}
