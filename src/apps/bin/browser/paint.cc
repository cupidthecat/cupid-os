/**
 * @file paint.cc
 * @brief Paint the browser view.
 *
 * Drawing combines document content with browser controls and scroll
 * indicators.
 */

int viewport_x() {
    return 0;
}

int viewport_y() {
    return ADDR_H + 1;
}

/* Carve out chrome rows: address bar (top, ADDR_H + 1px hairline) and
 * status bar (bottom, STATUS_H + 1px hairline). The extra 1px on each
 * side keeps glyph descenders from the last visible line bleeding
 * across the status-bar fill, which the user reported as the quote
 * line overlapping the bottom chrome on d1_selectors_v2.*/
int viewport_h() {
    int h = cur_ch - (ADDR_H + 1) - (STATUS_H + 1);
    if (h < 60)
        h = 60;
    return h;
}

/* §6 Render-tree paint - single traversal, decoration -> content -> children.
 * Decoration order matches Blink BoxPainter::paintBoxDecorationBackground:
 *   shadow (offset blits) -> background (rounded if border-radius) ->
 *   border (mitered to corners). Reference:
 *   blink/Source/core/paint/BoxPainter.cpp.*/

/* Clip stack for `overflow: hidden`. gfx2d_clip_set replaces (no native
 * push/pop), so we mirror the rect history in userland. The viewport-wide
 * clip from render() lives at index 0 and never pops; nested clips push on
 * entry to an OVERFLOW_HIDDEN node and pop on exit.*/
int paint_clip_x[16];
int paint_clip_y[16];
int paint_clip_w[16];
int paint_clip_h[16];
int paint_clip_top;

void paint_clip_init(int x, int y, int w, int h) {
    paint_clip_top = 0;
    paint_clip_x[0] = x;
    paint_clip_y[0] = y;
    paint_clip_w[0] = w;
    paint_clip_h[0] = h;
    gfx2d_clip_set(x, y, w, h);
}

/* Intersect (x,y,w,h) with the current top of stack and push the result.
 * gfx2d_clip_set is replaced with the intersection.*/
void paint_clip_push(int x, int y, int w, int h) {
    if (paint_clip_top + 1 >= 16)
        return;
    int px = paint_clip_x[paint_clip_top];
    int py = paint_clip_y[paint_clip_top];
    int pw = paint_clip_w[paint_clip_top];
    int ph = paint_clip_h[paint_clip_top];
    int x0 = (x > px) ? x : px;
    int y0 = (y > py) ? y : py;
    int x1 = ((x + w) < (px + pw)) ? (x + w) : (px + pw);
    int y1 = ((y + h) < (py + ph)) ? (y + h) : (py + ph);
    int nw = x1 - x0;
    if (nw < 0)
        nw = 0;
    int nh = y1 - y0;
    if (nh < 0)
        nh = 0;
    paint_clip_top++;
    paint_clip_x[paint_clip_top] = x0;
    paint_clip_y[paint_clip_top] = y0;
    paint_clip_w[paint_clip_top] = nw;
    paint_clip_h[paint_clip_top] = nh;
    gfx2d_clip_set(x0, y0, nw, nh);
}

void paint_clip_pop(void) {
    if (paint_clip_top <= 0)
        return;
    paint_clip_top--;
    gfx2d_clip_set(paint_clip_x[paint_clip_top], paint_clip_y[paint_clip_top],
                   paint_clip_w[paint_clip_top], paint_clip_h[paint_clip_top]);
}

int rt_screen_x(int n) {
    /* Walk parent chain summing x offsets; viewport_x() is the page
     * origin. rt_is_oof nodes hold absolute document-space coords (set
     * by layout_oof_one); paint stops summing the moment it crosses
     * one. `position: relative` adds cs_left as a paint-time offset
     * without reflowing (CSS 2.1 §9.4.3) - restricted to nodes with
     * a real DOM origin so anonymous wrappers and line boxes that
     * share the relative element's cs don't double-apply the shift.*/
    int x = 0;
    int cur = n;
    while (cur >= 0) {
        x += rt_x[cur];
        if (rt_is_oof[cur])
            break;
        if (rt_dom[cur] >= 0) {
            int sty = rt_style[cur];
            if (cs_position[sty] == POS_RELATIVE) {
                int pset_r = cs_pos_set[sty];
                if (pset_r & 8) {
                    x += cs_left[sty];
                } else if (pset_r & 2) {
                    x -= cs_right[sty];
                }
            }
        }
        cur = rt_parent[cur];
    }
    return x + viewport_x();
}

int rt_screen_y(int n) {
    int y = 0;
    int cur = n;
    /* Track whether the chain passes through a fixed ancestor; if so,
     * paint ignores scroll_y so a top:0 fixed nav bar sticks.*/
    int fixed_anchor = 0;
    while (cur >= 0) {
        y += rt_y[cur];
        if (rt_is_fixed[cur]) {
            fixed_anchor = 1;
            break;
        }
        if (rt_is_oof[cur])
            break;
        if (rt_dom[cur] >= 0) {
            int sty = rt_style[cur];
            if (cs_position[sty] == POS_RELATIVE) {
                int pset_r = cs_pos_set[sty];
                if (pset_r & 1) {
                    y += cs_top[sty];
                } else if (pset_r & 4) {
                    y -= cs_bottom[sty];
                }
            }
        }
        cur = rt_parent[cur];
    }
    int sub = fixed_anchor ? 0 : scroll_y;
    return y + viewport_y() - sub;
}

/* Box decoration (shadow + bg + border). Split out from paint_rt_node so
 * border-radius and box-shadow live in one place; matches the structure of
 * Blink's BoxPainter::paintBoxDecorationBackground.*/
void paint_rt_box_decoration(int n, int sx, int sy, int w, int h) {
    int kind = rt_kind[n];
    int cs = rt_style[n];

    int paints_box = (kind == RT_BLOCK || kind == RT_INLINE_BLOCK || kind == RT_LIST_ITEM ||
                      kind == RT_TABLE_CELL || kind == RT_REPLACED);
    if (!paints_box)
        return;

    int radius = cs_border_radius[cs];
    if (radius * 2 > w)
        radius = w / 2;
    if (radius * 2 > h)
        radius = h / 2;
    if (radius < 0)
        radius = 0;

    /* 1. Box-shadow (no blur, no spread). One offset rect underneath the
     * box, rounded to match if a radius is set.*/
    if (cs_shadow_has[cs]) {
        int dx = cs_shadow_dx[cs];
        int dy = cs_shadow_dy[cs];
        int sc = cs_shadow_color[cs];
        if (radius > 0) {
            gfx2d_rect_round_fill(sx + dx, sy + dy, w, h, radius, sc);
        } else {
            gfx2d_rect_fill(sx + dx, sy + dy, w, h, sc);
        }
    }

    /* 2. Background. CSS canvas-painting rule: if body's bg propagated up
     * to the document canvas (because html has no bg), the body element
     * itself must NOT paint bg again. Anonymous blocks share the parent's
     * cs but have rt_dom == -1, so the suppression key is the dom tag.
     *
     * Linear-gradient (cardinal-direction, 2-stop) takes priority over the
     * solid bg color. Reference: blink/Source/core/css/CSSGradientValue.cpp
     * + RoundedRect clip in BoxPainterBase::paintFillLayer.*/
    int bg = cs_bg[cs];
    int suppress_bg = 0;
    if (doc_bg_suppress_body && rt_dom[n] >= 0 && n_tag[rt_dom[n]] == T_BODY)
        suppress_bg = 1;
    if (!suppress_bg) {
        int gtype = cs_bg_grad[cs];
        if (gtype != BG_GRAD_NONE) {
            int gc1 = cs_bg_grad_c1[cs];
            int gc2 = cs_bg_grad_c2[cs];
            if (gtype == BG_GRAD_HORIZONTAL) {
                if (radius > 0) {
                    gfx2d_gradient_h_round(sx, sy, w, h, radius, gc1, gc2);
                } else {
                    gfx2d_gradient_h(sx, sy, w, h, gc1, gc2);
                }
            } else {
                if (radius > 0) {
                    gfx2d_gradient_v_round(sx, sy, w, h, radius, gc1, gc2);
                } else {
                    gfx2d_gradient_v(sx, sy, w, h, gc1, gc2);
                }
            }
        } else if (bg >= 0) {
            if (radius > 0) {
                gfx2d_rect_round_fill(sx, sy, w, h, radius, bg);
            } else {
                gfx2d_rect_fill(sx, sy, w, h, bg);
            }
        }
    }

    /* 2b. Background-image. Drawn over the solid bg or gradient.
     *   - Resolve tile size from cs_bg_size_w/h: AUTO uses intrinsic;
     *     COVER scales to box, may overflow on one axis; CONTAIN scales
     *     to fit inside the box.
     *   - Resolve tile origin from cs_bg_pos_x/y: positive = px from
     *     left/top; sentinel -10000 = center; -20000 = right/bottom.
     *   - cs_bg_repeat decides whether to draw a single tile or repeat
     *     across the box on each axis.
     * Reference: blink/Source/core/paint/BackgroundImageGeometry.cpp
     * (calculateFillTileSize + calculateTilePhase).*/
    int bgh = cs_bg_handle[cs];
    int iw = cs_bg_intrinsic_w[cs];
    int ih = cs_bg_intrinsic_h[cs];
    if (bgh >= 0 && iw > 0 && ih > 0 && !suppress_bg) {
        int tile_w = cs_bg_size_w[cs];
        int tile_h = cs_bg_size_h[cs];
        if (tile_w == BG_SIZE_COVER || tile_h == BG_SIZE_COVER) {
            /* Scale so both axes >= box, preserve aspect ratio. */
            int scale_x_q = (w * 1000) / iw;
            int scale_y_q = (h * 1000) / ih;
            int scale = (scale_x_q > scale_y_q) ? scale_x_q : scale_y_q;
            tile_w = (iw * scale) / 1000;
            tile_h = (ih * scale) / 1000;
        } else if (tile_w == BG_SIZE_CONTAIN || tile_h == BG_SIZE_CONTAIN) {
            int scale_x_q = (w * 1000) / iw;
            int scale_y_q = (h * 1000) / ih;
            int scale = (scale_x_q < scale_y_q) ? scale_x_q : scale_y_q;
            tile_w = (iw * scale) / 1000;
            tile_h = (ih * scale) / 1000;
        } else {
            if (tile_w == BG_SIZE_AUTO)
                tile_w = iw;
            if (tile_h == BG_SIZE_AUTO)
                tile_h = ih;
            if (cs_bg_size_w[cs] == BG_SIZE_AUTO && cs_bg_size_h[cs] != BG_SIZE_AUTO &&
                tile_h > 0) {
                tile_w = (iw * tile_h) / ih;
            }
            if (cs_bg_size_h[cs] == BG_SIZE_AUTO && cs_bg_size_w[cs] != BG_SIZE_AUTO &&
                tile_w > 0) {
                tile_h = (ih * tile_w) / iw;
            }
        }
        if (tile_w < 1)
            tile_w = 1;
        if (tile_h < 1)
            tile_h = 1;

        int px = cs_bg_pos_x[cs];
        int py = cs_bg_pos_y[cs];
        int origin_x;
        int origin_y;
        if (px == -10000)
            origin_x = (w - tile_w) / 2;
        else if (px == -20000)
            origin_x = w - tile_w;
        else
            origin_x = px;
        if (py == -10000)
            origin_y = (h - tile_h) / 2;
        else if (py == -20000)
            origin_y = h - tile_h;
        else
            origin_y = py;

        int rep = cs_bg_repeat[cs];
        int tile_x_count;
        int tile_y_count;
        int start_x;
        int start_y;
        if (rep == BG_REPEAT_NONE) {
            tile_x_count = 1;
            tile_y_count = 1;
            start_x = origin_x;
            start_y = origin_y;
        } else {
            /* Step start back to the first tile that intersects the box. */
            if (rep == BG_REPEAT_X || rep == BG_REPEAT_BOTH) {
                start_x = origin_x;
                while (start_x > 0)
                    start_x = start_x - tile_w;
                tile_x_count = (w - start_x + tile_w - 1) / tile_w;
            } else {
                start_x = origin_x;
                tile_x_count = 1;
            }
            if (rep == BG_REPEAT_Y || rep == BG_REPEAT_BOTH) {
                start_y = origin_y;
                while (start_y > 0)
                    start_y = start_y - tile_h;
                tile_y_count = (h - start_y + tile_h - 1) / tile_h;
            } else {
                start_y = origin_y;
                tile_y_count = 1;
            }
        }
        if (tile_x_count > 64)
            tile_x_count = 64;
        if (tile_y_count > 64)
            tile_y_count = 64;
        /* CSS Backgrounds & Borders §3.10: `background-clip` default is
         * `border-box`, so the bg image must not paint outside the
         * element's border box. Without this clip, `cover` (which scales
         * one axis past the box on purpose) bleeds across adjacent
         * elements. Reference: blink/Source/core/paint/BoxPainterBase.cpp
         * (clipBox + paintFillLayer's BackgroundClip handling).*/
        paint_clip_push(sx, sy, w, h);
        int ti;
        int tj;
        for (tj = 0; tj < tile_y_count; tj = tj + 1) {
            int dy = sy + start_y + tj * tile_h;
            for (ti = 0; ti < tile_x_count; ti = ti + 1) {
                int dx = sx + start_x + ti * tile_w;
                gfx2d_image_draw_scaled(bgh, dx, dy, tile_w, tile_h);
            }
        }
        paint_clip_pop();
    }

    /* 3. Border. Each side stores its declared pixel width in
     * cs_border[cs][0..3] (top/right/bottom/left). With a non-zero
     * radius the rounded outline replaces the four-sided rect-fill.
     * Reference: blink/Source/core/paint/BoxPainterBase.cpp
     * (paintBorderForRect) sums per-side widths into the rect strip.*/
    int bw_t = cs_border[cs][0];
    int bw_r = cs_border[cs][1];
    int bw_b = cs_border[cs][2];
    int bw_l = cs_border[cs][3];
    int has_border = bw_t || bw_r || bw_b || bw_l;
    if (has_border && cs_border_style[cs] != BS_NONE) {
        int bc = cs_border_color[cs];
        int style = cs_border_style[cs];
        if (radius > 0) {
            /* Rounded outline always solid 1px for now. Wider rounded
             * borders need a thickness sweep along the rounded path.*/
            gfx2d_rect_round(sx, sy, w, h, radius, bc);
        } else if (style == BS_DASHED || style == BS_DOTTED) {
            int dash = (style == BS_DASHED) ? 4 : 1;
            int gap = (style == BS_DASHED) ? 4 : 2;
            int step = dash + gap;
            int xx;
            if (bw_t || bw_b) {
                xx = 0;
                while (xx < w) {
                    int seg = dash;
                    if (xx + seg > w)
                        seg = w - xx;
                    if (bw_t)
                        gfx2d_rect_fill(sx + xx, sy, seg, bw_t, bc);
                    if (bw_b)
                        gfx2d_rect_fill(sx + xx, sy + h - bw_b, seg, bw_b, bc);
                    xx = xx + step;
                }
            }
            int yy;
            if (bw_l || bw_r) {
                yy = 0;
                while (yy < h) {
                    int seg = dash;
                    if (yy + seg > h)
                        seg = h - yy;
                    if (bw_l)
                        gfx2d_rect_fill(sx, sy + yy, bw_l, seg, bc);
                    if (bw_r)
                        gfx2d_rect_fill(sx + w - bw_r, sy + yy, bw_r, seg, bc);
                    yy = yy + step;
                }
            }
        } else {
            if (bw_t)
                gfx2d_rect_fill(sx, sy, w, bw_t, bc);
            if (bw_b)
                gfx2d_rect_fill(sx, sy + h - bw_b, w, bw_b, bc);
            if (bw_l)
                gfx2d_rect_fill(sx, sy, bw_l, h, bc);
            if (bw_r)
                gfx2d_rect_fill(sx + w - bw_r, sy, bw_r, h, bc);
        }
    }
}

/* Foreground content (text / replaced / marker / line box). Matches the
 * Blink foreground paint pass.*/
void paint_rt_content(int n, int sx, int sy) {
    int kind = rt_kind[n];
    if (kind == RT_TEXT) {
        paint_rt_text(n, sx, sy);
    } else if (kind == RT_REPLACED) {
        paint_rt_replaced(n, sx, sy);
    } else if (kind == RT_LIST_MARKER) {
        paint_rt_marker(n, sx, sy);
    } else if (kind == RT_LINE_BOX) {
        paint_rt_line_box(n, sx, sy);
    }
}

void paint_rt_node(int n) {
    int sx = rt_screen_x(n);
    int sy = rt_screen_y(n);
    int w = rt_w[n];
    int h = rt_h[n];

    int cs = rt_style[n];

    /* Off-screen cull */
    if (sy + h < viewport_y())
        return;
    if (sy > viewport_y() + viewport_h())
        return;

    paint_rt_box_decoration(n, sx, sy, w, h);
    paint_rt_content(n, sx, sy);

    /* Push a clip rect for overflow:hidden so descendant paints are
     * trimmed to the content area. Match Blink's RenderLayer clip-rect
     * behaviour for non-stacking-context overflow clip: clip to the
     * border box (we don't yet inset by border width).*/
    int clip_pushed = 0;
    if (cs_overflow[cs] == OVERFLOW_HIDDEN) {
        paint_clip_push(sx, sy, w, h);
        clip_pushed = 1;
    }

    /* Children. Inline subtrees (RT_INLINE/RT_TEXT/RT_INLINE_BLOCK/
     * RT_REPLACED) were absorbed into RT_LINE_BOX siblings during
     * flush_inline; LINE_BOX paint walks the atom slice and re-enters
     * replaced/inline-block via la_text_off < 0. Skip them here to avoid
     * double-paint.
     *
     * Two-pass to honour CSS 2.1 §E.2 stacking order: in-flow block
     * backgrounds + line content paint first, then floats paint over
     * them (floats sit at stacking level 4, in-flow non-positioned
     * blocks at level 3). Without this, a wide block's background
     * (e.g. clear:left div) would cover an earlier sibling float in
     * source-order paint. Reference:
     * blink/Source/core/paint/PaintLayerPainter.cpp ordering of
     * paintBackgroundForFragments / paintFloats / paintForeground.*/
    int c = rt_first_child[n];
    while (c >= 0) {
        int ck = rt_kind[c];
        int c_cs = rt_style[c];
        /* Inline-level children (RT_INLINE/TEXT/INLINE_BLOCK and inline
         * RT_REPLACED) were absorbed into RT_LINE_BOX siblings; skip
         * them here and let LINE_BOX paint walk the atom slice. But a
         * BLOCK-level RT_REPLACED (e.g. <img display:block>) lays out
         * as its own block child rather than going into a line box, so
         * paint it directly.*/
        int is_inline_atom_kind = (ck == RT_INLINE || ck == RT_TEXT || ck == RT_INLINE_BLOCK ||
                                   (ck == RT_REPLACED && cs_display[c_cs] != DISP_BLOCK));
        if (is_inline_atom_kind) {
            c = rt_next[c];
            continue;
        }
        /* Out-of-flow positioned children paint in a separate z-index-
         * ordered pass at the document root after the in-flow walk; skip
         * them here. Reference: blink/Source/core/paint/PaintLayerPainter
         * paintLayerWithEffects + sortByZOrder.*/
        if (rt_is_stack[c]) {
            c = rt_next[c];
            continue;
        }
        int is_float_child = (rt_dom[c] >= 0) && (cs_float[c_cs] != FLOAT_NONE);
        if (is_float_child) {
            c = rt_next[c];
            continue;
        }
        paint_rt_node(c);
        c = rt_next[c];
    }
    c = rt_first_child[n];
    while (c >= 0) {
        int ck = rt_kind[c];
        int c_cs = rt_style[c];
        int is_inline_atom_kind = (ck == RT_INLINE || ck == RT_TEXT || ck == RT_INLINE_BLOCK ||
                                   (ck == RT_REPLACED && cs_display[c_cs] != DISP_BLOCK));
        if (is_inline_atom_kind) {
            c = rt_next[c];
            continue;
        }
        if (rt_is_stack[c]) {
            c = rt_next[c];
            continue;
        }
        int is_float_child = (rt_dom[c] >= 0) && (cs_float[c_cs] != FLOAT_NONE);
        if (!is_float_child) {
            c = rt_next[c];
            continue;
        }
        paint_rt_node(c);
        c = rt_next[c];
    }

    if (clip_pushed)
        paint_clip_pop();
}

void paint_rt_text(int n, int sx, int sy) {
    /* RT_TEXT outside a LINE_BOX (rare - orphan text node not flushed): just draw. */
    int cs = rt_style[n];
    int tier = cs_font_size_tier[cs];
    int font = tier_to_font(tier);
    int fg = cs_color[cs];
    if (fg < 0)
        fg = 0x000000;
    char buf[256];
    int len = rt_text_len[n];
    if (len > 255)
        len = 255;
    for (int k = 0; k < len; k++)
        buf[k] = attr_pool[rt_text_off[n] + k];
    buf[len] = 0;
    int size_px = cs_font_size_px[cs];
    int face = cs_face_id_for(cs);
    int bold = cs_font_w[cs] >= 700;
    int italic = cs_font_i[cs];
    if (face >= 0 && size_px > 0) {
        int baseline = sy + fontsys_ascent(face, size_px);
        fontsys_draw_run_styled(face, size_px, sx, baseline, buf, len, fg, bold, italic);
    } else {
        gfx2d_text_n(sx, sy, buf, len, fg, font);
    }
    if (cs_text_dec[cs] & TD_UNDERLINE) {
        int uw = (face >= 0 && size_px > 0) ? fontsys_run_width(face, size_px, buf, len)
                                            : gfx2d_text_width_n(buf, len, font);
        gfx2d_rect_fill(sx, sy + effective_line_h(cs, tier) - 2, uw, 1, fg);
    }
}

void paint_rt_line_box(int n, int sx, int sy) {
    int first = rt_line_atom_first[n];
    int count = rt_line_atom_count[n];
    /* Per-line text-align: la_x is stored line-cx relative and atoms
     * pack from the left. To center / right-align, compute the visible
     * content width (rightmost atom's la_x + width) and shift every
     * atom by (line_w - content_w) or its half. CSS 2.1 §16.2.
     * Reference: blink/Source/core/rendering/RenderBlockLineLayout.cpp
     * (computeInlineDirectionPositionsForLine + setInlineBoxesAlignment).*/
    int line_cs = rt_style[n];
    int align = cs_text_align[line_cs];
    int align_shift = 0;
    if (align != TA_LEFT) {
        int content_w = 0;
        int kk;
        for (kk = first; kk < first + count; kk = kk + 1) {
            if (la_x[kk] < 0)
                continue;
            int rightmost = la_x[kk] + la_w[kk];
            if (rightmost > content_w)
                content_w = rightmost;
        }
        int slack = rt_w[n] - content_w;
        if (slack < 0)
            slack = 0;
        if (align == TA_CENTER)
            align_shift = slack / 2;
        else if (align == TA_RIGHT)
            align_shift = slack;
    }
    for (int k = first; k < first + count; k++) {
        if (la_x[k] < 0)
            continue; /* sentinel atom - break point not painted */
        int ax = sx + la_x[k] + align_shift;
        int tier = la_font_tier[k];
        /* Center glyph vertically in the line box: line_h is taller than the
         * glyph (1.5x), so put the glyph on the visual midline rather than
         * jammed against the top. Bias one px upward so the cap height feels
         * baseline-anchored.*/
        int glyph_h = (tier >= 3) ? 16 : 8;
        int ay = sy + (rt_h[n] - glyph_h) / 2;
        if (la_text_off[k] < 0) {
            /* Replaced/inline-block reference. Stash document-space x/y on
             * the rt node so paint_rt_node's rt_screen_x/y land it at the
             * line origin: rt_screen_y sums ancestor rt_y values then adds
             * viewport_y-scroll_y, so rt_y[child] = sy - rt_screen_y(parent)
             * makes rt_screen_y(child) == sy exactly. Width/height come
             * from the intrinsic stash; render_tree.cc sets these for
             * <input>, <img>, <button> and rt_alloc zeroes rt_w/h for
             * everything else, so paint_rt_replaced was drawing 0x0
             * invisible boxes (input row "missing or clipped" bug).*/
            int rt_n = -la_text_off[k] - 1;
            rt_x[rt_n] = sx + la_x[k] + align_shift - rt_screen_x(rt_parent[rt_n]);
            rt_y[rt_n] = sy - rt_screen_y(rt_parent[rt_n]);
            if (rt_intrinsic_w[rt_n] > 0)
                rt_w[rt_n] = rt_intrinsic_w[rt_n];
            if (rt_intrinsic_h[rt_n] > 0)
                rt_h[rt_n] = rt_intrinsic_h[rt_n];
            paint_rt_node(rt_n);
            continue;
        }
        int fg = la_fg[k];
        if (fg < 0)
            fg = 0x000000;
        int bg = la_bg[k];
        int line_h = effective_line_h(rt_style[n], tier);
        if (bg >= 0)
            gfx2d_rect_fill(ax, ay, la_w[k], line_h, bg);
        char buf[256];
        int len = la_text_len[k];
        if (len > 255)
            len = 255;
        for (int kk = 0; kk < len; kk++)
            buf[kk] = attr_pool[la_text_off[k] + kk];
        buf[len] = 0;
        int face = la_face_id[k];
        int size_px = la_size_px[k];
        if (face >= 0 && size_px > 0) {
            /* Place baseline so the glyph sits inside the line box with
             * roughly correct ascent above and descent below.*/
            int asc = fontsys_ascent(face, size_px);
            int line_full = fontsys_line_height(face, size_px);
            int extra = line_h - line_full;
            if (extra < 0)
                extra = 0;
            int baseline = sy + extra / 2 + asc;
            /* Walk UTF-8 codepoints, grouping consecutive same-face runs.
             * Without this, Google Fonts' Latin-only subset would draw
             * Cyrillic / Greek text from the wrong face (or .notdef
             * boxes). The sub-run grouping keeps the draw call count
             * low for ASCII-only runs.*/
            int x_cur = ax;
            int p = 0;
            int cs_atom = la_cs[k];
            /* Lookup cache so an ASCII-only run resolves the face once
             * instead of `cp_count * 2` times. cs_face_id_for_cp is
             * non-trivial (font_face_match_cp walks the family list,
             * fontsys_match scans every registered face). The cache
             * keys on (cs, cp) since neighbouring codepoints almost
             * always share the same face for the same atom.*/
            int last_cp_face_cp = -2;
            int last_cp_face = -1;
            while (p < len) {
                int cp;
                int adv = utf8_decode_one(buf + p, len - p, &cp);
                if (adv <= 0)
                    break;
                int sub_face;
                if (cs_atom >= 0) {
                    if (cp == last_cp_face_cp) {
                        sub_face = last_cp_face;
                    } else {
                        sub_face = cs_face_id_for_cp(cs_atom, cp);
                        last_cp_face_cp = cp;
                        last_cp_face = sub_face;
                    }
                } else {
                    sub_face = face;
                }
                if (sub_face < 0)
                    sub_face = face;
                /* Synthesised-glyph fallback: when no registered face
                 * carries this codepoint, try to draw a primitive
                 * approximation via gfx2d (snowman, etc) so the user
                 * sees something other than a .notdef box. Only fires
                 * for codepoints we recognise; everything else falls
                 * through to fontsys_draw_run_styled which paints
                 * .notdef. Match the synth set against the cp first to
                 * avoid an extra cmap probe per ASCII char.*/
                if (cp == 0x2603) {
                    if (!fontsys_face_has_cp(sub_face, cp)) {
                        int s = size_px;
                        int top_r = s / 7;
                        if (top_r < 2)
                            top_r = 2;
                        int mid_r = s / 5;
                        if (mid_r < 3)
                            mid_r = 3;
                        int bot_r = s / 4;
                        if (bot_r < 4)
                            bot_r = 4;
                        int gap = 1;
                        int cx_s = x_cur + s / 2;
                        int top_y = baseline - (top_r + mid_r * 2 + bot_r * 2 + gap * 2);
                        int top_cy = top_y + top_r;
                        int mid_cy = top_cy + top_r + mid_r + gap;
                        int bot_cy = mid_cy + mid_r + bot_r + gap;
                        gfx2d_circle_fill(cx_s, top_cy, top_r, (unsigned int)fg);
                        gfx2d_circle_fill(cx_s, mid_cy, mid_r, (unsigned int)fg);
                        gfx2d_circle_fill(cx_s, bot_cy, bot_r, (unsigned int)fg);
                        x_cur = x_cur + s;
                        p = p + adv;
                        continue;
                    }
                }
                int run_start = p;
                int run_end = p + adv;
                int cp_count = 1;
                while (run_end < len) {
                    int cp2;
                    int adv2 = utf8_decode_one(buf + run_end, len - run_end, &cp2);
                    if (adv2 <= 0)
                        break;
                    int f2;
                    if (cs_atom >= 0) {
                        if (cp2 == last_cp_face_cp) {
                            f2 = last_cp_face;
                        } else {
                            f2 = cs_face_id_for_cp(cs_atom, cp2);
                            last_cp_face_cp = cp2;
                            last_cp_face = f2;
                        }
                    } else {
                        f2 = face;
                    }
                    if (f2 < 0)
                        f2 = face;
                    if (f2 != sub_face)
                        break;
                    run_end = run_end + adv2;
                    cp_count = cp_count + 1;
                }
                int sub_len = run_end - run_start;
                fontsys_draw_run_styled(sub_face, size_px, x_cur, baseline, buf + run_start,
                                        sub_len, fg, la_bold[k], la_italic[k]);
                int sub_w = fontsys_run_width(sub_face, size_px, buf + run_start, sub_len);
                if (la_bold[k])
                    sub_w = sub_w + cp_count;
                x_cur = x_cur + sub_w;
                p = run_end;
            }
            if (la_underline[k] & TD_UNDERLINE) {
                gfx2d_rect_fill(ax, baseline + 2, la_w[k], 1, fg);
            }
            if (la_underline[k] & TD_LINE_THROUGH) {
                gfx2d_rect_fill(ax, baseline - asc / 2, la_w[k], 1, fg);
            }
        } else {
            int font = tier_to_font(tier);
            gfx2d_text_n(ax, ay, buf, len, fg, font);
            if (la_bold[k]) {
                gfx2d_text_n(ax + 1, ay, buf, len, fg, font);
                if (tier >= 3) {
                    gfx2d_text_n(ax, ay + 1, buf, len, fg, font);
                    gfx2d_text_n(ax + 1, ay + 1, buf, len, fg, font);
                }
            }
            if (la_underline[k] & TD_UNDERLINE) {
                gfx2d_rect_fill(ax, ay + glyph_h, la_w[k], 1, fg);
            }
            if (la_underline[k] & TD_LINE_THROUGH) {
                gfx2d_rect_fill(ax, ay + glyph_h / 2, la_w[k], 1, fg);
            }
        }
    }
}

void paint_rt_replaced(int n, int sx, int sy) {
    int tag = (rt_dom[n] >= 0) ? n_tag[rt_dom[n]] : 0;
    if (tag == T_IMG) {
        int dom = rt_dom[n];
        int handle = (dom >= 0) ? n_img_handle[dom] : -1;
        if (handle >= 0) {
            gfx2d_image_draw_scaled(handle, sx, sy, rt_w[n], rt_h[n]);
            return;
        }
        /* Pending / failed: dimmed placeholder rectangle. */
        gfx2d_rect_fill(sx, sy, rt_w[n], rt_h[n], 0xE0E0E0);
        gfx2d_rect_fill(sx, sy, rt_w[n], 1, 0x808080);
        gfx2d_rect_fill(sx, sy + rt_h[n] - 1, rt_w[n], 1, 0x808080);
        gfx2d_rect_fill(sx, sy, 1, rt_h[n], 0x808080);
        gfx2d_rect_fill(sx + rt_w[n] - 1, sy, 1, rt_h[n], 0x808080);
        gfx2d_text(sx + 4, sy + 4, "[img]", 0x404040, 0);
        return;
    }
    if (tag == T_INPUT) {
        char *type_s = dom_attr_str(rt_dom[n], "type");
        int is_check = 0;
        int is_radio = 0;
        if (type_s) {
            if (b_strieq(type_s, "checkbox"))
                is_check = 1;
            if (!is_check && b_strieq(type_s, "radio"))
                is_radio = 1;
        }
        int sty = rt_style[n];
        int border_set =
            (cs_border[sty][0] | cs_border[sty][1] | cs_border[sty][2] | cs_border[sty][3]) != 0;
        /* paint_rt_box_decoration already painted the author border (if
         * any) outside this call. Inset the white fill by 1px on each
         * side that has a border so we don't paint over the stroke and
         * black-hole the control. Without this, `input[type="checkbox"]
         * { border: 2px solid #c00 }` came back invisible since the white
         * fill covered the red stroke.*/
        int inset = border_set ? 1 : 0;
        if (is_check || is_radio) {
            int iw = rt_w[n] - 2 * inset;
            int ih = rt_h[n] - 2 * inset;
            if (iw < 0)
                iw = 0;
            if (ih < 0)
                ih = 0;
            gfx2d_rect_fill(sx + inset, sy + inset, iw, ih, 0xFFFFFF);
            if (!border_set) {
                gfx2d_rect_fill(sx, sy, rt_w[n], 1, 0x808080);
                gfx2d_rect_fill(sx, sy + rt_h[n] - 1, rt_w[n], 1, 0x808080);
                gfx2d_rect_fill(sx, sy, 1, rt_h[n], 0x808080);
                gfx2d_rect_fill(sx + rt_w[n] - 1, sy, 1, rt_h[n], 0x808080);
            }
            int checked = (rt_dom[n] >= 0) ? n_checkbox_state[rt_dom[n]] : 0;
            if (checked) {
                if (is_check) {
                    gfx2d_text(sx + 3, sy + 2, "x", 0x000000, 0);
                } else {
                    int dx = sx + rt_w[n] / 2 - 2;
                    int dy = sy + rt_h[n] / 2 - 2;
                    gfx2d_rect_fill(dx, dy, 4, 4, 0x000000);
                }
            }
            return;
        }
        /* text-style input */
        int iw = rt_w[n] - 2 * inset;
        int ih = rt_h[n] - 2 * inset;
        if (iw < 0)
            iw = 0;
        if (ih < 0)
            ih = 0;
        gfx2d_rect_fill(sx + inset, sy + inset, iw, ih, 0xFFFFFF);
        if (!border_set) {
            gfx2d_rect_fill(sx, sy, rt_w[n], 1, 0x808080);
            gfx2d_rect_fill(sx, sy + rt_h[n] - 1, rt_w[n], 1, 0x808080);
            gfx2d_rect_fill(sx, sy, 1, rt_h[n], 0x808080);
            gfx2d_rect_fill(sx + rt_w[n] - 1, sy, 1, rt_h[n], 0x808080);
        }
        int ii = rt_input_idx[n];
        int is_focused = (focus_mode == FOCUS_INPUT && ii >= 0 && ii == focused_input);
        if (is_focused) {
            /* Focus ring outside the existing border so it doesn't fight
             * the author's red border. Single-pixel inset blue.*/
            gfx2d_rect_fill(sx + 1, sy + 1, rt_w[n] - 2, 1, 0x0066CC);
            gfx2d_rect_fill(sx + 1, sy + rt_h[n] - 2, rt_w[n] - 2, 1, 0x0066CC);
            gfx2d_rect_fill(sx + 1, sy + 1, 1, rt_h[n] - 2, 0x0066CC);
            gfx2d_rect_fill(sx + rt_w[n] - 2, sy + 1, 1, rt_h[n] - 2, 0x0066CC);
        }
        if (ii >= 0) {
            char *iv = input_value + ii * 128;
            int tx = sx + 3 + inset;
            int ty = sy + 2 + inset;
            gfx2d_text(tx, ty, iv, 0x000000, 0);
            if (is_focused) {
                /* Caret at end of text. Width measured via gfx2d so it
                 * tracks bitmap-font advance.*/
                int tw = gfx2d_text_width(iv, 0);
                int cx = tx + tw;
                gfx2d_rect_fill(cx, ty, 1, 10, 0x000000);
            }
        }
        return;
    }
    if (tag == T_BUTTON) {
        gfx2d_rect_fill(sx, sy, rt_w[n], rt_h[n], 0xC0C0C0);
        /* button label: walk to first text child */
        int c = rt_first_child[n];
        while (c >= 0 && rt_kind[c] != RT_TEXT) {
            c = rt_first_child[c] >= 0 ? rt_first_child[c] : rt_next[c];
        }
        if (c >= 0) {
            char buf[64];
            int len = rt_text_len[c];
            if (len > 63)
                len = 63;
            for (int k = 0; k < len; k++)
                buf[k] = attr_pool[rt_text_off[c] + k];
            buf[len] = 0;
            gfx2d_text(sx + 4, sy + 2, buf, 0x000000, 0);
        }
        return;
    }
}

void paint_rt_marker(int n, int sx, int sy) {
    int parent = rt_parent[n];
    int cs = rt_style[parent];
    int ls = cs_list_style[cs];
    int fg = cs_color[cs] >= 0 ? cs_color[cs] : 0x000000;
    if (ls == LS_NONE)
        return;
    /* `list-style-position: outside` (default): marker sits in the
     * padding-left of the parent <ul>, vertically aligned to the first
     * line box's baseline. paint_rt_marker is called with sx = li
     * border-box left, sy = li border-box top; the first line box is
     * laid out at li padding-top, which is 0 in our UA defaults, so
     * sy IS the first line top. Baseline = sy + ascent (matching the
     * formula in paint_rt_line_box).*/
    char *glyph = "\xE2\x80\xA2";
    int glyph_len = 3;
    if (ls == LS_DISC)
        glyph = "\xE2\x80\xA2"; /* • */
    else if (ls == LS_CIRCLE)
        glyph = "\xE2\x97\xA6"; /* ◦ */
    else if (ls == LS_SQUARE)
        glyph = "\xE2\x96\xA0"; /* ■ */
    char dec_buf[16];
    if (ls == LS_DECIMAL) {
        int idx = 1;
        int sib = rt_first_child[rt_parent[parent]];
        while (sib >= 0 && sib != parent) {
            if (rt_kind[sib] == RT_LIST_ITEM)
                idx++;
            sib = rt_next[sib];
        }
        int p = b_append_int(dec_buf, 0, idx);
        dec_buf[p] = '.';
        dec_buf[p + 1] = 0;
        glyph = dec_buf;
        glyph_len = p + 1;
    }
    int face = cs_face_id_for(cs);
    int size_px = cs_font_size_px[cs] > 0 ? cs_font_size_px[cs] : 14;
    if (face >= 0) {
        int gw = fontsys_run_width(face, size_px, glyph, glyph_len);
        if (gw <= 0)
            gw = size_px / 2;
        int asc = fontsys_ascent(face, size_px);
        if (asc <= 0)
            asc = size_px - 2;
        /* Right-align the marker into the gap left of the content edge.
         * The 6px gutter mirrors what real browsers leave between
         * marker glyph and text (Blink: ListMarkerPainter.cpp uses an
         * em-relative offset; 6px is a fixed-pixel approximation that
         * looks right for body-sized fonts).*/
        fontsys_draw_run_styled(face, size_px, sx - gw - 6, sy + asc, glyph, glyph_len,
                                (unsigned int)fg, 0, 0);
    } else {
        /* No TTF face: fall back to the 8x8 bitmap '*'. */
        gfx2d_text(sx - 12, sy + 2, "*", fg, 0);
    }
}

void draw_address_bar(int sx, int sy, int sw) {
    int bg = (focus_mode == FOCUS_ADDR) ? 0xFFFFE0 : 0xF0F0F0;
    gfx2d_rect_fill(sx, sy, sw, ADDR_H, bg);
    gfx2d_hline(sx, sy + ADDR_H - 1, sw, 0x808080);

    /* Back/forward buttons. 22x20 each, vertically centered in the
     * 28-tall toolbar with 4 px clear top and bottom; left edge
     * starts at x+6 with a 4 px gap between them.  Click hit-test in
     * input.cc:handle_left_click matches these coordinates.*/
    int btn_w = 22;
    int btn_h = 20;
    int btn_y = sy + (ADDR_H - btn_h) / 2; /* 4 */
    int back_x = sx + 6;
    int fwd_x = back_x + btn_w + 4; /* 32 */
    int back_enabled = (hist_pos > 1);
    int fwd_enabled = (hist_pos < hist_count);
    /* Active fill is darker, disabled fill matches toolbar bg so the
     * button reads as flat.  Stroke contrast keeps disabled arrows
     * readable but muted (was 0xC0C0C0, invisible against 0xF0F0F0).*/
    int back_fill = back_enabled ? 0xFFFFFF : 0xE8E8E8;
    int fwd_fill = fwd_enabled ? 0xFFFFFF : 0xE8E8E8;
    int back_stroke = back_enabled ? 0x202020 : 0x808080;
    int fwd_stroke = fwd_enabled ? 0x202020 : 0x808080;
    int border_color = 0x808080;
    gfx2d_rect_fill(back_x, btn_y, btn_w, btn_h, back_fill);
    gfx2d_rect_fill(fwd_x, btn_y, btn_w, btn_h, fwd_fill);
    /* Centered glyph: "<" / ">" at NORMAL (8x8). Inset to put the
     * baseline visually centered inside a 20-tall button.*/
    int glyph_x_back = back_x + (btn_w - 8) / 2;
    int glyph_x_fwd = fwd_x + (btn_w - 8) / 2;
    int glyph_y = btn_y + (btn_h - 8) / 2;
    gfx2d_text(glyph_x_back, glyph_y, "<", back_stroke, 0);
    gfx2d_text(glyph_x_fwd, glyph_y, ">", fwd_stroke, 0);
    /* 1 px outlines */
    gfx2d_rect_fill(back_x, btn_y, btn_w, 1, border_color);
    gfx2d_rect_fill(back_x, btn_y + btn_h - 1, btn_w, 1, border_color);
    gfx2d_rect_fill(back_x, btn_y, 1, btn_h, border_color);
    gfx2d_rect_fill(back_x + btn_w - 1, btn_y, 1, btn_h, border_color);
    gfx2d_rect_fill(fwd_x, btn_y, btn_w, 1, border_color);
    gfx2d_rect_fill(fwd_x, btn_y + btn_h - 1, btn_w, 1, border_color);
    gfx2d_rect_fill(fwd_x, btn_y, 1, btn_h, border_color);
    gfx2d_rect_fill(fwd_x + btn_w - 1, btn_y, 1, btn_h, border_color);

    /* URL label + value baseline-aligned with the button text:
     *   text height 8 → top = sy + (ADDR_H - 8)/2 = 10.*/
    int label_x = fwd_x + btn_w + 8; /* 64 */
    int text_y = sy + (ADDR_H - 8) / 2;
    gfx2d_text(label_x, text_y, "URL:", 0x404040, 0);
    char tmp[128];
    int ml = addr_len;
    if (ml > 127)
        ml = 127;
    int k = 0;
    while (k < ml) {
        tmp[k] = addr_buf[k];
        k = k + 1;
    }
    tmp[ml] = 0;
    int field_x = label_x + 4 * char_w + 4;
    gfx2d_text(field_x, text_y, tmp, 0x000000, 0);
    if (focus_mode == FOCUS_ADDR) {
        int cx = field_x + addr_cursor * char_w;
        gfx2d_vline(cx, sy + 4, ADDR_H - 8, 0x000000);
    }
}

void draw_status_bar(int sx, int sy, int sw) {
    gfx2d_rect_fill(sx, sy, sw, STATUS_H, 0xE0E0E0);
    gfx2d_hline(sx, sy, sw, 0x808080);
    char *m = status_msg;
    if (hover_link >= 0 && hover_link < links_count) {
        m = attr_pool + link_url_off[hover_link];
    }
    char tmp[80];
    int k = 0;
    while (m[k] && k < 79) {
        tmp[k] = m[k];
        k = k + 1;
    }
    tmp[k] = 0;
    gfx2d_text(sx + 4, sy + 4, tmp, 0x202020, 0);
}

void draw_scrollbar(int sx, int sy) {
    int sb_x = sx + cur_cw - 12;
    int sb_y = sy;
    int sb_h = viewport_h();
    gfx2d_rect_fill(sb_x, sb_y, 12, sb_h, 0xE0E0E0);
    if (doc_h <= sb_h)
        return;
    int thumb_h = (sb_h * sb_h) / doc_h;
    if (thumb_h < 16)
        thumb_h = 16;
    int max_scroll = doc_h - sb_h;
    int thumb_y = sb_y + ((sb_h - thumb_h) * scroll_y) / max_scroll;
    gfx2d_rect_fill(sb_x + 2, thumb_y, 8, thumb_h, 0x808080);
}

/* Document background per CSS painting model: the canvas takes the html
 * background-color; if html has no background, body's background-color
 * propagates up. Falls back to page_bg (white). cs index == DOM node
 * index, so we scan for T_HTML / T_BODY by tag.
 *
 * Side effect: when body's bg is consumed by the canvas (html had none),
 * set doc_bg_suppress_body so paint_rt_node skips body's own bg paint -
 * otherwise body would paint a second, smaller (margin-inset) rect of
 * the same color, which is wrong if html bg is later set or if the body
 * has a non-default border.*/
int document_bg() {
    int html_bg = -1;
    int body_bg = -1;
    for (int n = 0; n < nodes_count; n++) {
        int tag = n_tag[n];
        if (tag == T_HTML && html_bg < 0)
            html_bg = cs_bg[n];
        else if (tag == T_BODY && body_bg < 0)
            body_bg = cs_bg[n];
    }
    doc_bg_suppress_body = 0;
    if (html_bg >= 0)
        return html_bg;
    if (body_bg >= 0) {
        doc_bg_suppress_body = 1;
        return body_bg;
    }
    return page_bg;
}

void render() {
    if (gui_win_begin_paint(win) != 0)
        return;
    /* Drawing inside begin_paint targets the window's offscreen surface
     * which has its own (0,0) origin; do NOT use gui_win_content_x/y
     * here.  Mouse handlers translate screen coords back to surface coords
     * separately.*/
    int cx = 0;
    int cy = 0;

    /* Surface background (covers everything before chrome paints over) */
    gfx2d_rect_fill(cx, cy, cur_cw, cur_ch, page_bg);

    /* Document background: html bg, then body bg, then white. Filled across
     * the full web viewport so a centered body still sits over its
     * propagated page color (CSS canvas-painting rule).*/
    int doc_color = document_bg();
    gfx2d_rect_fill(cx + viewport_x(), cy + viewport_y(), cur_cw, viewport_h(), doc_color);

    /* address bar */
    draw_address_bar(cx, cy, cur_cw);

    /* viewport (clipped) - paint the render tree into the content area.
     * paint_clip_init seeds the userland clip stack so OVERFLOW_HIDDEN
     * pushes intersect with the viewport rect.*/
    int vx = cx + viewport_x();
    int vy = cy + viewport_y();
    paint_clip_init(vx, vy, cur_cw - 12, viewport_h());

    if (rt_count > 0)
        paint_rt_node(0);

    /* Out-of-flow positioned subtrees paint AFTER the in-flow walk, in
     * z-index ascending order (document order as the stable tiebreaker).
     * Insertion sort runs in-place on rt_oof_list; layout rebuilds the
     * list each render-tree pass so the mutation never leaks across
     * frames. Reference:
     * blink/Source/core/paint/PaintLayerStackingNode.cpp
     * PaintLayerStackingNode::dirtyZOrderLists + sort by z-index.*/
    int oof_n = rt_oof_count;
    int oi;
    for (oi = 1; oi < oof_n; oi = oi + 1) {
        int key_n = rt_oof_list[oi];
        int key_z = cs_z_index[rt_style[key_n]];
        int oj = oi - 1;
        while (oj >= 0 && cs_z_index[rt_style[rt_oof_list[oj]]] > key_z) {
            rt_oof_list[oj + 1] = rt_oof_list[oj];
            oj = oj - 1;
        }
        rt_oof_list[oj + 1] = key_n;
    }
    for (oi = 0; oi < oof_n; oi = oi + 1)
        paint_rt_node(rt_oof_list[oi]);

    gfx2d_clip_clear();

    /* scrollbar */
    draw_scrollbar(cx, cy + viewport_y());

    /* status bar */
    draw_status_bar(cx, cy + cur_ch - STATUS_H, cur_cw);

    gui_win_end_paint(win);
    gui_win_present(win);
}

void error_page(char *msg) {
    /* Reset all pipeline state and draw the error inline. */
    nodes_count = 0;
    attr_pool_pos = 1;
    rt_count = 0;
    cs_count = 0;
    la_count = 0;
    page_bg = 0xFFE8E8;
    page_fg = 0x000000;
    doc_h = 40;
    if (gui_win_begin_paint(win) != 0)
        return;
    gfx2d_rect_fill(0, 0, cur_cw, cur_ch, page_bg);
    draw_address_bar(0, 0, cur_cw);
    int vx = viewport_x();
    int vy = viewport_y();
    gfx2d_text(vx + 8, vy + 16, msg, 0x800000, 0);
    draw_scrollbar(0, viewport_y());
    draw_status_bar(0, cur_ch - STATUS_H, cur_cw);
    gui_win_end_paint(win);
    gui_win_present(win);
}
