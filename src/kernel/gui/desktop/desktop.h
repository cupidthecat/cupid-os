/**
 * @file desktop.h
 * @brief Declare the desktop shell, taskbar and calendar controls.
 *
 * Apps use the background setters to change and save wallpaper. The shell
 * reads the current settings while drawing a frame.
 */

#ifndef DESKTOP_H
#define DESKTOP_H

#include "types.h"
#include "calendar.h"
#include "vga.h"

/* Taskbar dimensions */
#define TASKBAR_HEIGHT    24
#define TASKBAR_Y         (VGA_GFX_HEIGHT - TASKBAR_HEIGHT)
#define TASKBAR_BTN_MAX_W 120  /* Max width of a window button in the taskbar */
#define TASKBAR_BTN_START 120  /* X offset where window buttons begin */

/* Calendar popup dimensions */
#define CALENDAR_WIDTH    440
#define CALENDAR_HEIGHT   320

/* Initialize desktop (call after gui_init and mouse_init) */
void desktop_init(void);

/* Main event loop (never returns) */
void desktop_run(void);

/* Perform one redraw cycle (mouse + tick + repaint).
 * Call from blocking loops (e.g. getchar) to keep the GUI alive.*/
void desktop_redraw_cycle(void);

/* Drawing helpers (used internally and by redraw) */
void desktop_draw_background(void);
void desktop_draw_taskbar(void);
void desktop_draw_icons(void);

/* Invalidate desktop caches derived from the shared UI theme. Call while the
 * graphics writer lease that published the theme is still held. */
void desktop_theme_changed(void);

enum {
    DESKTOP_BG_ANIM = 0,
    DESKTOP_BG_SOLID = 1,
    DESKTOP_BG_BMP = 2,
    DESKTOP_BG_GRADIENT = 3,
    DESKTOP_BG_TILED = 4
};


/* Borrow this view only while holding the graphics writer lease. */
typedef struct {
    uint8_t mode;
    uint32_t solid;
    uint32_t grad_top;
    uint32_t grad_bottom;
    uint32_t *pixels;
    bool tile_use_bmp;
} desktop_background_t;

const desktop_background_t *desktop_background(void);
const char *desktop_bg_dialog_path(void);
void desktop_bg_load_config(void);
int desktop_bg_apply_selection(uint32_t color, const char *path, bool tiled);
void desktop_draw_tiled_region(int x0, int y0, int x1, int y1);
void desktop_invalidate_workspace_cache(void);

/* Desktop background API (used by apps like BG Studio) */
#define DESKTOP_ANIM_THEME_TIME   0
#define DESKTOP_ANIM_THEME_HEARTS 1
#define DESKTOP_ANIM_THEME_KITTY  2
#define DESKTOP_ANIM_THEME_CLOUDS 3

void desktop_bg_set_mode_anim(void);
void desktop_bg_set_mode_solid(uint32_t color);
void desktop_bg_set_mode_gradient(uint32_t top_color, uint32_t bottom_color);
void desktop_bg_set_mode_tiled_pattern(int pattern, uint32_t fg, uint32_t bg);
int  desktop_bg_set_mode_tiled_bmp(const char *path);
int  desktop_bg_set_mode_bmp(const char *path);
int  desktop_bg_get_mode(void);           /* 0=anim,1=solid,2=bmp,3=gradient,4=tiled */
uint32_t desktop_bg_get_solid_color(void);
void desktop_bg_set_anim_theme(int theme);
int  desktop_bg_get_anim_theme(void);
int  desktop_bg_get_tiled_pattern(void);
int  desktop_bg_get_tiled_use_bmp(void);

#define DESKTOP_TILE_PATTERN_CHECKER 0
#define DESKTOP_TILE_PATTERN_DIAG    1
#define DESKTOP_TILE_PATTERN_DOTS    2

/* Taskbar hit-test: returns window ID or -1 */
int  desktop_hit_test_taskbar(int16_t mx, int16_t my);

/* Minimized fullscreen app support.
 * Runs the desktop event loop with a taskbar button for the minimized app.
 * Blocks until the user clicks the taskbar button to restore the app.*/
void desktop_run_minimized_loop(const char *app_name);

/* CupidC notepad launcher */
void desktop_notepad_launch(void);
void desktop_notepad_launch_with_file(const char *vfs_path,
                                      const char *save_path);

/* Calendar popup */
extern calendar_state_t cal_state;
void desktop_toggle_calendar(void);
void desktop_close_calendar(void);
bool desktop_calendar_visible(void);

#endif
