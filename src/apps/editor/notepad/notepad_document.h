/**
 * @file notepad_document.h
 * @brief Manage the Notepad buffer, selection and undo history.
 *
 * Edits replace a byte range and rebuild the line index.
 */

void clear_sel() {
    sel_active = 0;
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
    int *starts;
    /* Ordinary typing cannot split a line. Keep the old index for undo
     * and adjust only offsets after the insertion point. */
    if (begin == end && n == 1 && insert[0] >= 32 &&
        begin == line_starts[cursor_line] + cursor_col) {
        count = line_count;
        width = np_line_len(cursor_line) + 1;
        if (width < longest_line)
            width = longest_line;
        starts = (int *)kmalloc(count * 4);
        if (starts) {
            memcpy(starts, line_starts, (cursor_line + 1) * 4);
            int row = cursor_line + 1;
            while (row < count) {
                starts[row] = line_starts[row] + 1;
                row++;
            }
        }
    } else {
        starts = np_index(text, size, &count, &width);
    }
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
    np_strcpy(filename, path, 512);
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

void save_file(char *path) {
    if (text_write_file(path, file_buf, file_size) != file_size) {
        message_dialog("Save failed. The document is still open.");
        return;
    }
    np_strcpy(filename, path, 512);
    modified = 0;
    parse_ctxt_if_needed();
    serial_printf("[notepad.cc] saved %d bytes\n", file_size);
}
