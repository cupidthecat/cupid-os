/**
 * @file ui.cc
 * @brief Draw common user interface elements.
 *
 * Window and control rendering share frames, text fields, title bars and
 * scrollbar geometry. The file picker uses the same layout for drawing
 * and hit testing.
 */

#include "ui.h"
#include "font_8x8.h"
#include "gfx2d.h"
#include "graphics.h"
#include "gui_themes.h"
#include "string.h"
#include "vga.h"

static int ui_channel(uint32_t color, int shift) {
    return (int)((color >> shift) & 0xFFu);
}

static uint32_t ui_titlebar_text_color(uint32_t preferred, uint32_t start, uint32_t end) {
    int br = (ui_channel(start, 16) + ui_channel(end, 16)) / 2;
    int bg = (ui_channel(start, 8) + ui_channel(end, 8)) / 2;
    int bb = (ui_channel(start, 0) + ui_channel(end, 0)) / 2;
    int brightness = br * 30 + bg * 59 + bb * 11;

    (void)preferred;
    return brightness < 14000 ? 0x00FFFFFFu : 0x00000000u;
}

static void ui_draw_3d_frame(ui_rect_t r, bool raised) {
    const ui_theme_t *theme = ui_theme_get();
    uint32_t light = theme->button_highlight;
    uint32_t dark = theme->button_shadow;

    if (!raised) {
        uint32_t tmp = light;
        light = dark;
        dark = tmp;
    }

    gfx_draw_hline(r.x, r.y, r.w, light);
    gfx_draw_vline(r.x, r.y, r.h, light);
    gfx_draw_hline(r.x, (int16_t)(r.y + (int16_t)r.h - 1), r.w, dark);
    gfx_draw_vline((int16_t)(r.x + (int16_t)r.w - 1), r.y, r.h, dark);
}

/*
 *  Constructors / layout helpers
 */

ui_rect_t ui_rect(int16_t x, int16_t y, uint16_t w, uint16_t h) {
    ui_rect_t r;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return r;
}

ui_rect_t ui_pad(ui_rect_t r, int16_t pad) {
    ui_rect_t o;
    o.x = (int16_t)(r.x + pad);
    o.y = (int16_t)(r.y + pad);
    o.w = (r.w > (uint16_t)(pad * 2)) ? (uint16_t)(r.w - (uint16_t)(pad * 2)) : 0;
    o.h = (r.h > (uint16_t)(pad * 2)) ? (uint16_t)(r.h - (uint16_t)(pad * 2)) : 0;
    return o;
}

ui_rect_t ui_pad_xy(ui_rect_t r, int16_t px, int16_t py) {
    ui_rect_t o;
    o.x = (int16_t)(r.x + px);
    o.y = (int16_t)(r.y + py);
    o.w = (r.w > (uint16_t)(px * 2)) ? (uint16_t)(r.w - (uint16_t)(px * 2)) : 0;
    o.h = (r.h > (uint16_t)(py * 2)) ? (uint16_t)(r.h - (uint16_t)(py * 2)) : 0;
    return o;
}

ui_rect_t ui_center(ui_rect_t outer, uint16_t cw, uint16_t ch) {
    ui_rect_t o;
    o.x = (int16_t)(outer.x + (int16_t)((outer.w - cw) / 2));
    o.y = (int16_t)(outer.y + (int16_t)((outer.h - ch) / 2));
    o.w = cw;
    o.h = ch;
    return o;
}

ui_rect_t ui_cut_top(ui_rect_t *r, uint16_t height) {
    ui_rect_t slice;
    slice.x = r->x;
    slice.y = r->y;
    slice.w = r->w;
    slice.h = (height > r->h) ? r->h : height;
    r->y = (int16_t)(r->y + (int16_t)slice.h);
    r->h = (uint16_t)(r->h - slice.h);
    return slice;
}

ui_rect_t ui_cut_bottom(ui_rect_t *r, uint16_t height) {
    ui_rect_t slice;
    uint16_t sh = (height > r->h) ? r->h : height;
    slice.x = r->x;
    slice.y = (int16_t)(r->y + (int16_t)(r->h - sh));
    slice.w = r->w;
    slice.h = sh;
    r->h = (uint16_t)(r->h - sh);
    return slice;
}

ui_rect_t ui_cut_left(ui_rect_t *r, uint16_t width) {
    ui_rect_t slice;
    uint16_t sw = (width > r->w) ? r->w : width;
    slice.x = r->x;
    slice.y = r->y;
    slice.w = sw;
    slice.h = r->h;
    r->x = (int16_t)(r->x + (int16_t)sw);
    r->w = (uint16_t)(r->w - sw);
    return slice;
}

ui_rect_t ui_cut_right(ui_rect_t *r, uint16_t width) {
    ui_rect_t slice;
    uint16_t sw = (width > r->w) ? r->w : width;
    slice.x = (int16_t)(r->x + (int16_t)(r->w - sw));
    slice.y = r->y;
    slice.w = sw;
    slice.h = r->h;
    r->w = (uint16_t)(r->w - sw);
    return slice;
}

/*
 *  Hit testing
 */

bool ui_contains(ui_rect_t r, int16_t px, int16_t py) {
    return px >= r.x && px < (int16_t)(r.x + (int16_t)r.w) && py >= r.y &&
           py < (int16_t)(r.y + (int16_t)r.h);
}

/*
 *  Drawing: low-level
 */

void ui_draw_shadow(ui_rect_t r, uint32_t color, int16_t offset) {
    gfx_fill_rect((int16_t)(r.x + offset), (int16_t)(r.y + offset), r.w, r.h, color);
}

void ui_draw_panel(ui_rect_t r, uint32_t bg, bool border_3d, bool raised) {
    const ui_theme_t *theme = ui_theme_get();
    if (bg == 0) {
        bg = theme->window_bg;
    }
    gfx_fill_rect(r.x, r.y, r.w, r.h, bg);
    if (border_3d) {
        ui_draw_3d_frame(r, raised);
    } else {
        gfx_draw_rect(r.x, r.y, r.w, r.h, theme->window_border);
    }
}

/*
 *  Drawing: composite widgets
 */

/* Button */

void ui_draw_button(ui_rect_t r, const char *label, bool focused) {
    const ui_theme_t *theme = ui_theme_get();
    /* Background + 3D raised edge */
    ui_draw_panel(r, theme->button_face, true, true);

    /* Focus ring (black outline) */
    if (focused) {
        gfx_draw_rect((int16_t)(r.x - 1), (int16_t)(r.y - 1), (uint16_t)(r.w + 2),
                      (uint16_t)(r.h + 2), theme->accent_primary);
    }

    /* Auto-center label text */
    uint16_t tw = gfx_text_width(label);
    int16_t tx = (int16_t)(r.x + (int16_t)((r.w - tw) / 2));
    int16_t ty = (int16_t)(r.y + (int16_t)((r.h - (uint16_t)FONT_H) / 2));
    gfx_draw_text(tx, ty, label, theme->button_text);
}

/* Label */

void ui_draw_label(ui_rect_t r, const char *text, uint32_t color, ui_align_t align) {
    uint16_t tw = gfx_text_width(text);
    int16_t tx;

    switch (align) {
        case UI_ALIGN_CENTER:
            tx = (int16_t)(r.x + (int16_t)((r.w - tw) / 2));
            break;
        case UI_ALIGN_RIGHT:
            tx = (int16_t)(r.x + (int16_t)r.w - (int16_t)tw);
            break;
        default: /* UI_ALIGN_LEFT */
            tx = r.x;
            break;
    }

    /* Vertically center */
    int16_t ty = (int16_t)(r.y + (int16_t)((r.h - (uint16_t)FONT_H) / 2));
    gfx_draw_text(tx, ty, text, color);
}

/* Text field (sunken input box) */

void ui_draw_textfield(ui_rect_t r, const char *text, int cursor_pos) {
    const ui_theme_t *theme = ui_theme_get();
    /* Sunken background */
    ui_draw_panel(r, theme->input_bg, true, false);

    /* Text with 2px left padding, vertically centered (clipped to box width) */
    int16_t tx = (int16_t)(r.x + 2);
    int16_t ty = (int16_t)(r.y + (int16_t)((r.h - (uint16_t)FONT_H) / 2));
    int max_chars = ((int)r.w - 4) / FONT_W;
    if (max_chars < 1)
        max_chars = 1;

    char visible[128];
    int vis_len = 0;
    int text_len = (int)strlen(text);
    int start = 0;

    if (text_len > max_chars) {
        if (max_chars >= 4) {
            visible[0] = '.';
            visible[1] = '.';
            visible[2] = '.';
            start = text_len - (max_chars - 3);
            if (start < 0)
                start = 0;
            vis_len = 3;
            while (text[start] && vis_len < max_chars && vis_len < 127) {
                visible[vis_len++] = text[start++];
            }
        } else {
            start = text_len - max_chars;
            if (start < 0)
                start = 0;
            while (text[start] && vis_len < max_chars && vis_len < 127) {
                visible[vis_len++] = text[start++];
            }
        }
    } else {
        while (text[vis_len] && vis_len < max_chars && vis_len < 127)
            vis_len++;
        for (int i = 0; i < vis_len; i++)
            visible[i] = text[i];
    }
    visible[vis_len] = '\0';

    gfx_draw_text(tx, ty, visible, theme->input_text);

    /* Blinking cursor */
    if (cursor_pos >= 0) {
        int rel_cursor = cursor_pos - start;
        if (text_len > max_chars && max_chars >= 4)
            rel_cursor += 3;
        if (rel_cursor < 0)
            rel_cursor = 0;
        if (rel_cursor > vis_len)
            rel_cursor = vis_len;
        int16_t cx = (int16_t)(tx + (int16_t)(rel_cursor * FONT_W));
        int16_t max_x = (int16_t)(r.x + (int16_t)r.w - 2);
        if (cx < max_x) {
            gfx_draw_vline(cx, (int16_t)(r.y + 2), (uint16_t)(r.h - 4), theme->input_text);
        }
    }
}

/* Title bar */

void ui_draw_titlebar(ui_rect_t r, const char *title, bool focused) {
    const ui_theme_t *theme = ui_theme_get();
    uint32_t start = focused ? theme->titlebar_active_start : theme->titlebar_inactive_start;
    uint32_t end = focused ? theme->titlebar_active_end : theme->titlebar_inactive_end;
    uint32_t text = ui_titlebar_text_color(theme->titlebar_text, start, end);
    gfx2d_gradient_h(r.x, r.y, r.w, r.h, start, end);

    /* Left-aligned text with 3px padding, vertically centered */
    int16_t tx = (int16_t)(r.x + 3);
    int16_t ty = (int16_t)(r.y + (int16_t)((r.h - (uint16_t)FONT_H) / 2));
    gfx_draw_text(tx, ty, title, text);
}

/* Vertical scrollbar */

void ui_draw_vscrollbar(ui_rect_t r, int total, int visible, int offset) {
    const ui_theme_t *theme = ui_theme_get();
    int rw = (int)r.w;
    int rh = (int)r.h;

    /* Track background */
    gfx_fill_rect(r.x, r.y, r.w, r.h, theme->menu_separator);

    /* Up arrow button */
    ui_rect_t up_btn = ui_rect(r.x, r.y, r.w, r.w);
    ui_draw_panel(up_btn, theme->button_face, true, true);
    gfx_draw_char((int16_t)(r.x + 2), (int16_t)(r.y + 2), '^', theme->button_text);

    /* Down arrow button */
    ui_rect_t dn_btn = ui_rect(r.x, (int16_t)(r.y + (int16_t)r.h - (int16_t)r.w), r.w, r.w);
    ui_draw_panel(dn_btn, theme->button_face, true, true);
    gfx_draw_char((int16_t)(dn_btn.x + 2), (int16_t)(dn_btn.y + 2), 'v', theme->button_text);

    /* Thumb (only if content overflows) */
    int track_h = rh - 2 * rw;
    if (track_h > 4 && total > visible && visible > 0) {
        int thumb_h = (track_h * visible) / total;
        if (thumb_h < 8)
            thumb_h = 8;
        if (thumb_h > track_h)
            thumb_h = track_h;

        int thumb_max = track_h - thumb_h;
        int thumb_off = 0;
        int max_scroll = total - visible;
        if (max_scroll > 0) {
            thumb_off = (offset * thumb_max) / max_scroll;
        }

        int16_t thumb_y = (int16_t)(r.y + (int16_t)r.w + (int16_t)thumb_off);
        ui_rect_t thumb =
            ui_rect((int16_t)(r.x + 1), thumb_y, (uint16_t)(rw - 2), (uint16_t)thumb_h);
        ui_draw_panel(thumb, theme->button_face, true, true);
    }
}

/* Vertical scrollbar hit test */

int ui_vscrollbar_hit(ui_rect_t r, int16_t mx, int16_t my, bool *page) {
    if (!ui_contains(r, mx, my))
        return 0;

    if (page)
        *page = false;

    int rw = (int)r.w;
    int ry = (int)r.y;
    int rh = (int)r.h;

    /* Up arrow area */
    if (my < (int16_t)(ry + rw)) {
        return -1;
    }

    /* Down arrow area */
    if (my >= (int16_t)(ry + rh - rw)) {
        return 1;
    }

    /* Track area - page scroll */
    if (page)
        *page = true;
    int mid = ry + rh / 2;
    return (my < (int16_t)mid) ? -1 : 1;
}

fdlg_layout_t ui_file_dialog_layout(const struct gfx2d_file_dialog *dlg) {
    fdlg_layout_t L;
    int16_t dx = (int16_t)(((int)dlg->viewport_w - FDLG_W) / 2);
    int16_t dy = (int16_t)(((int)dlg->viewport_h - FDLG_H) / 2);

    L.dialog = ui_rect(dx, dy, FDLG_W, FDLG_H);

    /* Title bar */
    L.titlebar = ui_rect((int16_t)(dx + 3), (int16_t)(dy + 3), (uint16_t)(FDLG_W - 6), 20);

    /* Current path row */
    L.path_row = ui_rect((int16_t)(dx + 10), (int16_t)(dy + 28), (uint16_t)(FDLG_W - 20), 10);

    /* File list + scrollbar sunken area */
    int16_t list_x = (int16_t)(dx + 10);
    int16_t list_y = (int16_t)(dy + 40);
    uint16_t list_inner_w = (uint16_t)(FDLG_W - 20 - FDLG_SCROLLBAR_W);

    L.list_area = ui_rect(list_x, list_y, (uint16_t)(FDLG_W - 20), FDLG_LIST_H);
    L.list = ui_rect(list_x, list_y, list_inner_w, FDLG_LIST_H);
    L.scrollbar = ui_rect((int16_t)(list_x + (int16_t)list_inner_w), (int16_t)(list_y + 1),
                          FDLG_SCROLLBAR_W, (uint16_t)(FDLG_LIST_H - 2));

    /* Items area (below column header row) */
    L.items_y = (int)list_y + FDLG_ITEM_H + 1;
    L.items_h = FDLG_LIST_H - FDLG_ITEM_H - 2;
    L.items_visible = L.items_h / FDLG_ITEM_H;
    if (L.items_visible < 1)
        L.items_visible = 1;

    /* Input row */
    int16_t row_y = (int16_t)(dy + 40 + FDLG_LIST_H + 14);
    L.input_label = ui_rect((int16_t)(dx + 10), row_y, 40, 20);
    L.input_field = ui_rect((int16_t)(dx + 50), row_y, (uint16_t)(FDLG_W - 60 - 140), 20);

    /* Buttons (right side) */
    int16_t btn_y = row_y;
    L.ok_btn = ui_rect((int16_t)(dx + FDLG_W - 140), btn_y, FDLG_BTN_W, FDLG_BTN_H);
    L.cancel_btn = ui_rect((int16_t)(dx + FDLG_W - 70), btn_y, FDLG_BTN_W, FDLG_BTN_H);

    /* Status text (own bottom line) */
    int16_t status_x = (int16_t)(dx + 10);
    int16_t status_y = (int16_t)(dy + FDLG_H - 14);
    L.status = ui_rect(status_x, status_y, (uint16_t)(FDLG_W - 20), 10);

    return L;
}

static int fdlg_itoa(char *buf, uint32_t val) {
    if (val == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return 1;
    }
    char tmp[12];
    int ti = 0;
    while (val > 0) {
        tmp[ti++] = (char)('0' + (val % 10));
        val /= 10;
    }
    int sp = 0;
    for (int j = ti - 1; j >= 0; j--)
        buf[sp++] = tmp[j];
    buf[sp] = '\0';
    return sp;
}

void ui_draw_file_dialog(const struct gfx2d_file_dialog *dlg) {
    fdlg_layout_t L = ui_file_dialog_layout(dlg);

    /* Drop shadow + dialog panel */
    ui_draw_shadow(L.dialog, COLOR_TEXT, 3);
    ui_draw_panel(L.dialog, COLOR_BORDER, true, true);

    /* Title bar */
    {
        char title[48];
        int ti = 0;
        const char *base = dlg->save_mode ? "Save File" : "Open File";
        while (base[ti]) {
            title[ti] = base[ti];
            ti++;
        }

        /* Show filter in title if present */
        if (dlg->filter_ext && dlg->filter_ext[0]) {
            title[ti++] = ' ';
            title[ti++] = '(';
            title[ti++] = '*';
            const char *ext = dlg->filter_ext;
            while (*ext && ti < 44)
                title[ti++] = *ext++;
            title[ti++] = ')';
        }
        title[ti] = '\0';
        gfx_fill_rect(L.titlebar.x, L.titlebar.y, L.titlebar.w, L.titlebar.h, 0x000080);
        gfx_draw_rect(L.titlebar.x, L.titlebar.y, L.titlebar.w, L.titlebar.h, COLOR_TEXT_LIGHT);
        gfx_draw_text((int16_t)(L.titlebar.x + 6), (int16_t)(L.titlebar.y + 6), title, 0xFFFFFF);
    }

    /* Current path row */
    {
        char path_disp[64];
        int pi = 0;
        while (dlg->current_path[pi] && pi < 63) {
            path_disp[pi] = dlg->current_path[pi];
            pi++;
        }
        path_disp[pi] = '\0';
        gfx_draw_text(L.path_row.x, L.path_row.y, path_disp, COLOR_BLACK);
    }

    /* File list area (sunken) */
    ui_draw_panel(L.list_area, COLOR_TEXT_LIGHT, true, false);

    /* Column header */
    gfx_fill_rect((int16_t)(L.list.x + 1), (int16_t)(L.list.y + 1), (uint16_t)(L.list.w - 1),
                  FDLG_ITEM_H, COLOR_BORDER);
    gfx_draw_text((int16_t)(L.list.x + 4), (int16_t)(L.list.y + 2), "Name", COLOR_BLACK);
    int size_col_x = (int)L.list.x + (int)L.list.w - 50;
    gfx_draw_text((int16_t)size_col_x, (int16_t)(L.list.y + 2), "Size", COLOR_BLACK);
    gfx_draw_vline((int16_t)(size_col_x - 3), (int16_t)(L.list.y + 1), FDLG_ITEM_H, COLOR_TEXT);

    /* File entries */
    for (int i = 0; i < L.items_visible; i++) {
        int fi = i + dlg->scroll_offset;
        if (fi >= dlg->file_count)
            break;
        int16_t fy = (int16_t)(L.items_y + i * FDLG_ITEM_H);
        int16_t list_bottom = (int16_t)(L.list.y + (int16_t)L.list.h - 1);
        if (fy < L.list.y || fy + FONT_H >= list_bottom)
            continue;

        /* Highlight selected row */
        if (fi == dlg->selected_index) {
            gfx_fill_rect((int16_t)(L.list.x + 1), fy, (uint16_t)(L.list.w - 1), FDLG_ITEM_H,
                          0x000080);
        }

        uint32_t tc = (fi == dlg->selected_index) ? COLOR_TEXT_LIGHT : COLOR_BLACK;

        char name_buf[40];
        {
            int name_start_x =
                (dlg->files[fi].is_directory) ? ((int)L.list.x + 28) : ((int)L.list.x + 18);
            int max_name_px = size_col_x - name_start_x - 4;
            int max_name_chars = max_name_px / FONT_W;
            if (max_name_chars < 1)
                max_name_chars = 1;
            if (max_name_chars > 35)
                max_name_chars = 35;

            int ni = 0;
            const char *src_name = dlg->files[fi].name;
            while (src_name[ni] && ni < max_name_chars) {
                name_buf[ni] = src_name[ni];
                ni++;
            }
            if (src_name[ni] && max_name_chars >= 3) {
                name_buf[max_name_chars - 3] = '.';
                name_buf[max_name_chars - 2] = '.';
                name_buf[max_name_chars - 1] = '.';
                ni = max_name_chars;
            }
            name_buf[ni] = '\0';
        }

        if (dlg->files[fi].is_directory) {
            uint32_t dir_col = (fi == dlg->selected_index) ? COLOR_TEXT_LIGHT : 0x0000AA;
            gfx_draw_text((int16_t)(L.list.x + 3), (int16_t)(fy + 1), "[D]", dir_col);
            gfx_draw_text((int16_t)(L.list.x + 28), (int16_t)(fy + 1), name_buf, tc);
            /* Show <DIR> in size column */
            gfx_draw_text((int16_t)size_col_x, (int16_t)(fy + 1), "<DIR>", tc);
        } else {
            gfx_draw_char((int16_t)(L.list.x + 3), (int16_t)(fy + 1), '|', COLOR_TEXT);
            gfx_draw_char((int16_t)(L.list.x + 8), (int16_t)(fy + 1), '=', COLOR_TEXT);
            gfx_draw_text((int16_t)(L.list.x + 18), (int16_t)(fy + 1), name_buf, tc);

            /* File size */
            char size_buf[16];
            uint32_t sz = dlg->files[fi].size;
            int sp;
            if (sz < 1024) {
                sp = fdlg_itoa(size_buf, sz);
                size_buf[sp++] = 'B';
                size_buf[sp] = '\0';
            } else {
                uint32_t kb = sz / 1024;
                sp = fdlg_itoa(size_buf, kb);
                size_buf[sp++] = 'K';
                size_buf[sp] = '\0';
            }
            gfx_draw_text((int16_t)size_col_x, (int16_t)(fy + 1), size_buf, tc);
        }
    }

    if (dlg->file_count == 0) {
        gfx_draw_text((int16_t)(L.list.x + 8), (int16_t)(L.items_y + 4), "(empty)", COLOR_TEXT);
    }

    /* Vertical scrollbar */
    ui_draw_vscrollbar(L.scrollbar, dlg->file_count, L.items_visible, dlg->scroll_offset);

    /* "File:" label + input field */
    ui_draw_label(L.input_label, "File:", COLOR_BLACK, UI_ALIGN_LEFT);
    ui_draw_textfield(L.input_field, dlg->input, dlg->input_len);

    /* OK / Cancel buttons */
    ui_draw_button(L.ok_btn, "OK", true);
    ui_draw_button(L.cancel_btn, "Cancel", true);

    /* File count status */
    {
        char count_buf[24];
        int cp = fdlg_itoa(count_buf, (uint32_t)dlg->file_count);
        strcpy(count_buf + cp, dlg->file_count == 1 ? " file" : " files");
        ui_draw_label(L.status, count_buf, COLOR_TEXT, UI_ALIGN_LEFT);
    }
}
