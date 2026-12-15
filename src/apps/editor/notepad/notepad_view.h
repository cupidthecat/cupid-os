/**
 * @file notepad_view.h
 * @brief Lay out and draw the Notepad window.
 *
 * Painting and mouse input share the same scrollbar geometry.
 */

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

void draw_text_area(int cx, int cy, int cw, int ch_h, int line_only) {
    int area_y = cy + 12;
    int area_h = ch_h - 12 - 10 - 12 - np_console_h();
    int area_w = cw - 12;
    int rows = get_rows(ch_h);
    int cols = get_cols(area_w);
    int cell = 8 * font_scale;

    int area_bg = (render_mode && is_ctxt) ? ctxt_col_bg : COL_BG;
    int first_row = 0;
    if (line_only) {
        first_row = cursor_line - scroll_y;
        if (first_row < 0 || first_row >= rows)
            return;
        gfx2d_rect_fill(cx, area_y + first_row * cell, area_w, cell, area_bg);
    } else {
        gfx2d_rect_fill(cx, area_y, area_w, area_h, area_bg);
    }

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

    int r = first_row;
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
            if (ch2 > 32)
                gfx2d_char_scaled(px, py, ch2, COL_TEXT, font_scale);
            px = px + cell;
            c = c + 1;
        }

        if (line_only)
            break;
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
