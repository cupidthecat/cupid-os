// icon: "My Computer"
// icon_desc: "File Manager"
// icon_x: 10
// icon_y: 130
// icon_type: folder
// icon_color: 0xFFFF00

/**
 * @file fm.cc
 * @brief Browse files in a desktop window.
 *
 * The file manager handles directory views, toolbar controls and context
 * menu actions.
 */

#define FM_MAX_FILES 256
#define FM_MAX_PATH 512
#define FM_MAX_NAME 128
#define FM_CLIP_MAX 8
int FM_ITEM_H = 16;
int FM_TOOLBAR_H = 28;
int FM_ADDR_H = 20;
int FM_STATUSBAR_H = 18;
int FM_SCROLLBAR_W = 14;

int FM_COL_ICON_W = 24;
int FM_COL_NAME_W = 300;
int FM_COL_SIZE_W = 80;
int FM_COL_TYPE_W = 90;

int COL_BG = 0x00FFF0F5;
int COL_BLACK = 0x00000000;
int COL_WHITE = 0x00F8F8F8;
int COL_TEXT = 0x00282830;
int COL_BORDER = 0x009898A0;
int COL_SELECT = 0x00C0D8FF;
int COL_HOVER = 0x00D8E8FF;
int COL_TOOLBAR = 0x00E8D8F8;
int COL_LIST_BG = 0x00FFFFFF;
int COL_HEADER = 0x00D0D0D8;
int COL_ICON_DIR = 0x00EECC44;
int COL_ICON_FIL = 0x00AAAACC;

int VFS_TYPE_DIR = 1;

struct fm_entry {
    char name[FM_MAX_NAME];
    int size;
    int is_dir;
    int selected;
};

int win = -1;
int should_close = 0;

char cwd[FM_MAX_PATH];
struct fm_entry files[FM_MAX_FILES];
int file_count = 0;
int scroll_off = 0;
int cursor_idx = 0;

/* Clipboard */
char clip_paths[FM_CLIP_MAX][FM_MAX_PATH];
int clip_is_dir[FM_CLIP_MAX];
int clip_count = 0;
int clip_cut = 0;

/* Layout cache each frame */
int list_x = 0;
int list_y = 0;
int list_w = 0;
int list_h = 0;

int dbl_click_time = 0;
int dbl_click_idx = -1;

int fm_strlen(char *s) {
    int n = 0;
    while (s[n])
        n++;
    return n;
}

void fm_strcpy(char *dst, char *src) {
    int i = 0;
    while (src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

void fm_strcat(char *dst, char *src) {
    int d = fm_strlen(dst);
    int i = 0;
    while (src[i]) {
        dst[d + i] = src[i];
        i++;
    }
    dst[d + i] = 0;
}

int fm_strcmp(char *a, char *b) {
    while (*a && *b && *a == *b) {
        a++;
        b++;
    }
    return *a - *b;
}

char fm_tolower(char c) {
    if (c >= 'A' && c <= 'Z')
        return c + ('a' - 'A');
    return c;
}

int fm_ends_with_txt(char *name) {
    int n = fm_strlen(name);
    if (n < 4)
        return 0;
    return fm_tolower(name[n - 4]) == '.' && fm_tolower(name[n - 3]) == 't' &&
           fm_tolower(name[n - 2]) == 'x' && fm_tolower(name[n - 1]) == 't';
}

int fm_ends_with_ctxt(char *name) {
    int n = fm_strlen(name);
    if (n < 5)
        return 0;
    return fm_tolower(name[n - 5]) == '.' && fm_tolower(name[n - 4]) == 'c' &&
           fm_tolower(name[n - 3]) == 't' && fm_tolower(name[n - 2]) == 'x' &&
           fm_tolower(name[n - 1]) == 't';
}

int fm_ends_with_cc(char *name) {
    int n = fm_strlen(name);
    if (n < 3)
        return 0;
    return fm_tolower(name[n - 3]) == '.' && fm_tolower(name[n - 2]) == 'c' &&
           fm_tolower(name[n - 1]) == 'c';
}

int fm_ends_with_dd(char *name) {
    /* TempleOS-style .DD vocabulary / data files (e.g. /god/Vocab.DD) */
    int n = fm_strlen(name);
    if (n < 3)
        return 0;
    return fm_tolower(name[n - 3]) == '.' && fm_tolower(name[n - 2]) == 'd' &&
           fm_tolower(name[n - 1]) == 'd';
}

int fm_ends_with_md(char *name) {
    int n = fm_strlen(name);
    if (n < 3)
        return 0;
    return fm_tolower(name[n - 3]) == '.' && fm_tolower(name[n - 2]) == 'm' &&
           fm_tolower(name[n - 1]) == 'd';
}

int fm_ends_with_asm(char *name) {
    int n = fm_strlen(name);
    if (n < 4)
        return 0;
    return fm_tolower(name[n - 4]) == '.' && fm_tolower(name[n - 3]) == 'a' &&
           fm_tolower(name[n - 2]) == 's' && fm_tolower(name[n - 1]) == 'm';
}

void fm_itoa(int val, char *buf) {
    if (val == 0) {
        buf[0] = '0';
        buf[1] = 0;
        return;
    }

    char tmp[16];
    int i = 0;
    int neg = 0;
    if (val < 0) {
        neg = 1;
        val = -val;
    }

    while (val > 0 && i < 15) {
        tmp[i] = '0' + (val % 10);
        val = val / 10;
        i++;
    }

    int p = 0;
    if (neg) {
        buf[p] = '-';
        p++;
    }
    while (i > 0) {
        i--;
        buf[p] = tmp[i];
        p++;
    }
    buf[p] = 0;
}

void fm_size_str(int size, char *buf) {
    if (size < 1024) {
        fm_itoa(size, buf);
        fm_strcat(buf, " B");
    } else if (size < 1024 * 1024) {
        fm_itoa(size / 1024, buf);
        fm_strcat(buf, " KB");
    } else {
        fm_itoa(size / (1024 * 1024), buf);
        fm_strcat(buf, " MB");
    }
}

int fm_build_path(char *out, char *dir, char *name) {
    int len = fm_strlen(dir);
    int separator = len > 0 && dir[len - 1] != '/';
    if (len + separator + fm_strlen(name) >= FM_MAX_PATH)
        return 0;
    fm_strcpy(out, dir);
    if (separator)
        out[len++] = '/';
    fm_strcpy(out + len, name);
    return 1;
}

int fm_valid_name(char *name) {
    if (!name[0] || fm_strcmp(name, ".") == 0 || fm_strcmp(name, "..") == 0)
        return 0;
    for (int i = 0; name[i]; i++) {
        if (name[i] == '/')
            return 0;
    }
    return 1;
}

int fm_delete_path_recursive(char *path, int is_dir) {
    if (!path || !path[0])
        return -1;
    if (path[0] == '/' && path[1] == 0)
        return -1;

    if (!is_dir) {
        return vfs_unlink(path);
    }

    int fd = vfs_open(path, 0);
    if (fd < 0)
        return fd;

    // vfs_dirent_t: name[128], size@128, type@132. 136 bytes total.
    char ent[136];
    int result = vfs_readdir(fd, ent);
    while (result > 0) {
        if (fm_valid_name(ent)) {
            char child[FM_MAX_PATH];
            if (!fm_build_path(child, path, ent)) {
                result = -1;
                break;
            }
            result = fm_delete_path_recursive(child, ent[132] == VFS_TYPE_DIR);
            if (result < 0)
                break;
        }
        result = vfs_readdir(fd, ent);
    }
    vfs_close(fd);
    if (result < 0)
        return result;
    return vfs_unlink(path);
}

void fm_sort_files() {
    int i = 0;
    while (i < file_count - 1) {
        int j = i + 1;
        while (j < file_count) {
            int swap = 0;
            if (files[j].is_dir && !files[i].is_dir)
                swap = 1;
            if (files[i].is_dir == files[j].is_dir) {
                if (fm_strcmp(files[i].name, files[j].name) > 0)
                    swap = 1;
            }
            if (swap) {
                struct fm_entry tmp;
                memcpy(&tmp, &files[i], sizeof(struct fm_entry));
                memcpy(&files[i], &files[j], sizeof(struct fm_entry));
                memcpy(&files[j], &tmp, sizeof(struct fm_entry));
            }
            j++;
        }
        i++;
    }
}

int fm_try_set_start_dir(char *path) {
    int fd = vfs_open(path, 0);
    if (fd < 0)
        return 0;
    vfs_close(fd);
    fm_strcpy(cwd, path);
    return 1;
}

void fm_refresh() {
    file_count = 0;
    scroll_off = 0;
    cursor_idx = 0;
    dbl_click_idx = -1;

    int fd = vfs_open(cwd, 0);
    if (fd < 0)
        return;

    // vfs_dirent_t: name[128], size@128, type@132. 136 bytes total.
    char ent[136];
    while (1) {
        int r = vfs_readdir(fd, ent);
        if (r <= 0)
            break;

        char *dname = ent;
        if (dname[0] == '.' && dname[1] == 0)
            continue;

        if (file_count >= FM_MAX_FILES)
            break;

        dname[FM_MAX_NAME - 1] = 0;
        fm_strcpy(files[file_count].name, dname);
        {
            int b0 = ((int)ent[128]) & 255;
            int b1 = ((int)ent[129]) & 255;
            int b2 = ((int)ent[130]) & 255;
            int b3 = ((int)ent[131]) & 255;
            files[file_count].size = b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
        }
        files[file_count].is_dir = ((((int)ent[132]) & 255) == VFS_TYPE_DIR) ? 1 : 0;
        files[file_count].selected = 0;
        file_count++;
    }

    vfs_close(fd);
    fm_sort_files();
}

void fm_navigate(char *path) {
    int fd = vfs_open(path, 0);
    if (fd < 0) {
        message_dialog("Cannot open directory");
        return;
    }
    vfs_close(fd);
    fm_strcpy(cwd, path);
    fm_refresh();
}

void fm_go_up() {
    if (cwd[0] == '/' && cwd[1] == 0)
        return;

    int last = -1;
    int i = 0;
    while (cwd[i]) {
        if (cwd[i] == '/')
            last = i;
        i++;
    }

    if (last <= 0) {
        cwd[0] = '/';
        cwd[1] = 0;
    } else {
        cwd[last] = 0;
    }

    fm_refresh();
}

void fm_select_all() {
    int i = 0;
    while (i < file_count) {
        files[i].selected = 1;
        i++;
    }
}

void fm_deselect_all() {
    int i = 0;
    while (i < file_count) {
        files[i].selected = 0;
        i++;
    }
}

int fm_count_selected() {
    int c = 0;
    int i = 0;
    while (i < file_count) {
        if (files[i].selected)
            c++;
        i++;
    }
    return c;
}

void fm_open_selected() {
    if (cursor_idx < 0 || cursor_idx >= file_count)
        return;

    if (fm_strcmp(files[cursor_idx].name, "..") == 0) {
        fm_go_up();
        return;
    }

    char path[FM_MAX_PATH];
    if (!fm_build_path(path, cwd, files[cursor_idx].name)) {
        message_dialog("Path is too long");
        return;
    }

    if (files[cursor_idx].is_dir) {
        fm_navigate(path);
    } else {
        if (fm_ends_with_txt(files[cursor_idx].name) || fm_ends_with_ctxt(files[cursor_idx].name) ||
            fm_ends_with_cc(files[cursor_idx].name) || fm_ends_with_dd(files[cursor_idx].name) ||
            fm_ends_with_md(files[cursor_idx].name) || fm_ends_with_asm(files[cursor_idx].name)) {
            notepad_open_file(path);
            return;
        }

        if (exec(path, files[cursor_idx].name) < 0) {
            notepad_open_file(path);
        }
    }
}

int fm_add_to_clipboard(int index) {
    if (!fm_valid_name(files[index].name))
        return 1;
    if (!fm_build_path(clip_paths[clip_count], cwd, files[index].name))
        return 0;
    clip_is_dir[clip_count] = files[index].is_dir;
    clip_count++;
    return 1;
}

void fm_copy() {
    clip_count = 0;
    clip_cut = 0;
    int skipped = 0;
    int selected = 0;
    for (int i = 0; i < file_count && clip_count < FM_CLIP_MAX; i++) {
        if (files[i].selected) {
            selected = 1;
            if (!fm_add_to_clipboard(i))
                skipped = 1;
        }
    }
    if (!selected && cursor_idx >= 0 && cursor_idx < file_count)
        skipped = !fm_add_to_clipboard(cursor_idx);
    if (skipped)
        message_dialog("Some paths are too long to copy");
}

void fm_cut() {
    fm_copy();
    clip_cut = clip_count > 0;
}

void fm_paste() {
    if (clip_count <= 0)
        return;

    int failed = 0;
    int folders = 0;
    int remaining = 0;
    int changed = 0;
    for (int i = 0; i < clip_count; i++) {
        char *src = clip_paths[i];
        char *name = src;
        for (char *p = src; *p; p++) {
            if (*p == '/')
                name = p + 1;
        }

        char dst[FM_MAX_PATH];
        int result = -1;
        if (clip_is_dir[i]) {
            /* VFS rename and copy only handle files. Preserve the folder. */
            folders = 1;
        } else if (fm_build_path(dst, cwd, name) && fm_strcmp(src, dst) != 0) {
            if (clip_cut)
                result = vfs_rename(src, dst);
            else
                result = vfs_copy_file(src, dst);
        }

        if (result >= 0) {
            changed = 1;
        } else {
            failed = 1;
            if (clip_cut) {
                if (remaining != i) {
                    fm_strcpy(clip_paths[remaining], src);
                    clip_is_dir[remaining] = clip_is_dir[i];
                }
                remaining++;
            }
        }
    }
    if (clip_cut) {
        clip_count = remaining;
        clip_cut = remaining > 0;
    }
    if (changed)
        fm_refresh();
    if (folders)
        message_dialog("Pasting folders is unavailable. Source folders were kept.");
    else if (failed)
        message_dialog("Some files could not be pasted");
}

void fm_delete_selected() {
    int count = fm_count_selected();
    if (count == 0 && cursor_idx >= 0 && cursor_idx < file_count) {
        files[cursor_idx].selected = 1;
        count = 1;
    }
    if (count == 0)
        return;

    char msg[64];
    fm_strcpy(msg, "Delete ");
    char num[8];
    fm_itoa(count, num);
    fm_strcat(msg, num);
    fm_strcat(msg, " item(s)?");

    if (!confirm_dialog(msg))
        return;

    int failed = 0;
    for (int i = 0; i < file_count; i++) {
        if (files[i].selected && fm_valid_name(files[i].name)) {
            char path[FM_MAX_PATH];
            if (!fm_build_path(path, cwd, files[i].name) ||
                fm_delete_path_recursive(path, files[i].is_dir) < 0)
                failed = 1;
        }
    }
    fm_refresh();
    if (failed)
        message_dialog("Some items could not be deleted");
}

void fm_rename_item() {
    if (cursor_idx < 0 || cursor_idx >= file_count || !fm_valid_name(files[cursor_idx].name))
        return;

    char new_name[FM_MAX_NAME];
    char prompt[FM_MAX_NAME + 8];
    fm_strcpy(prompt, "Rename: ");
    fm_strcat(prompt, files[cursor_idx].name);
    if (input_dialog(prompt, new_name, FM_MAX_NAME)) {
        char old_path[FM_MAX_PATH];
        char new_path[FM_MAX_PATH];
        if (!fm_valid_name(new_name) || !fm_build_path(old_path, cwd, files[cursor_idx].name) ||
            !fm_build_path(new_path, cwd, new_name) || vfs_rename(old_path, new_path) < 0) {
            message_dialog("Cannot rename item");
            return;
        }
        fm_refresh();
    }
}

void fm_new_folder() {
    char name[FM_MAX_NAME];
    if (input_dialog("New folder name:", name, FM_MAX_NAME)) {
        char path[FM_MAX_PATH];
        if (!fm_valid_name(name) || !fm_build_path(path, cwd, name) || vfs_mkdir(path) < 0) {
            message_dialog("Cannot create folder");
            return;
        }
        fm_refresh();
    }
}

void draw_folder_icon(int ox, int oy, int x, int y) {
    gfx2d_rect_fill(ox + x, oy + y, 7, 3, COL_ICON_DIR);
    gfx2d_rect_fill(ox + x, oy + y + 3, 14, 9, COL_ICON_DIR);
    gfx2d_rect(ox + x, oy + y + 3, 14, 9, COL_TEXT);
    gfx2d_hline(ox + x, oy + y, 7, COL_TEXT);
    gfx2d_vline(ox + x, oy + y, 3, COL_TEXT);
    gfx2d_vline(ox + x + 7, oy + y, 3, COL_TEXT);
}

void draw_file_icon(int ox, int oy, int x, int y, int bg_col) {
    gfx2d_rect_fill(ox + x + 1, oy + y, 10, 13, bg_col);
    gfx2d_rect(ox + x + 1, oy + y, 10, 13, COL_TEXT);
    gfx2d_line(ox + x + 8, oy + y, ox + x + 11, oy + y + 3, COL_TEXT);
    gfx2d_hline(ox + x + 3, oy + y + 4, 5, COL_ICON_FIL);
    gfx2d_hline(ox + x + 3, oy + y + 6, 6, COL_ICON_FIL);
    gfx2d_hline(ox + x + 3, oy + y + 8, 4, COL_ICON_FIL);
}

char *fm_toolbar_labels[8];
int fm_toolbar_widths[8] = {26, 50, 50, 46, 54, 46, 60, 62};

int fm_toolbar_hit(int mx, int my) {
    if (my < 2 || my >= FM_TOOLBAR_H - 2)
        return -1;
    int x = 4;
    for (int i = 0; i < 8; i++) {
        int width = fm_toolbar_widths[i];
        if (mx >= x && mx < x + width)
            return i;
        x += width + 4;
    }
    return -1;
}

void fm_run_toolbar_action(int button) {
    switch (button) {
        case 0: fm_go_up(); break;
        case 1: fm_new_folder(); break;
        case 2: fm_copy(); break;
        case 3: fm_cut(); break;
        case 4: fm_paste(); break;
        case 5: fm_delete_selected(); break;
        case 6: fm_rename_item(); break;
        case 7: fm_refresh(); break;
    }
}

void fm_draw_toolbar(int ox, int oy, int cw, int mx, int my) {
    gfx2d_rect_fill(ox, oy, cw, FM_TOOLBAR_H, COL_TOOLBAR);
    gfx2d_hline(ox, oy + FM_TOOLBAR_H - 1, cw, COL_BORDER);
    int hover = fm_toolbar_hit(mx, my);
    int x = 4;
    int h = FM_TOOLBAR_H - 4;
    for (int i = 0; i < 8; i++) {
        int width = fm_toolbar_widths[i];
        if (i == hover) {
            gfx2d_rect_fill(ox + x, oy + 2, width, h, COL_HOVER);
            gfx2d_rect(ox + x, oy + 2, width, h, COL_BORDER);
        }
        gfx2d_text(ox + x + 4, oy + 7, fm_toolbar_labels[i], COL_BLACK, 1);
        x += width + 4;
    }
}

int fm_visible_rows() {
    if (list_h <= FM_ITEM_H)
        return 0;
    return (list_h - FM_ITEM_H) / FM_ITEM_H;
}

void fm_scroll_by(int rows) {
    int max_offset = file_count - fm_visible_rows();
    if (max_offset < 0)
        max_offset = 0;
    scroll_off += rows;
    if (scroll_off < 0)
        scroll_off = 0;
    if (scroll_off > max_offset)
        scroll_off = max_offset;
}

int fm_row_at(int mx, int my) {
    int y = my - list_y - FM_ITEM_H;
    if (mx < list_x || mx >= list_x + list_w || y < 0 || y >= fm_visible_rows() * FM_ITEM_H)
        return -1;
    int index = scroll_off + y / FM_ITEM_H;
    return index < file_count ? index : -1;
}

void fm_draw_list(int ox, int oy) {
    if (list_h < FM_ITEM_H)
        return;

    int hy = list_y;
    gfx2d_rect_fill(ox + list_x, oy + hy, list_w, FM_ITEM_H, COL_HEADER);
    gfx2d_hline(ox + list_x, oy + hy + FM_ITEM_H - 1, list_w, COL_BORDER);
    gfx2d_text(ox + list_x + FM_COL_ICON_W + 2, oy + hy + 2, "Name", COL_BLACK, 1);
    gfx2d_text(ox + list_x + FM_COL_ICON_W + FM_COL_NAME_W + 4, oy + hy + 2, "Size", COL_BLACK, 1);
    gfx2d_text(ox + list_x + FM_COL_ICON_W + FM_COL_NAME_W + FM_COL_SIZE_W + 4, oy + hy + 2, "Type",
               COL_BLACK, 1);

    int items_y = list_y + FM_ITEM_H;
    int items_h = list_h - FM_ITEM_H;
    int items_visible = fm_visible_rows();
    if (items_visible == 0)
        return;

    gfx2d_rect_fill(ox + list_x, oy + items_y, list_w, items_h, COL_LIST_BG);

    int row = 0;
    while (row < items_visible && (scroll_off + row) < file_count) {
        int idx = scroll_off + row;
        int iy = items_y + row * FM_ITEM_H;
        int row_bg = COL_LIST_BG;

        if (files[idx].selected) {
            gfx2d_rect_fill(ox + list_x, oy + iy, list_w, FM_ITEM_H, COL_SELECT);
            row_bg = COL_SELECT;
        } else if (idx == cursor_idx) {
            gfx2d_rect_fill(ox + list_x, oy + iy, list_w, FM_ITEM_H, COL_HOVER);
            row_bg = COL_HOVER;
        }

        if (files[idx].is_dir)
            draw_folder_icon(ox, oy, list_x + 4, iy + 1);
        else
            draw_file_icon(ox, oy, list_x + 4, iy + 1, row_bg);

        gfx2d_text(ox + list_x + FM_COL_ICON_W + 2, oy + iy + 2, files[idx].name, COL_BLACK, 1);

        if (!files[idx].is_dir) {
            char sbuf[16];
            fm_size_str(files[idx].size, sbuf);
            gfx2d_text(ox + list_x + FM_COL_ICON_W + FM_COL_NAME_W + 4, oy + iy + 2, sbuf, COL_TEXT,
                       1);
        } else {
            gfx2d_text(ox + list_x + FM_COL_ICON_W + FM_COL_NAME_W + 4, oy + iy + 2, "<DIR>",
                       COL_TEXT, 1);
        }

        char *ext = files[idx].is_dir ? "Folder" : "File";
        gfx2d_text(ox + list_x + FM_COL_ICON_W + FM_COL_NAME_W + FM_COL_SIZE_W + 4, oy + iy + 2,
                   ext, COL_TEXT, 1);

        row++;
    }

    gfx2d_rect(ox + list_x, oy + items_y, list_w, items_h, COL_BORDER);

    int sb_x = list_x + list_w;
    int sb_h = items_h;
    gfx2d_rect_fill(ox + sb_x, oy + items_y, FM_SCROLLBAR_W, sb_h, COL_BG);
    gfx2d_rect(ox + sb_x, oy + items_y, FM_SCROLLBAR_W, sb_h, COL_BORDER);
    if (file_count > items_visible) {
        int thumb_h = (items_visible * sb_h) / file_count;
        if (thumb_h < 12)
            thumb_h = 12;
        int thumb_y = items_y + (scroll_off * (sb_h - thumb_h)) / (file_count - items_visible);
        gfx2d_rect_fill(ox + sb_x + 1, oy + thumb_y, FM_SCROLLBAR_W - 2, thumb_h, COL_BORDER);
    }
}

void fm_render(int ox, int oy, int cw, int ch, int mx, int my) {
    gfx2d_rect_fill(ox, oy, cw, ch, COL_BG);
    fm_draw_toolbar(ox, oy, cw, mx, my);

    int ay = FM_TOOLBAR_H;
    gfx2d_rect_fill(ox, oy + ay, cw, FM_ADDR_H, COL_WHITE);
    gfx2d_rect(ox, oy + ay, cw, FM_ADDR_H, COL_BORDER);
    gfx2d_text(ox + 6, oy + ay + 4, cwd, COL_BLACK, 1);
    fm_draw_list(ox, oy);

    if (ch < FM_STATUSBAR_H)
        return;
    int sy = ch - FM_STATUSBAR_H;
    gfx2d_rect_fill(ox, oy + sy, cw, FM_STATUSBAR_H, COL_TOOLBAR);
    gfx2d_hline(ox, oy + sy, cw, COL_BORDER);

    char status[80];
    fm_itoa(file_count, status);
    fm_strcat(status, " items");
    int sel = fm_count_selected();
    if (sel > 0) {
        fm_strcat(status, " | ");
        char s2[8];
        fm_itoa(sel, s2);
        fm_strcat(status, s2);
        fm_strcat(status, " selected");
    }
    gfx2d_text(ox + 6, oy + sy + 3, status, COL_TEXT, 1);
}

void fm_context_menu(int mx, int my) {
    char *items[8];
    items[0] = "Open";
    items[1] = "Copy";
    items[2] = "Cut";
    items[3] = "Paste";
    items[4] = "Delete";
    items[5] = "Rename";
    items[6] = "New Folder";
    items[7] = "Refresh";

    int choice = popup_menu(mx, my, (void *)items, 8);
    if (choice == 0)
        fm_open_selected();
    if (choice == 1)
        fm_copy();
    if (choice == 2)
        fm_cut();
    if (choice == 3)
        fm_paste();
    if (choice == 4)
        fm_delete_selected();
    if (choice == 5)
        fm_rename_item();
    if (choice == 6)
        fm_new_folder();
    if (choice == 7)
        fm_refresh();
}

void fm_handle_left_click(int mx, int my) {
    int button = fm_toolbar_hit(mx, my);
    if (button >= 0) {
        dbl_click_idx = -1;
        fm_run_toolbar_action(button);
        return;
    }

    int index = fm_row_at(mx, my);
    if (index >= 0) {
        int now = uptime_ms();
        int elapsed = now - dbl_click_time;
        cursor_idx = index;
        if (index == dbl_click_idx && elapsed >= 0 && elapsed < 700) {
            dbl_click_idx = -1;
            fm_open_selected();
        } else {
            fm_deselect_all();
            files[index].selected = 1;
            dbl_click_idx = index;
            dbl_click_time = now;
        }
        return;
    }

    dbl_click_idx = -1;
    int items_y = list_y + FM_ITEM_H;
    int items_h = list_h - FM_ITEM_H;
    int visible = fm_visible_rows();
    if (visible > 0 && mx >= list_x + list_w && my >= items_y && my < items_y + items_h) {
        if (my < items_y + items_h / 2)
            fm_scroll_by(-visible);
        else
            fm_scroll_by(visible);
    }
}

void fm_handle_right_click(int mx, int my, int screen_x, int screen_y) {
    dbl_click_idx = -1;
    int index = fm_row_at(mx, my);
    if (index >= 0) {
        cursor_idx = index;
        if (!files[index].selected) {
            fm_deselect_all();
            files[index].selected = 1;
        }
    }
    fm_context_menu(screen_x, screen_y);
}

void fm_handle_key(int key) {
    int sc = (key >> 8) & 255;
    int chv = key & 255;

    if (chv == 27)
        should_close = 1;
    if (chv == 13 || chv == 10)
        fm_open_selected();
    if (chv == 8)
        fm_go_up();
    if (chv == 3)
        fm_copy();
    if (chv == 24)
        fm_cut();
    if (chv == 22)
        fm_paste();
    if (chv == 1)
        fm_select_all();
    if (chv == 127)
        fm_delete_selected();
    if (sc == 72 && cursor_idx > 0)
        cursor_idx--;
    if (sc == 80 && cursor_idx + 1 < file_count)
        cursor_idx++;
}

void main() {
    should_close = 0;
    file_count = 0;
    scroll_off = 0;
    cursor_idx = 0;
    clip_count = 0;
    clip_cut = 0;
    fm_toolbar_labels[0] = "<-";
    fm_toolbar_labels[1] = "New";
    fm_toolbar_labels[2] = "Copy";
    fm_toolbar_labels[3] = "Cut";
    fm_toolbar_labels[4] = "Paste";
    fm_toolbar_labels[5] = "Del";
    fm_toolbar_labels[6] = "Rename";
    fm_toolbar_labels[7] = "Refresh";

    char *start = get_cwd();
    if (start != 0 && start[0] != 0) {
        fm_strcpy(cwd, start);
    } else {
        cwd[0] = '/';
        cwd[1] = 0;
    }

    if (cwd[0] == '/' && cwd[1] == 0) {
        if (!fm_try_set_start_dir("/home")) {
            if (!fm_try_set_start_dir("/bin")) {
                if (!fm_try_set_start_dir("/docs")) {
                    if (!fm_try_set_start_dir("/cupidos-txt")) {
                        if (!fm_try_set_start_dir("/demos")) {
                            cwd[0] = '/';
                            cwd[1] = 0;
                        }
                    }
                }
            }
        }
    }

    win = gui_win_create("CupidFM", 80, 50, 520, 360);
    if (win == -1) {
        message_dialog("CupidFM: failed to create window");
        return;
    }

    fm_refresh();

    if (file_count == 0 && cwd[0] == '/' && cwd[1] == 0) {
        if (fm_try_set_start_dir("/home") || fm_try_set_start_dir("/bin") ||
            fm_try_set_start_dir("/docs") || fm_try_set_start_dir("/cupidos-txt") ||
            fm_try_set_start_dir("/demos")) {
            fm_refresh();
        }
    }

    int prev_buttons = mouse_buttons();
    int previous_hover = -1;
    int redraw = 1;

    while (gui_win_is_open(win) && !should_close) {
        if (!gui_win_can_draw(win)) {
            redraw = 1;
            yield();
            continue;
        }

        int screen_x = gui_win_content_x(win);
        int screen_y = gui_win_content_y(win);
        int cw = gui_win_content_w(win);
        int ch = gui_win_content_h(win);
        int width = cw - FM_SCROLLBAR_W;
        int height = ch - FM_TOOLBAR_H - FM_ADDR_H - FM_STATUSBAR_H;
        if (list_w != width || list_h != height) {
            list_x = 0;
            list_y = FM_TOOLBAR_H + FM_ADDR_H;
            list_w = width;
            list_h = height;
            fm_scroll_by(0);
            redraw = 1;
        }

        int key = gui_win_poll_key(win);
        while (key != -1 && !should_close) {
            fm_handle_key(key);
            redraw = 1;
            key = gui_win_poll_key(win);
        }
        if (should_close)
            break;

        int mx = mouse_x();
        int my = mouse_y();
        int btns = mouse_buttons();
        int pressed = btns & ~prev_buttons;
        prev_buttons = btns;
        int lmx = mx - screen_x;
        int lmy = my - screen_y;
        int in_content = lmx >= 0 && lmx < cw && lmy >= 0 && lmy < ch;
        int hover = in_content ? fm_toolbar_hit(lmx, lmy) : -1;
        if (hover != previous_hover) {
            previous_hover = hover;
            redraw = 1;
        }

        /* Handle commands before painting so dialogs can draw to the desktop. */
        if (in_content) {
            if (pressed & 1)
                fm_handle_left_click(lmx, lmy);
            else if (pressed & 2)
                fm_handle_right_click(lmx, lmy, mx, my);
            if (pressed & 3) {
                prev_buttons = mouse_buttons();
                redraw = 1;
            }
            int wheel = mouse_scroll();
            if (wheel && fm_visible_rows() > 0) {
                fm_scroll_by(wheel * 3);
                redraw = 1;
            }
        } else if (pressed & 3) {
            dbl_click_idx = -1;
        }

        /* Keep polling input without presenting an unchanged window. */
        if (redraw && gui_win_begin_paint(win) == 0) {
            fm_render(0, 0, cw, ch, lmx, lmy);
            gui_win_end_paint(win);
            gui_win_present(win);
            redraw = 0;
        }
        yield();
    }

    if (win != -1) {
        gui_win_close(win);
        win = -1;
    }
}
