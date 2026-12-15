/**
 * @file gfx2d.cc
 * @brief Manage graphics surfaces, frame presentation and interactive controls.
 *
 * Coordinates desktop and fullscreen ownership, allocates surfaces and runs
 * window and dialog event loops. Drawing and target selection live in graphics.cc.
 */

#include "gfx2d.h"
#include "desktop.h"
#include "font_8x8.h"
#include "fontsys.h"
#include "gfx2d_handoff.h"
#include "graphics.h"
#include "gui.h"
#include "keyboard.h"
#include "memory.h"
#include "mouse.h"
#include "process.h"
#include "serial.h"
#include "shell.h"
#include "simd.h"
#include "string.h"
#include "timer.h"
#include "ui.h"
#include "vfs.h"
#include "vga.h"

static gfx2d_handoff_t g2d_handoff;

#define GFX2D_PROCESS_RELEASE_RETRIES 4096u
#define GFX2D_PROCESS_RELEASE_DEFERRED -2

typedef struct {
    uint32_t remaining;
    int bounded;
} gfx2d_release_budget_t;

/* Offscreen surface pool */
static uint32_t *g2d_surf_data[GFX2D_MAX_SURFACES];
static int g2d_surf_w[GFX2D_MAX_SURFACES];
static int g2d_surf_h[GFX2D_MAX_SURFACES];
static int g2d_surf_used[GFX2D_MAX_SURFACES];

#define G2D_W VGA_GFX_WIDTH
#define G2D_H VGA_GFX_HEIGHT

static void gfx2d_init_locked(void) {
    /* Leave allocated surfaces intact when resuming a minimized application. */
    gfx_init();
    gfx2d_surface_unset_active();
    gfx2d_clip_set(0, 0, G2D_W, G2D_H);
    gfx2d_clip_clear();
    gfx2d_blend_mode(GFX2D_BLEND_NORMAL);
    serial_printf("[gfx2d] initialized\n");
}

void gfx2d_init(void) {
    int writer_lease = gfx2d_shared_writer_begin();
    gfx2d_init_locked();
    gfx2d_shared_writer_end(writer_lease);
}

static int g2d_debug_frame = 0;
static uint32_t g2d_last_flip_ms = 0;

void gfx2d_clear(uint32_t color) {
    uint32_t *pixels = gfx2d_get_active_fb();
    if (pixels != gfx_screen_framebuffer()) {
        simd_memset32(pixels, color, (uint32_t)(gfx2d_width() * gfx2d_height()));
        return;
    }
    if (g2d_debug_frame < 3)
        serial_printf("[gfx2d] clear frame=%d\n", g2d_debug_frame);
    vga_clear_screen(color);
}

void gfx2d_flip(void) {
    if (gfx2d_fullscreen_active()) {
        uint32_t now = timer_get_uptime_ms();
        if (g2d_last_flip_ms != 0) {
            /* Yield until ~16ms have elapsed.  Was hlt - but if the calling
             * process happens to be running with IF=0 (e.g. if a kernel call
             * earlier disabled interrupts and never re-enabled), hlt waits
             * for an IRQ that never arrives and the app freezes.  Yielding to
             * the scheduler is safer and lets other processes run while we
             * wait for the next frame.*/
            while ((uint32_t)(now - g2d_last_flip_ms) < 16u) {
                process_yield();
                now = timer_get_uptime_ms();
            }
        }
        g2d_last_flip_ms = now;
    } else {
        /* Windowed mode: still cap to ~60 fps so app loops don't flood
         * VRAM with memcpy calls faster than QEMU can display them.*/
        if (!vga_flip_ready())
            return;
        g2d_last_flip_ms = 0;
    }

    if (g2d_debug_frame < 3)
        serial_printf("[gfx2d] flip frame=%d\n", g2d_debug_frame);
    g2d_debug_frame++;
    vga_flip();
}

int gfx2d_surface_alloc(int w, int h) {
    if (w <= 0 || h <= 0 || (uint32_t)w > (0xFFFFFFFFu / 4u) / (uint32_t)h)
        return -1;
    uint32_t count = (uint32_t)w * (uint32_t)h;
    for (int i = 0; i < GFX2D_MAX_SURFACES; i++) {
        if (g2d_surf_used[i])
            continue;
        uint32_t *pixels = (uint32_t *)kmalloc(count * 4u);
        if (!pixels)
            return -1;
        simd_memset32(pixels, 0, count);
        g2d_surf_data[i] = pixels;
        g2d_surf_w[i] = w;
        g2d_surf_h[i] = h;
        g2d_surf_used[i] = 1;
        return i;
    }
    return -1;
}

void gfx2d_surface_free(int handle) {
    uint32_t *old_data;
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES)
        return;
    if (!g2d_surf_used[handle])
        return;
    old_data = g2d_surf_data[handle];
    if (gfx2d_get_active_fb() == old_data)
        gfx2d_surface_unset_active();
    __atomic_store_n(&g2d_surf_used[handle], 0, __ATOMIC_SEQ_CST);
    g2d_surf_data[handle] = NULL;
    g2d_surf_w[handle] = 0;
    g2d_surf_h[handle] = 0;
    if (old_data)
        kfree(old_data);
}

void gfx2d_surface_fill(int handle, uint32_t color) {
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES || !g2d_surf_used[handle])
        return;
    int n = g2d_surf_w[handle] * g2d_surf_h[handle];
    simd_memset32(g2d_surf_data[handle], color, (uint32_t)n);
}

/* Copy current main framebuffer into an existing surface (fast memcpy). */
void gfx2d_capture_screen_to_surface(int handle) {
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES || !g2d_surf_used[handle])
        return;
    int sw = g2d_surf_w[handle];
    int sh = g2d_surf_h[handle];
    if (sw != G2D_W || sh != G2D_H)
        return; /* only full-screen captures supported */
    memcpy(g2d_surf_data[handle], gfx_screen_framebuffer(), (size_t)G2D_W * (size_t)G2D_H * 4u);
}

uint32_t *gfx2d_surface_data(int handle, int *w, int *h) {
    if (handle < 0 || handle >= GFX2D_MAX_SURFACES || !g2d_surf_used[handle])
        return NULL;
    if (w)
        *w = g2d_surf_w[handle];
    if (h)
        *h = g2d_surf_h[handle];
    return g2d_surf_data[handle];
}

/* Fullscreen mode owns the shared back buffer after desktop quiescence. */

static uint32_t g2d_handoff_save_and_cli(void) {
    uint32_t eflags;
    __asm__ volatile("" ::: "memory");
    __asm__ volatile("pushf; pop %0; cli" : "=r"(eflags));
    __asm__ volatile("" ::: "memory");
    return eflags;
}

static void g2d_handoff_restore_if(uint32_t eflags) {
    __asm__ volatile("" ::: "memory");
    if (eflags & (1u << 9))
        __asm__ volatile("sti");
    __asm__ volatile("" ::: "memory");
}

int gfx2d_desktop_render_begin(void) {
    uint32_t eflags = g2d_handoff_save_and_cli();
    int acquired = gfx2d_handoff_desktop_begin(&g2d_handoff, process_get_current_pid() + 1u);
    g2d_handoff_restore_if(eflags);
    return acquired;
}

int gfx2d_shared_writer_try_begin(void) {
    uint32_t eflags = g2d_handoff_save_and_cli();
    int acquired = gfx2d_handoff_writer_begin(&g2d_handoff, process_get_current_pid() + 1u);
    g2d_handoff_restore_if(eflags);
    return acquired;
}

int gfx2d_desktop_writer_owned_by_other(void) {
    return gfx2d_handoff_desktop_owned_by_other(&g2d_handoff, process_get_current_pid() + 1u);
}

void gfx2d_shared_writer_end(int lease) {
    if (lease == GFX2D_HANDOFF_WRITER_DESKTOP)
        gfx2d_desktop_render_end();
}

int gfx2d_shared_writer_begin(void) {
    int lease;
    do {
        lease = gfx2d_shared_writer_try_begin();
        if (lease == GFX2D_HANDOFF_WRITER_BUSY)
            process_yield();
    } while (lease == GFX2D_HANDOFF_WRITER_BUSY);
    return lease;
}

void gfx2d_desktop_render_end(void) {
    int released = gfx2d_handoff_desktop_end_owned(&g2d_handoff, process_get_current_pid() + 1u);
    if (released < 0)
        serial_printf("[gfx2d] ignored desktop render end from non-owner\n");
}

void gfx2d_fullscreen_enter(void) {
    int acquired;
    uint32_t eflags;
    uint32_t owner = process_get_current_pid() + 1u;
    do {
        eflags = g2d_handoff_save_and_cli();
        acquired = gfx2d_handoff_try_request_fullscreen(&g2d_handoff, owner);
        g2d_handoff_restore_if(eflags);
        if (!acquired)
            process_yield();
    } while (!acquired);
    while (!gfx2d_handoff_desktop_quiescent(&g2d_handoff))
        process_yield();
    do {
        eflags = g2d_handoff_save_and_cli();
        acquired = gfx2d_handoff_try_mark_fullscreen_entered(&g2d_handoff, owner);
        g2d_handoff_restore_if(eflags);
        if (!acquired)
            process_yield();
    } while (!acquired);
    g2d_last_flip_ms = 0;
    vga_set_vsync_wait(false);
    /* Refresh the framebuffer pointer in case it changed */
    gfx_init();
    serial_printf("[gfx2d] fullscreen mode entered (fb=%x)\n", (uint32_t)gfx_screen_framebuffer());
}

static int gfx2d_release_budget_take(gfx2d_release_budget_t *budget) {
    if (!budget || !budget->bounded)
        return 1;
    if (budget->remaining == 0u)
        return 0;
    budget->remaining--;
    return 1;
}

static void gfx2d_release_budget_pause(void) {
    __asm__ volatile("pause");
}

static int gfx2d_fullscreen_release_token(uint32_t owner, int warn_non_owner,
                                          gfx2d_release_budget_t *budget) {
    int finished;
    int released;
    uint32_t eflags;
    do {
        if (!gfx2d_release_budget_take(budget))
            return GFX2D_PROCESS_RELEASE_DEFERRED;
        eflags = g2d_handoff_save_and_cli();
        released = gfx2d_handoff_try_prepare_fullscreen_release(&g2d_handoff, owner);
        g2d_handoff_restore_if(eflags);
        if (released == GFX2D_HANDOFF_RELEASE_BUSY)
            gfx2d_release_budget_pause();
    } while (released == GFX2D_HANDOFF_RELEASE_BUSY);
    if (released == GFX2D_HANDOFF_RELEASE_NON_OWNER) {
        if (warn_non_owner)
            serial_printf("[gfx2d] ignored fullscreen exit from non-owner\n");
        return released;
    }
    if (released == GFX2D_HANDOFF_RELEASE_ENTERED_FINAL) {
        /* Restore process-global render state before the desktop gate opens. */
        gfx2d_surface_unset_active();
        gfx2d_clip_clear();
        gfx2d_blend_mode(GFX2D_BLEND_NORMAL);
        g2d_last_flip_ms = 0;
        vga_set_vsync_wait(true);
    }
    if (released == GFX2D_HANDOFF_RELEASE_ENTERED_FINAL ||
        released == GFX2D_HANDOFF_RELEASE_PENDING_FINAL) {
        do {
            if (!gfx2d_release_budget_take(budget))
                return GFX2D_PROCESS_RELEASE_DEFERRED;
            eflags = g2d_handoff_save_and_cli();
            finished = gfx2d_handoff_try_finish_fullscreen_release(&g2d_handoff, owner);
            g2d_handoff_restore_if(eflags);
            if (finished == GFX2D_HANDOFF_RELEASE_BUSY)
                gfx2d_release_budget_pause();
        } while (finished == GFX2D_HANDOFF_RELEASE_BUSY);
        if (finished != GFX2D_HANDOFF_RELEASE_ENTERED_FINAL) {
            serial_printf("[gfx2d] fullscreen release finalization failed\n");
            return GFX2D_HANDOFF_RELEASE_NON_OWNER;
        }
        if (released == GFX2D_HANDOFF_RELEASE_ENTERED_FINAL)
            serial_printf("[gfx2d] fullscreen mode exited\n");
    }
    return released;
}

static int gfx2d_fullscreen_release_token_all(uint32_t owner, gfx2d_release_budget_t *budget,
                                              uint32_t *released_depth) {
    uint32_t depth = 0u;
    int released;
    do {
        released = gfx2d_fullscreen_release_token(owner, 0, budget);
        if (released == GFX2D_PROCESS_RELEASE_DEFERRED)
            return 0;
        if (released > 0)
            depth++;
    } while (released == GFX2D_HANDOFF_RELEASE_NESTED);
    if (released_depth)
        *released_depth = depth;
    return 1;
}

void gfx2d_fullscreen_exit(void) {
    gfx2d_release_budget_t budget = {0u, 0};
    (void)gfx2d_fullscreen_release_token(process_get_current_pid() + 1u, 1, &budget);
}

uint32_t gfx2d_fullscreen_release_all(void) {
    gfx2d_release_budget_t budget = {0u, 0};
    uint32_t released_depth = 0u;
    (void)gfx2d_fullscreen_release_token_all(process_get_current_pid() + 1u, &budget,
                                             &released_depth);
    return released_depth;
}

static int gfx2d_release_process_ownership_with_budget(uint32_t pid,
                                                       gfx2d_release_budget_t *budget) {
    int owns_desktop;
    int released;
    uint32_t eflags;
    uint32_t owner;
    if (pid == 0u || pid == 0xFFFFFFFFu)
        return 1;
    owner = pid + 1u;
    if (!gfx2d_fullscreen_release_token_all(owner, budget, NULL))
        return 0;
    do {
        if (!gfx2d_release_budget_take(budget))
            return 0;
        eflags = g2d_handoff_save_and_cli();
        owns_desktop = gfx2d_handoff_owner_has_desktop(&g2d_handoff, owner);
        g2d_handoff_restore_if(eflags);
        if (owns_desktop < 0)
            gfx2d_release_budget_pause();
    } while (owns_desktop < 0);
    if (owns_desktop) {
        /* Restore shared render state while the dead/current owner still gates it. */
        gfx2d_surface_unset_active();
        gfx2d_clip_clear();
        gfx2d_blend_mode(GFX2D_BLEND_NORMAL);
    }
    do {
        if (!gfx2d_release_budget_take(budget))
            return 0;
        eflags = g2d_handoff_save_and_cli();
        released = gfx2d_handoff_desktop_end(&g2d_handoff, owner);
        g2d_handoff_restore_if(eflags);
        if (released == 0)
            gfx2d_release_budget_pause();
    } while (released == 0 || released == 1);
    return 1;
}

void gfx2d_release_process_ownership(uint32_t pid) {
    gfx2d_release_budget_t budget = {0u, 0};
    (void)gfx2d_release_process_ownership_with_budget(pid, &budget);
}

int gfx2d_try_release_process_ownership(uint32_t pid) {
    gfx2d_release_budget_t budget = {
        GFX2D_PROCESS_RELEASE_RETRIES,
        1,
    };
    return gfx2d_release_process_ownership_with_budget(pid, &budget);
}

int gfx2d_try_process_owns_render_state(uint32_t pid) {
    if (pid == 0u || pid == 0xFFFFFFFFu)
        return 0;
    uint32_t eflags = g2d_handoff_save_and_cli();
    int owns_state = gfx2d_handoff_owner_has_state(&g2d_handoff, pid + 1u);
    g2d_handoff_restore_if(eflags);
    return owns_state;
}

int gfx2d_process_owns_render_state(uint32_t pid) {
    int owns_state;
    do {
        owns_state = gfx2d_try_process_owns_render_state(pid);
        if (owns_state < 0)
            __asm__ volatile("pause");
    } while (owns_state < 0);
    return owns_state;
}

int gfx2d_fullscreen_active(void) {
    return gfx2d_handoff_fullscreen_active(&g2d_handoff);
}

int gfx2d_should_quit(void) {
    return shell_jit_program_was_killed();
}

void gfx2d_minimize(const char *app_name) {
    /* Release every nested lease so the desktop can render. */
    uint32_t suspended_depth = gfx2d_fullscreen_release_all();
    if (suspended_depth == 0u)
        return;
    /* Suspend JIT input routing so keys go to the shell/desktop */
    shell_jit_program_suspend();
    /* Run the desktop with a taskbar button for this app */
    desktop_run_minimized_loop(app_name);
    /* Resume JIT input routing for the app */
    shell_jit_program_resume();
    /* Restore the caller's original nesting depth. */
    while (suspended_depth != 0u) {
        suspended_depth--;
        gfx2d_fullscreen_enter();
    }
}

/* App Toolbar (title bar with close/minimize for fullscreen apps) */

int gfx2d_app_toolbar(const char *title, int mx, int my, int clicked) {
    int w = gfx2d_width();
    int h = GFX2D_TOOLBAR_H;
    int btn_sz = h - 4;
    if (btn_sz < 8)
        btn_sz = 8;
    int btn_y = (h - btn_sz) / 2;
    int btn_gap = 2;

    /* Title bar gradient background (Win95-style blue) */
    gfx2d_gradient_h(0, 0, w, h, 0x000080u, 0x1084D0u);

    /* Title text (white, with shadow) */
    gfx2d_text(6, (h - 8) / 2, title, 0xFFFFFFu, GFX2D_FONT_NORMAL);

    /* Close button [X] - right side */
    int close_x = w - 2 - btn_sz;
    gfx2d_rect_fill(close_x, btn_y, btn_sz, btn_sz, 0xC0C0C0u);
    gfx2d_bevel(close_x, btn_y, btn_sz, btn_sz, 1);
    gfx2d_text(close_x + (btn_sz - 8) / 2, btn_y + (btn_sz - 8) / 2, "X", 0x000000u,
               GFX2D_FONT_NORMAL);

    /* Minimize button [_] - left of close */
    int min_x = close_x - btn_gap - btn_sz;
    gfx2d_rect_fill(min_x, btn_y, btn_sz, btn_sz, 0xC0C0C0u);
    gfx2d_bevel(min_x, btn_y, btn_sz, btn_sz, 1);
    gfx2d_text(min_x + (btn_sz - 8) / 2, btn_y + (btn_sz - 8) / 2 + 1, "_", 0x000000u,
               GFX2D_FONT_NORMAL);

    /* Bottom border line */
    gfx2d_hline(0, h - 1, w, 0x808080u);

    /* Hit-test buttons on click */
    if (clicked && my >= btn_y && my < btn_y + btn_sz) {
        if (mx >= close_x && mx < close_x + btn_sz) {
            return GFX2D_TOOLBAR_CLOSE;
        }
        if (mx >= min_x && mx < min_x + btn_sz) {
            return GFX2D_TOOLBAR_MINIMIZE;
        }
    }
    return GFX2D_TOOLBAR_NONE;
}

/* Windowed App Frame Helper (for fullscreen apps) */

static int g2d_win_x = 80;
static int g2d_win_y = 60;
static int g2d_win_w = 480;
static int g2d_win_h = 320;
static int g2d_win_dragging = 0;
static int g2d_win_drag_off_x = 0;
static int g2d_win_drag_off_y = 0;

static int g2d_clamp_i(int v, int lo, int hi) {
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

void gfx2d_window_reset(int x, int y, int w, int h) {
    int sw = gfx2d_width();
    int sh = gfx2d_height();

    if (w < 120)
        w = 120;
    if (h < 80)
        h = 80;
    if (w > sw)
        w = sw;
    if (h > sh)
        h = sh;

    g2d_win_w = w;
    g2d_win_h = h;
    g2d_win_x = g2d_clamp_i(x, 0, sw - g2d_win_w);
    g2d_win_y = g2d_clamp_i(y, 0, sh - g2d_win_h);
    g2d_win_dragging = 0;
    g2d_win_drag_off_x = 0;
    g2d_win_drag_off_y = 0;
}

int gfx2d_window_frame(const char *title, int mx, int my, int clicked, int mouse_down) {
    int title_h = GFX2D_TOOLBAR_H;
    int btn_sz = 14;
    int btn_pad = 3;
    int action = GFX2D_WINDOW_NONE;

    int close_x = g2d_win_x + g2d_win_w - btn_pad - btn_sz;
    int min_x = close_x - 2 - btn_sz;
    int btn_y = g2d_win_y + btn_pad;

    if (clicked) {
        if (my >= btn_y && my < btn_y + btn_sz) {
            if (mx >= close_x && mx < close_x + btn_sz) {
                action = GFX2D_WINDOW_CLOSE;
            } else if (mx >= min_x && mx < min_x + btn_sz) {
                action = GFX2D_WINDOW_MINIMIZE;
            }
        }

        if (action == GFX2D_WINDOW_NONE && mx >= g2d_win_x && mx < g2d_win_x + g2d_win_w &&
            my >= g2d_win_y && my < g2d_win_y + title_h) {
            g2d_win_dragging = 1;
            g2d_win_drag_off_x = mx - g2d_win_x;
            g2d_win_drag_off_y = my - g2d_win_y;
        }
    }

    if (!mouse_down) {
        g2d_win_dragging = 0;
    }

    if (g2d_win_dragging) {
        int sw = gfx2d_width();
        int sh = gfx2d_height();
        int nx = mx - g2d_win_drag_off_x;
        int ny = my - g2d_win_drag_off_y;
        g2d_win_x = g2d_clamp_i(nx, 0, sw - g2d_win_w);
        g2d_win_y = g2d_clamp_i(ny, 0, sh - g2d_win_h);
    }

    gfx2d_shadow(g2d_win_x + 3, g2d_win_y + 3, g2d_win_w, g2d_win_h, 2, 0x000000u);
    gfx2d_rect_fill(g2d_win_x, g2d_win_y, g2d_win_w, g2d_win_h, 0xC0C0C0u);
    gfx2d_bevel(g2d_win_x, g2d_win_y, g2d_win_w, g2d_win_h, 1);

    gfx2d_gradient_h(g2d_win_x + 2, g2d_win_y + 2, g2d_win_w - 4, title_h - 2, 0x000080u,
                     0x1084D0u);
    gfx2d_text(g2d_win_x + 8, g2d_win_y + 6, title, 0xFFFFFFu, GFX2D_FONT_NORMAL);

    gfx2d_rect_fill(close_x, btn_y, btn_sz, btn_sz, 0xC0C0C0u);
    gfx2d_bevel(close_x, btn_y, btn_sz, btn_sz, 1);
    gfx2d_text(close_x + 3, btn_y + 3, "X", 0x000000u, GFX2D_FONT_NORMAL);

    gfx2d_rect_fill(min_x, btn_y, btn_sz, btn_sz, 0xC0C0C0u);
    gfx2d_bevel(min_x, btn_y, btn_sz, btn_sz, 1);
    gfx2d_text(min_x + 4, btn_y + 3, "_", 0x000000u, GFX2D_FONT_NORMAL);

    return action;
}

int gfx2d_window_x(void) {
    return g2d_win_x;
}

int gfx2d_window_y(void) {
    return g2d_win_y;
}

int gfx2d_window_w(void) {
    return g2d_win_w;
}

int gfx2d_window_h(void) {
    return g2d_win_h;
}

int gfx2d_window_content_x(void) {
    return g2d_win_x + 2;
}

int gfx2d_window_content_y(void) {
    return g2d_win_y + GFX2D_TOOLBAR_H + 1;
}

int gfx2d_window_content_w(void) {
    return g2d_win_w - 4;
}

int gfx2d_window_content_h(void) {
    return g2d_win_h - GFX2D_TOOLBAR_H - 3;
}

/* Mouse Cursor Rendering (for fullscreen apps) */

/* 8x10 arrow cursor bitmap (matches drivers/mouse.cc) */
#define G2D_CURSOR_W 8
#define G2D_CURSOR_H 10

static const uint8_t g2d_cursor_bitmap[G2D_CURSOR_H] = {
    0x80, /* X....... */
    0xC0, /* XX...... */
    0xE0, /* XXX..... */
    0xF0, /* XXXX.... */
    0xF8, /* XXXXX... */
    0xFC, /* XXXXXX.. */
    0xFE, /* XXXXXXX. */
    0xF0, /* XXXX.... */
    0xD8, /* XX.XX... */
    0x18  /* ...XX... */
};

static const uint8_t g2d_cursor_outline[G2D_CURSOR_H] = {
    0xC0, /* XX...... */
    0xE0, /* XXX..... */
    0xF0, /* XXXX.... */
    0xF8, /* XXXXX... */
    0xFC, /* XXXXXX.. */
    0xFE, /* XXXXXXX. */
    0xFF, /* XXXXXXXX */
    0xF8, /* XXXXX... */
    0xFC, /* XXXXXX.. */
    0x3C  /* ..XXXX.. */
};

/* Save-under buffer for cursor */
static uint32_t g2d_cursor_under[G2D_CURSOR_W * G2D_CURSOR_H];
static int g2d_cursor_saved_x = -1;
static int g2d_cursor_saved_y = -1;

/* Restore pixels under cursor (call before canvas drawing operations) */
void gfx2d_cursor_hide(void) {
    uint32_t *fb = gfx_screen_framebuffer();
    if (g2d_cursor_saved_x >= 0) {
        for (int row = 0; row < G2D_CURSOR_H; row++) {
            uint8_t outline = g2d_cursor_outline[row];
            for (int col = 0; col < G2D_CURSOR_W; col++) {
                int px = g2d_cursor_saved_x + col;
                int py = g2d_cursor_saved_y + row;
                uint8_t mask = (uint8_t)(0x80U >> (unsigned)col);
                if (outline & mask) {
                    if (px >= 0 && px < G2D_W && py >= 0 && py < G2D_H) {
                        fb[(uint32_t)py * G2D_W + (uint32_t)px] =
                            g2d_cursor_under[row * G2D_CURSOR_W + col];
                    }
                }
            }
        }
        g2d_cursor_saved_x = -1; /* Mark as hidden */
    }
}

/* Restore the cursor before drawing a patch. gfx2d_move_cursor() then
 * captures the new background and presents both cursor positions. */
void gfx2d_begin_update(int x, int y, int w, int h) {
    if (g2d_cursor_saved_x >= 0)
        vga_mark_dirty(g2d_cursor_saved_x, g2d_cursor_saved_y, G2D_CURSOR_W, G2D_CURSOR_H);
    gfx2d_cursor_hide();
    vga_mark_dirty(x, y, w, h);
}

void gfx2d_move_cursor(void) {
    if (g2d_cursor_saved_x >= 0)
        vga_mark_dirty(g2d_cursor_saved_x, g2d_cursor_saved_y, G2D_CURSOR_W, G2D_CURSOR_H);
    gfx2d_draw_cursor();
    vga_mark_dirty(g2d_cursor_saved_x, g2d_cursor_saved_y, G2D_CURSOR_W, G2D_CURSOR_H);
    gfx2d_flip();
}

void gfx2d_draw_cursor(void) {
    int mx = mouse.x;
    int my = mouse.y;
    uint32_t *fb = gfx_screen_framebuffer();

    /* Restore pixels under previous cursor position */
    if (g2d_cursor_saved_x >= 0) {
        for (int row = 0; row < G2D_CURSOR_H; row++) {
            uint8_t outline = g2d_cursor_outline[row];
            for (int col = 0; col < G2D_CURSOR_W; col++) {
                int px = g2d_cursor_saved_x + col;
                int py = g2d_cursor_saved_y + row;
                uint8_t mask = (uint8_t)(0x80U >> (unsigned)col);
                if (outline & mask) {
                    /* Only restore pixels that were part of cursor */
                    if (px >= 0 && px < G2D_W && py >= 0 && py < G2D_H) {
                        fb[(uint32_t)py * G2D_W + (uint32_t)px] =
                            g2d_cursor_under[row * G2D_CURSOR_W + col];
                    }
                }
            }
        }
    }

    /* Save pixels under new cursor position */
    for (int row = 0; row < G2D_CURSOR_H; row++) {
        for (int col = 0; col < G2D_CURSOR_W; col++) {
            int px = mx + col;
            int py = my + row;
            if (px >= 0 && px < G2D_W && py >= 0 && py < G2D_H) {
                g2d_cursor_under[row * G2D_CURSOR_W + col] =
                    fb[(uint32_t)py * G2D_W + (uint32_t)px];
            }
        }
    }
    g2d_cursor_saved_x = mx;
    g2d_cursor_saved_y = my;

    /* Draw cursor at new position */
    for (int row = 0; row < G2D_CURSOR_H; row++) {
        uint8_t outline = g2d_cursor_outline[row];
        uint8_t fill = g2d_cursor_bitmap[row];
        for (int col = 0; col < G2D_CURSOR_W; col++) {
            int px = mx + col;
            int py = my + row;
            uint8_t mask = (uint8_t)(0x80U >> (unsigned)col);
            if (px < 0 || px >= G2D_W || py < 0 || py >= G2D_H)
                continue;
            if (fill & mask) {
                fb[(uint32_t)py * G2D_W + (uint32_t)px] = 0x00FFFFFFu;
            } else if (outline & mask) {
                fb[(uint32_t)py * G2D_W + (uint32_t)px] = 0x00000000u;
            }
        }
    }
}

/* Route picker events to the active window or the fullscreen framebuffer. */

#define FDLG_SC_ESCAPE 0x01
#define FDLG_SC_BACKSPACE 0x0E
#define FDLG_SC_ENTER 0x1C
#define FDLG_SC_ARROW_UP 0x48
#define FDLG_SC_ARROW_DOWN 0x50
#define FDLG_SC_PAGE_UP 0x49
#define FDLG_SC_PAGE_DOWN 0x51

#define FDLG_BACKDROP_PAD 4

static void fdlg_copy_region(uint32_t *buf, const uint32_t *fb, int stride, int x, int y, int w,
                             int h) {
    for (int row = 0; row < h; row++) {
        memcpy(buf + row * w, fb + (uint32_t)(y + row) * (uint32_t)stride + (uint32_t)x,
               (uint32_t)w * 4u);
    }
}

static void fdlg_restore_region(uint32_t *fb, int stride, const uint32_t *buf, int x, int y, int w,
                                int h) {
    for (int row = 0; row < h; row++) {
        memcpy(fb + (uint32_t)(y + row) * (uint32_t)stride + (uint32_t)x, buf + row * w,
               (uint32_t)w * 4u);
    }
}

static void fdlg_handle_key(gfx2d_file_dialog_t *dlg, uint8_t scancode, char ch) {
    if (scancode == FDLG_SC_ESCAPE) {
        dlg->done = true;
        return;
    }

    if (scancode == FDLG_SC_ENTER) {
        gfx2d_picker_confirm(dlg);
        return;
    }

    if (scancode == FDLG_SC_ARROW_UP || scancode == FDLG_SC_ARROW_DOWN ||
        scancode == FDLG_SC_PAGE_UP || scancode == FDLG_SC_PAGE_DOWN) {
        if (!dlg->file_count ||
            (scancode == FDLG_SC_ARROW_UP && dlg->selected_index <= 0) ||
            (scancode == FDLG_SC_ARROW_DOWN && dlg->selected_index == dlg->file_count - 1))
            return;
        fdlg_layout_t layout = ui_file_dialog_layout(dlg);
        int rows = layout.items_visible;
        bool page = scancode == FDLG_SC_PAGE_UP || scancode == FDLG_SC_PAGE_DOWN;
        int step = page ? rows : 1;
        if (scancode == FDLG_SC_ARROW_UP || scancode == FDLG_SC_PAGE_UP)
            step = -step;
        int next = g2d_clamp_i(dlg->selected_index + step, 0, dlg->file_count - 1);
        gfx2d_picker_select(dlg, next);
        if (page) {
            int last = dlg->file_count > rows ? dlg->file_count - rows : 0;
            dlg->scroll_offset = g2d_clamp_i(dlg->scroll_offset + step, 0, last);
        }
        if (next < dlg->scroll_offset)
            dlg->scroll_offset = next;
        if (next >= dlg->scroll_offset + rows)
            dlg->scroll_offset = next - rows + 1;
        return;
    }

    if (scancode == FDLG_SC_BACKSPACE) {
        if (dlg->input_len > 0) {
            dlg->input_len--;
            dlg->input[dlg->input_len] = '\0';
        }
        return;
    }

    /* Regular printable character */
    if (ch >= 32 && ch < 127 && dlg->input_len < VFS_MAX_NAME - 1) {
        dlg->input[dlg->input_len++] = ch;
        dlg->input[dlg->input_len] = '\0';
    }
}

static void fdlg_handle_mouse(gfx2d_file_dialog_t *dlg, int16_t mx, int16_t my, uint8_t buttons,
                              uint8_t prev_buttons) {
    bool pressed = (buttons & MOUSE_LEFT) && !(prev_buttons & MOUSE_LEFT);
    if (!pressed)
        return;

    fdlg_layout_t L = ui_file_dialog_layout(dlg);

    /* Scrollbar clicks */
    {
        bool page = false;
        int dir = ui_vscrollbar_hit(L.scrollbar, mx, my, &page);
        if (dir != 0) {
            int max_scroll = dlg->file_count - L.items_visible;
            if (max_scroll < 0)
                max_scroll = 0;
            if (page)
                dlg->scroll_offset += dir * L.items_visible;
            else
                dlg->scroll_offset += dir;
            if (dlg->scroll_offset < 0)
                dlg->scroll_offset = 0;
            if (dlg->scroll_offset > max_scroll)
                dlg->scroll_offset = max_scroll;
            return;
        }
    }

    /* OK button */
    if (ui_contains(L.ok_btn, mx, my)) {
        gfx2d_picker_confirm(dlg);
        return;
    }

    /* Cancel button */
    if (ui_contains(L.cancel_btn, mx, my)) {
        dlg->done = true;
        return;
    }

    /* File list item click */
    {
        ui_rect_t items_area = ui_rect(L.list.x, (int16_t)L.items_y, L.list.w, (uint16_t)L.items_h);
        if (ui_contains(items_area, mx, my)) {
            int item = ((int)my - L.items_y) / FDLG_ITEM_H + dlg->scroll_offset;
            if (item >= 0 && item < dlg->file_count) {
                bool activate = dlg->selected_index == item &&
                                (dlg->files[item].is_directory || !dlg->save_mode);
                gfx2d_picker_select(dlg, item);
                if (activate)
                    gfx2d_picker_confirm(dlg);
            }
        }
    }
}

static void fdlg_handle_scroll(gfx2d_file_dialog_t *dlg, int8_t delta) {
    fdlg_layout_t L = ui_file_dialog_layout(dlg);
    int max_scroll = dlg->file_count - L.items_visible;
    if (max_scroll < 0)
        max_scroll = 0;
    dlg->scroll_offset += (int)delta;
    if (dlg->scroll_offset < 0)
        dlg->scroll_offset = 0;
    if (dlg->scroll_offset > max_scroll)
        dlg->scroll_offset = max_scroll;
}

static int fdlg_run_screen(gfx2d_file_dialog_t *dlg) {
    uint8_t prev_buttons = mouse.buttons;
    fdlg_layout_t L = ui_file_dialog_layout(dlg);
    int bx = (int)L.dialog.x - FDLG_BACKDROP_PAD;
    int by = (int)L.dialog.y - FDLG_BACKDROP_PAD;
    int bw = (int)L.dialog.w + FDLG_BACKDROP_PAD * 2;
    int bh = (int)L.dialog.h + FDLG_BACKDROP_PAD * 2;
    uint32_t *backdrop = NULL;
    uint32_t *fb;
    int writer_lease = gfx2d_shared_writer_begin();
    int result = 0;

    fb = gfx_screen_framebuffer();

    if (bx < 0) {
        bw += bx;
        bx = 0;
    }
    if (by < 0) {
        bh += by;
        by = 0;
    }
    if (bx + bw > G2D_W)
        bw = G2D_W - bx;
    if (by + bh > G2D_H)
        bh = G2D_H - by;

    gfx2d_cursor_hide();
    mouse_restore_under_cursor();

    if (bw > 0 && bh > 0) {
        backdrop = (uint32_t *)kmalloc((uint32_t)bw * (uint32_t)bh * 4u);
        if (backdrop) {
            fdlg_copy_region(backdrop, fb, G2D_W, bx, by, bw, bh);
        }
    }

    while (!dlg->done) {
        /* Read keyboard events */
        key_event_t evt;
        while (keyboard_read_event(&evt)) {
            if (evt.pressed) {
                fdlg_handle_key(dlg, evt.scancode, evt.character);
                if (dlg->done)
                    break;
            }
        }
        if (dlg->done)
            break;

        /* Read mouse state */
        int16_t mx = mouse.x;
        int16_t my = mouse.y;
        uint8_t btns = mouse.buttons;

        fdlg_handle_mouse(dlg, mx, my, btns, prev_buttons);
        prev_buttons = btns;

        /* Scroll wheel */
        if (mouse.scroll_z != 0) {
            fdlg_handle_scroll(dlg, mouse.scroll_z);
            mouse.scroll_z = 0;
        }

        /* Render */
        gfx2d_cursor_hide();
        if (backdrop) {
            fdlg_restore_region(fb, G2D_W, backdrop, bx, by, bw, bh);
        }
        ui_draw_file_dialog(dlg);
        gfx2d_draw_cursor();
        vga_mark_dirty_full();
        gfx2d_flip();

        process_yield();
    }

    gfx2d_cursor_hide();
    if (backdrop) {
        fdlg_restore_region(fb, G2D_W, backdrop, bx, by, bw, bh);
        kfree(backdrop);
    }
    mouse_save_under_cursor();
    mouse_draw_cursor();
    vga_mark_dirty_full();
    vga_flip();

    if (dlg->user_confirmed && dlg->input_len > 0) {
        result = 1;
    }
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

static bool fdlg_window_modal_target(int *out_wid, uint32_t *out_owner, int *out_cw, int *out_ch) {
    window_t *win = gui_get_focused_window();
    int cw;
    int ch;

    if (!win || win->redraw || gfx2d_fullscreen_active())
        return false;

    cw = (int)win->width - 2;
    ch = (int)win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER;
    if (cw < FDLG_W + FDLG_BACKDROP_PAD * 2 || ch < FDLG_H + FDLG_BACKDROP_PAD * 2) {
        return false;
    }

    if (out_wid)
        *out_wid = (int)win->id;
    if (out_owner)
        *out_owner = win->owner_pid;
    if (out_cw)
        *out_cw = cw;
    if (out_ch)
        *out_ch = ch;
    return true;
}

static int fdlg_run_window(gfx2d_file_dialog_t *dlg, int wid, uint32_t expected_owner, int content_w,
                           int content_h) {
    uint8_t prev_buttons = mouse.buttons;
    fdlg_layout_t L = ui_file_dialog_layout(dlg);
    int bx = (int)L.dialog.x - FDLG_BACKDROP_PAD;
    int by = (int)L.dialog.y - FDLG_BACKDROP_PAD;
    int bw = (int)L.dialog.w + FDLG_BACKDROP_PAD * 2;
    int bh = (int)L.dialog.h + FDLG_BACKDROP_PAD * 2;
    uint32_t *backdrop = NULL;
    uint32_t *surface_fb;
    window_t *win;
    int stride;
    int height;
    int paint_result;

    if (bx < 0) {
        bw += bx;
        bx = 0;
    }
    if (by < 0) {
        bh += by;
        by = 0;
    }
    if (bx + bw > content_w)
        bw = content_w - bx;
    if (by + bh > content_h)
        bh = content_h - by;

    do {
        paint_result = gui_begin_window_paint(wid);
        if (paint_result == GUI_ERR_BUSY)
            process_yield();
    } while (paint_result == GUI_ERR_BUSY);
    if (paint_result != GUI_OK)
        return GUI_ERR_INVALID_ARGS;

    win = gui_get_window(wid);
    if (!win || win->owner_pid != expected_owner || (int)win->width - 2 != content_w ||
        (int)win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER != content_h) {
        gui_end_window_paint(wid);
        return GUI_ERR_INVALID_ARGS;
    }
    surface_fb = gfx2d_get_active_fb();
    stride = gfx2d_width();
    height = gfx2d_height();
    if (!surface_fb || stride != content_w || height != content_h) {
        gui_end_window_paint(wid);
        return GUI_ERR_INVALID_ARGS;
    }

    if (bw > 0 && bh > 0) {
        backdrop = (uint32_t *)kmalloc((uint32_t)bw * (uint32_t)bh * 4u);
        if (backdrop)
            fdlg_copy_region(backdrop, surface_fb, stride, bx, by, bw, bh);
    }
    gui_end_window_paint(wid);

    while (!dlg->done) {
        paint_result = gui_begin_window_paint(wid);
        if (paint_result == GUI_ERR_BUSY) {
            process_yield();
            continue;
        }
        if (paint_result != GUI_OK)
            break;
        win = gui_get_window(wid);
        if (!win || win->owner_pid != expected_owner || (int)win->width - 2 != content_w ||
            (int)win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER != content_h) {
            gui_end_window_paint(wid);
            break;
        }

        /* Read keys from the host window's per-window queue rather than the
         * global keyboard ring. The desktop loop routes key events into the
         * focused window's key_queue via gui_handle_key(); if we read the
         * global queue directly we race with desktop dispatch, so typed
         * chars can leak past the dialog into the underlying app.*/
        while (win->key_head != win->key_tail) {
            uint32_t packed = (uint32_t)win->key_queue[win->key_head];
            win->key_head = (win->key_head + 1) % GUI_KEY_QUEUE_SIZE;
            uint8_t scancode = (uint8_t)((packed >> 8) & 0xFFu);
            char ch = (char)(packed & 0xFFu);
            fdlg_handle_key(dlg, scancode, ch);
            if (dlg->done)
                break;
        }
        if (!dlg->done) {
            int screen_cx = (int)win->x + 1;
            int screen_cy = (int)win->y + TITLEBAR_H + WINDOW_CONTENT_TOP_PAD;
            int16_t mx = (int16_t)(mouse.x - screen_cx);
            int16_t my = (int16_t)(mouse.y - screen_cy);
            uint8_t btns = mouse.buttons;

            fdlg_handle_mouse(dlg, mx, my, btns, prev_buttons);
            prev_buttons = btns;
        }

        if (!dlg->done && mouse.scroll_z != 0) {
            fdlg_handle_scroll(dlg, mouse.scroll_z);
            mouse.scroll_z = 0;
        }

        if (!dlg->done) {
            surface_fb = gfx2d_get_active_fb();
            if (surface_fb && backdrop) {
                fdlg_restore_region(surface_fb, stride, backdrop, bx, by, bw, bh);
            }
            ui_draw_file_dialog(dlg);
        }
        gui_end_window_paint(wid);
        if (dlg->done)
            break;
        (void)gui_present_windows();

        process_yield();
    }

    do {
        paint_result = gui_begin_window_paint(wid);
        if (paint_result == GUI_ERR_BUSY)
            process_yield();
    } while (paint_result == GUI_ERR_BUSY);
    if (paint_result == GUI_OK) {
        win = gui_get_window(wid);
        if (!win || win->owner_pid != expected_owner || (int)win->width - 2 != content_w ||
            (int)win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER != content_h) {
            gui_end_window_paint(wid);
            win = NULL;
        }
    } else {
        win = NULL;
    }
    if (win) {
        /* Drop keys that arrived during the dialog so they do not replay into
         * the host app after the modal loop returns. */
        win->key_head = win->key_tail;
        surface_fb = gfx2d_get_active_fb();
        if (surface_fb && backdrop) {
            fdlg_restore_region(surface_fb, stride, backdrop, bx, by, bw, bh);
        }
        gui_end_window_paint(wid);
        (void)gui_present_windows();
    }

    if (backdrop)
        kfree(backdrop);

    if (dlg->user_confirmed && dlg->input_len > 0) {
        return 1;
    }
    return 0;
}

int gfx2d_picker_run(gfx2d_file_dialog_t *dlg) {
    uint32_t owner = 0u;
    int wid = -1;
    int cw = G2D_W;
    int ch = G2D_H;
    int writer_lease = gfx2d_shared_writer_begin();
    bool window_target = fdlg_window_modal_target(&wid, &owner, &cw, &ch);
    gfx2d_shared_writer_end(writer_lease);

    if (window_target) {
        dlg->viewport_w = (uint16_t)cw;
        dlg->viewport_h = (uint16_t)ch;
        return fdlg_run_window(dlg, wid, owner, cw, ch);
    }

    dlg->viewport_w = G2D_W;
    dlg->viewport_h = G2D_H;
    return fdlg_run_screen(dlg);
}

/* Confirm Dialog - modal Yes/No dialog */

int gfx2d_confirm_dialog(const char *message) {
    if (!message)
        return 0;

    int writer_lease = gfx2d_shared_writer_begin();

    int sw = gfx2d_width();
    int sh = gfx2d_height();
    int16_t dw = 300, dh = 120;
    int16_t dx = (int16_t)((sw - dw) / 2);
    int16_t dy = (int16_t)((sh - dh) / 2);

    ui_rect_t dialog = ui_rect(dx, dy, (uint16_t)dw, (uint16_t)dh);
    ui_rect_t body = dialog;
    ui_rect_t tbar = ui_cut_top(&body, 20);
    ui_rect_t btn_row = ui_cut_bottom(&body, 30);

    ui_rect_t yes_btn = ui_rect((int16_t)(dx + dw / 2 - 80), (int16_t)(btn_row.y + 5), 70, 20);
    ui_rect_t no_btn = ui_rect((int16_t)(dx + dw / 2 + 10), (int16_t)(btn_row.y + 5), 70, 20);

    int result = -1;
    uint8_t prev_buttons = mouse.buttons;

    while (result < 0) {
        /* Keyboard */
        key_event_t evt;
        while (keyboard_read_event(&evt)) {
            if (!evt.pressed)
                continue;
            if (evt.character == 'y' || evt.character == 'Y')
                result = 1;
            if (evt.character == 'n' || evt.character == 'N')
                result = 0;
            if (evt.scancode == FDLG_SC_ESCAPE)
                result = 0;
            if (evt.scancode == FDLG_SC_ENTER)
                result = 1;
            if (result >= 0)
                break;
        }

        /* Mouse */
        int16_t mx = mouse.x, my = mouse.y;
        uint8_t btns = mouse.buttons;
        bool pressed = (btns & MOUSE_LEFT) && !(prev_buttons & MOUSE_LEFT);
        prev_buttons = btns;

        if (pressed) {
            if (ui_contains(yes_btn, mx, my))
                result = 1;
            if (ui_contains(no_btn, mx, my))
                result = 0;
        }

        /* Render */
        gfx2d_cursor_hide();
        ui_draw_shadow(dialog, COLOR_TEXT, 2);
        ui_draw_panel(dialog, COLOR_WINDOW_BG, true, true);
        ui_draw_titlebar(tbar, "Confirm", true);

        ui_rect_t msg_area = ui_pad(body, 8);
        ui_draw_label(msg_area, message, COLOR_BLACK, UI_ALIGN_CENTER);
        ui_draw_button(yes_btn, "Yes", true);
        ui_draw_button(no_btn, "No", false);
        gfx2d_draw_cursor();
        gfx2d_flip();
        process_yield();
    }
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

/* Input Dialog - modal text input dialog */

int gfx2d_input_dialog(const char *prompt, char *result, int maxlen) {
    if (!prompt || !result || maxlen <= 0)
        return 0;

    int writer_lease = gfx2d_shared_writer_begin();

    int sw = gfx2d_width();
    int sh = gfx2d_height();
    int16_t dw = 340, dh = 140;
    int16_t dx = (int16_t)((sw - dw) / 2);
    int16_t dy = (int16_t)((sh - dh) / 2);

    ui_rect_t dialog = ui_rect(dx, dy, (uint16_t)dw, (uint16_t)dh);
    ui_rect_t body = dialog;
    ui_rect_t tbar = ui_cut_top(&body, 20);
    ui_rect_t btn_row = ui_cut_bottom(&body, 30);

    ui_rect_t ok_btn = ui_rect((int16_t)(dx + dw / 2 - 80), (int16_t)(btn_row.y + 5), 70, 20);
    ui_rect_t cancel_btn = ui_rect((int16_t)(dx + dw / 2 + 10), (int16_t)(btn_row.y + 5), 70, 20);

    char input[128];
    int input_len = 0;
    input[0] = '\0';

    int done = 0;
    int confirmed = 0;
    uint8_t prev_buttons = mouse.buttons;

    while (!done) {
        /* Keyboard */
        key_event_t evt;
        while (keyboard_read_event(&evt)) {
            if (!evt.pressed)
                continue;
            if (evt.scancode == FDLG_SC_ESCAPE) {
                done = 1;
                break;
            }
            if (evt.scancode == FDLG_SC_ENTER) {
                confirmed = 1;
                done = 1;
                break;
            }
            if (evt.scancode == FDLG_SC_BACKSPACE) {
                if (input_len > 0) {
                    input_len--;
                    input[input_len] = '\0';
                }
            } else if (evt.character >= 0x20 && evt.character < 0x7F) {
                if (input_len < maxlen - 1 && input_len < 126) {
                    input[input_len] = evt.character;
                    input_len++;
                    input[input_len] = '\0';
                }
            }
        }

        /* Mouse */
        int16_t mx = mouse.x, my = mouse.y;
        uint8_t btns = mouse.buttons;
        bool pressed = (btns & MOUSE_LEFT) && !(prev_buttons & MOUSE_LEFT);
        prev_buttons = btns;

        if (pressed) {
            if (ui_contains(ok_btn, mx, my)) {
                confirmed = 1;
                done = 1;
            }
            if (ui_contains(cancel_btn, mx, my)) {
                done = 1;
            }
        }

        /* Render */
        gfx2d_cursor_hide();
        ui_draw_shadow(dialog, COLOR_TEXT, 2);
        ui_draw_panel(dialog, COLOR_WINDOW_BG, true, true);
        ui_draw_titlebar(tbar, "Input", true);

        ui_rect_t prompt_area =
            ui_rect((int16_t)(dx + 10), (int16_t)(tbar.y + tbar.h + 8), (uint16_t)(dw - 20), 16);
        ui_draw_label(prompt_area, prompt, COLOR_BLACK, UI_ALIGN_LEFT);

        ui_rect_t field =
            ui_rect((int16_t)(dx + 10), (int16_t)(prompt_area.y + 22), (uint16_t)(dw - 20), 20);
        ui_draw_textfield(field, input, input_len);

        ui_draw_button(ok_btn, "OK", true);
        ui_draw_button(cancel_btn, "Cancel", false);
        gfx2d_draw_cursor();
        gfx2d_flip();
        process_yield();
    }

    if (confirmed && input_len > 0) {
        int i = 0;
        while (i < input_len && i < maxlen - 1) {
            result[i] = input[i];
            i++;
        }
        result[i] = '\0';
    }
    gfx2d_shared_writer_end(writer_lease);
    return confirmed && input_len > 0;
}

/* Message Dialog - modal OK dialog */

static const char *g2d_message_next_line(const char *p, int max_chars, char *out, int out_cap) {
    int len = 0;
    int last_space = -1;
    const char *scan;

    if (!p) {
        if (out && out_cap > 0)
            out[0] = '\0';
        return p;
    }

    if (*p == '\n') {
        if (out && out_cap > 0)
            out[0] = '\0';
        return p + 1;
    }

    scan = p;
    while (*scan && *scan != '\n' && len < max_chars && len < out_cap - 1) {
        if (*scan == ' ' || *scan == '\t')
            last_space = len;
        len++;
        scan++;
    }

    if (*scan && *scan != '\n' && len >= max_chars && last_space > 0) {
        len = last_space;
        scan = p + last_space;
        while (*scan == ' ' || *scan == '\t')
            scan++;
    }

    if (out && out_cap > 0) {
        int i;
        for (i = 0; i < len && i < out_cap - 1; i++)
            out[i] = p[i];
        out[i] = '\0';
    }

    if (*scan == '\n')
        return scan + 1;
    return scan;
}

static int g2d_message_count_lines(const char *message, int max_chars) {
    int lines = 0;
    const char *p = message;
    char sink[2];

    if (!message || !message[0])
        return 1;

    while (*p) {
        const char *next = g2d_message_next_line(p, max_chars, sink, sizeof(sink));
        lines++;
        if (next <= p) {
            p++;
        } else {
            p = next;
        }
    }

    if (lines < 1)
        lines = 1;
    return lines;
}

void gfx2d_message_dialog(const char *message) {
    if (!message)
        return;

    int writer_lease = gfx2d_shared_writer_begin();

    int sw = gfx2d_width();
    int sh = gfx2d_height();
    int16_t dw = 300;
    if (sw > 360) {
        int want = sw - 120;
        if (want > 520)
            want = 520;
        if (want < 300)
            want = 300;
        dw = (int16_t)want;
    }

    int text_w = dw - 20;
    int char_w = 8;
    int max_chars = text_w / char_w;
    if (max_chars < 1)
        max_chars = 1;

    int lines = g2d_message_count_lines(message, max_chars);

    int line_h = gfx2d_text_height(GFX2D_FONT_NORMAL) + 2;
    int text_h = lines * line_h;

    int16_t dh = (int16_t)(20 + 30 + text_h + 18);
    if (dh < 110)
        dh = 110;
    {
        int max_h = sh - 80;
        if (max_h > 240)
            max_h = 240;
        if (max_h < 110)
            max_h = 110;
        if (dh > max_h)
            dh = (int16_t)max_h;
    }

    int16_t dx = (int16_t)((sw - dw) / 2);
    int16_t dy = (int16_t)((sh - dh) / 2);

    ui_rect_t dialog = ui_rect(dx, dy, (uint16_t)dw, (uint16_t)dh);
    ui_rect_t body = dialog;
    ui_rect_t tbar = ui_cut_top(&body, 20);
    ui_rect_t btn_row = ui_cut_bottom(&body, 30);
    ui_rect_t msg_area = ui_pad(body, 8);

    ui_rect_t ok_btn = ui_rect((int16_t)(dx + dw / 2 - 35), (int16_t)(btn_row.y + 5), 70, 20);

    int visible_lines = msg_area.h / line_h;
    if (visible_lines < 1)
        visible_lines = 1;
    int max_scroll = lines - visible_lines;
    if (max_scroll < 0)
        max_scroll = 0;
    int scroll_line = 0;

    int done = 0;
    uint8_t prev_buttons = mouse.buttons;

    while (!done) {
        key_event_t evt;
        while (keyboard_read_event(&evt)) {
            if (!evt.pressed)
                continue;
            if (evt.scancode == FDLG_SC_ESCAPE || evt.scancode == FDLG_SC_ENTER)
                done = 1;
            else if (evt.scancode == FDLG_SC_ARROW_UP) {
                if (scroll_line > 0)
                    scroll_line--;
            } else if (evt.scancode == FDLG_SC_ARROW_DOWN) {
                if (scroll_line < max_scroll)
                    scroll_line++;
            } else if (evt.scancode == FDLG_SC_PAGE_UP) {
                scroll_line -= visible_lines;
                if (scroll_line < 0)
                    scroll_line = 0;
            } else if (evt.scancode == FDLG_SC_PAGE_DOWN) {
                scroll_line += visible_lines;
                if (scroll_line > max_scroll)
                    scroll_line = max_scroll;
            }
        }

        if (mouse.scroll_z != 0) {
            scroll_line -= (int)mouse.scroll_z;
            if (scroll_line < 0)
                scroll_line = 0;
            if (scroll_line > max_scroll)
                scroll_line = max_scroll;
            mouse.scroll_z = 0;
        }

        int16_t mx = mouse.x, my = mouse.y;
        uint8_t btns = mouse.buttons;
        bool pressed = (btns & MOUSE_LEFT) && !(prev_buttons & MOUSE_LEFT);
        prev_buttons = btns;

        if (pressed && ui_contains(ok_btn, mx, my))
            done = 1;

        gfx2d_cursor_hide();
        ui_draw_shadow(dialog, COLOR_TEXT, 2);
        ui_draw_panel(dialog, COLOR_WINDOW_BG, true, true);
        ui_draw_titlebar(tbar, "Message", true);

        if (msg_area.h > 0) {
            gfx2d_clip_set(msg_area.x, msg_area.y, msg_area.w, msg_area.h);
            {
                const char *p = message;
                int line_idx = 0;
                int drawn = 0;
                int y0 = msg_area.y;
                char line[256];

                if (lines <= visible_lines) {
                    int spare = visible_lines - lines;
                    if (spare > 0)
                        y0 += (spare * line_h) / 2;
                }

                while (*p && line_idx < scroll_line) {
                    const char *next = g2d_message_next_line(p, max_chars, line, (int)sizeof(line));
                    if (next <= p)
                        p++;
                    else
                        p = next;
                    line_idx++;
                }

                while (*p && drawn < visible_lines) {
                    const char *next = g2d_message_next_line(p, max_chars, line, (int)sizeof(line));
                    gfx2d_text(msg_area.x, y0 + drawn * line_h, line, COLOR_BLACK,
                               GFX2D_FONT_NORMAL);
                    if (next <= p)
                        p++;
                    else
                        p = next;
                    drawn++;
                }
            }
            gfx2d_clip_clear();
        }
        ui_draw_button(ok_btn, "OK", true);
        gfx2d_draw_cursor();
        gfx2d_flip();
        process_yield();
    }
    gfx2d_shared_writer_end(writer_lease);
}

/* Popup Menu - modal context menu, returns selected index or -1 */

int gfx2d_popup_menu(int x, int y, const char **items, int count) {
    if (!items || count <= 0)
        return -1;
    if (count > 16)
        count = 16;

    int writer_lease = gfx2d_shared_writer_begin();
    serial_printf("[gfx2d] popup input ready\n");

    int item_h = 18;
    int pad = 4;
    int max_w = 60;

    /* Measure widths */
    int i;
    for (i = 0; i < count; i++) {
        int tw = gfx2d_text_width(items[i], 1) + pad * 4;
        if (tw > max_w)
            max_w = tw;
    }

    int menu_w = max_w;
    int menu_h = count * item_h + pad * 2;
    int msw = gfx2d_width();
    int msh = gfx2d_height();

    /* Clamp to screen */
    if (x + menu_w > msw)
        x = msw - menu_w;
    if (y + menu_h > msh)
        y = msh - menu_h;
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;

    int hover = -1;
    int selected = -1;
    uint8_t prev_buttons = mouse.buttons;

    while (selected < 0) {
        key_event_t evt;
        while (keyboard_read_event(&evt)) {
            if (!evt.pressed)
                continue;
            if (evt.scancode == FDLG_SC_ESCAPE) {
                selected = -2;
                break;
            }
            if (evt.scancode == FDLG_SC_ENTER && hover >= 0) {
                selected = hover;
                break;
            }
            if (evt.scancode == FDLG_SC_ARROW_UP) {
                hover--;
                if (hover < 0)
                    hover = count - 1;
            }
            if (evt.scancode == FDLG_SC_ARROW_DOWN) {
                hover++;
                if (hover >= count)
                    hover = 0;
            }
        }
        if (selected == -2) {
            selected = -1;
            break;
        }

        int mx = mouse.x, my = mouse.y;
        uint8_t btns = mouse.buttons;
        bool pressed = (btns & MOUSE_LEFT) && !(prev_buttons & MOUSE_LEFT);
        prev_buttons = btns;

        /* Update hover from mouse position */
        if (mx >= x && mx < x + menu_w && my >= y + pad && my < y + menu_h - pad) {
            hover = (my - y - pad) / item_h;
            if (hover >= count)
                hover = count - 1;
        }

        if (pressed) {
            if (mx >= x && mx < x + menu_w && my >= y + pad && my < y + menu_h - pad) {
                selected = (my - y - pad) / item_h;
                if (selected >= count)
                    selected = count - 1;
            } else {
                /* Clicked outside */
                selected = -1;
                break;
            }
        }

        /* Render */
        gfx2d_cursor_hide();

        /* Shadow */
        gfx2d_rect_fill(x + 2, y + 2, menu_w, menu_h, 0x00404040);
        /* Background */
        gfx2d_rect_fill(x, y, menu_w, menu_h, COLOR_WINDOW_BG);
        gfx2d_rect(x, y, menu_w, menu_h, COLOR_BORDER);

        for (i = 0; i < count; i++) {
            int iy = y + pad + i * item_h;
            if (i == hover) {
                gfx2d_rect_fill(x + 1, iy, menu_w - 2, item_h, COLOR_BUTTON);
                gfx2d_text(x + pad * 2, iy + 3, items[i], COLOR_TEXT_LIGHT, 1);
            } else {
                gfx2d_text(x + pad * 2, iy + 3, items[i], COLOR_BLACK, 1);
            }
        }

        gfx2d_draw_cursor();
        gfx2d_flip();
        process_yield();
    }
    gfx2d_shared_writer_end(writer_lease);
    return selected;
}

void gfx2d_tooltip(int x, int y, const char *text) {
    if (!text || !text[0])
        return;

    int sw = gfx2d_width();
    int sh = gfx2d_height();
    int tw = gfx2d_text_width(text, GFX2D_FONT_NORMAL);
    int th = gfx2d_text_height(GFX2D_FONT_NORMAL);
    int pad = 4;
    int bw = tw + pad * 2;
    int bh = th + pad * 2;

    if (x + bw > sw)
        x = sw - bw;
    if (y + bh > sh)
        y = sh - bh;
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;

    gfx2d_rect_fill_alpha(x, y, bw, bh, 0xC0000000u);
    gfx2d_rect(x, y, bw, bh, 0x00FFFFFFu);
    gfx2d_text(x + pad, y + pad, text, 0x00FFFFFFu, GFX2D_FONT_NORMAL);
}
