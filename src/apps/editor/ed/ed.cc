// help: Ed line editor
// help: Usage: ed [filename]
// help: A POSIX-like ed(1) line editor for CupidOS.
// help: Commands: a i c d p n l = q Q w r e f s m t j k u g v H h
// help: Enter '.' on a line by itself to end input mode.

/**
 * @file ed.cc
 * @brief Edit text with line commands.
 *
 * The editor tracks buffered lines and parses addresses and substitutions in
 * its command loop.
 */

#include "/lib/cupidc/include/textfile.h"

// Constants
enum {
    CMD_BUF = 512,
    FNAME_LEN = 256
};

// Global state
int *ed_lines;
int ed_capacity;
int ed_nlines;
int ed_cur;
int ed_dirty;
int ed_quit;
int ed_show_errs;
char ed_fname[256];
char ed_lerr[128];
char ed_lpat[256];
char ed_lrep[256];
int *ed_undo_lines;
int ed_undo_capacity;
int ed_undo_nlines;
int ed_undo_cur;
int ed_undo_valid;
int ed_marks[26];
int ed_undo_marks[26];
int ed_undo_dirty;
int ed_discard_warning;
int ed_global_active;

// Utility
int ed_isdigit(int c) {
    if (c >= '0' && c <= '9')
        return 1;
    return 0;
}

/* Each line has a pointer to its allocation's reference count and its
 * original ending immediately before the text. A loaded file shares one
 * allocation across its lines. Undo shares immutable lines with the buffer. */
struct EdLine {
    int *owner;
    int ending;
};

int ed_store_line(struct EdLine *header, int *owner, char *text, int len, int ending) {
    header->owner = owner;
    header->ending = ending;
    char *data = (char *)(header + 1);
    memcpy(data, text, len);
    data[len] = 0;
    return (int)data;
}

int ed_new_line(char *text, int ending) {
    int len = strlen(text);
    int overhead = sizeof(int) + sizeof(struct EdLine) + 1;
    if (len > 2147483647 - overhead)
        return 0;
    int *owner = (int *)kmalloc(len + overhead);
    if (!owner)
        return 0;
    *owner = 1;
    return ed_store_line((struct EdLine *)(owner + 1), owner, text, len, ending);
}

int ed_ending(int line) {
    struct EdLine *header = ((struct EdLine *)line) - 1;
    return header->ending;
}

void ed_ref(int line, int change) {
    struct EdLine *header = ((struct EdLine *)line) - 1;
    int *owner = header->owner;
    *owner = *owner + change;
    if (*owner == 0)
        kfree(owner);
}

void ed_release_lines(int *lines, int count) {
    int i = 0;
    while (i < count) {
        ed_ref(lines[i], -1);
        i = i + 1;
    }
    if (lines)
        kfree(lines);
}

// Error handling
void ed_error(char *msg) {
    strcpy(ed_lerr, msg);
    print("?\n");
    if (ed_show_errs) {
        print(msg);
        print("\n");
    }
}

int ed_parse_int_at(char *s, int *pos) {
    int val = 0;
    while (ed_isdigit(s[*pos])) {
        int digit = s[*pos] - '0';
        if (val > (2147483647 - digit) / 10) {
            ed_error("number too large");
            return -2;
        }
        val = val * 10 + digit;
        *pos = *pos + 1;
    }
    return val;
}

// Buffer manipulation
int ed_reserve(int need) {
    if (need <= ed_capacity)
        return 1;
    if (need > 536870911)
        return 0;
    int capacity = need;
    if (ed_capacity < 268435456 && ed_capacity * 2 > capacity)
        capacity = ed_capacity * 2;
    if (capacity < 16)
        capacity = 16;
    int *rows = (int *)kmalloc(capacity * 4);
    if (!rows)
        return 0;
    if (ed_lines) {
        memcpy(rows, ed_lines, ed_nlines * 4);
        kfree(ed_lines);
    }
    ed_lines = rows;
    ed_capacity = capacity;
    return 1;
}

int ed_insert_rows(int after, int *rows, int count) {
    if (!count)
        return 1;
    if (after < 0 || after > ed_nlines || count > 536870911 - ed_nlines ||
        !ed_reserve(ed_nlines + count)) {
        ed_error("cannot insert lines");
        return 0;
    }
    int i = ed_nlines;
    while (i > after) {
        i = i - 1;
        ed_lines[i + count] = ed_lines[i];
    }
    memcpy(ed_lines + after, rows, count * 4);
    ed_nlines = ed_nlines + count;
    i = 0;
    while (i < 26) {
        if (ed_marks[i] > after)
            ed_marks[i] = ed_marks[i] + count;
        i = i + 1;
    }
    return 1;
}

int ed_insert_line(int after, char *text) {
    int line = ed_new_line(text, 10);
    if (!line) {
        ed_error("out of memory");
        return 0;
    }
    if (!ed_insert_rows(after, &line, 1)) {
        ed_ref(line, -1);
        return 0;
    }
    return 1;
}

void ed_delete_rows(int first, int last) {
    int count = last - first + 1;
    int i = first - 1;
    while (i < last) {
        ed_ref(ed_lines[i], -1);
        i = i + 1;
    }
    i = last;
    while (i < ed_nlines) {
        ed_lines[i - count] = ed_lines[i];
        i = i + 1;
    }
    ed_nlines = ed_nlines - count;
    i = 0;
    while (i < 26) {
        if (ed_marks[i] >= first && ed_marks[i] <= last)
            ed_marks[i] = 0;
        else if (ed_marks[i] > last)
            ed_marks[i] = ed_marks[i] - count;
        i = i + 1;
    }
}

int ed_replace_line(int pos, char *text) {
    if (pos < 1 || pos > ed_nlines)
        return 0;
    int idx = pos - 1;
    int dup = ed_new_line(text, ed_ending(ed_lines[idx]));
    if (dup == 0) {
        ed_error("out of memory");
        return 0;
    }
    ed_ref(ed_lines[idx], -1);
    ed_lines[idx] = dup;
    return 1;
}

// Undo
int ed_save_undo() {
    if (ed_global_active == 2)
        return 1;
    int *rows = 0;
    if (ed_nlines) {
        rows = (int *)kmalloc(ed_nlines * 4);
        if (!rows) {
            ed_error("out of memory saving undo");
            return 0;
        }
        memcpy(rows, ed_lines, ed_nlines * 4);
        int i = 0;
        while (i < ed_nlines) {
            ed_ref(rows[i], 1);
            i = i + 1;
        }
    }
    ed_release_lines(ed_undo_lines, ed_undo_nlines);
    ed_undo_lines = rows;
    ed_undo_capacity = ed_nlines;
    ed_undo_nlines = ed_nlines;
    ed_undo_cur = ed_cur;
    ed_undo_valid = 1;
    ed_undo_dirty = ed_dirty;
    memcpy(ed_undo_marks, ed_marks, sizeof(ed_marks));
    if (ed_global_active)
        ed_global_active = 2;
    return 1;
}

void ed_restore_undo() {
    if (!ed_undo_valid) {
        ed_error("nothing to undo");
        return;
    }
    int *rows = ed_lines;
    int count = ed_nlines;
    int capacity = ed_capacity;
    int current = ed_cur;
    ed_lines = ed_undo_lines;
    ed_nlines = ed_undo_nlines;
    ed_capacity = ed_undo_capacity;
    ed_cur = ed_undo_cur;
    ed_undo_lines = rows;
    ed_undo_nlines = count;
    ed_undo_capacity = capacity;
    ed_undo_cur = current;
    int dirty = ed_dirty;
    ed_dirty = ed_undo_dirty;
    ed_undo_dirty = dirty;
    int marks[26];
    memcpy(marks, ed_marks, sizeof(marks));
    memcpy(ed_marks, ed_undo_marks, sizeof(marks));
    memcpy(ed_undo_marks, marks, sizeof(marks));
}

// Return the length of the longest match starting here, or -1.
int ed_match_length(char *pattern, char *text) {
    char *start = text;
    while (*pattern) {
        char ch = *pattern;
        if (ch == '$' && !pattern[1])
            return *text ? -1 : (int)(text - start);
        int any = ch == '.';
        if (ch == '\\' && pattern[1]) {
            pattern = pattern + 1;
            ch = *pattern;
        }
        pattern = pattern + 1;
        if (*pattern == '*') {
            char *end = text;
            while (*end && (any || *end == ch))
                end = end + 1;
            while (1) {
                int rest = ed_match_length(pattern + 1, end);
                if (rest >= 0)
                    return (int)(end - start) + rest;
                if (end == text)
                    break;
                end = end - 1;
            }
            return -1;
        }
        if (!*text || (!any && *text != ch))
            return -1;
        text = text + 1;
    }
    return (int)(text - start);
}

int ed_find_match(char *pattern, char *line, int offset, int *length) {
    int anchored = pattern[0] == '^';
    if (anchored) {
        if (offset)
            return -1;
        pattern = pattern + 1;
    }
    while (1) {
        *length = ed_match_length(pattern, line + offset);
        if (*length >= 0)
            return offset;
        if (anchored || !line[offset])
            return -1;
        offset = offset + 1;
    }
}

int ed_regex_search(char *pattern, char *line) {
    int length = 0;
    return ed_find_match(pattern, line, 0, &length);
}

// Console I/O
int ed_readline(char *buf, int maxlen) {
    putchar(':');
    int count = 0;
    while (1) {
        char c = getchar();
        if (c == '\n' || c == '\r') {
            putchar('\n');
            break;
        }
        if (c == 8 || c == 127) {
            if (count > 0) {
                count = count - 1;
                print("\b \b");
            }
        } else {
            if (count < maxlen - 1)
                buf[count] = c;
            count = count + 1;
            putchar(c);
        }
    }
    if (count >= maxlen) {
        ed_error("command too long");
        return 0;
    }
    buf[count] = 0;
    return 1;
}

struct EdText {
    char *data;
    int length;
    int capacity;
};

int ed_append(struct EdText *text, char *data, int len) {
    if (len > 2147483646 - text->length)
        return 0;
    int need = text->length + len + 1;
    if (need > text->capacity) {
        int cap = need;
        if (text->capacity < 1073741824 && text->capacity * 2 > cap)
            cap = text->capacity * 2;
        if (cap < 64)
            cap = 64;
        char *grown = (char *)kmalloc(cap);
        if (!grown)
            return 0;
        if (text->data) {
            memcpy(grown, text->data, text->length);
            kfree(text->data);
        }
        text->data = grown;
        text->capacity = cap;
    }
    memcpy(text->data + text->length, data, len);
    text->length = text->length + len;
    text->data[text->length] = 0;
    return 1;
}

int ed_input_mode(int after) {
    struct EdText input;
    input.data = 0;
    input.capacity = 0;
    input.length = 0;
    int count = 0;
    while (1) {
        char ch = getchar();
        if (ch == '\n' || ch == '\r') {
            putchar('\n');
            char *line = input.length ? input.data : "";
            if (!strcmp(line, ".") || !ed_insert_line(after + count, line))
                break;
            count = count + 1;
            ed_cur = after + count;
            input.length = 0;
        } else if (ch == 8 || ch == 127) {
            if (input.length) {
                input.length = input.length - 1;
                input.data[input.length] = 0;
                print("\b \b");
            }
        } else {
            if (!ed_append(&input, &ch, 1)) {
                ed_error("out of memory");
                break;
            }
            putchar(ch);
        }
    }
    if (input.data)
        kfree(input.data);
    if (count)
        ed_dirty = 1;
    return after + count;
}

// File I/O
int ed_read_at(char *fname, int after, int replace) {
    char path[256];
    resolve_path(fname, path);
    int st[2];
    st[1] = 0;
    int rc = vfs_stat(path, st);
    if (rc < 0)
        return rc;
    int size = st[0];
    if (st[1] || size < 0 || size > 2147483646) {
        ed_error("cannot read this file");
        return -1;
    }
    char *data = (char *)kmalloc(size + 1);
    if (!data) {
        ed_error("out of memory");
        return -1;
    }
    if (vfs_read_all(path, data, size) != size) {
        kfree(data);
        ed_error("could not read complete file");
        return -1;
    }
    data[size] = 0;
    if (strlen(data) != size) {
        kfree(data);
        ed_error("binary data in text file");
        return -1;
    }

    int *rows = 0;
    int *owner = 0;
    struct EdLine *header = 0;
    int count = 0;
    int space = sizeof(int);
    int overhead = sizeof(struct EdLine) + 1 + 3;
    int pass = 0;
    while (pass < 2) {
        int pos = 0;
        int row = 0;
        while (pos < size) {
            int start = pos;
            while (pos < size && data[pos] != 10 && data[pos] != 13)
                pos = pos + 1;
            int length = pos - start;
            int ending = 0;
            if (pos < size) {
                ending = data[pos];
                pos = pos + 1;
                if (ending == 13 && pos < size && data[pos] == 10) {
                    ending = 2;
                    pos = pos + 1;
                }
            }
            if (pass == 0 && (length > 2147483647 - overhead || space > 2147483647 - ((length + overhead) & ~3))) {
                kfree(data);
                ed_error("file too large");
                return -1;
            }
            int span = (length + overhead) & ~3;
            if (pass == 0) {
                space = space + span;
            } else {
                rows[row] = ed_store_line(header, owner, data + start, length, ending);
                header = (struct EdLine *)((char *)header + span);
            }
            row = row + 1;
        }
        if (pass == 0 && row) {
            rows = (int *)kmalloc(row * 4);
            owner = (int *)kmalloc(space);
            if (!rows || !owner) {
                if (rows)
                    kfree(rows);
                if (owner)
                    kfree(owner);
                kfree(data);
                ed_error("out of memory");
                return -1;
            }
            *owner = row;
            header = (struct EdLine *)(owner + 1);
        }
        count = row;
        pass = pass + 1;
    }
    kfree(data);
    if (replace) {
        ed_release_lines(ed_lines, ed_nlines);
        ed_release_lines(ed_undo_lines, ed_undo_nlines);
        ed_undo_lines = 0;
        ed_undo_nlines = 0;
        ed_undo_valid = 0;
        ed_lines = rows;
        ed_nlines = count;
        ed_capacity = count;
        ed_cur = count;
        ed_dirty = 0;
        memset(ed_marks, 0, 104);
    } else {
        if (!ed_insert_rows(after, rows, count)) {
            ed_release_lines(rows, count);
            return -1;
        }
        if (rows)
            kfree(rows);
        if (count)
            ed_cur = after + count;
    }
    return size;
}

int ed_read_file(char *fname) {
    return ed_read_at(fname, ed_nlines, 0);
}

int ed_output_ending(int row) {
    int ending = ed_ending(ed_lines[row - 1]);
    if (ending == 0 && row < ed_nlines)
        return 10;
    return ending;
}

int ed_write_range(char *fname, int from, int to, int append) {
    char path[256];
    resolve_path(fname, path);
    if (from < 1 || to > ed_nlines || from > to + 1) {
        ed_error("invalid address");
        return -1;
    }
    int total = 0;
    int i = from;
    while (i <= to) {
        int length = strlen((char *)ed_lines[i - 1]);
        int ending = ed_output_ending(i);
        if (length > 2147483644 - total) {
            ed_error("file too large");
            return -1;
        }
        total = total + length;
        if (ending)
            total = total + (ending == 2 ? 2 : 1);
        i = i + 1;
    }
    int old = 0;
    if (append) {
        int st[2];
        st[1] = 0;
        int rc = vfs_stat(path, st);
        if (rc == 0)
            old = st[0];
        if ((rc < 0 && rc != -2) || (rc == 0 && st[1]) || old < 0 || old > 2147483646 - total) {
            ed_error("cannot append to file");
            return -1;
        }
    }
    char *buf = (char *)kmalloc(old + total + 1);
    if (!buf) {
        ed_error("out of memory");
        return -1;
    }
    if (old && vfs_read_all(path, buf, old) != old) {
        kfree(buf);
        ed_error("could not read file for append");
        return -1;
    }
    int pos = old;
    i = from;
    while (i <= to) {
        char *line = (char *)ed_lines[i - 1];
        int length = strlen(line);
        memcpy(buf + pos, line, length);
        pos = pos + length;
        int ending = ed_output_ending(i);
        if (ending == 2) {
            buf[pos] = 13;
            pos = pos + 1;
            ending = 10;
        }
        if (ending) {
            buf[pos] = ending;
            pos = pos + 1;
        }
        i = i + 1;
    }
    int written = text_write_file(path, buf, pos);
    kfree(buf);
    if (written != pos) {
        ed_error("write failed");
        return -1;
    }
    return total;
}

int ed_write_file(char *fname, int from, int to) {
    return ed_write_range(fname, from, to, 0);
}

int ed_filename(char *cmdline, int pos, char *out) {
    while (cmdline[pos] == ' ' || cmdline[pos] == '\t')
        pos = pos + 1;
    if (!cmdline[pos]) {
        strcpy(out, ed_fname);
    } else {
        int len = strlen(cmdline + pos);
        while (len && (cmdline[pos + len - 1] == ' ' || cmdline[pos + len - 1] == '\t'))
            len = len - 1;
        if (len >= FNAME_LEN) {
            ed_error("filename too long");
            return 0;
        }
        memcpy(out, cmdline + pos, len);
        out[len] = 0;
    }
    if (!out[0]) {
        ed_error("no filename");
        return 0;
    }
    return 1;
}

// Copy a delimited expression, including escaped delimiters, or reject it
// before an editing command can act on a partial pattern or replacement.
int ed_expression(char *cmd, int *pos, int delim, char *out, int capacity) {
    int size = 0;
    while (cmd[*pos] && cmd[*pos] != delim) {
        int chars = cmd[*pos] == '\\' && cmd[*pos + 1] ? 2 : 1;
        if (size + chars >= capacity) {
            ed_error("expression too long");
            return -1;
        }
        while (chars) {
            out[size] = cmd[*pos];
            size = size + 1;
            *pos = *pos + 1;
            chars = chars - 1;
        }
    }
    out[size] = 0;
    if (cmd[*pos] == delim)
        *pos = *pos + 1;
    return size;
}

// Address parsing
// Returns address (1-based), -1 if no address, -2 on error.
int ed_parse_addr(char *cmd, int *pos) {
    int addr = -1;
    while (cmd[*pos] == ' ')
        *pos = *pos + 1;

    if (ed_isdigit(cmd[*pos])) {
        addr = ed_parse_int_at(cmd, pos);
        if (addr < 0)
            return -2;
    } else if (cmd[*pos] == '.') {
        addr = ed_cur;
        *pos = *pos + 1;
    } else if (cmd[*pos] == '$') {
        addr = ed_nlines;
        *pos = *pos + 1;
    } else if (cmd[*pos] == '\'') {
        *pos = *pos + 1;
        int ch = cmd[*pos];
        if (ch >= 'a' && ch <= 'z') {
            int m = ch - 'a';
            if (ed_marks[m] == 0) {
                ed_error("undefined mark");
                return -2;
            }
            addr = ed_marks[m];
            *pos = *pos + 1;
        } else {
            ed_error("invalid mark");
            return -2;
        }
    } else if (cmd[*pos] == '/' || cmd[*pos] == '?') {
        int delim = cmd[*pos];
        *pos = *pos + 1;
        char pattern[256];
        int pi = ed_expression(cmd, pos, delim, pattern, sizeof(pattern));
        if (pi < 0)
            return -2;

        // Use last pattern if empty
        if (pi == 0) {
            if (ed_lpat[0] == 0) {
                ed_error("no previous pattern");
                return -2;
            }
            strcpy(pattern, ed_lpat);
        } else {
            strcpy(ed_lpat, pattern);
        }

        // Search
        int found = 0;
        if (delim == '/') {
            // Forward from cur+1, wrapping
            int si = 0;
            while (si < ed_nlines) {
                int ln = ((ed_cur + si) % ed_nlines) + 1;
                char *ltext = (char *)ed_lines[ln - 1];
                if (ltext != 0 && ed_regex_search(pattern, ltext) >= 0) {
                    addr = ln;
                    found = 1;
                    break;
                }
                si = si + 1;
            }
        } else {
            // Backward from cur-1, wrapping
            int si = 0;
            while (si < ed_nlines) {
                int ln = ed_cur - 1 - si;
                while (ln < 1)
                    ln = ln + ed_nlines;
                char *ltext = (char *)ed_lines[ln - 1];
                if (ltext != 0 && ed_regex_search(pattern, ltext) >= 0) {
                    addr = ln;
                    found = 1;
                    break;
                }
                si = si + 1;
            }
        }
        if (found == 0) {
            ed_error("pattern not found");
            return -2;
        }
    }

    if (addr == -1)
        return -1;

    // Handle +/- offsets
    while (cmd[*pos] == '+' || cmd[*pos] == '-') {
        int op = cmd[*pos];
        *pos = *pos + 1;
        int offset = 1;
        if (ed_isdigit(cmd[*pos])) {
            offset = ed_parse_int_at(cmd, pos);
        }
        if (offset < 0 || (op == '+' && addr > 2147483647 - offset) || (op == '-' && addr < offset)) {
            ed_error("invalid address");
            return -2;
        }
        if (op == '+')
            addr = addr + offset;
        else
            addr = addr - offset;
    }

    if (addr < 0) {
        ed_error("invalid address");
        return -2;
    }
    return addr;
}

// Substitution on a single line
int ed_sub_line(int linenum, char *pattern, char *repl, int gflag, int count_tgt) {
    char *line = (char *)ed_lines[linenum - 1];
    int copied = 0;
    int offset = 0;
    int previous_end = -1;
    struct EdText result;
    result.data = 0;
    result.length = 0;
    result.capacity = 0;
    int matches = 0;
    int subs = 0;
    int ok = 1;
    while (ok) {
        int length = 0;
        int at = ed_find_match(pattern, line, offset, &length);
        if (at < 0)
            break;
        if (!length && at == previous_end) {
            if (!line[at])
                break;
            offset = at + 1;
            continue;
        }
        matches = matches + 1;
        if (gflag || matches == (count_tgt ? count_tgt : 1)) {
            ok = ed_append(&result, line + copied, at - copied);
            int i = 0;
            while (ok && repl[i]) {
                char ch = repl[i];
                if (ch == '&') {
                    ok = ed_append(&result, line + at, length);
                } else {
                    if (ch == '\\' && repl[i + 1]) {
                        i = i + 1;
                        ch = repl[i];
                        if (ch == 'n')
                            ch = '\n';
                        else if (ch == 't')
                            ch = '\t';
                    }
                    ok = ed_append(&result, &ch, 1);
                }
                i = i + 1;
            }
            subs = subs + 1;
            copied = at + length;
            if (!gflag)
                break;
        }
        previous_end = at + length;
        offset = previous_end;
        if (!length) {
            if (!line[at])
                break;
            offset = at + 1;
        }
    }
    if (ok && subs)
        ok = ed_append(&result, line + copied, strlen(line + copied));
    if (!ok)
        ed_error("out of memory");
    else if (subs)
        ok = ed_replace_line(linenum, result.data);
    if (result.data)
        kfree(result.data);
    return ok ? subs : -1;
}

// Command execution
void ed_exec_cmd(char *cmdline) {
    int previous_warning = ed_discard_warning;
    ed_discard_warning = 0;
    int pos = 0;
    int addr1;
    int addr2;
    int has_range = 0;
    int i;
    int j;
    int n;

    while (cmdline[pos] == ' ' || cmdline[pos] == '\t')
        pos = pos + 1;

    // Skip optional ':' prefix (vi/vim compatibility)
    if (cmdline[pos] == ':')
        pos = pos + 1;

    // Empty line: advance and print next line
    if (cmdline[pos] == 0) {
        if (ed_nlines == 0) {
            ed_error("invalid address");
            return;
        }
        if (ed_cur < ed_nlines) {
            ed_cur = ed_cur + 1;
            print((char *)ed_lines[ed_cur - 1]);
            print("\n");
        } else {
            ed_error("invalid address");
        }
        return;
    }

    // Peek ahead to find the command character for default addresses
    int peek_pos = pos;
    int pa = ed_parse_addr(cmdline, &peek_pos);
    while (cmdline[peek_pos] == ' ')
        peek_pos = peek_pos + 1;
    if (cmdline[peek_pos] == ',' || cmdline[peek_pos] == ';') {
        peek_pos = peek_pos + 1;
        int pa2 = ed_parse_addr(cmdline, &peek_pos);
    }
    while (cmdline[peek_pos] == ' ')
        peek_pos = peek_pos + 1;
    int upcoming = cmdline[peek_pos];

    // Set defaults based on command
    int def1 = ed_cur;
    int def2 = ed_cur;
    if (upcoming == 'w' || upcoming == 'W' || upcoming == 'g' || upcoming == 'v') {
        def1 = 1;
        def2 = ed_nlines;
    }

    addr1 = def1;
    addr2 = def2;

    // Parse address range
    if (cmdline[pos] == '%') {
        addr1 = 1;
        addr2 = ed_nlines;
        pos = pos + 1;
        has_range = 1;
    } else if (cmdline[pos] == ',' && cmdline[pos + 1] != 0) {
        addr1 = 1;
        addr2 = ed_nlines;
        pos = pos + 1;
        has_range = 1;
    } else {
        int a1 = ed_parse_addr(cmdline, &pos);
        if (a1 == -2)
            return; // error reported
        if (a1 >= 0) {
            addr1 = a1;
            addr2 = a1;
            has_range = 1;
        }
        while (cmdline[pos] == ' ')
            pos = pos + 1;
        if (cmdline[pos] == ',' || cmdline[pos] == ';') {
            int sep = cmdline[pos];
            pos = pos + 1;
            if (sep == ';')
                ed_cur = addr1;
            int a2 = ed_parse_addr(cmdline, &pos);
            if (a2 == -2)
                return;
            if (a2 >= 0) {
                addr2 = a2;
            } else {
                addr2 = ed_nlines;
            }
        }
    }

    while (cmdline[pos] == ' ')
        pos = pos + 1;
    int cmd = cmdline[pos];

    if (has_range && (addr1 < 0 || addr2 < addr1 || addr2 > ed_nlines ||
                      (addr1 == 0 && cmd != 'a' && cmd != 'r' && cmd != '='))) {
        ed_error("invalid address");
        return;
    }

    // Handle line-number-only input (bare address)
    if (cmd == 0 && has_range) {
        if (addr2 >= 1 && addr2 <= ed_nlines) {
            ed_cur = addr2;
            print((char *)ed_lines[ed_cur - 1]);
            print("\n");
        } else {
            ed_error("invalid address");
        }
        return;
    }

    // Command dispatch
    if (cmd == 'a') {
        // Append
        if (has_range == 0)
            addr1 = ed_cur;
        if (ed_nlines == 0)
            addr1 = 0;
        else if (addr1 < 0 || addr1 > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        pos = pos + 1;
        if (!ed_save_undo())
            return;
        ed_input_mode(addr1);
    } else if (cmd == 'i') {
        // Insert
        if (has_range == 0)
            addr1 = ed_cur;
        if (ed_nlines == 0)
            addr1 = 0;
        else if (addr1 < 1)
            addr1 = 1;
        if (addr1 > ed_nlines && ed_nlines > 0) {
            ed_error("invalid address");
            return;
        }
        pos = pos + 1;
        if (!ed_save_undo())
            return;
        if (addr1 > 0) {
            ed_input_mode(addr1 - 1);
        } else {
            ed_input_mode(0);
        }
    } else if (cmd == 'c') {
        // Change
        if (ed_nlines == 0) {
            pos = pos + 1;
            if (!ed_save_undo())
                return;
            ed_input_mode(0);
            return;
        }
        if (addr1 < 1 || addr2 > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        pos = pos + 1;
        if (!ed_save_undo())
            return;
        int insert_at = addr1 - 1;
        ed_delete_rows(addr1, addr2);
        ed_dirty = 1;
        ed_input_mode(insert_at);
    } else if (cmd == 'd') {
        // Delete
        if (ed_nlines == 0 || addr1 < 1 || addr2 > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        if (!ed_save_undo())
            return;
        ed_delete_rows(addr1, addr2);
        if (ed_nlines == 0) {
            ed_cur = 0;
        } else if (addr1 <= ed_nlines) {
            ed_cur = addr1;
        } else {
            ed_cur = ed_nlines;
        }
        ed_dirty = 1;
    } else if (cmd == 'p') {
        // Print
        if (ed_nlines == 0) {
            ed_error("invalid address");
            return;
        }
        if (addr1 < 1 || addr2 > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        i = addr1;
        while (i <= addr2) {
            char *line = (char *)ed_lines[i - 1];
            if (line != 0)
                print(line);
            print("\n");
            i = i + 1;
        }
        ed_cur = addr2;
    } else if (cmd == 'n') {
        // Number
        if (ed_nlines == 0 || addr1 < 1 || addr2 > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        i = addr1;
        while (i <= addr2) {
            print_int(i);
            putchar('\t');
            char *line = (char *)ed_lines[i - 1];
            if (line != 0)
                print(line);
            print("\n");
            i = i + 1;
        }
        ed_cur = addr2;
    } else if (cmd == 'l') {
        // List (show escaped)
        if (ed_nlines == 0 || addr1 < 1 || addr2 > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        i = addr1;
        while (i <= addr2) {
            char *line = (char *)ed_lines[i - 1];
            if (line != 0) {
                j = 0;
                while (line[j] != 0) {
                    int ch = line[j];
                    if (ch == '\\')
                        print("\\\\");
                    else if (ch == '\t')
                        print("\\t");
                    else if (ch == '\b')
                        print("\\b");
                    else if (ch == '\r')
                        print("\\r");
                    else if (ch < 32 || ch == 127) {
                        print("\\x");
                        print_hex_byte(ch);
                    } else {
                        putchar(ch);
                    }
                    j = j + 1;
                }
            }
            print("$\n");
            i = i + 1;
        }
        ed_cur = addr2;
    } else if (cmd == '=') {
        // Print line number
        if (has_range == 0)
            addr2 = ed_nlines;
        print_int(addr2);
        print("\n");
    } else if (cmd == 'q') {
        // Quit
        if (ed_dirty && previous_warning != cmd) {
            ed_error("warning: buffer modified");
            ed_discard_warning = cmd;
            return;
        }
        ed_quit = 1;
    } else if (cmd == 'Q') {
        // Quit unconditionally
        ed_quit = 1;
    } else if (cmd == 'w' || cmd == 'W') {
        pos = pos + 1;
        int do_quit = cmd == 'w' && cmdline[pos] == 'q';
        if (do_quit)
            pos = pos + 1;
        char target[256];
        if (!ed_filename(cmdline, pos, target))
            return;
        if (!has_range) {
            addr1 = 1;
            addr2 = ed_nlines;
        }
        int bytes = ed_write_range(target, addr1, addr2, cmd == 'W');
        if (bytes < 0)
            return;
        strcpy(ed_fname, target);
        print_int(bytes);
        print("\n");
        if (cmd == 'w' && addr1 == 1 && addr2 == ed_nlines) {
            ed_dirty = 0;
            ed_undo_dirty = 1;
        }
        if (do_quit)
            ed_quit = 1;
    } else if (cmd == 'r' || cmd == 'e' || cmd == 'E') {
        if (cmd == 'e' && ed_dirty && previous_warning != cmd) {
            ed_error("warning: buffer modified");
            ed_discard_warning = cmd;
            return;
        }
        char target[256];
        if (!ed_filename(cmdline, pos + 1, target))
            return;
        int after = has_range ? addr2 : ed_nlines;
        if (cmd == 'r' && !ed_save_undo())
            return;
        int bytes = ed_read_at(target, after, cmd != 'r');
        if (bytes < 0) {
            if (bytes == -2)
                ed_error("no such file");
            return;
        }
        if (cmd == 'r') {
            if (bytes)
                ed_dirty = 1;
        } else {
            strcpy(ed_fname, target);
        }
        print_int(bytes);
        print("\n");
    } else if (cmd == 'f') {
        // Filename
        char name[256];
        if (ed_filename(cmdline, pos + 1, name)) {
            strcpy(ed_fname, name);
            print(ed_fname);
            print("\n");
        }
    } else if (cmd == 's') {
        if (addr1 < 1 || addr2 > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        // Substitute
        pos = pos + 1;
        int delim = cmdline[pos];
        if (delim == 0 || delim == ' ' || delim == '\n') {
            // Repeat last substitution
            if (ed_lpat[0] == 0) {
                ed_error("no previous substitution");
                return;
            }
            if (!ed_save_undo())
                return;
            int total = 0;
            i = addr1;
            while (i <= addr2) {
                n = ed_sub_line(i, ed_lpat, ed_lrep, 0, 0);
                if (n < 0) {
                    ed_restore_undo();
                    return;
                }
                total = total + n;
                i = i + 1;
            }
            if (total == 0)
                ed_error("no match");
            else
                ed_dirty = 1;
            return;
        }
        pos = pos + 1;
        // Parse pattern
        char pattern[256];
        int pi = ed_expression(cmdline, &pos, delim, pattern, sizeof(pattern));
        char repl[256];
        if (pi < 0 || ed_expression(cmdline, &pos, delim, repl, sizeof(repl)) < 0)
            return;
        // Parse flags
        int gflag = 0;
        int pflag = 0;
        int nflag = 0;
        int count_tgt = 0;
        while (cmdline[pos] != 0) {
            if (cmdline[pos] == 'g')
                gflag = 1;
            else if (cmdline[pos] == 'p')
                pflag = 1;
            else if (cmdline[pos] == 'n')
                nflag = 1;
            else if (ed_isdigit(cmdline[pos])) {
                count_tgt = ed_parse_int_at(cmdline, &pos);
                if (count_tgt < 0)
                    return;
                continue;
            }
            pos = pos + 1;
        }
        // Use last pattern if empty
        if (pi == 0) {
            if (ed_lpat[0] == 0) {
                ed_error("no previous pattern");
                return;
            }
            strcpy(pattern, ed_lpat);
        } else {
            strcpy(ed_lpat, pattern);
        }
        strcpy(ed_lrep, repl);

        if (!ed_save_undo())
            return;
        int total_subs = 0;
        i = addr1;
        while (i <= addr2) {
            n = ed_sub_line(i, pattern, repl, gflag, count_tgt);
            if (n < 0) {
                ed_restore_undo();
                return;
            }
            if (n > 0) {
                total_subs = total_subs + n;
                ed_cur = i;
            }
            i = i + 1;
        }
        if (total_subs == 0) {
            ed_error("no match");
            return;
        }
        ed_dirty = 1;
        if (pflag || nflag) {
            if (nflag) {
                print_int(ed_cur);
                putchar('\t');
            }
            char *line = (char *)ed_lines[ed_cur - 1];
            if (line != 0)
                print(line);
            print("\n");
        }
    } else if (cmd == 'm') {
        // Move lines
        if (ed_nlines == 0 || addr1 < 1 || addr2 > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        pos = pos + 1;
        int dest = ed_parse_addr(cmdline, &pos);
        if (dest == -2)
            return;
        if (dest == -1)
            dest = ed_cur;
        if (dest < 0 || dest > ed_nlines || (dest >= addr1 && dest <= addr2)) {
            ed_error("invalid destination");
            return;
        }
        if (!ed_save_undo())
            return;
        // Collect lines to move
        int count = addr2 - addr1 + 1;
        int *tmp = (int *)kmalloc(count * 4);
        if (tmp == 0) {
            ed_error("out of memory");
            return;
        }
        i = 0;
        while (i < count) {
            tmp[i] = ed_lines[addr1 - 1 + i];
            i = i + 1;
        }
        // Remove from source (shift up)
        i = addr1 - 1;
        while (i < ed_nlines - count) {
            ed_lines[i] = ed_lines[i + count];
            i = i + 1;
        }
        ed_nlines = ed_nlines - count;
        // Adjust destination
        if (dest > addr2)
            dest = dest - count;
        int mark = 0;
        while (mark < 26) {
            int at = ed_marks[mark];
            if (at >= addr1 && at <= addr2) {
                ed_marks[mark] = dest + 1 + at - addr1;
            } else if (at) {
                if (at > addr2)
                    at = at - count;
                if (at > dest)
                    at = at + count;
                ed_marks[mark] = at;
            }
            mark = mark + 1;
        }
        // Insert at destination
        i = ed_nlines - 1;
        while (i >= dest) {
            ed_lines[i + count] = ed_lines[i];
            i = i - 1;
        }
        i = 0;
        while (i < count) {
            ed_lines[dest + i] = tmp[i];
            i = i + 1;
        }
        ed_nlines = ed_nlines + count;
        ed_cur = dest + count;
        ed_dirty = 1;
        kfree(tmp);
    } else if (cmd == 't') {
        // Transfer (copy) lines
        if (ed_nlines == 0 || addr1 < 1 || addr2 > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        pos = pos + 1;
        int dest = ed_parse_addr(cmdline, &pos);
        if (dest == -2)
            return;
        if (dest == -1)
            dest = ed_cur;
        if (dest < 0 || dest > ed_nlines) {
            ed_error("invalid destination");
            return;
        }
        if (!ed_save_undo())
            return;
        int count = addr2 - addr1 + 1;
        if (count <= 0) {
            ed_error("invalid address");
            return;
        }
        int *copies = (int *)kmalloc(count * 4);
        if (!copies) {
            ed_error("out of memory");
            return;
        }
        i = 0;
        while (i < count) {
            int line = ed_lines[addr1 - 1 + i];
            copies[i] = ed_new_line((char *)line, ed_ending(line));
            if (!copies[i]) {
                ed_release_lines(copies, i);
                ed_error("out of memory");
                return;
            }
            i = i + 1;
        }
        if (!ed_insert_rows(dest, copies, count)) {
            ed_release_lines(copies, count);
            return;
        }
        ed_cur = dest + count;
        ed_dirty = 1;
        kfree(copies);
    } else if (cmd == 'j') {
        // Join lines
        if (has_range == 0) {
            addr1 = ed_cur;
            addr2 = ed_cur + 1;
        }
        if (addr1 < 1 || addr2 > ed_nlines || addr1 >= addr2) {
            if (addr1 == addr2)
                return; // joining single line is no-op
            ed_error("invalid address");
            return;
        }
        if (!ed_save_undo())
            return;
        struct EdText joined;
        joined.data = 0;
        joined.length = 0;
        joined.capacity = 0;
        i = addr1;
        while (i <= addr2) {
            char *part = (char *)ed_lines[i - 1];
            if (!ed_append(&joined, part, strlen(part))) {
                if (joined.data)
                    kfree(joined.data);
                ed_error("out of memory");
                return;
            }
            i = i + 1;
        }
        int combined = ed_new_line(joined.data, ed_ending(ed_lines[addr2 - 1]));
        kfree(joined.data);
        if (!combined) {
            ed_error("out of memory");
            return;
        }
        ed_ref(ed_lines[addr1 - 1], -1);
        ed_lines[addr1 - 1] = combined;
        ed_delete_rows(addr1 + 1, addr2);
        ed_cur = addr1;
        ed_dirty = 1;
    } else if (cmd == 'k') {
        // Mark
        pos = pos + 1;
        int mark_ch = cmdline[pos];
        if (mark_ch < 'a' || mark_ch > 'z') {
            ed_error("invalid mark");
            return;
        }
        if (has_range == 0)
            addr2 = ed_cur;
        if (addr2 < 1 || addr2 > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        ed_marks[mark_ch - 'a'] = addr2;
    } else if (cmd == 'u') {
        if (ed_global_active) {
            ed_error("cannot undo during global command");
            return;
        }
        ed_restore_undo();
    } else if (cmd == 'g' || cmd == 'v') {
        if (!ed_nlines || ed_global_active) {
            ed_error("invalid global command");
            return;
        }
        if (!has_range) {
            addr1 = 1;
            addr2 = ed_nlines;
        }
        pos = pos + 1;
        char delim = cmdline[pos];
        if (!delim) {
            ed_error("missing pattern");
            return;
        }
        pos = pos + 1;
        char pattern[256];
        int length = ed_expression(cmdline, &pos, delim, pattern, sizeof(pattern));
        if (length < 0)
            return;
        if (length) {
            strcpy(ed_lpat, pattern);
        } else if (!ed_lpat[0]) {
            ed_error("no previous pattern");
            return;
        }
        char *command = cmdline[pos] ? cmdline + pos : "p";
        int *marked = (int *)kmalloc((addr2 - addr1 + 1) * 4);
        if (!marked) {
            ed_error("out of memory");
            return;
        }
        int count = 0;
        i = addr1;
        while (i <= addr2) {
            int line = ed_lines[i - 1];
            int match = ed_regex_search(ed_lpat, (char *)line) >= 0;
            if ((cmd == 'g' && match) || (cmd == 'v' && !match)) {
                marked[count] = line;
                ed_ref(line, 1);
                count = count + 1;
            }
            i = i + 1;
        }
        // Commands can move or delete later matches. Follow the original
        // lines even if their addresses change. Copies have their own identity.
        ed_global_active = 1;
        int cursor = addr1 - 1;
        i = 0;
        while (i < count && !ed_quit) {
            int seen = 0;
            while (seen < ed_nlines) {
                if (cursor >= ed_nlines)
                    cursor = 0;
                if (ed_lines[cursor] == marked[i]) {
                    ed_cur = cursor + 1;
                    ed_exec_cmd(command);
                    break;
                }
                cursor = cursor + 1;
                seen = seen + 1;
            }
            i = i + 1;
        }
        ed_global_active = 0;
        ed_release_lines(marked, count);
    } else if (cmd == 'H') {
        // Toggle error messages
        if (ed_show_errs == 0)
            ed_show_errs = 1;
        else
            ed_show_errs = 0;
        if (ed_show_errs && ed_lerr[0] != 0) {
            print(ed_lerr);
            print("\n");
        }
    } else if (cmd == 'h') {
        // Show last error
        if (ed_lerr[0] != 0) {
            print(ed_lerr);
            print("\n");
        }
    } else if (cmd == 'P') {
        // Prompt toggle (accepted, no-op)
    } else if (cmd == '+') {
        // Forward navigation
        pos = pos + 1;
        int offset = 1;
        if (ed_isdigit(cmdline[pos]))
            offset = ed_parse_int_at(cmdline, &pos);
        if (offset < 0 || offset > ed_nlines - ed_cur) {
            ed_error("invalid address");
            return;
        }
        int target = ed_cur + offset;
        if (target < 1 || target > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        ed_cur = target;
        print((char *)ed_lines[ed_cur - 1]);
        print("\n");
    } else if (cmd == '-') {
        // Backward navigation
        pos = pos + 1;
        int offset = 1;
        if (ed_isdigit(cmdline[pos]))
            offset = ed_parse_int_at(cmdline, &pos);
        if (offset < 0 || offset >= ed_cur) {
            ed_error("invalid address");
            return;
        }
        int target = ed_cur - offset;
        if (target < 1 || target > ed_nlines) {
            ed_error("invalid address");
            return;
        }
        ed_cur = target;
        print((char *)ed_lines[ed_cur - 1]);
        print("\n");
    } else {
        ed_error("unknown command");
    }
}

// Main entry point
void main() {
    // Initialize state
    ed_nlines = 0;
    ed_cur = 0;
    ed_dirty = 0;
    ed_quit = 0;
    ed_show_errs = 0;
    ed_lerr[0] = 0;
    ed_lpat[0] = 0;
    ed_lrep[0] = 0;
    ed_undo_nlines = 0;
    ed_undo_valid = 0;
    ed_fname[0] = 0;
    memset(ed_marks, 0, 104);
    ed_lines = 0;
    ed_capacity = 0;
    ed_undo_lines = 0;
    ed_undo_capacity = 0;

    // Get filename from args
    char *args = (char *)get_args();
    if (args && *args && ed_filename(args, 0, ed_fname)) {
        int bytes = ed_read_file(ed_fname);
        if (bytes >= 0) {
            print_int(bytes);
            print("\n");
        } else if (bytes == -2) {
            print(ed_fname);
            print(": No such file\n");
        } else {
            ed_fname[0] = 0;
        }
    }

    // Main command loop
    char cmd[512];
    while (ed_quit == 0) {
        if (ed_readline(cmd, CMD_BUF))
            ed_exec_cmd(cmd);
    }

    // Clean up
    ed_release_lines(ed_lines, ed_nlines);
    ed_release_lines(ed_undo_lines, ed_undo_nlines);
}
