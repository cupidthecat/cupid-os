// icon: "Notepad"
// icon_desc: "CupidC Text Editor"
// icon_x: 200
// icon_y: 250
// icon_type: app
// icon_color: 0xFFFFAA

/**
 * @file notepad.cc
 * @brief Edit text in a desktop window.
 *
 * Keyboard and mouse handlers update the document, menus and scrolling
 * state.
 */

#include "/lib/cupidc/include/textfile.h"
#include "/lib/cupidc/notepad/ctxt.cc"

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

char filename[512];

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

#include "/lib/cupidc/notepad/notepad_ctxt.h"
#include "/lib/cupidc/notepad/notepad_document.h"
#include "/lib/cupidc/notepad/notepad_view.h"

void do_open() {
    char start[512];
    char out[512];
    current_dialog_dir(start, 512);
    out[0] = 0;
    int ok = file_dialog_open(start, out, "");
    if (ok && out[0]) {
        load_file(out);
    }
}

void do_save() {
    if (filename[0] == 0) {
        char start[512];
        char suggest[512];
        char out[512];
        current_dialog_dir(start, 512);
        current_dialog_name(suggest, 512);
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
    char start[512];
    char suggest[512];
    char out[512];
    current_dialog_dir(start, 512);
    current_dialog_name(suggest, 512);
    out[0] = 0;
    int ok = file_dialog_save(start, suggest, out, "");
    if (!ok || !out[0])
        return;
    save_file(out);
}

void handle_key(int sc, int ch) {
    /* The key queue can outlive the modifier press. Ctrl+A..Z already
     * arrive as control bytes. Keep Tab, Enter and Backspace as editing keys. */
    int ctrl = ch >= 1 && ch <= 26 && sc != 15 && sc != 28 && sc != 14;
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
        char open_path[512];
        char save_path[512];
        open_path[0] = 0;
        save_path[0] = 0;
        notepad_get_open_path(open_path, save_path);

        int loaded = 0;
        if (save_path[0] && np_readable_file(save_path)) {
            loaded = load_file(save_path);
        } else if (open_path[0]) {
            loaded = load_file(open_path);
        }

        if (loaded && save_path[0] && strcmp(filename, save_path) != 0) {
            np_strcpy(filename, save_path, 512);
            is_ctxt = ends_with_ctxt(filename);
            if (render_mode && is_ctxt)
                parse_ctxt_if_needed();
        }
    }

    /* Force first paint so menu/text/status appear immediately on launch.
     * Without this, dirty=0 on first iter and the window stays blank until
     * the user types or moves the mouse.*/
    int first_paint = 1;
    int painted_w = 0;
    int painted_h = 0;
    int last_x = -1;
    int last_y = -1;

    while (gui_win_is_open(win)) {
        if (should_close) {
            gui_win_close(win);
            win = -1;
            break;
        }

        if (!gui_win_can_draw(win)) {
            first_paint = 1;
            yield();
            continue;
        }

        int screen_cx = gui_win_content_x(win);
        int screen_cy = gui_win_content_y(win);
        int cx = 0;
        int cy = 0;
        int cw = gui_win_content_w(win);
        int ch_h = gui_win_content_h(win);

        int dirty = first_paint || cw != painted_w || ch_h != painted_h;
        int line_only = !dirty && !render_mode && !sel_active && !console_open && active_menu < 0;
        int old_line = cursor_line;
        int old_scroll_x = scroll_x;
        int old_scroll_y = scroll_y;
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
            if (ch < 32 || ch >= 127)
                line_only = 0;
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
                line_only = 0;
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
                        ctxt_sx = ctxt_sx + delta * 16;
                        if (ctxt_sx < 0)
                            ctxt_sx = 0;
                    } else {
                        ctxt_sy = ctxt_sy + delta * 24;
                        if (ctxt_sy < 0)
                            ctxt_sy = 0;
                    }
                } else {
                    if (use_x) {
                        scroll_x = scroll_x + delta * 2;
                        if (scroll_x < 0)
                            scroll_x = 0;
                    } else {
                        scroll_y = scroll_y + delta * 3;
                        if (scroll_y < 0)
                            scroll_y = 0;
                    }
                }
            }
        }

        clamp_scroll_state(ch_h, cw);

        {
            int buttons = mouse_buttons();
            int mx = mouse_x() - screen_cx;
            int my = mouse_y() - screen_cy;
            if (buttons != prev_buttons ||
                ((buttons || active_menu >= 0) && (mx != last_x || my != last_y))) {
                handle_mouse(mx, my, buttons, cx, cy, cw, ch_h);
                line_only = 0;
                dirty = 1;
            }
            last_x = mx;
            last_y = my;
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
            first_paint = 1;
            yield();
            continue;
        }

        clamp_scroll_state(ch_h, cw);
        if (cursor_line != old_line || scroll_x != old_scroll_x || scroll_y != old_scroll_y)
            line_only = 0;
        draw_text_area(cx, cy, cw, ch_h, line_only);
        if (!line_only || key_handled) {
            draw_scrollbars(cx, cy, cw, ch_h);
            draw_status(cx, cy, cw, ch_h);
        }
        if (!line_only) {
            draw_console(cx, cy, cw, ch_h);
            draw_menu(cx, cy, cw);
        }
        painted_w = cw;
        painted_h = ch_h;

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
