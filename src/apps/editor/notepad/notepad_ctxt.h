/**
 * @file notepad_ctxt.h
 * @brief Open CTXT links and run embedded CupidC in Notepad.
 *
 * The console shows results and remembers its scroll position.
 */

int np_try_open_candidate(char *candidate) {
    char alt[512];
    char alt2[512];
    char low[512];
    char low2[512];
    alt[0] = 0;
    alt2[0] = 0;
    low[0] = 0;
    low2[0] = 0;
    serial_printf("[notepad.cc] link try: %s\n", candidate);
    if (np_readable_file(candidate)) {
        serial_printf("[notepad.cc] link open: %s\n", candidate);
        return load_file(candidate);
    }
    np_ext_to_lower(candidate, alt2, 512);
    if (alt2[0] && np_strcmp(alt2, candidate) != 0) {
        serial_printf("[notepad.cc] link try ext lowercase: %s\n", alt2);
        if (np_readable_file(alt2)) {
            serial_printf("[notepad.cc] link open ext lowercase: %s\n", alt2);
            return load_file(alt2);
        }
    }
    np_to_lower_str(candidate, low, 512);
    if (low[0]) {
        serial_printf("[notepad.cc] link try lowercase: %s\n", low);
        if (np_readable_file(low)) {
            serial_printf("[notepad.cc] link open lowercase: %s\n", low);
            return load_file(low);
        }
    }
    if (np_swap_txt_to_ctxt(candidate, alt, 512)) {
        serial_printf("[notepad.cc] link try fallback: %s\n", alt);
        if (np_readable_file(alt)) {
            serial_printf("[notepad.cc] link open fallback: %s\n", alt);
            return load_file(alt);
        }
        np_to_lower_str(alt, low2, 512);
        if (low2[0]) {
            serial_printf("[notepad.cc] link try fallback: %s\n", low2);
            if (np_readable_file(low2)) {
                serial_printf("[notepad.cc] link open fallback: %s\n", low2);
                return load_file(low2);
            }
        }
        np_ext_to_lower(alt, alt2, 512);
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
    char path[512];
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
        resolve_link_path(target, path, 512);
        if (path[0] && np_try_open_candidate(path))
            return 1;

        np_path_join("/docs", target, path, 512);
        if (np_try_open_candidate(path))
            return 1;

        np_path_join("/", target, path, 512);
        if (np_try_open_candidate(path))
            return 1;

        np_path_join("/home", target, path, 512);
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
        while (i <= slash && i < 511) {
            path[i] = filename[i];
            i = i + 1;
        }
        path[i] = 0;
        np_strcpy(path + i, target, 512 - i);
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
