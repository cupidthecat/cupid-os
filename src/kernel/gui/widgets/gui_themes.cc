/**
 * @file gui_themes.cc
 * @brief Manage desktop themes and background settings.
 *
 * Theme selection, persistence and style lookup provide shared settings for
 * widget rendering.
 */

#include "gui_themes.h"
#include "desktop.h"
#include "gfx2d.h"
#include "memory.h"
#include "string.h"
#include "vfs.h"

/* Built-in Theme Presets */

const ui_theme_t UI_THEME_WINDOWS95 = {
    /* window */
    .window_bg = 0x00C0C0C0,
    .window_border = 0x00000000,
    .titlebar_active_start = 0x00000080,
    .titlebar_active_end = 0x001084D0,
    .titlebar_inactive_start = 0x00808080,
    .titlebar_inactive_end = 0x00C0C0C0,
    .titlebar_text = 0x00FFFFFF,
    /* controls */
    .button_face = 0x00C0C0C0,
    .button_highlight = 0x00FFFFFF,
    .button_shadow = 0x00808080,
    .button_text = 0x00000000,
    .button_disabled_text = 0x00808080,
    /* input */
    .input_bg = 0x00FFFFFF,
    .input_border = 0x00808080,
    .input_text = 0x00000000,
    .input_selection = 0x000000C0,
    /* menu */
    .menu_bg = 0x00C0C0C0,
    .menu_hover = 0x000000C0,
    .menu_selected = 0x000000C0,
    .menu_text = 0x00000000,
    .menu_disabled_text = 0x00808080,
    .menu_separator = 0x00808080,
    /* accent */
    .accent_primary = 0x000000C0,
    .accent_secondary = 0x00008080,
    .link_color = 0x000000FF,
    /* status */
    .success = 0x00008000,
    .warning = 0x00808000,
    .error = 0x00C00000,
    .info = 0x000000C0,
    /* desktop */
    .desktop_bg = 0x00008080,
    .taskbar_bg = 0x00C0C0C0,
    .taskbar_text = 0x00000000,
    .terminal_bg = 0x00000000,
    .terminal_text = 0x00C0C0C0,
    .shadow_color = 0x00808080};

const ui_theme_t UI_THEME_PASTEL_DREAM = {
    /* window */
    .window_bg = 0x00FFF0F5,
    .window_border = 0x009898A0,
    .titlebar_active_start = 0x00B8DDFF,
    .titlebar_active_end = 0x00E0F0FF,
    .titlebar_inactive_start = 0x00D0D0D8,
    .titlebar_inactive_end = 0x00E8E8F0,
    .titlebar_text = 0x00282830,
    /* controls */
    .button_face = 0x00E8E0F0,
    .button_highlight = 0x00FFFFFF,
    .button_shadow = 0x00A0A0B0,
    .button_text = 0x00282830,
    .button_disabled_text = 0x00A0A0B0,
    /* input */
    .input_bg = 0x00FFFFFF,
    .input_border = 0x00B0B0C0,
    .input_text = 0x00282830,
    .input_selection = 0x00B8DDFF,
    /* menu */
    .menu_bg = 0x00F0F0F5,
    .menu_hover = 0x00D0E4F8,
    .menu_selected = 0x00B8DDFF,
    .menu_text = 0x00282830,
    .menu_disabled_text = 0x00A0A0B0,
    .menu_separator = 0x00D0D0D8,
    /* accent */
    .accent_primary = 0x00B8DDFF,
    .accent_secondary = 0x00FFB8D0,
    .link_color = 0x006080C0,
    /* status */
    .success = 0x0060C060,
    .warning = 0x00E0B040,
    .error = 0x00E06060,
    .info = 0x0060A0E0,
    /* desktop */
    .desktop_bg = 0x00E8F0FF,
    .taskbar_bg = 0x00D8D8E8,
    .taskbar_text = 0x00282830,
    .terminal_bg = 0x002A2238,
    .terminal_text = 0x00F0E0FF,
    .shadow_color = 0x00B0A0C0};

const ui_theme_t UI_THEME_DARK_MODE = {
    /* window */
    .window_bg = 0x00282830,
    .window_border = 0x00484858,
    .titlebar_active_start = 0x00384870,
    .titlebar_active_end = 0x00506090,
    .titlebar_inactive_start = 0x00383840,
    .titlebar_inactive_end = 0x00484858,
    .titlebar_text = 0x00E0E0E8,
    /* controls */
    .button_face = 0x00404050,
    .button_highlight = 0x00585868,
    .button_shadow = 0x00202028,
    .button_text = 0x00E0E0E8,
    .button_disabled_text = 0x00686878,
    /* input */
    .input_bg = 0x00202028,
    .input_border = 0x00585868,
    .input_text = 0x00E0E0E8,
    .input_selection = 0x00506090,
    /* menu */
    .menu_bg = 0x00303038,
    .menu_hover = 0x00506090,
    .menu_selected = 0x00506090,
    .menu_text = 0x00E0E0E8,
    .menu_disabled_text = 0x00686878,
    .menu_separator = 0x00484858,
    /* accent */
    .accent_primary = 0x006090D0,
    .accent_secondary = 0x00D07090,
    .link_color = 0x0080B0F0,
    /* status */
    .success = 0x0050C070,
    .warning = 0x00D0A040,
    .error = 0x00D05050,
    .info = 0x005090D0,
    /* desktop */
    .desktop_bg = 0x00181820,
    .taskbar_bg = 0x00202028,
    .taskbar_text = 0x00E0E0E8,
    .terminal_bg = 0x001A1A1A,
    .terminal_text = 0x00E0E0E0,
    .shadow_color = 0x00000000};

const ui_theme_t UI_THEME_HIGH_CONTRAST = {
    /* window */
    .window_bg = 0x00000000,
    .window_border = 0x00FFFFFF,
    .titlebar_active_start = 0x000000FF,
    .titlebar_active_end = 0x000000FF,
    .titlebar_inactive_start = 0x00008000,
    .titlebar_inactive_end = 0x00008000,
    .titlebar_text = 0x00FFFFFF,
    /* controls */
    .button_face = 0x00000000,
    .button_highlight = 0x00FFFFFF,
    .button_shadow = 0x00FFFFFF,
    .button_text = 0x00FFFFFF,
    .button_disabled_text = 0x00808080,
    /* input */
    .input_bg = 0x00000000,
    .input_border = 0x00FFFFFF,
    .input_text = 0x00FFFFFF,
    .input_selection = 0x00FFFF00,
    /* menu */
    .menu_bg = 0x00000000,
    .menu_hover = 0x00FFFF00,
    .menu_selected = 0x00FFFF00,
    .menu_text = 0x00FFFFFF,
    .menu_disabled_text = 0x00808080,
    .menu_separator = 0x00FFFFFF,
    /* accent */
    .accent_primary = 0x00FFFF00,
    .accent_secondary = 0x0000FFFF,
    .link_color = 0x0000FF00,
    /* status */
    .success = 0x0000FF00,
    .warning = 0x00FFFF00,
    .error = 0x00FF0000,
    .info = 0x0000FFFF,
    /* desktop */
    .desktop_bg = 0x00000000,
    .taskbar_bg = 0x00000000,
    .taskbar_text = 0x00FFFFFF,
    .terminal_bg = 0x00000000,
    .terminal_text = 0x00FFFFFF,
    .shadow_color = 0x00FFFFFF};

const ui_theme_t UI_THEME_RETRO_AMBER = {
    /* window */
    .window_bg = 0x00201000,
    .window_border = 0x00C88020,
    .titlebar_active_start = 0x00C88020,
    .titlebar_active_end = 0x00E8A040,
    .titlebar_inactive_start = 0x00604010,
    .titlebar_inactive_end = 0x00805020,
    .titlebar_text = 0x00201000,
    /* controls */
    .button_face = 0x00402008,
    .button_highlight = 0x00C88020,
    .button_shadow = 0x00100800,
    .button_text = 0x00FFB840,
    .button_disabled_text = 0x00604010,
    /* input */
    .input_bg = 0x00100800,
    .input_border = 0x00C88020,
    .input_text = 0x00FFB840,
    .input_selection = 0x00805020,
    /* menu */
    .menu_bg = 0x00201000,
    .menu_hover = 0x00C88020,
    .menu_selected = 0x00C88020,
    .menu_text = 0x00FFB840,
    .menu_disabled_text = 0x00604010,
    .menu_separator = 0x00805020,
    /* accent */
    .accent_primary = 0x00FFB840,
    .accent_secondary = 0x00C88020,
    .link_color = 0x00FFD870,
    /* status */
    .success = 0x00C88020,
    .warning = 0x00FFB840,
    .error = 0x00FF4020,
    .info = 0x00C88020,
    /* desktop */
    .desktop_bg = 0x00100800,
    .taskbar_bg = 0x00201000,
    .taskbar_text = 0x00FFB840,
    .terminal_bg = 0x00201000,
    .terminal_text = 0x00FFB000,
    .shadow_color = 0x00603000};

const ui_theme_t UI_THEME_TEMPLE = {
    /* TempleOS palette: 16-color VGA vibe - red/yellow/white/cyan on black. */
    /* window */
    .window_bg = 0x00000000,
    .window_border = 0x00FFFFFF,
    .titlebar_active_start = 0x000000AA,
    .titlebar_active_end = 0x000000AA,
    .titlebar_inactive_start = 0x00555555,
    .titlebar_inactive_end = 0x00555555,
    .titlebar_text = 0x00FFFFFF,
    /* controls */
    .button_face = 0x00AAAAAA,
    .button_highlight = 0x00FFFFFF,
    .button_shadow = 0x00555555,
    .button_text = 0x00000000,
    .button_disabled_text = 0x00555555,
    /* input */
    .input_bg = 0x00000000,
    .input_border = 0x00FFFFFF,
    .input_text = 0x00FFFF55,
    .input_selection = 0x00AA0000,
    /* menu */
    .menu_bg = 0x00000000,
    .menu_hover = 0x00AA0000,
    .menu_selected = 0x00AA0000,
    .menu_text = 0x00FFFFFF,
    .menu_disabled_text = 0x00555555,
    .menu_separator = 0x00FFFFFF,
    /* accent */
    .accent_primary = 0x00FF5555,
    .accent_secondary = 0x0055FFFF,
    .link_color = 0x0055FFFF,
    /* status */
    .success = 0x0055FF55,
    .warning = 0x00FFFF55,
    .error = 0x00FF5555,
    .info = 0x0055FFFF,
    /* desktop */
    .desktop_bg = 0x00000000,
    .taskbar_bg = 0x00AA0000,
    .taskbar_text = 0x00FFFFFF,
    .terminal_bg = 0x00000080,
    .terminal_text = 0x00FFFFFF,
    .shadow_color = 0x00000000};

const ui_theme_t UI_THEME_VAPORWAVE = {
    /* window */
    .window_bg = 0x001A0028,
    .window_border = 0x00FF71CE,
    .titlebar_active_start = 0x00FF71CE,
    .titlebar_active_end = 0x0001CDFE,
    .titlebar_inactive_start = 0x00602080,
    .titlebar_inactive_end = 0x00404080,
    .titlebar_text = 0x00FFFFFF,
    /* controls */
    .button_face = 0x002D1050,
    .button_highlight = 0x00FF71CE,
    .button_shadow = 0x00100020,
    .button_text = 0x0001CDFE,
    .button_disabled_text = 0x00604080,
    /* input */
    .input_bg = 0x00100020,
    .input_border = 0x00B967FF,
    .input_text = 0x0001CDFE,
    .input_selection = 0x00FF71CE,
    /* menu */
    .menu_bg = 0x001A0028,
    .menu_hover = 0x00FF71CE,
    .menu_selected = 0x00B967FF,
    .menu_text = 0x0001CDFE,
    .menu_disabled_text = 0x00604080,
    .menu_separator = 0x00B967FF,
    /* accent */
    .accent_primary = 0x00FF71CE,
    .accent_secondary = 0x0001CDFE,
    .link_color = 0x00B967FF,
    /* status */
    .success = 0x0005FFA1,
    .warning = 0x00FFFB96,
    .error = 0x00FF6B6B,
    .info = 0x0001CDFE,
    /* desktop */
    .desktop_bg = 0x000D0018,
    .taskbar_bg = 0x001A0028,
    .taskbar_text = 0x0001CDFE,
    .terminal_bg = 0x00200838,
    .terminal_text = 0x00FF71CE,
    .shadow_color = 0x00FF00AA};

/* Active State */

static ui_theme_t g_active_theme;
static ui_style_t g_active_style;
static int g_themes_initialized = 0;

static void gui_themes_init_locked(void) {
    if (g_themes_initialized)
        return;
    g_active_theme = UI_THEME_PASTEL_DREAM;

    g_active_style.window_shadow_offset = 2;
    g_active_style.window_shadow_blur = 0;
    g_active_style.window_border_width = 1;
    g_active_style.button_border_width = 1;
    g_active_style.corner_radius = 0;
    g_active_style.use_gradients = false;
    g_active_style.use_shadows = true;
    g_active_style.use_animations = false;
    g_active_style.animation_duration_ms = 200;
    g_themes_initialized = 1;
}

void gui_themes_init(void) {
    int writer_lease = gfx2d_shared_writer_begin();
    gui_themes_init_locked();
    gfx2d_shared_writer_end(writer_lease);
}

static void ui_theme_set_locked(const ui_theme_t *theme) {
    if (theme)
        g_active_theme = *theme;
}

void ui_theme_set(const ui_theme_t *theme) {
    int writer_lease = gfx2d_shared_writer_begin();
    desktop_theme_changed();
    ui_theme_set_locked(theme);
    gfx2d_shared_writer_end(writer_lease);
}

const ui_theme_t *ui_theme_get(void) {
    return &g_active_theme;
}

static void ui_theme_reset_default_locked(void) {
    g_active_theme = UI_THEME_PASTEL_DREAM;
}

void ui_theme_reset_default(void) {
    int writer_lease = gfx2d_shared_writer_begin();
    desktop_theme_changed();
    ui_theme_reset_default_locked();
    gfx2d_shared_writer_end(writer_lease);
}

static void ui_style_set_locked(const ui_style_t *style) {
    if (style)
        g_active_style = *style;
}

void ui_style_set(const ui_style_t *style) {
    int writer_lease = gfx2d_shared_writer_begin();
    desktop_theme_changed();
    ui_style_set_locked(style);
    gfx2d_shared_writer_end(writer_lease);
}

const ui_style_t *ui_style_get(void) {
    return &g_active_style;
}

/* Theme File I/O */

/* parse hex value from string like "0x00FF80" or "FF80" */
static uint32_t parse_hex(const char *s) {
    uint32_t val = 0;
    /* Skip "0x" or "0X" prefix */
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
    }
    while (*s) {
        char c = *s;
        uint32_t digit;
        if (c >= '0' && c <= '9')
            digit = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            digit = (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            digit = (uint32_t)(c - 'A' + 10);
        else
            break;
        val = (val << 4) | digit;
        s++;
    }
    return val;
}

/* write hex to buffer */
static int hex_to_str(uint32_t v, char *buf) {
    static const char hex[] = "0123456789ABCDEF";
    int i;
    buf[0] = '0';
    buf[1] = 'x';
    for (i = 0; i < 8; i++) {
        buf[2 + i] = hex[(v >> (28 - i * 4)) & 0xF];
    }
    buf[10] = '\0';
    return 10;
}

/* Simple line-by-line parser for INI-style .theme files.
   Format:
     [Colors]
     window_bg = 0x00FFF0F5
     ...
*/

/* Map of field name -> offset into ui_theme_t */
typedef struct {
    const char *name;
    int offset;
} theme_field_t;

#define FIELD(n) {#n, (int)__builtin_offsetof(ui_theme_t, n)}

static const theme_field_t theme_fields[] = {FIELD(window_bg),
                                             FIELD(window_border),
                                             FIELD(titlebar_active_start),
                                             FIELD(titlebar_active_end),
                                             FIELD(titlebar_inactive_start),
                                             FIELD(titlebar_inactive_end),
                                             FIELD(titlebar_text),
                                             FIELD(button_face),
                                             FIELD(button_highlight),
                                             FIELD(button_shadow),
                                             FIELD(button_text),
                                             FIELD(button_disabled_text),
                                             FIELD(input_bg),
                                             FIELD(input_border),
                                             FIELD(input_text),
                                             FIELD(input_selection),
                                             FIELD(menu_bg),
                                             FIELD(menu_hover),
                                             FIELD(menu_selected),
                                             FIELD(menu_text),
                                             FIELD(menu_disabled_text),
                                             FIELD(menu_separator),
                                             FIELD(accent_primary),
                                             FIELD(accent_secondary),
                                             FIELD(link_color),
                                             FIELD(success),
                                             FIELD(warning),
                                             FIELD(error),
                                             FIELD(info),
                                             FIELD(desktop_bg),
                                             FIELD(taskbar_bg),
                                             FIELD(taskbar_text),
                                             FIELD(terminal_bg),
                                             FIELD(terminal_text),
                                             FIELD(shadow_color),
                                             {NULL, 0}};

#undef FIELD

static int ui_theme_load_locked(const char *path) {
    int fd;
    char buf[512];
    int bytes_read;
    int pos, line_start;

    fd = vfs_open(path, O_RDONLY);
    if (fd < 0)
        return -1;

    bytes_read = vfs_read(fd, buf, (int)sizeof(buf) - 1);
    vfs_close(fd);

    if (bytes_read <= 0)
        return -1;
    buf[bytes_read] = '\0';

    /* Parse line by line */
    pos = 0;
    while (pos < bytes_read) {
        char line[128];
        int len = 0;

        line_start = pos;

        /* Extract line */
        while (pos < bytes_read && buf[pos] != '\n' && len < 127) {
            line[len++] = buf[pos++];
        }
        line[len] = '\0';
        if (pos < bytes_read && buf[pos] == '\n')
            pos++;

        (void)line_start;

        /* Skip comments and section headers */
        if (line[0] == '#' || line[0] == ';' || line[0] == '[' || len == 0)
            continue;

        /* Find '=' */
        {
            int eq = -1;
            int k;
            for (k = 0; k < len; k++) {
                if (line[k] == '=') {
                    eq = k;
                    break;
                }
            }
            if (eq < 0)
                continue;

            /* Extract key (trim trailing spaces) */
            {
                char key[64];
                char val[64];
                int klen = eq;
                int vstart = eq + 1;

                while (klen > 0 && line[klen - 1] == ' ')
                    klen--;
                if (klen <= 0 || klen >= 64)
                    continue;
                memcpy(key, line, (uint32_t)klen);
                key[klen] = '\0';

                /* Extract value (skip leading spaces) */
                while (vstart < len && line[vstart] == ' ')
                    vstart++;
                {
                    int vlen = len - vstart;
                    if (vlen <= 0 || vlen >= 64)
                        continue;
                    memcpy(val, line + vstart, (uint32_t)vlen);
                    val[vlen] = '\0';
                }

                /* Look up field and set */
                {
                    const theme_field_t *f = theme_fields;
                    while (f->name) {
                        if (strcmp(f->name, key) == 0) {
                            uint32_t *dst = (uint32_t *)((char *)&g_active_theme + f->offset);
                            *dst = parse_hex(val);
                            break;
                        }
                        f++;
                    }
                }
            }
        }
    }

    return 0;
}

int ui_theme_load(const char *path) {
    int writer_lease = gfx2d_shared_writer_begin();
    desktop_theme_changed();
    int result = ui_theme_load_locked(path);
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

static int ui_theme_save_locked(const char *path) {
    int fd;
    char buf[1024];
    int pos = 0;
    const theme_field_t *f;

    fd = vfs_open(path, O_WRONLY | O_CREAT);
    if (fd < 0)
        return -1;

    /* Write header */
    {
        const char *hdr = "[Colors]\n";
        int hlen = (int)strlen(hdr);
        memcpy(buf + pos, hdr, (uint32_t)hlen);
        pos += hlen;
    }

    /* Write each field */
    f = theme_fields;
    while (f->name && pos < 900) {
        uint32_t *src = (uint32_t *)((char *)&g_active_theme + f->offset);
        int nlen = (int)strlen(f->name);

        memcpy(buf + pos, f->name, (uint32_t)nlen);
        pos += nlen;

        buf[pos++] = ' ';
        buf[pos++] = '=';
        buf[pos++] = ' ';

        pos += hex_to_str(*src, buf + pos);

        buf[pos++] = '\n';
        f++;
    }

    buf[pos] = '\0';
    vfs_write(fd, buf, (uint32_t)pos);
    vfs_close(fd);

    return 0;
}

int ui_theme_save(const char *path) {
    int writer_lease = gfx2d_shared_writer_begin();
    int result = ui_theme_save_locked(path);
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

/* Desktop wallpaper. Publish pixels only after the decoder has finished. */
static desktop_background_t background = {
    .mode = DESKTOP_BG_ANIM,
    .solid = COLOR_DESKTOP_BG,
    .grad_top = COLOR_DESKTOP_BG,
    .grad_bottom = COLOR_TASKBAR
};
static uint8_t desktop_anim_theme = DESKTOP_ANIM_THEME_KITTY;
static uint32_t desktop_tile_fg = 0x00C0C0C0u;
static uint32_t desktop_tile_bg = 0x00008080u;
static uint8_t desktop_tile_pattern = DESKTOP_TILE_PATTERN_CHECKER;
static char desktop_tile_bmp_path[VFS_MAX_PATH];
static uint32_t *desktop_tile_bmp_data = NULL;
static int desktop_tile_bmp_w = 0;
static int desktop_tile_bmp_h = 0;
static char desktop_bg_bmp_path[VFS_MAX_PATH];
static const char *DESKTOP_BG_CONFIG_PATH = "/home/.desktop_bg.conf";

const desktop_background_t *desktop_background(void) {
    return &background;
}

const char *desktop_bg_dialog_path(void) {
    if (background.mode == DESKTOP_BG_TILED && background.tile_use_bmp)
        return desktop_tile_bmp_path;
    return desktop_bg_bmp_path;
}

static int desktop_bg_apply_bmp(const char *path) {
    int width = VGA_GFX_WIDTH;
    int height = TASKBAR_Y;
    uint32_t *replacement;
    int rc = gfx2d_load_bmp_scaled(path, &width, &height, false, &replacement);
    if (rc != 0)
        return rc;

    desktop_invalidate_workspace_cache();
    uint32_t *old_pixels = background.pixels;
    background.pixels = replacement;
    strcpy(desktop_bg_bmp_path, path);
    if (old_pixels)
        kfree(old_pixels);
    return 0;
}

static void desktop_release_tile_bmp_locked(void) {
    uint32_t *old_pixels = desktop_tile_bmp_data;
    desktop_tile_bmp_data = NULL;
    desktop_tile_bmp_w = 0;
    desktop_tile_bmp_h = 0;
    if (old_pixels)
        kfree(old_pixels);
}

static int desktop_bg_apply_tile_bmp(const char *path) {
    int tile_w = 256;
    int tile_h = 256;
    uint32_t *pixels;
    int rc = gfx2d_load_bmp_scaled(path, &tile_w, &tile_h, true, &pixels);
    if (rc != 0)
        return rc;

    desktop_invalidate_workspace_cache();
    uint32_t *old_pixels = desktop_tile_bmp_data;
    desktop_tile_bmp_data = NULL;
    desktop_tile_bmp_w = tile_w;
    desktop_tile_bmp_h = tile_h;
    strcpy(desktop_tile_bmp_path, path);
    background.tile_use_bmp = true;
    desktop_tile_bmp_data = pixels;
    if (old_pixels)
        kfree(old_pixels);
    return 0;
}

void desktop_draw_tiled_region(int x0, int y0, int x1, int y1) {
    uint32_t *fb = vga_get_framebuffer();
    int y;

    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > VGA_GFX_WIDTH)
        x1 = VGA_GFX_WIDTH;
    if (y1 > TASKBAR_Y)
        y1 = TASKBAR_Y;
    if (x1 <= x0 || y1 <= y0)
        return;

    if (background.tile_use_bmp && desktop_tile_bmp_data && desktop_tile_bmp_w > 0 &&
        desktop_tile_bmp_h > 0) {
        for (y = y0; y < y1; y++) {
            int tx = x0 % desktop_tile_bmp_w;
            int ty = y % desktop_tile_bmp_h;
            const uint32_t *tile = desktop_tile_bmp_data + ty * desktop_tile_bmp_w;
            uint32_t *dst = fb + y * VGA_GFX_WIDTH;
            for (int x = x0; x < x1; x++) {
                dst[x] = tile[tx++];
                if (tx == desktop_tile_bmp_w)
                    tx = 0;
            }
        }
        return;
    }

    for (y = y0; y < y1; y++) {
        int x;
        uint32_t *dst = fb + y * VGA_GFX_WIDTH;
        for (x = x0; x < x1; x++) {
            int local_x = x & 7;
            int local_y = y & 7;
            int on = 0;

            if (desktop_tile_pattern == DESKTOP_TILE_PATTERN_DIAG) {
                on = ((local_x + local_y) & 3) == 0;
            } else if (desktop_tile_pattern == DESKTOP_TILE_PATTERN_DOTS) {
                on = (local_x == 1 || local_x == 5) && (local_y == 1 || local_y == 5);
            } else {
                on = (((local_x >> 1) + (local_y >> 1)) & 1);
            }

            dst[x] = on ? desktop_tile_fg : desktop_tile_bg;
        }
    }
}

/* Allow two VFS paths plus the header, keys, colors and single-digit options. */
#define DESKTOP_BG_CONFIG_SIZE (2 * VFS_MAX_PATH + 256)

static bool desktop_bg_valid_path(const char *path) {
    return path && path[0] && strlen(path) < VFS_MAX_PATH &&
           !strchr(path, '\n') && !strchr(path, '\r');
}

static char *bg_append(char *dst, const char *text) {
    while (*text)
        *dst++ = *text++;
    return dst;
}

static char *bg_option(char *dst, const char *key, int value) {
    dst = bg_append(dst, key);
    *dst++ = (char)('0' + value);
    *dst++ = '\n';
    return dst;
}

static char *bg_color(char *dst, const char *key, uint32_t value) {
    const char *hex = "0123456789ABCDEF";
    dst = bg_append(dst, key);
    for (int shift = 20; shift >= 0; shift -= 4)
        *dst++ = hex[(value >> shift) & 15u];
    *dst++ = '\n';
    return dst;
}

static void desktop_bg_save_config(void) {
    char buf[DESKTOP_BG_CONFIG_SIZE];
    char *out = bg_append(buf, "# cupid-os desktop background settings\n");
    out = bg_option(out, "mode=", background.mode);
    out = bg_color(out, "tile_fg=0x", desktop_tile_fg);
    out = bg_color(out, "tile_bg=0x", desktop_tile_bg);
    out = bg_option(out, "tile_pattern=", desktop_tile_pattern);
    out = bg_option(out, "tile_use_bmp=", background.tile_use_bmp);
    out = bg_append(out, "tile_bmp=");
    out = bg_append(out, desktop_tile_bmp_path);
    out = bg_color(out, "\nsolid=0x", background.solid);
    out = bg_color(out, "grad_top=0x", background.grad_top);
    out = bg_color(out, "grad_bottom=0x", background.grad_bottom);
    out = bg_append(out, "bmp=");
    out = bg_append(out, desktop_bg_bmp_path);
    out = bg_option(out, "\ntheme=", desktop_anim_theme);

    int fd = vfs_open(DESKTOP_BG_CONFIG_PATH, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0)
        return;
    char *pos = buf;
    while (pos < out) {
        int n = vfs_write(fd, pos, (uint32_t)(out - pos));
        if (n <= 0)
            break;
        pos += n;
    }
    vfs_close(fd);
}

static void bg_read_color(const char *text, uint32_t *color) {
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        text += 2;
    if (!*text)
        return;
    for (int i = 0; text[i]; i++) {
        char c = text[i];
        if (i >= 8 || !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') ||
                        (c >= 'a' && c <= 'f')))
            return;
    }
    *color = parse_hex(text) & 0x00FFFFFFu;
}

static void desktop_bg_read_line(char *line, char *bmp_path, char *tile_path) {
    char *value = strchr(line, '=');
    if (!value)
        return;
    *value = '\0';
    value++;
    if (strcmp(line, "solid") == 0)
        bg_read_color(value, &background.solid);
    else if (strcmp(line, "grad_top") == 0)
        bg_read_color(value, &background.grad_top);
    else if (strcmp(line, "grad_bottom") == 0)
        bg_read_color(value, &background.grad_bottom);
    else if (strcmp(line, "tile_fg") == 0)
        bg_read_color(value, &desktop_tile_fg);
    else if (strcmp(line, "tile_bg") == 0)
        bg_read_color(value, &desktop_tile_bg);
    else if (strcmp(line, "bmp") == 0)
        strcpy(bmp_path, desktop_bg_valid_path(value) ? value : "");
    else if (strcmp(line, "tile_bmp") == 0)
        strcpy(tile_path, desktop_bg_valid_path(value) ? value : "");
    else if (value[0] >= '0' && value[0] <= '9' && !value[1]) {
        uint8_t option = (uint8_t)(value[0] - '0');
        if (strcmp(line, "mode") == 0 && option <= DESKTOP_BG_TILED)
            background.mode = option;
        else if (strcmp(line, "theme") == 0 && option <= DESKTOP_ANIM_THEME_CLOUDS)
            desktop_anim_theme = option;
        else if (strcmp(line, "tile_pattern") == 0 && option <= DESKTOP_TILE_PATTERN_DOTS)
            desktop_tile_pattern = option;
        else if (strcmp(line, "tile_use_bmp") == 0 && option <= 1)
            background.tile_use_bmp = option != 0;
    }
}

void desktop_bg_load_config(void) {
    int fd = vfs_open(DESKTOP_BG_CONFIG_PATH, O_RDONLY);
    if (fd < 0)
        return;

    char buf[DESKTOP_BG_CONFIG_SIZE];
    int used = 0;
    while (used < (int)sizeof(buf)) {
        int n = vfs_read(fd, buf + used, (uint32_t)sizeof(buf) - (uint32_t)used);
        if (n <= 0) {
            if (n < 0)
                used = 0;
            break;
        }
        used += n;
    }
    vfs_close(fd);
    if (!used || used == (int)sizeof(buf))
        return;
    buf[used] = '\0';

    desktop_invalidate_workspace_cache();
    char bmp_path[VFS_MAX_PATH];
    char tile_path[VFS_MAX_PATH];
    bmp_path[0] = '\0';
    tile_path[0] = '\0';
    char *line = buf;
    while (line && *line) {
        char *next = strchr(line, '\n');
        if (next) {
            *next = '\0';
            next++;
        }
        char *cr = strchr(line, '\r');
        if (cr)
            *cr = '\0';
        desktop_bg_read_line(line, bmp_path, tile_path);
        line = next;
    }

    if (background.mode == DESKTOP_BG_BMP) {
        if (!bmp_path[0] || desktop_bg_apply_bmp(bmp_path) != 0) {
            background.mode = DESKTOP_BG_SOLID;
            desktop_bg_bmp_path[0] = '\0';
        }
    } else {
        strcpy(desktop_bg_bmp_path, bmp_path);
    }

    desktop_release_tile_bmp_locked();
    if (background.tile_use_bmp) {
        if (!tile_path[0] || desktop_bg_apply_tile_bmp(tile_path) != 0) {
            background.tile_use_bmp = false;
            desktop_tile_bmp_path[0] = '\0';
        }
    } else {
        strcpy(desktop_tile_bmp_path, tile_path);
    }
}

int desktop_bg_apply_selection(uint32_t color, const char *path, bool tiled) {
    if (path) {
        if (!desktop_bg_valid_path(path))
            return -1;
        int rc = tiled ? desktop_bg_apply_tile_bmp(path) : desktop_bg_apply_bmp(path);
        if (rc != 0)
            return rc;
        background.mode = tiled ? DESKTOP_BG_TILED : DESKTOP_BG_BMP;
    } else {
        desktop_invalidate_workspace_cache();
        background.mode = DESKTOP_BG_SOLID;
        background.tile_use_bmp = false;
    }
    background.solid = color & 0x00FFFFFFu;
    desktop_bg_save_config();
    return 0;
}

static void desktop_bg_set_mode_anim_locked(void) {
    background.mode = DESKTOP_BG_ANIM;
    desktop_invalidate_workspace_cache();
    desktop_bg_save_config();
}

static void desktop_bg_set_mode_solid_locked(uint32_t color) {
    background.solid = color & 0x00FFFFFFu;
    background.mode = DESKTOP_BG_SOLID;
    desktop_invalidate_workspace_cache();
    desktop_bg_save_config();
}

static void desktop_bg_set_mode_gradient_locked(uint32_t top_color, uint32_t bottom_color) {
    background.grad_top = top_color & 0x00FFFFFFu;
    background.grad_bottom = bottom_color & 0x00FFFFFFu;
    background.mode = DESKTOP_BG_GRADIENT;
    desktop_invalidate_workspace_cache();
    desktop_bg_save_config();
}

static void desktop_bg_set_mode_tiled_pattern_locked(int pattern, uint32_t fg, uint32_t bg) {
    if (pattern < DESKTOP_TILE_PATTERN_CHECKER)
        pattern = DESKTOP_TILE_PATTERN_CHECKER;
    if (pattern > DESKTOP_TILE_PATTERN_DOTS)
        pattern = DESKTOP_TILE_PATTERN_DOTS;

    desktop_tile_pattern = (uint8_t)pattern;
    desktop_tile_fg = fg & 0x00FFFFFFu;
    desktop_tile_bg = bg & 0x00FFFFFFu;
    background.tile_use_bmp = 0;
    background.mode = DESKTOP_BG_TILED;
    desktop_invalidate_workspace_cache();
    desktop_bg_save_config();
}

static int desktop_bg_get_mode_locked(void) {
    return (int)background.mode;
}

static uint32_t desktop_bg_get_solid_color_locked(void) {
    return background.solid & 0x00FFFFFFu;
}

static void desktop_bg_set_anim_theme_locked(int theme) {
    (void)theme;
    desktop_anim_theme = DESKTOP_ANIM_THEME_KITTY;
    background.mode = DESKTOP_BG_ANIM;
    desktop_invalidate_workspace_cache();
    desktop_bg_save_config();
}

static int desktop_bg_get_anim_theme_locked(void) {
    return DESKTOP_ANIM_THEME_KITTY;
}

static int desktop_bg_get_tiled_pattern_locked(void) {
    return (int)desktop_tile_pattern;
}

static int desktop_bg_get_tiled_use_bmp_locked(void) {
    return (int)background.tile_use_bmp;
}

void desktop_bg_set_mode_anim(void) {
    int writer_lease = gfx2d_shared_writer_begin();
    desktop_bg_set_mode_anim_locked();
    gfx2d_shared_writer_end(writer_lease);
}

void desktop_bg_set_mode_solid(uint32_t color) {
    int writer_lease = gfx2d_shared_writer_begin();
    desktop_bg_set_mode_solid_locked(color);
    gfx2d_shared_writer_end(writer_lease);
}

void desktop_bg_set_mode_gradient(uint32_t top_color, uint32_t bottom_color) {
    int writer_lease = gfx2d_shared_writer_begin();
    desktop_bg_set_mode_gradient_locked(top_color, bottom_color);
    gfx2d_shared_writer_end(writer_lease);
}

void desktop_bg_set_mode_tiled_pattern(int pattern, uint32_t fg, uint32_t bg) {
    int writer_lease = gfx2d_shared_writer_begin();
    desktop_bg_set_mode_tiled_pattern_locked(pattern, fg, bg);
    gfx2d_shared_writer_end(writer_lease);
}

int desktop_bg_set_mode_tiled_bmp(const char *path) {
    int writer_lease = gfx2d_shared_writer_begin();
    int result = path ? desktop_bg_apply_selection(background.solid, path, true) : -1;
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

int desktop_bg_set_mode_bmp(const char *path) {
    int writer_lease = gfx2d_shared_writer_begin();
    int result = path ? desktop_bg_apply_selection(background.solid, path, false) : -1;
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

int desktop_bg_get_mode(void) {
    int writer_lease = gfx2d_shared_writer_begin();
    int result = desktop_bg_get_mode_locked();
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

uint32_t desktop_bg_get_solid_color(void) {
    int writer_lease = gfx2d_shared_writer_begin();
    uint32_t result = desktop_bg_get_solid_color_locked();
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

void desktop_bg_set_anim_theme(int theme) {
    int writer_lease = gfx2d_shared_writer_begin();
    desktop_bg_set_anim_theme_locked(theme);
    gfx2d_shared_writer_end(writer_lease);
}

int desktop_bg_get_anim_theme(void) {
    int writer_lease = gfx2d_shared_writer_begin();
    int result = desktop_bg_get_anim_theme_locked();
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

int desktop_bg_get_tiled_pattern(void) {
    int writer_lease = gfx2d_shared_writer_begin();
    int result = desktop_bg_get_tiled_pattern_locked();
    gfx2d_shared_writer_end(writer_lease);
    return result;
}

int desktop_bg_get_tiled_use_bmp(void) {
    int writer_lease = gfx2d_shared_writer_begin();
    int result = desktop_bg_get_tiled_use_bmp_locked();
    gfx2d_shared_writer_end(writer_lease);
    return result;
}
