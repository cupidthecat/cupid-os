/**
 * cupidc.cc - CupidC compiler driver for Cupid OS
 *
 * Provides the main entry points for JIT and AOT compilation:
 *   - cupidc_jit(): Compile and execute a .cc file immediately
 *   - cupidc_aot(): Compile a .cc file to an ELF32 binary on disk
 *
 * Initializes kernel function bindings so CupidC programs can call
 * print(), kmalloc(), outb(), inb(), and other kernel APIs directly.
 */

#include "cupidc.h"
#include "ansi.h"
#include "arp.h"
#include "ata.h"
#include "audio/ac97.h"
#include "audio/midiopl.h"
#include "audio/mixer.h"
#include "audio/opl_smoke.h"
#include "bkl.h"
#include "blockcache.h"
#include "blockdev.h"
#include "bmp.h"
#include "calendar.h"
#include "chacha20.h"
#include "clipboard.h"
#include "csprng.h"
#include "ctxt_image_worker.h"
#include "deflate.h"
#include "desktop.h"
#include "dhcp.h"
#include "dns.h"
#include "doom/dglibc.h"
#include "ed.h"
#include "ed25519.h"
#include "exec.h"
#include "fat16.h"
#include "fontsys.h"
#include "gfx2d.h"
#include "gfx2d_assets.h"
#include "gfx2d_effects.h"
#include "gfx2d_icons.h"
#include "gfx2d_transform.h"
#include "graphics.h"
#include "gui.h"
#include "gui_containers.h"
#include "gui_events.h"
#include "gui_menus.h"
#include "gui_themes.h"
#include "gui_widgets.h"
#include "hmac.h"
#include "icmp.h"
#include "ip.h"
#include "jpeg.h"
#include "kernel.h"
#include "keyboard.h"
#include "lapic.h"
#include "libm.h"
#include "math.h"
#include "memory.h"
#include "mouse.h"
#include "net_if.h"
#include "panic.h"
#include "pci.h"
#include "percpu.h"
#include "pit.h"
#include "png.h"
#include "poly1305.h"
#include "ports.h"
#include "process.h"
#include "rsa.h"
#include "rtc.h"
#include "serial.h"
#include "sha256.h"
#include "sha512.h"
#include "shell.h"
#include "smp.h"
#include "socket.h"
#include "speaker.h"
#include "ssh_io.h"
#include "string.h"
#include "swap.h"
#include "timer.h"
#include "udp.h"
#include "usb.h"
#include "vfs.h"
#include "vfs_helpers.h"
#include "vga.h"
#include "x25519.h"

char cc_notepad_open_path[256];
char cc_notepad_save_path[256];
static repl_state_t repl_state = {0};

/* Port I/O wrappers for CupidC kernel bindings
 * The compiler binds calls to outb()/inb() to these wrappers which
 * match cdecl calling convention with 32-bit args on the stack.
 **/

static void cc_outb(uint32_t port, uint32_t value) {
    outb((uint16_t)port, (uint8_t)value);
}

static uint32_t cc_inb(uint32_t port) {
    return (uint32_t)inb((uint16_t)port);
}

static void cc_println(const char *s) {
    print(s ? s : "");
    print("\n");
}

static void cc_print(const char *s) {
    print(s ? s : "");
}

static void cc_putchar(char c) {
    putchar(c);
}

static void cc_print_int(uint32_t v) {
    print_int(v);
}

typedef __builtin_va_list cc_va_list;
#define cc_va_start(ap, last) __builtin_va_start(ap, last)
#define cc_va_end(ap) __builtin_va_end(ap)
#define cc_va_arg(ap, type) __builtin_va_arg(ap, type)

static void cc_print_signed_i32(int32_t v) {
    if (v < 0) {
        print("-");
        print_int((uint32_t)(0 - v));
    } else {
        print_int((uint32_t)v);
    }
}

static void cc_print_builtin(const char *fmt, ...) {
    if (!fmt)
        return;

    cc_va_list ap;
    cc_va_start(ap, fmt);

    while (*fmt) {
        if (*fmt != '%') {
            char ch[2];
            ch[0] = *fmt;
            ch[1] = '\0';
            print(ch);
            fmt++;
            continue;
        }

        fmt++;
        if (*fmt == '\0')
            break;

        /* Optional ".N" precision for %f. */
        int prec = -1;
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            while (*fmt >= '0' && *fmt <= '9') {
                prec = prec * 10 + (*fmt - '0');
                fmt++;
            }
        }

        switch (*fmt) {
            case 'd': {
                int32_t v = cc_va_arg(ap, int32_t);
                cc_print_signed_i32(v);
                break;
            }
            case 'u': {
                uint32_t v = cc_va_arg(ap, uint32_t);
                print_int(v);
                break;
            }
            case 'x':
            case 'X': {
                uint32_t v = cc_va_arg(ap, uint32_t);
                print_hex(v);
                break;
            }
            case 'c': {
                int v = cc_va_arg(ap, int);
                putchar((char)v);
                break;
            }
            case 's': {
                const char *s = cc_va_arg(ap, const char *);
                if (s)
                    print(s);
                else
                    print("(null)");
                break;
            }
            case 'p': {
                uint32_t v = (uint32_t)cc_va_arg(ap, const void *);
                print_hex(v);
                break;
            }
            case 'f': {
                double v = cc_va_arg(ap, double);
                char buf[48];
                int w = fmt_f(buf, (int)sizeof(buf), v, prec);
                buf[w] = '\0';
                print(buf);
                break;
            }
            case 'e': {
                double v = cc_va_arg(ap, double);
                char buf[48];
                int w = fmt_e(buf, (int)sizeof(buf), v, prec);
                buf[w] = '\0';
                print(buf);
                break;
            }
            case 'g': {
                double v = cc_va_arg(ap, double);
                char buf[48];
                int w = fmt_g(buf, (int)sizeof(buf), v, prec >= 0 ? prec : 6);
                buf[w] = '\0';
                print(buf);
                break;
            }
            case '%':
                print("%");
                break;
            default:
                print("%");
                putchar(*fmt);
                break;
        }
        fmt++;
    }

    cc_va_end(ap);
}

static void cc_printline_builtin(const char *fmt, ...) {
    if (!fmt) {
        print("\n");
        return;
    }

    cc_va_list ap;
    cc_va_start(ap, fmt);

    while (*fmt) {
        if (*fmt != '%') {
            char ch[2];
            ch[0] = *fmt;
            ch[1] = '\0';
            print(ch);
            fmt++;
            continue;
        }

        fmt++;
        if (*fmt == '\0')
            break;

        /* Optional ".N" precision for %f. */
        int prec = -1;
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            while (*fmt >= '0' && *fmt <= '9') {
                prec = prec * 10 + (*fmt - '0');
                fmt++;
            }
        }

        switch (*fmt) {
            case 'd': {
                int32_t v = cc_va_arg(ap, int32_t);
                cc_print_signed_i32(v);
                break;
            }
            case 'u': {
                uint32_t v = cc_va_arg(ap, uint32_t);
                print_int(v);
                break;
            }
            case 'x':
            case 'X': {
                uint32_t v = cc_va_arg(ap, uint32_t);
                print_hex(v);
                break;
            }
            case 'c': {
                int v = cc_va_arg(ap, int);
                putchar((char)v);
                break;
            }
            case 's': {
                const char *s = cc_va_arg(ap, const char *);
                if (s)
                    print(s);
                else
                    print("(null)");
                break;
            }
            case 'p': {
                uint32_t v = (uint32_t)cc_va_arg(ap, const void *);
                print_hex(v);
                break;
            }
            case 'f': {
                double v = cc_va_arg(ap, double);
                char buf[48];
                int w = fmt_f(buf, (int)sizeof(buf), v, prec);
                buf[w] = '\0';
                print(buf);
                break;
            }
            case 'e': {
                double v = cc_va_arg(ap, double);
                char buf[48];
                int w = fmt_e(buf, (int)sizeof(buf), v, prec);
                buf[w] = '\0';
                print(buf);
                break;
            }
            case 'g': {
                double v = cc_va_arg(ap, double);
                char buf[48];
                int w = fmt_g(buf, (int)sizeof(buf), v, prec >= 0 ? prec : 6);
                buf[w] = '\0';
                print(buf);
                break;
            }
            case '%':
                print("%");
                break;
            default:
                print("%");
                putchar(*fmt);
                break;
        }
        fmt++;
    }

    cc_va_end(ap);
    print("\n");
}

static void cc_yield(void) {
    process_yield();
}

static void cc_exit(void) {
    process_exit();
}

static void *cc_kmalloc(size_t size) {
    return kmalloc_debug(size, "cupidc", 0);
}

/* Open a file in GUI notepad from CupidC apps. */
static void cc_notepad_open_file(const char *path) {
    if (!path || path[0] == '\0')
        return;
    desktop_notepad_launch_with_file(path, path);
}

static void cc_clipboard_set(const char *ptr, int len) {
    clipboard_copy(ptr, len);
}

static int cc_clipboard_get(void) {
    const char *d = clipboard_get_data();
    return (int)(uint32_t)d;
}

static int cc_clipboard_len(void) {
    return clipboard_get_length();
}

static void cc_notepad_get_open_path(char *out, char *out_save) {
    int i = 0;
    while (cc_notepad_open_path[i] && i < 255) {
        out[i] = cc_notepad_open_path[i];
        i++;
    }
    out[i] = '\0';
    cc_notepad_open_path[0] = '\0';
    i = 0;
    while (cc_notepad_save_path[i] && i < 255) {
        out_save[i] = cc_notepad_save_path[i];
        i++;
    }
    out_save[i] = '\0';
    cc_notepad_save_path[0] = '\0';
}

static void cc_test_counting_process(void) {
    uint32_t pid = process_get_current_pid();
    for (int i = 0; i < 10; i++) {
        serial_printf("[PROCESS] PID %u count %d\n", pid, i);
        process_yield();
    }
}

static uint32_t cc_spawn_test(uint32_t count) {
    if (count > 16)
        count = 16;
    uint32_t spawned = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t pid = process_create(cc_test_counting_process, "test", DEFAULT_STACK_SIZE);
        if (pid == 0)
            break;
        print("Spawned PID ");
        print_int(pid);
        print("\n");
        spawned++;
    }
    return spawned;
}

static int cc_rtc_hour(void) {
    rtc_time_t t;
    rtc_read_time(&t);
    return (int)t.hour;
}

static int cc_rtc_minute(void) {
    rtc_time_t t;
    rtc_read_time(&t);
    return (int)t.minute;
}

static int cc_rtc_second(void) {
    rtc_time_t t;
    rtc_read_time(&t);
    return (int)t.second;
}

static int cc_rtc_day(void) {
    rtc_date_t d;
    rtc_read_date(&d);
    return (int)d.day;
}

static int cc_rtc_month(void) {
    rtc_date_t d;
    rtc_read_date(&d);
    return (int)d.month;
}

static int cc_rtc_year(void) {
    rtc_date_t d;
    rtc_read_date(&d);
    return (int)d.year;
}

static int cc_rtc_weekday(void) {
    rtc_date_t d;
    rtc_read_date(&d);
    return (int)d.weekday;
}

/* Format date as "Thursday, February 6, 2026" into static buffer */
static char cc_date_full_buf[48];

static const char *cc_date_full_string(void) {
    rtc_date_t d;
    rtc_read_date(&d);
    format_date_full(&d, cc_date_full_buf, 48);
    return cc_date_full_buf;
}

/* Format date as "Feb 6, 2026" into static buffer */
static char cc_date_short_buf[20];

static const char *cc_date_short_string(void) {
    rtc_date_t d;
    rtc_read_date(&d);
    format_date_short(&d, cc_date_short_buf, 20);
    return cc_date_short_buf;
}

/* Format time as "6:32:15 PM" into static buffer */
static char cc_time_buf[20];

static const char *cc_time_string(void) {
    rtc_time_t t;
    rtc_read_time(&t);
    format_time_12hr_sec(&t, cc_time_buf, 20);
    return cc_time_buf;
}

/* Format time as "6:32 PM" into static buffer */
static char cc_time_short_buf[20];

static const char *cc_time_short_string(void) {
    rtc_time_t t;
    rtc_read_time(&t);
    format_time_12hr(&t, cc_time_short_buf, 20);
    return cc_time_short_buf;
}

static const char *cc_mount_name(int index) {
    const vfs_mount_t *m = vfs_get_mount(index);
    if (m && m->mounted && m->ops)
        return m->ops->name;
    return NULL;
}

static const char *cc_mount_path(int index) {
    const vfs_mount_t *m = vfs_get_mount(index);
    if (m && m->mounted)
        return m->path;
    return NULL;
}

/* CupidC can't do inline asm, so we provide a wrapper that captures
 * the current EBP/EIP and calls print_stack_trace().*/
static void cc_dump_stack_trace(void) {
    uint32_t ebp, eip;
    __asm__ volatile("movl %%ebp, %0" : "=r"(ebp));
    __asm__ volatile("call 1f\n1: popl %0" : "=r"(eip));
    print_stack_trace(ebp, eip);
}

/* CupidC can't do inline asm - capture and print all CPU registers */
static void cc_dump_registers(void) {
    uint32_t eax_v, ebx_v, ecx_v, edx_v, esi_v, edi_v, ebp_v, esp_v, eflags_v;
    __asm__ volatile("movl %%eax, %0" : "=r"(eax_v));
    __asm__ volatile("movl %%ebx, %0" : "=r"(ebx_v));
    __asm__ volatile("movl %%ecx, %0" : "=r"(ecx_v));
    __asm__ volatile("movl %%edx, %0" : "=r"(edx_v));
    __asm__ volatile("movl %%esi, %0" : "=r"(esi_v));
    __asm__ volatile("movl %%edi, %0" : "=r"(edi_v));
    __asm__ volatile("movl %%ebp, %0" : "=r"(ebp_v));
    __asm__ volatile("movl %%esp, %0" : "=r"(esp_v));
    __asm__ volatile("pushfl; popl %0" : "=r"(eflags_v));

    print("CPU Registers:\n");
    print("  EAX: ");
    print_hex(eax_v);
    print("  EBX: ");
    print_hex(ebx_v);
    print("  ECX: ");
    print_hex(ecx_v);
    print("  EDX: ");
    print_hex(edx_v);
    print("\n");
    print("  ESI: ");
    print_hex(esi_v);
    print("  EDI: ");
    print_hex(edi_v);
    print("  EBP: ");
    print_hex(ebp_v);
    print("  ESP: ");
    print_hex(esp_v);
    print("\n");
    print("  EFLAGS: ");
    print_hex(eflags_v);
    print("\n");
}

/* get_cpu_freq returns uint64_t but CupidC only has 32-bit ints */
static uint32_t cc_get_cpu_mhz(void) {
    return (uint32_t)(get_cpu_freq() / 1000000);
}

/* Read a single byte from a given memory address */
static int cc_peek_byte(uint32_t addr) {
    return (int)*((volatile uint8_t *)addr);
}

/* is_gui_mode - wrapper for shell_get_output_mode() */
static uint32_t cc_is_gui_mode(void) {
    return (shell_get_output_mode() == SHELL_OUTPUT_GUI) ? 1 : 0;
}

/* kernel_panic is variadic - provide simple 1-arg wrapper */
static void cc_kernel_panic_msg(const char *msg) {
    kernel_panic("%s", msg);
}

/* Crashtest wrappers - CupidC can't do volatile pointer tricks etc. */
static void cc_crashtest_nullptr(void) {
    volatile int *p = (volatile int *)0;
    (void)*p;
}

static void cc_crashtest_divzero(void) {
    volatile int a = 1;
    volatile int b = 0;
    volatile int c = a / b;
    (void)c;
}

static void cc_crashtest_overflow(void) {
    char *buf = kmalloc(16);
    if (buf) {
        memset(buf, 'A', 32); /* overflow by 16 bytes */
        kfree(buf);           /* triggers canary detection */
    }
}

static void cc_crashtest_stackoverflow(void) {
    volatile char big[65536];
    big[0] = 'x';
    big[65535] = 'y';
    (void)big;
}

/* Print a byte as 2 hex digits - wrapper with uint32_t arg for CupidC */
static void cc_print_hex_byte(uint32_t val) {
    print_hex_byte((uint8_t)val);
}

/* 16.16 Fixed-Point Math Helpers for CupidC */

static int cc_fp_mul(int a, int b) {
    /* Use 64-bit multiply (no libgcc needed for multiply, only divide) */
    return (int)(((int64_t)a * (int64_t)b) >> 16);
}

static int cc_fp_div(int a, int b) {
    /* 16.16 fixed-point division using 32-bit math only
     * Result = (a << 16) / b, but we can't do 64-bit division
     * Use iterative approach: divide in parts to avoid overflow*/
    if (b == 0)
        return 0;

    int sign = 1;
    if (a < 0) {
        a = -a;
        sign = -sign;
    }
    if (b < 0) {
        b = -b;
        sign = -sign;
    }

    /* Integer part: a / b */
    int int_part = a / b;
    int remainder = a % b;

    /* Fractional part: (remainder << 16) / b, done in steps to avoid overflow */
    int frac = 0;
    for (int i = 15; i >= 0; i--) {
        remainder <<= 1;
        frac <<= 1;
        if (remainder >= b) {
            remainder -= b;
            frac |= 1;
        }
    }

    int result = (int_part << 16) | frac;
    return sign < 0 ? -result : result;
}

static int cc_fp_from_int(int a) {
    return a << 16;
}

static int cc_fp_to_int(int a) {
    return a >> 16;
}

static int cc_fp_frac(int a) {
    return a & 0xFFFF;
}

static int cc_fp_one(void) {
    return 65536;
} /* FP_ONE = 1.0 in 16.16 */

/* Mouse Input Accessors for CupidC */

static int cc_mouse_x(void) {
    return (int)mouse.x;
}

static int cc_mouse_y(void) {
    return (int)mouse.y;
}

static int cc_mouse_buttons(void) {
    return (int)mouse.buttons;
}

static int cc_mouse_scroll(void) {
    int dz = (int)mouse.scroll_z;
    mouse.scroll_z = 0;
    return dz;
}

static int cc_key_shift_held(void) {
    return keyboard_get_shift() ? 1 : 0;
}

static int cc_keyboard_ctrl_held(void) {
    return keyboard_get_ctrl() ? 1 : 0;
}

static void cc_terminal_window_redraw(window_t *win) {
    if (!win)
        return;

    int16_t content_x = (int16_t)(win->x + 2);
    int16_t content_y = (int16_t)(win->y + TITLEBAR_H + WINDOW_CONTENT_TOP_PAD);
    uint16_t content_w = (uint16_t)(win->width - 4);
    uint16_t content_h = (uint16_t)(win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER);

    int cell = 8;
    int cols = (int)content_w / cell;
    int rows = (int)content_h / cell;
    if (cols > SHELL_COLS)
        cols = SHELL_COLS;
    if (rows > SHELL_ROWS)
        rows = SHELL_ROWS;
    if (rows < 1)
        rows = 1;

    gfx_fill_rect(content_x, content_y, content_w, content_h, 0x001E1E1Eu);

    const char *buf = shell_get_buffer();
    const shell_color_t *colors = shell_get_color_buffer();
    int shell_cx = shell_get_cursor_x();
    int shell_cy = shell_get_cursor_y();

    int first_row = shell_cy - rows + 1;
    if (first_row < 0)
        first_row = 0;

    for (int r = 0; r < rows; r++) {
        int src_row = first_row + r;
        if (src_row < 0 || src_row >= SHELL_ROWS)
            continue;
        int py = content_y + r * cell;
        for (int c = 0; c < cols; c++) {
            int idx = src_row * SHELL_COLS + c;
            int px = content_x + c * cell;
            uint8_t fg = colors[idx].fg;
            uint8_t bg = colors[idx].bg;
            char ch = buf[idx];

            if (bg != 0) {
                gfx_fill_rect((int16_t)px, (int16_t)py, (uint16_t)cell, (uint16_t)cell,
                              ansi_vga_to_palette(bg));
            }
            if (ch != 0 && ch != ' ') {
                gfx_draw_char((int16_t)px, (int16_t)py, ch, ansi_vga_to_palette(fg));
            }
        }
    }

    int vis_cursor_row = shell_cy - first_row;
    if (vis_cursor_row >= 0 && vis_cursor_row < rows && shell_cx >= 0 && shell_cx < cols) {
        int cx = content_x + shell_cx * cell;
        int cy = content_y + vis_cursor_row * cell;
        gfx_fill_rect((int16_t)cx, (int16_t)cy, 2, (uint16_t)cell, ansi_vga_to_palette(7));
    }
}

/* GUI window wrappers for CupidC terminal process */
static int cc_gui_win_create(const char *title, int x, int y, int w, int h) {
    static int terminal_wid = -1;
    if (title && strcmp(title, "Terminal") == 0) {
        if (terminal_wid >= 0 && gui_get_window(terminal_wid))
            return -1;
    }

    int wid = gui_create_window((int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h, title);
    if (wid >= 0 && title && strcmp(title, "Terminal") == 0) {
        terminal_wid = wid;
        window_t *win = gui_get_window(wid);
        if (win) {
            win->redraw = cc_terminal_window_redraw;
        }
    }
    return wid;
}

static void cc_gui_win_close(int win_id) {
    (void)gui_destroy_window(win_id);
}

static int cc_gui_win_is_open(int win_id) {
    return gui_get_window(win_id) ? 1 : 0;
}

static int cc_gui_win_content_x(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return 0;
    return (int)win->x + 1;
}

static int cc_gui_win_content_y(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return 0;
    return (int)win->y + TITLEBAR_H + WINDOW_CONTENT_TOP_PAD;
}

static int cc_gui_win_content_w(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return 0;
    return (int)win->width - 2;
}

static int cc_gui_win_content_h(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return 0;
    return (int)win->height - TITLEBAR_H - WINDOW_CONTENT_BORDER;
}

static int cc_gui_win_poll_key(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return -1;
    if (win->key_head == win->key_tail)
        return -1;
    int key = win->key_queue[win->key_head];
    win->key_head = (win->key_head + 1) % GUI_KEY_QUEUE_SIZE;
    return key;
}

static int cc_gui_win_begin_paint(int win_id) {
    return gui_begin_window_paint(win_id);
}

static int cc_gui_win_end_paint(int win_id) {
    return gui_end_window_paint(win_id);
}

static int cc_gui_win_invalidate(int win_id) {
    return gui_invalidate_window(win_id);
}

static int cc_gui_win_invalidate_rect(int win_id, int x, int y, int w, int h) {
    return gui_invalidate_window_rect(win_id, x, y, w, h);
}

static int cc_gui_win_present(int win_id) {
    window_t *win = gui_get_window(win_id);
    if (!win)
        return GUI_ERR_INVALID_ID;
    if (gui_is_minimized(win_id))
        return GUI_OK;
    return gui_present_windows();
}

static void cc_gui_win_flip(int win_id) {
    (void)gui_end_legacy_frame(win_id);
}

static int cc_gui_win_can_draw(int win_id) {
    window_t *focused = gui_get_focused_window();
    window_t *win = gui_get_window(win_id);
    if (!win || gui_is_minimized(win_id))
        return 0;
    if (focused && (int)focused->id == win_id)
        return 1;
    return (win->flags & WINDOW_FLAG_DIRTY) ? 1 : 0;
}

static int cc_gui_win_focus(int win_id) {
    return gui_set_focus(win_id);
}

static int cc_gui_win_draw_frame(int win_id) {
    window_t *focused = gui_get_focused_window();
    if (!focused)
        return -1;
    if ((int)focused->id != win_id)
        return 0;
    return gui_begin_legacy_frame(win_id);
}

/* Shell buffer wrappers */
static int cc_shell_buf_rows(void) {
    return SHELL_ROWS;
}

static int cc_shell_buf_cols(void) {
    return SHELL_COLS;
}

static int cc_shell_buf_char(int row, int col) {
    if (row < 0 || row >= SHELL_ROWS || col < 0 || col >= SHELL_COLS)
        return 0;
    const char *buf = shell_get_buffer();
    return (int)(unsigned char)buf[row * SHELL_COLS + col];
}

static int cc_shell_buf_color(int row, int col) {
    if (row < 0 || row >= SHELL_ROWS || col < 0 || col >= SHELL_COLS)
        return 0x07;
    const shell_color_t *colors = shell_get_color_buffer();
    const shell_color_t cell = colors[row * SHELL_COLS + col];
    return (int)(cell.fg | (uint8_t)(cell.bg << 4));
}

static int cc_shell_cursor_x(void) {
    return shell_get_cursor_x();
}

static int cc_shell_cursor_y(void) {
    return shell_get_cursor_y();
}

static void cc_shell_send_key(int scancode, int ch) {
    shell_gui_handle_key((uint8_t)scancode, (char)ch);
}

/* Text glyph wrappers */
static void cc_gfx2d_char(int x, int y, int ch, int color) {
    gfx_draw_char((int16_t)x, (int16_t)y, (char)ch, (uint32_t)color);
}

static void cc_gfx2d_char_scaled(int x, int y, int ch, int color, int scale) {
    if (scale < 1)
        scale = 1;
    if (scale > 3)
        scale = 3;
    gfx_draw_char_scaled((int16_t)x, (int16_t)y, (char)ch, (uint32_t)color, scale);
}

static void cc_gfx2d_text_simple(int x, int y, const char *str, int color) {
    gfx_draw_text((int16_t)x, (int16_t)y, str, (uint32_t)color);
}

static uint32_t cc_ansi_color(int idx) {
    if (idx < 0 || idx > 15)
        idx = ANSI_DEFAULT_FG;
    return ansi_vga_to_palette((uint8_t)idx);
}

/* Wrappers: networking + drivers + low-level access */

/* Network interface info - primary NIC only (covers the common case). */
static uint32_t cc_net_get_ip(void) {
    net_if_t *n = net_if_primary();
    return n ? n->ipv4_addr : 0u;
}

static uint32_t cc_net_get_gateway(void) {
    net_if_t *n = net_if_primary();
    return n ? n->ipv4_gateway : 0u;
}

static uint32_t cc_net_get_dns(void) {
    net_if_t *n = net_if_primary();
    return n ? n->ipv4_dns : 0u;
}

static uint32_t cc_net_get_mask(void) {
    net_if_t *n = net_if_primary();
    return n ? n->ipv4_mask : 0u;
}

static void cc_net_get_mac(uint8_t *out) {
    net_if_t *n = net_if_primary();
    int i;
    if (!out)
        return;
    if (!n) {
        for (i = 0; i < 6; i++)
            out[i] = 0u;
        return;
    }
    for (i = 0; i < 6; i++)
        out[i] = n->mac[i];
}

static uint32_t cc_net_link_up(void) {
    net_if_t *n = net_if_primary();
    return (n && n->link_up) ? 1u : 0u;
}

static uint32_t cc_net_rx_packets(void) {
    net_if_t *n = net_if_primary();
    return n ? (uint32_t)n->rx_packets : 0u;
}

static uint32_t cc_net_tx_packets(void) {
    net_if_t *n = net_if_primary();
    return n ? (uint32_t)n->tx_packets : 0u;
}

static uint32_t cc_net_rx_drops(void) {
    net_if_t *n = net_if_primary();
    return n ? (uint32_t)n->rx_drops : 0u;
}

static uint32_t cc_net_tx_errors(void) {
    net_if_t *n = net_if_primary();
    return n ? (uint32_t)n->tx_errors : 0u;
}

/* IP_PROTO_* constants exposed as 0-arg getters (CupidC has no const-bind). */
static uint32_t cc_proto_icmp(void) {
    return (uint32_t)IP_PROTO_ICMP;
}

static uint32_t cc_proto_udp(void) {
    return (uint32_t)IP_PROTO_UDP;
}

static uint32_t cc_proto_tcp(void) {
    return (uint32_t)IP_PROTO_TCP;
}

/* Block device by index - wraps blkdev_get + blkdev_read/write. */
static int cc_blkdev_read(int idx, uint32_t lba, uint32_t count, void *buf) {
    block_device_t *d = blkdev_get(idx);
    if (!d)
        return -1;
    int result = blkdev_read(d, lba, count, buf);
    (void)blkdev_put(d);
    return result;
}

static int cc_blkdev_write(int idx, uint32_t lba, uint32_t count, const void *buf) {
    block_device_t *d = blkdev_get(idx);
    if (!d)
        return -1;
    int result = blkdev_write(d, lba, count, buf);
    (void)blkdev_put(d);
    return result;
}

/* PCI introspection by index (avoids exposing pci_device_t* to user code). */
static uint32_t cc_pci_vendor(int idx) {
    pci_device_t *d = pci_get_device(idx);
    return d ? d->vendor_id : 0u;
}

static uint32_t cc_pci_device_id(int idx) {
    pci_device_t *d = pci_get_device(idx);
    return d ? d->device_id : 0u;
}

static uint32_t cc_pci_class(int idx) {
    pci_device_t *d = pci_get_device(idx);
    if (!d)
        return 0u;
    /* pack: class<<16 | subclass<<8 | prog_if */
    return ((uint32_t)d->class_code << 16) | ((uint32_t)d->subclass << 8) | (uint32_t)d->prog_if;
}

static uint32_t cc_pci_irq(int idx) {
    pci_device_t *d = pci_get_device(idx);
    return d ? (uint32_t)d->irq_line : 0u;
}

static uint32_t cc_pci_bar(int idx, int bar) {
    pci_device_t *d = pci_get_device(idx);
    if (!d || bar < 0 || bar >= 6)
        return 0u;
    return d->bars[bar];
}

static uint32_t cc_pci_bar_is_mmio(int idx, int bar) {
    pci_device_t *d = pci_get_device(idx);
    if (!d || bar < 0 || bar >= 6)
        return 0u;
    return d->bar_is_mmio[bar] ? 1u : 0u;
}

static void cc_pci_enable_bus_master(int idx) {
    pci_device_t *d = pci_get_device(idx);
    if (d)
        pci_enable_bus_master(d);
}

/* LAPIC ID returned as uint32 (driver returns uint8_t). */
static uint32_t cc_lapic_get_id(void) {
    return (uint32_t)lapic_get_id();
}

static const ui_theme_t *cc_ui_theme_windows95(void) {
    return &UI_THEME_WINDOWS95;
}

static const ui_theme_t *cc_ui_theme_dark_mode(void) {
    return &UI_THEME_DARK_MODE;
}

static const ui_theme_t *cc_ui_theme_pastel_dream(void) {
    return &UI_THEME_PASTEL_DREAM;
}

/* Kernel Bindings Registration */

static void cc_register_kernel_bindings(cc_state_t *cc) {
/* The legacy path publishes only a result and an advisory parameter count.
 * Keep it for declarations whose full ABI has not been reviewed. */
#define BIND_LEGACY_RESULT(name_str, func_ptr, nparams, ret_type)                                  \
    do {                                                                                           \
        uint32_t binding_address;                                                                  \
        memcpy(&binding_address, &(func_ptr), sizeof(binding_address));                            \
        if (!cc_register_kernel_binding_legacy(cc, (name_str), binding_address, (nparams),         \
                                               (ret_type)))                                        \
            return;                                                                                \
    } while (0)
#define BIND_LEGACY_VOID(name_str, func_ptr, nparams)                                              \
    BIND_LEGACY_RESULT((name_str), (func_ptr), (nparams), TYPE_VOID)

/* Existing unreviewed registrations keep their short spelling while routing
 * through the explicitly named legacy result-only seam above. */
#define BIND_T(name_str, func_ptr, nparams, ret_type)                                              \
    BIND_LEGACY_RESULT((name_str), (func_ptr), (nparams), (ret_type))
#define BIND(name_str, func_ptr, nparams) BIND_LEGACY_VOID((name_str), (func_ptr), (nparams))

#define BIND_SIGNATURE(name_str, func_ptr, nparams, ret_type, variadic, ...)                       \
    do {                                                                                           \
        cc_function_pointer_signature_t binding_signature;                                         \
        cc_type_t binding_parameter_types[] = {__VA_ARGS__};                                       \
        uint32_t binding_address;                                                                  \
        int binding_parameter_index;                                                               \
        memset(&binding_signature, 0, sizeof(binding_signature));                                  \
        memset(binding_signature.param_struct_indices, -1,                                         \
               sizeof(binding_signature.param_struct_indices));                                    \
        binding_signature.return_type = (ret_type);                                                \
        binding_signature.return_struct_index = -1;                                                \
        binding_signature.param_count = (nparams);                                                 \
        binding_signature.has_param_types = 1;                                                     \
        binding_signature.is_variadic = (variadic);                                                \
        for (binding_parameter_index = 0; binding_parameter_index < (nparams);                     \
             binding_parameter_index++)                                                            \
            binding_signature.param_types[binding_parameter_index] =                               \
                (uint8_t)binding_parameter_types[binding_parameter_index];                         \
        memcpy(&binding_address, &(func_ptr), sizeof(binding_address));                            \
        if (!cc_register_kernel_binding(cc, (name_str), binding_address, &binding_signature))      \
            return;                                                                                \
    } while (0)
#define BIND_FIXED(name_str, func_ptr, nparams, ret_type, ...)                                     \
    BIND_SIGNATURE((name_str), (func_ptr), (nparams), (ret_type), 0, __VA_ARGS__)
#define BIND_VARIADIC(name_str, func_ptr, nparams, ret_type, ...)                                  \
    BIND_SIGNATURE((name_str), (func_ptr), (nparams), (ret_type), 1, __VA_ARGS__)
#define BIND_RETAINED(name_str, func_ptr, nparams, ret_type, signature)                            \
    do {                                                                                           \
        uint32_t binding_address;                                                                  \
        memcpy(&binding_address, &(func_ptr), sizeof(binding_address));                            \
        if (!cc_register_kernel_binding(cc, (name_str), binding_address, &(signature)))            \
            return;                                                                                \
    } while (0)

    /* Console output */
    void (*p_print)(const char *) = cc_print;
    BIND_FIXED("print", p_print, 1, TYPE_VOID, TYPE_CHAR_PTR);

    void (*p_println)(const char *) = cc_println;
    BIND_FIXED("println", p_println, 1, TYPE_VOID, TYPE_CHAR_PTR);

    void (*p_putchar)(char) = cc_putchar;
    BIND_FIXED("putchar", p_putchar, 1, TYPE_VOID, TYPE_CHAR);

    void (*p_print_int)(uint32_t) = cc_print_int;
    BIND_FIXED("print_int", p_print_int, 1, TYPE_VOID, TYPE_UINT);

    void (*p_print_hex)(uint32_t) = print_hex;
    BIND_FIXED("print_hex", p_print_hex, 1, TYPE_VOID, TYPE_UINT);

    void (*p_clear)(void) = clear_screen;
    BIND_FIXED("clear_screen", p_clear, 0, TYPE_VOID, TYPE_VOID);

    void (*p_serial_printf)(const char *, ...) = serial_printf;
    BIND_VARIADIC("serial_printf", p_serial_printf, 1, TYPE_VOID, TYPE_CHAR_PTR);

    void (*p_cc_print_builtin)(const char *, ...) = cc_print_builtin;
    BIND_VARIADIC("__cc_Print", p_cc_print_builtin, 1, TYPE_VOID, TYPE_CHAR_PTR);

    void (*p_cc_printline_builtin)(const char *, ...) = cc_printline_builtin;
    BIND_VARIADIC("__cc_PrintLine", p_cc_printline_builtin, 1, TYPE_VOID, TYPE_CHAR_PTR);

    /* Memory management */
    void *(*p_malloc)(size_t) = cc_kmalloc;
    BIND_FIXED("kmalloc", p_malloc, 1, TYPE_PTR, TYPE_UINT);

    void (*p_free)(void *) = kfree;
    BIND_FIXED("kfree", p_free, 1, TYPE_VOID, TYPE_PTR);

    /* String operations */
    size_t (*p_strlen)(const char *) = strlen;
    BIND_FIXED("strlen", p_strlen, 1, TYPE_UINT, TYPE_CHAR_PTR);

    int (*p_strcmp)(const char *, const char *) = strcmp;
    BIND_FIXED("strcmp", p_strcmp, 2, TYPE_INT, TYPE_CHAR_PTR, TYPE_CHAR_PTR);

    int (*p_strncmp)(const char *, const char *, size_t) = strncmp;
    BIND_FIXED("strncmp", p_strncmp, 3, TYPE_INT, TYPE_CHAR_PTR, TYPE_CHAR_PTR, TYPE_UINT);

    void *(*p_memset)(void *, int, size_t) = memset;
    BIND_FIXED("memset", p_memset, 3, TYPE_PTR, TYPE_PTR, TYPE_INT, TYPE_UINT);

    void *(*p_memcpy)(void *, const void *, size_t) = memcpy;
    BIND_FIXED("memcpy", p_memcpy, 3, TYPE_PTR, TYPE_PTR, TYPE_PTR, TYPE_UINT);

    /* Port I/O */
    void (*p_outb)(uint32_t, uint32_t) = cc_outb;
    BIND_FIXED("outb", p_outb, 2, TYPE_VOID, TYPE_UINT, TYPE_UINT);

    uint32_t (*p_inb)(uint32_t) = cc_inb;
    BIND_FIXED("inb", p_inb, 1, TYPE_UINT, TYPE_UINT);

    /* PC speaker */
    void (*p_pc_speaker_on)(uint32_t) = pc_speaker_on;
    BIND("pc_speaker_on", p_pc_speaker_on, 1);

    void (*p_pc_speaker_off)(void) = pc_speaker_off;
    BIND("pc_speaker_off", p_pc_speaker_off, 0);

    /* VFS file operations */
    int (*p_vfs_open)(const char *, uint32_t) = vfs_open;
    BIND_FIXED("vfs_open", p_vfs_open, 2, TYPE_INT, TYPE_CHAR_PTR, TYPE_UINT);

    int (*p_vfs_close)(int) = vfs_close;
    BIND_FIXED("vfs_close", p_vfs_close, 1, TYPE_INT, TYPE_INT);

    int (*p_vfs_read)(int, void *, uint32_t) = vfs_read;
    BIND_FIXED("vfs_read", p_vfs_read, 3, TYPE_INT, TYPE_INT, TYPE_PTR, TYPE_UINT);

    int (*p_vfs_write)(int, const void *, uint32_t) = vfs_write;
    BIND_FIXED("vfs_write", p_vfs_write, 3, TYPE_INT, TYPE_INT, TYPE_PTR, TYPE_UINT);

    int (*p_vfs_seek)(int, int32_t, int) = vfs_seek;
    BIND_FIXED("vfs_seek", p_vfs_seek, 3, TYPE_INT, TYPE_INT, TYPE_INT, TYPE_INT);

    int (*p_vfs_stat)(const char *, vfs_stat_t *) = vfs_stat;
    BIND_T("vfs_stat", p_vfs_stat, 2, TYPE_INT);

    int (*p_vfs_readdir)(int, vfs_dirent_t *) = vfs_readdir;
    BIND_T("vfs_readdir", p_vfs_readdir, 2, TYPE_INT);

    int (*p_vfs_mkdir)(const char *) = vfs_mkdir;
    BIND_FIXED("vfs_mkdir", p_vfs_mkdir, 1, TYPE_INT, TYPE_CHAR_PTR);

    int (*p_vfs_unlink)(const char *) = vfs_unlink;
    BIND_FIXED("vfs_unlink", p_vfs_unlink, 1, TYPE_INT, TYPE_CHAR_PTR);

    int (*p_vfs_rename)(const char *, const char *) = vfs_rename;
    BIND_FIXED("vfs_rename", p_vfs_rename, 2, TYPE_INT, TYPE_CHAR_PTR, TYPE_CHAR_PTR);

    /* Swap API bindings (opt-in disk-backed swap via handles) */
    int (*p_swap_init)(const char *, uint32_t) = swap_init;
    BIND_FIXED("swap_init", p_swap_init, 2, TYPE_INT, TYPE_CHAR_PTR, TYPE_UINT);

    swap_handle_t (*p_swap_kmalloc)(uint32_t) = swap_kmalloc;
    BIND_FIXED("swap_kmalloc", p_swap_kmalloc, 1, TYPE_UINT, TYPE_UINT);

    void *(*p_swap_pin)(swap_handle_t) = swap_pin;
    BIND_FIXED("swap_pin", p_swap_pin, 1, TYPE_PTR, TYPE_UINT);

    void (*p_swap_unpin)(swap_handle_t) = swap_unpin;
    BIND_FIXED("swap_unpin", p_swap_unpin, 1, TYPE_VOID, TYPE_UINT);

    void (*p_swap_free)(swap_handle_t) = swap_free;
    BIND_FIXED("swap_free", p_swap_free, 1, TYPE_VOID, TYPE_UINT);

    /* USB API bindings (read-only introspection for feature19_usb.cc) */
    int (*p_usb_device_count)(void) = usb_device_count;
    BIND_T("usb_device_count", p_usb_device_count, 0, TYPE_INT);

    uint8_t (*p_usb_device_class)(int) = usb_device_class;
    BIND_T("usb_device_class", p_usb_device_class, 1, TYPE_INT);

    /* SMP API bindings (P5) */
    int (*p_smp_cpu_count)(void) = smp_cpu_count;
    BIND_T("smp_cpu_count", p_smp_cpu_count, 0, TYPE_INT);

    int (*p_smp_current_cpu)(void) = smp_current_cpu;
    BIND_T("smp_current_cpu", p_smp_current_cpu, 0, TYPE_INT);

    void (*p_smp_atomic_inc)(uint32_t *) = smp_atomic_inc;
    BIND("smp_atomic_inc", p_smp_atomic_inc, 1);

    /* Networking (P6) */
    int (*p_socket)(int) = socket_create;
    BIND_FIXED("socket", p_socket, 1, TYPE_INT, TYPE_INT);
    int (*p_bind)(int, uint32_t, uint16_t) = socket_bind;
    BIND_FIXED("bind", p_bind, 3, TYPE_INT, TYPE_INT, TYPE_UINT, TYPE_USHORT);
    int (*p_listen)(int, int) = socket_listen;
    BIND_FIXED("listen", p_listen, 2, TYPE_INT, TYPE_INT, TYPE_INT);
    int (*p_accept)(int, uint32_t *, uint16_t *) = socket_accept;
    BIND_FIXED("accept", p_accept, 3, TYPE_INT, TYPE_INT, TYPE_UINT_PTR, TYPE_USHORT_PTR);
    int (*p_connect)(int, uint32_t, uint16_t) = socket_connect;
    BIND_FIXED("connect", p_connect, 3, TYPE_INT, TYPE_INT, TYPE_UINT, TYPE_USHORT);
    int (*p_send)(int, const void *, uint32_t) = socket_send;
    BIND_FIXED("send", p_send, 3, TYPE_INT, TYPE_INT, TYPE_PTR, TYPE_UINT);
    int (*p_recv)(int, void *, uint32_t) = socket_recv;
    BIND_FIXED("recv", p_recv, 3, TYPE_INT, TYPE_INT, TYPE_PTR, TYPE_UINT);
    int (*p_close)(int) = socket_close;
    BIND_FIXED("close", p_close, 1, TYPE_INT, TYPE_INT);
    int (*p_setsockopt)(int, int, int, const void *, uint32_t) = socket_setsockopt;
    BIND_FIXED("setsockopt", p_setsockopt, 5, TYPE_INT, TYPE_INT, TYPE_INT, TYPE_INT, TYPE_PTR,
               TYPE_UINT);
    int (*p_sock_avail)(int) = socket_avail;
    BIND_FIXED("sock_avail", p_sock_avail, 1, TYPE_INT, TYPE_INT);
    int (*p_sock_state)(int) = socket_state;
    BIND_FIXED("sock_state", p_sock_state, 1, TYPE_INT, TYPE_INT);
    int (*p_sendto)(int, const void *, uint32_t, uint32_t, uint16_t) = socket_sendto;
    BIND_FIXED("sendto", p_sendto, 5, TYPE_INT, TYPE_INT, TYPE_PTR, TYPE_UINT, TYPE_UINT,
               TYPE_USHORT);
    int (*p_recvfrom)(int, void *, uint32_t, uint32_t *, uint16_t *) = socket_recvfrom;
    BIND_FIXED("recvfrom", p_recvfrom, 5, TYPE_INT, TYPE_INT, TYPE_PTR, TYPE_UINT, TYPE_UINT_PTR,
               TYPE_USHORT_PTR);
    int (*p_dns_resolve)(const char *, uint32_t *) = dns_resolve;
    BIND_FIXED("dns_resolve", p_dns_resolve, 2, TYPE_INT, TYPE_CHAR_PTR, TYPE_UINT_PTR);
    uint16_t (*p_htons)(uint16_t) = htons;
    BIND_FIXED("htons", p_htons, 1, TYPE_USHORT, TYPE_USHORT);
    uint32_t (*p_htonl)(uint32_t) = htonl;
    BIND_FIXED("htonl", p_htonl, 1, TYPE_UINT, TYPE_UINT);

    /* SSH crypto primitives */
    void (*p_sha256)(const uint8_t *, uint32_t, uint8_t *) = sha256;
    BIND("sha256", p_sha256, 3);
    void (*p_sha256_init)(sha256_ctx_t *) = sha256_init;
    BIND("sha256_init", p_sha256_init, 1);
    void (*p_sha256_update)(sha256_ctx_t *, const uint8_t *, uint32_t) = sha256_update;
    BIND("sha256_update", p_sha256_update, 3);
    void (*p_sha256_final)(sha256_ctx_t *, uint8_t *) = sha256_final;
    BIND("sha256_final", p_sha256_final, 2);
    void (*p_sha512)(const uint8_t *, uint32_t, uint8_t *) = sha512;
    BIND("sha512", p_sha512, 3);
    void (*p_hmac_sha256)(const uint8_t *, uint32_t, const uint8_t *, uint32_t, uint8_t *) =
        hmac_sha256;
    BIND("hmac_sha256", p_hmac_sha256, 5);

    void (*p_x25519)(uint8_t *, const uint8_t *, const uint8_t *) = x25519;
    BIND("x25519", p_x25519, 3);
    int (*p_ed25519_verify)(const uint8_t *, const uint8_t *, uint32_t, const uint8_t *) =
        ed25519_verify;
    BIND_T("ed25519_verify", p_ed25519_verify, 4, TYPE_INT);

    void (*p_chacha20)(const uint8_t *, uint32_t, const uint8_t *, const uint8_t *, uint8_t *,
                       uint32_t) = chacha20_xor;
    BIND("chacha20_xor", p_chacha20, 6);
    void (*p_poly1305_auth)(uint8_t *, const uint8_t *, uint32_t, const uint8_t *) = poly1305_auth;
    BIND("poly1305_auth", p_poly1305_auth, 4);

    void (*p_rand)(uint8_t *, uint32_t) = crypto_random_bytes;
    BIND("crypto_random_bytes", p_rand, 2);

    int (*p_rsa_v256)(const uint8_t *, uint32_t, const uint8_t *, uint32_t, const uint8_t *,
                      uint32_t, const uint8_t *) = rsa_pkcs1v15_verify_sha256;
    BIND_T("rsa_pkcs1v15_verify_sha256", p_rsa_v256, 7, TYPE_INT);
    int (*p_rsa_v512)(const uint8_t *, uint32_t, const uint8_t *, uint32_t, const uint8_t *,
                      uint32_t, const uint8_t *) = rsa_pkcs1v15_verify_sha512;
    BIND_T("rsa_pkcs1v15_verify_sha512", p_rsa_v512, 7, TYPE_INT);

    int (*p_ecdsa_blob)(const uint8_t *, const uint8_t *, uint32_t, const uint8_t *, uint32_t,
                        const uint8_t *, uint32_t) = ssh_ecdsa_p256_verify_blob;
    BIND_T("ssh_ecdsa_p256_verify_blob", p_ecdsa_blob, 7, TYPE_INT);

    /* SSH terminal I/O helpers */
    int (*p_read_line)(char *, uint32_t) = ssh_read_line;
    BIND_T("read_line", p_read_line, 2, TYPE_INT);
    int (*p_read_password)(char *, uint32_t) = ssh_read_password;
    BIND_T("read_password", p_read_password, 2, TYPE_INT);
    int (*p_poll_key_vt)(char *) = ssh_poll_key_vt;
    BIND_T("poll_key_vt", p_poll_key_vt, 1, TYPE_INT);
    void (*p_print_n)(const char *, uint32_t) = ssh_print_n;
    BIND("print_n", p_print_n, 2);
    void (*p_screen_size)(int *, int *) = ssh_get_screen_size;
    BIND("get_screen_size", p_screen_size, 2);

    /* Process management */
    void (*p_yield)(void) = cc_yield;
    BIND("yield", p_yield, 0);

    void (*p_exit)(void) = cc_exit;
    BIND("exit", p_exit, 0);

    /* Program execution */
    int (*p_exec)(const char *, const char *) = exec;
    BIND_T("exec", p_exec, 2, TYPE_INT);

    /* Memory diagnostics */
    void (*p_memstats)(void) = print_memory_stats;
    BIND("memstats", p_memstats, 0);

    /* Shell integration */
    const char *(*p_get_cwd)(void) = shell_get_cwd;
    BIND_T("get_cwd", p_get_cwd, 0, TYPE_CHAR_PTR);

    void (*p_set_cwd)(const char *) = shell_set_cwd;
    BIND("set_cwd", p_set_cwd, 1);

    void (*p_resolve_path)(const char *, char *) = shell_resolve_path;
    BIND("resolve_path", p_resolve_path, 2);

    int (*p_get_history_count)(void) = shell_get_history_count;
    BIND_T("get_history_count", p_get_history_count, 0, TYPE_INT);

    const char *(*p_get_history_entry)(int) = shell_get_history_entry;
    BIND_T("get_history_entry", p_get_history_entry, 1, TYPE_CHAR_PTR);

    /* Process management - extended */
    void (*p_process_list)(void) = process_list;
    BIND("process_list", p_process_list, 0);

    void (*p_process_kill)(uint32_t) = process_kill;
    BIND("process_kill", p_process_kill, 1);

    uint32_t (*p_process_kill_after_ms)(uint32_t, uint32_t) = process_kill_after_ms;
    BIND_T("process_kill_after_ms", p_process_kill_after_ms, 2, TYPE_UINT);

    uint32_t (*p_spawn_test)(uint32_t) = cc_spawn_test;
    BIND_T("spawn_test", p_spawn_test, 1, TYPE_UINT);

    /* Mount info */
    int (*p_mount_count)(void) = vfs_mount_count;
    BIND_T("mount_count", p_mount_count, 0, TYPE_INT);

    const char *(*p_mount_name)(int) = cc_mount_name;
    BIND_T("mount_name", p_mount_name, 1, TYPE_CHAR_PTR);

    const char *(*p_mount_path)(int) = cc_mount_path;
    BIND_T("mount_path", p_mount_path, 1, TYPE_CHAR_PTR);

    uint32_t (*p_storage_total_bytes)(void) = fat16_total_bytes;
    BIND_T("storage_total_bytes", p_storage_total_bytes, 0, TYPE_UINT);

    uint32_t (*p_storage_free_bytes)(void) = fat16_free_bytes;
    BIND_T("storage_free_bytes", p_storage_free_bytes, 0, TYPE_UINT);

    /* TempleOS-style argument passing: CupidC programs call get_args()
     * to receive command-line arguments set by the shell.*/
    const char *(*p_get_args)(void) = shell_get_program_args;
    BIND_T("get_args", p_get_args, 0, TYPE_CHAR_PTR);

    /* Timer */
    uint32_t (*p_uptime)(void) = timer_get_uptime_ms;
    BIND_T("uptime_ms", p_uptime, 0, TYPE_UINT);

    void (*p_sleep_ms)(uint32_t) = timer_sleep_ms;
    BIND("sleep_ms", p_sleep_ms, 1);

    /* RTC - individual field accessors */
    int (*p_rtc_hour)(void) = cc_rtc_hour;
    BIND_T("rtc_hour", p_rtc_hour, 0, TYPE_INT);

    int (*p_rtc_minute)(void) = cc_rtc_minute;
    BIND_T("rtc_minute", p_rtc_minute, 0, TYPE_INT);

    int (*p_rtc_second)(void) = cc_rtc_second;
    BIND_T("rtc_second", p_rtc_second, 0, TYPE_INT);

    int (*p_rtc_day)(void) = cc_rtc_day;
    BIND_T("rtc_day", p_rtc_day, 0, TYPE_INT);

    int (*p_rtc_month)(void) = cc_rtc_month;
    BIND_T("rtc_month", p_rtc_month, 0, TYPE_INT);

    int (*p_rtc_year)(void) = cc_rtc_year;
    BIND_T("rtc_year", p_rtc_year, 0, TYPE_INT);

    int (*p_rtc_weekday)(void) = cc_rtc_weekday;
    BIND_T("rtc_weekday", p_rtc_weekday, 0, TYPE_INT);

    uint32_t (*p_rtc_epoch)(void) = rtc_get_epoch_seconds;
    BIND_T("rtc_epoch", p_rtc_epoch, 0, TYPE_UINT);

    /* RTC - formatted string accessors */
    const char *(*p_date_full)(void) = cc_date_full_string;
    BIND_T("date_full_string", p_date_full, 0, TYPE_CHAR_PTR);

    const char *(*p_date_short)(void) = cc_date_short_string;
    BIND_T("date_short_string", p_date_short, 0, TYPE_CHAR_PTR);

    const char *(*p_time_str)(void) = cc_time_string;
    BIND_T("time_string", p_time_str, 0, TYPE_CHAR_PTR);

    const char *(*p_time_short)(void) = cc_time_short_string;
    BIND_T("time_short_string", p_time_short, 0, TYPE_CHAR_PTR);

    /* Block cache */
    int (*p_blockcache_sync)(void) = blockcache_sync;
    BIND_T("blockcache_sync", p_blockcache_sync, 0, TYPE_INT);

    void (*p_blockcache_stats)(void) = blockcache_stats;
    BIND("blockcache_stats", p_blockcache_stats, 0);

    /* Memory diagnostics - extended */
    void (*p_detect_leaks)(uint32_t) = detect_memory_leaks;
    BIND("detect_memory_leaks", p_detect_leaks, 1);

    void (*p_heap_check)(void) = heap_check_integrity;
    BIND("heap_check_integrity", p_heap_check, 0);

    uint32_t (*p_pmm_free)(void) = pmm_free_pages;
    BIND_T("pmm_free_pages", p_pmm_free, 0, TYPE_UINT);

    uint32_t (*p_pmm_total)(void) = pmm_total_pages;
    BIND_T("pmm_total_pages", p_pmm_total, 0, TYPE_UINT);

    /* Timer - extended */
    uint32_t (*p_timer_freq)(void) = timer_get_frequency;
    BIND_T("timer_get_frequency", p_timer_freq, 0, TYPE_UINT);

    /* CPU info */
    uint32_t (*p_cpu_mhz)(void) = cc_get_cpu_mhz;
    BIND_T("get_cpu_mhz", p_cpu_mhz, 0, TYPE_UINT);

    /* Process info - extended */
    uint32_t (*p_proc_count)(void) = process_get_count;
    BIND_T("process_get_count", p_proc_count, 0, TYPE_UINT);

    /* Serial log control */
    void (*p_set_log)(int) = (void (*)(int))set_log_level;
    BIND("set_log_level", p_set_log, 1);

    const char *(*p_get_log_name)(void) = get_log_level_name;
    BIND_T("get_log_level_name", p_get_log_name, 0, TYPE_CHAR_PTR);

    void (*p_print_log_buf)(void) = print_log_buffer;
    BIND("print_log_buffer", p_print_log_buf, 0);

    /* Debug wrappers (CupidC can't do inline asm) */
    void (*p_dump_stack)(void) = cc_dump_stack_trace;
    BIND("dump_stack_trace", p_dump_stack, 0);

    void (*p_dump_regs)(void) = cc_dump_registers;
    BIND("dump_registers", p_dump_regs, 0);

    /* Memory peek */
    int (*p_peek)(uint32_t) = cc_peek_byte;
    BIND_T("peek_byte", p_peek, 1, TYPE_INT);

    /* Hex byte printing */
    void (*p_hex_byte)(uint32_t) = cc_print_hex_byte;
    BIND("print_hex_byte", p_hex_byte, 1);

    /* Crash testing */
    void (*p_panic_msg)(const char *) = cc_kernel_panic_msg;
    BIND("kernel_panic", p_panic_msg, 1);

    void (*p_crash_null)(void) = cc_crashtest_nullptr;
    BIND("crashtest_nullptr", p_crash_null, 0);

    void (*p_crash_div)(void) = cc_crashtest_divzero;
    BIND("crashtest_divzero", p_crash_div, 0);

    void (*p_crash_overflow)(void) = cc_crashtest_overflow;
    BIND("crashtest_overflow", p_crash_overflow, 0);

    void (*p_crash_stack)(void) = cc_crashtest_stackoverflow;
    BIND("crashtest_stackoverflow", p_crash_stack, 0);

    /* Ed line editor */
    void (*p_ed_run)(const char *) = ed_run;
    BIND("ed_run", p_ed_run, 1);

    /* Notepad integration */
    void (*p_notepad_open_file)(const char *) = cc_notepad_open_file;
    BIND("notepad_open_file", p_notepad_open_file, 1);

    void (*p_ctxt_image_worker_start)(void) = ctxt_image_worker_start;
    BIND("ctxt_image_worker_start", p_ctxt_image_worker_start, 0);

    void (*p_shell_execute_line)(const char *) = shell_execute_line;
    BIND("shell_execute_line", p_shell_execute_line, 1);

    void (*p_shell_set_output_mode)(int) = (void (*)(int))shell_set_output_mode;
    BIND("shell_set_output_mode", p_shell_set_output_mode, 1);

    void (*p_shell_gui_reset_input)(void) = shell_gui_reset_input;
    BIND("shell_gui_reset_input", p_shell_gui_reset_input, 0);

    void (*p_shell_gui_execute_line)(const char *) = shell_gui_execute_line;
    BIND("shell_gui_execute_line", p_shell_gui_execute_line, 1);

    void (*p_shell_jit_program_suspend)(void) = shell_jit_program_suspend;
    BIND("shell_jit_program_suspend", p_shell_jit_program_suspend, 0);

    void (*p_shell_jit_program_resume)(void) = shell_jit_program_resume;
    BIND("shell_jit_program_resume", p_shell_jit_program_resume, 0);

    int (*p_repl_eval)(const char *) = repl_eval;
    BIND_T("repl_eval", p_repl_eval, 1, TYPE_INT);

    int (*p_repl_consume_prompt_result)(int32_t *, int *, uint32_t *) = repl_consume_prompt_result;
    BIND_T("repl_consume_prompt_result", p_repl_consume_prompt_result, 3, TYPE_INT);

    /* GUI mode query */
    uint32_t (*p_is_gui)(void) = cc_is_gui_mode;
    BIND_T("is_gui_mode", p_is_gui, 0, TYPE_UINT);

    /* VFS mount count */
    int (*p_vfs_mount_count)(void) = vfs_mount_count;
    BIND_T("vfs_mount_count", p_vfs_mount_count, 0, TYPE_INT);

    /* Keyboard input */
    char (*p_getchar)(void) = getchar;
    BIND_T("getchar", p_getchar, 0, TYPE_INT);

    /* Non-blocking keyboard poll */
    char (*p_poll_key)(void) = shell_jit_program_pollchar;
    BIND_T("poll_key", p_poll_key, 0, TYPE_INT);

    /* Keyboard modifier state */
    int (*p_key_shift_held)(void) = cc_key_shift_held;
    BIND_T("key_shift_held", p_key_shift_held, 0, TYPE_INT);

    /* Mouse input */
    int (*p_mouse_x)(void) = cc_mouse_x;
    BIND_T("mouse_x", p_mouse_x, 0, TYPE_INT);

    int (*p_mouse_y)(void) = cc_mouse_y;
    BIND_T("mouse_y", p_mouse_y, 0, TYPE_INT);

    int (*p_mouse_buttons)(void) = cc_mouse_buttons;
    BIND_T("mouse_buttons", p_mouse_buttons, 0, TYPE_INT);

    int (*p_mouse_scroll)(void) = cc_mouse_scroll;
    BIND_T("mouse_scroll", p_mouse_scroll, 0, TYPE_INT);

    int (*p_keyboard_ctrl_held)(void) = cc_keyboard_ctrl_held;
    BIND_T("keyboard_ctrl_held", p_keyboard_ctrl_held, 0, TYPE_INT);

    int (*p_gui_win_create)(const char *, int, int, int, int) = cc_gui_win_create;
    BIND_T("gui_win_create", p_gui_win_create, 5, TYPE_INT);

    void (*p_gui_win_close)(int) = cc_gui_win_close;
    BIND("gui_win_close", p_gui_win_close, 1);

    int (*p_gui_win_is_open)(int) = cc_gui_win_is_open;
    BIND_T("gui_win_is_open", p_gui_win_is_open, 1, TYPE_INT);

    int (*p_gui_win_content_x)(int) = cc_gui_win_content_x;
    BIND_T("gui_win_content_x", p_gui_win_content_x, 1, TYPE_INT);

    int (*p_gui_win_content_y)(int) = cc_gui_win_content_y;
    BIND_T("gui_win_content_y", p_gui_win_content_y, 1, TYPE_INT);

    int (*p_gui_win_content_w)(int) = cc_gui_win_content_w;
    BIND_T("gui_win_content_w", p_gui_win_content_w, 1, TYPE_INT);

    int (*p_gui_win_content_h)(int) = cc_gui_win_content_h;
    BIND_T("gui_win_content_h", p_gui_win_content_h, 1, TYPE_INT);

    int (*p_gui_win_poll_key)(int) = cc_gui_win_poll_key;
    BIND_T("gui_win_poll_key", p_gui_win_poll_key, 1, TYPE_INT);

    int (*p_gui_win_begin_paint)(int) = cc_gui_win_begin_paint;
    BIND_T("gui_win_begin_paint", p_gui_win_begin_paint, 1, TYPE_INT);

    int (*p_gui_win_end_paint)(int) = cc_gui_win_end_paint;
    BIND_T("gui_win_end_paint", p_gui_win_end_paint, 1, TYPE_INT);

    int (*p_gui_win_invalidate)(int) = cc_gui_win_invalidate;
    BIND_T("gui_win_invalidate", p_gui_win_invalidate, 1, TYPE_INT);

    int (*p_gui_win_invalidate_rect)(int, int, int, int, int) = cc_gui_win_invalidate_rect;
    BIND_T("gui_win_invalidate_rect", p_gui_win_invalidate_rect, 5, TYPE_INT);

    int (*p_gui_win_present)(int) = cc_gui_win_present;
    BIND_T("gui_win_present", p_gui_win_present, 1, TYPE_INT);

    void (*p_gui_win_flip)(int) = cc_gui_win_flip;
    BIND("gui_win_flip", p_gui_win_flip, 1);

    int (*p_gui_win_can_draw)(int) = cc_gui_win_can_draw;
    BIND_T("gui_win_can_draw", p_gui_win_can_draw, 1, TYPE_INT);

    int (*p_gui_win_focus)(int) = cc_gui_win_focus;
    BIND_T("gui_win_focus", p_gui_win_focus, 1, TYPE_INT);

    int (*p_gui_win_draw_frame)(int) = cc_gui_win_draw_frame;
    BIND_T("gui_win_draw_frame", p_gui_win_draw_frame, 1, TYPE_INT);

    int (*p_shell_buf_rows)(void) = cc_shell_buf_rows;
    BIND_T("shell_buf_rows", p_shell_buf_rows, 0, TYPE_INT);

    int (*p_shell_buf_cols)(void) = cc_shell_buf_cols;
    BIND_T("shell_buf_cols", p_shell_buf_cols, 0, TYPE_INT);

    int (*p_shell_buf_char)(int, int) = cc_shell_buf_char;
    BIND_T("shell_buf_char", p_shell_buf_char, 2, TYPE_INT);

    int (*p_shell_buf_color)(int, int) = cc_shell_buf_color;
    BIND_T("shell_buf_color", p_shell_buf_color, 2, TYPE_INT);

    int (*p_shell_cursor_x)(void) = cc_shell_cursor_x;
    BIND_T("shell_cursor_x", p_shell_cursor_x, 0, TYPE_INT);

    int (*p_shell_cursor_y)(void) = cc_shell_cursor_y;
    BIND_T("shell_cursor_y", p_shell_cursor_y, 0, TYPE_INT);

    void (*p_shell_send_key)(int, int) = cc_shell_send_key;
    BIND("shell_send_key", p_shell_send_key, 2);

    void (*p_gfx2d_char)(int, int, int, int) = cc_gfx2d_char;
    BIND("gfx2d_char", p_gfx2d_char, 4);

    void (*p_gfx2d_char_scaled)(int, int, int, int, int) = cc_gfx2d_char_scaled;
    BIND("gfx2d_char_scaled", p_gfx2d_char_scaled, 5);

    void (*p_gfx2d_text_simple)(int, int, const char *, int) = cc_gfx2d_text_simple;
    BIND("gfx2d_text_simple", p_gfx2d_text_simple, 4);

    uint32_t (*p_ansi_color)(int) = cc_ansi_color;
    BIND_T("ansi_color", p_ansi_color, 1, TYPE_UINT);

    /* String operations - extended */

    char *(*p_strcpy)(char *, const char *) = strcpy;
    BIND_T("strcpy", p_strcpy, 2, TYPE_CHAR_PTR);

    char *(*p_strncpy)(char *, const char *, size_t) = strncpy;
    BIND_T("strncpy", p_strncpy, 3, TYPE_CHAR_PTR);

    char *(*p_strcat)(char *, const char *) = strcat;
    BIND_T("strcat", p_strcat, 2, TYPE_CHAR_PTR);

    char *(*p_strchr)(const char *, int) = strchr;
    BIND_T("strchr", p_strchr, 2, TYPE_CHAR_PTR);

    char *(*p_strstr)(const char *, const char *) = strstr;
    BIND_T("strstr", p_strstr, 2, TYPE_CHAR_PTR);

    int (*p_memcmp)(const void *, const void *, size_t) = memcmp;
    BIND_T("memcmp", p_memcmp, 3, TYPE_INT);

    /* gfx2d - 2D graphics library */
    void (*p_gfx2d_init)(void) = gfx2d_init;
    BIND("gfx2d_init", p_gfx2d_init, 0);

    void (*p_gfx2d_clear)(uint32_t) = gfx2d_clear;
    BIND("gfx2d_clear", p_gfx2d_clear, 1);

    void (*p_gfx2d_flip)(void) = gfx2d_flip;
    BIND("gfx2d_flip", p_gfx2d_flip, 0);

    int (*p_gfx2d_width)(void) = gfx2d_width;
    BIND_T("gfx2d_width", p_gfx2d_width, 0, TYPE_INT);

    int (*p_gfx2d_height)(void) = gfx2d_height;
    BIND_T("gfx2d_height", p_gfx2d_height, 0, TYPE_INT);

    void (*p_gfx2d_pixel)(int, int, uint32_t) = gfx2d_pixel;
    BIND("gfx2d_pixel", p_gfx2d_pixel, 3);

    uint32_t (*p_gfx2d_getpixel)(int, int) = gfx2d_getpixel;
    BIND_T("gfx2d_getpixel", p_gfx2d_getpixel, 2, TYPE_UINT);

    void (*p_gfx2d_pixel_alpha)(int, int, uint32_t) = gfx2d_pixel_alpha;
    BIND("gfx2d_pixel_alpha", p_gfx2d_pixel_alpha, 3);

    void (*p_gfx2d_line)(int, int, int, int, uint32_t) = gfx2d_line;
    BIND("gfx2d_line", p_gfx2d_line, 5);

    void (*p_gfx2d_hline)(int, int, int, uint32_t) = gfx2d_hline;
    BIND("gfx2d_hline", p_gfx2d_hline, 4);

    void (*p_gfx2d_vline)(int, int, int, uint32_t) = gfx2d_vline;
    BIND("gfx2d_vline", p_gfx2d_vline, 4);

    void (*p_gfx2d_rect)(int, int, int, int, uint32_t) = gfx2d_rect;
    BIND("gfx2d_rect", p_gfx2d_rect, 5);

    void (*p_gfx2d_rect_fill)(int, int, int, int, uint32_t) = gfx2d_rect_fill;
    BIND("gfx2d_rect_fill", p_gfx2d_rect_fill, 5);

    void (*p_gfx2d_rect_round)(int, int, int, int, int, uint32_t) = gfx2d_rect_round;
    BIND("gfx2d_rect_round", p_gfx2d_rect_round, 6);

    void (*p_gfx2d_rect_round_fill)(int, int, int, int, int, uint32_t) = gfx2d_rect_round_fill;
    BIND("gfx2d_rect_round_fill", p_gfx2d_rect_round_fill, 6);

    void (*p_gfx2d_circle)(int, int, int, uint32_t) = gfx2d_circle;
    BIND("gfx2d_circle", p_gfx2d_circle, 4);

    void (*p_gfx2d_circle_fill)(int, int, int, uint32_t) = gfx2d_circle_fill;
    BIND("gfx2d_circle_fill", p_gfx2d_circle_fill, 4);

    void (*p_gfx2d_ellipse)(int, int, int, int, uint32_t) = gfx2d_ellipse;
    BIND("gfx2d_ellipse", p_gfx2d_ellipse, 5);

    void (*p_gfx2d_ellipse_fill)(int, int, int, int, uint32_t) = gfx2d_ellipse_fill;
    BIND("gfx2d_ellipse_fill", p_gfx2d_ellipse_fill, 5);

    void (*p_gfx2d_rect_fill_alpha)(int, int, int, int, uint32_t) = gfx2d_rect_fill_alpha;
    BIND("gfx2d_rect_fill_alpha", p_gfx2d_rect_fill_alpha, 5);

    void (*p_gfx2d_gradient_h)(int, int, int, int, uint32_t, uint32_t) = gfx2d_gradient_h;
    BIND("gfx2d_gradient_h", p_gfx2d_gradient_h, 6);

    void (*p_gfx2d_gradient_v)(int, int, int, int, uint32_t, uint32_t) = gfx2d_gradient_v;
    BIND("gfx2d_gradient_v", p_gfx2d_gradient_v, 6);

    void (*p_gfx2d_gradient_h_round)(int, int, int, int, int, uint32_t, uint32_t) =
        gfx2d_gradient_h_round;
    BIND("gfx2d_gradient_h_round", p_gfx2d_gradient_h_round, 7);

    void (*p_gfx2d_gradient_v_round)(int, int, int, int, int, uint32_t, uint32_t) =
        gfx2d_gradient_v_round;
    BIND("gfx2d_gradient_v_round", p_gfx2d_gradient_v_round, 7);

    void (*p_gfx2d_gradient_radial)(int, int, int, int, uint32_t, uint32_t) = gfx2d_gradient_radial;
    BIND("gfx2d_gradient_radial", p_gfx2d_gradient_radial, 6);

    uint32_t (*p_gfx2d_color_hsv)(int, int, int) = gfx2d_color_hsv;
    BIND_T("gfx2d_color_hsv", p_gfx2d_color_hsv, 3, TYPE_UINT);

    void (*p_gfx2d_color_picker_draw_sv)(int, int, int, int, int, int, int) =
        gfx2d_color_picker_draw_sv;
    BIND("gfx2d_color_picker_draw_sv", p_gfx2d_color_picker_draw_sv, 7);

    void (*p_gfx2d_color_picker_draw_hue)(int, int, int, int, int) = gfx2d_color_picker_draw_hue;
    BIND("gfx2d_color_picker_draw_hue", p_gfx2d_color_picker_draw_hue, 5);

    int (*p_gfx2d_color_picker_pick_hue)(int, int, int, int, int, int) =
        gfx2d_color_picker_pick_hue;
    BIND_T("gfx2d_color_picker_pick_hue", p_gfx2d_color_picker_pick_hue, 6, TYPE_INT);

    int (*p_gfx2d_color_picker_pick_sat)(int, int, int, int, int, int) =
        gfx2d_color_picker_pick_sat;
    BIND_T("gfx2d_color_picker_pick_sat", p_gfx2d_color_picker_pick_sat, 6, TYPE_INT);

    int (*p_gfx2d_color_picker_pick_val)(int, int, int, int, int, int) =
        gfx2d_color_picker_pick_val;
    BIND_T("gfx2d_color_picker_pick_val", p_gfx2d_color_picker_pick_val, 6, TYPE_INT);

    void (*p_gfx2d_shadow)(int, int, int, int, int, uint32_t) = gfx2d_shadow;
    BIND("gfx2d_shadow", p_gfx2d_shadow, 6);

    void (*p_gfx2d_dither_rect)(int, int, int, int, uint32_t, uint32_t, int) = gfx2d_dither_rect;
    BIND("gfx2d_dither_rect", p_gfx2d_dither_rect, 7);

    void (*p_gfx2d_scanlines)(int, int, int, int, int) = gfx2d_scanlines;
    BIND("gfx2d_scanlines", p_gfx2d_scanlines, 5);

    void (*p_gfx2d_clip_set)(int, int, int, int) = gfx2d_clip_set;
    BIND("gfx2d_clip_set", p_gfx2d_clip_set, 4);

    void (*p_gfx2d_clip_clear)(void) = gfx2d_clip_clear;
    BIND("gfx2d_clip_clear", p_gfx2d_clip_clear, 0);

    int (*p_gfx2d_image_load)(const char *) = gfx2d_image_load;
    BIND_T("gfx2d_image_load", p_gfx2d_image_load, 1, TYPE_INT);

    int (*p_gfx2d_image_load_mem)(const uint8_t *, uint32_t) = gfx2d_image_load_mem;
    BIND_T("gfx2d_image_load_mem", p_gfx2d_image_load_mem, 2, TYPE_INT);

    int (*p_kdeflate_raw)(const uint8_t *, uint32_t, uint8_t *, uint32_t) = kdeflate_raw;
    BIND_T("kdeflate_raw", p_kdeflate_raw, 4, TYPE_INT);

    int (*p_png_decode_mem)(const uint8_t *, uint32_t, uint32_t **, int *, int *) = png_decode_mem;
    BIND_T("png_decode_mem", p_png_decode_mem, 5, TYPE_INT);
    int (*p_jpeg_decode_mem)(const uint8_t *, uint32_t, uint32_t **, int *, int *) =
        jpeg_decode_mem;
    BIND_T("jpeg_decode_mem", p_jpeg_decode_mem, 5, TYPE_INT);

    void (*p_gfx2d_image_free)(int) = gfx2d_image_free;
    BIND("gfx2d_image_free", p_gfx2d_image_free, 1);

    void (*p_gfx2d_image_draw)(int, int, int) = gfx2d_image_draw;
    BIND("gfx2d_image_draw", p_gfx2d_image_draw, 3);

    void (*p_gfx2d_image_draw_scaled)(int, int, int, int, int) = gfx2d_image_draw_scaled;
    BIND("gfx2d_image_draw_scaled", p_gfx2d_image_draw_scaled, 5);

    void (*p_gfx2d_image_draw_region)(int, int, int, int, int, int, int) = gfx2d_image_draw_region;
    BIND("gfx2d_image_draw_region", p_gfx2d_image_draw_region, 7);

    int (*p_gfx2d_image_width)(int) = gfx2d_image_width;
    BIND_T("gfx2d_image_width", p_gfx2d_image_width, 1, TYPE_INT);

    int (*p_gfx2d_image_height)(int) = gfx2d_image_height;
    BIND_T("gfx2d_image_height", p_gfx2d_image_height, 1, TYPE_INT);

    uint32_t (*p_gfx2d_image_get_pixel)(int, int, int) = gfx2d_image_get_pixel;
    BIND_T("gfx2d_image_get_pixel", p_gfx2d_image_get_pixel, 3, TYPE_UINT);

    void (*p_gfx2d_image_draw_transformed)(int, int, int) = gfx2d_image_draw_transformed;
    BIND("gfx2d_image_draw_transformed", p_gfx2d_image_draw_transformed, 3);

    int (*p_gfx2d_sprite_load)(const char *) = gfx2d_sprite_load;
    BIND_T("gfx2d_sprite_load", p_gfx2d_sprite_load, 1, TYPE_INT);

    void (*p_gfx2d_sprite_free)(int) = gfx2d_sprite_free;
    BIND("gfx2d_sprite_free", p_gfx2d_sprite_free, 1);

    void (*p_gfx2d_sprite_draw)(int, int, int) = gfx2d_sprite_draw;
    BIND("gfx2d_sprite_draw", p_gfx2d_sprite_draw, 3);

    void (*p_gfx2d_sprite_draw_alpha)(int, int, int) = gfx2d_sprite_draw_alpha;
    BIND("gfx2d_sprite_draw_alpha", p_gfx2d_sprite_draw_alpha, 3);

    void (*p_gfx2d_sprite_draw_scaled)(int, int, int, int, int) = gfx2d_sprite_draw_scaled;
    BIND("gfx2d_sprite_draw_scaled", p_gfx2d_sprite_draw_scaled, 5);

    int (*p_gfx2d_sprite_width)(int) = gfx2d_sprite_width;
    BIND_T("gfx2d_sprite_width", p_gfx2d_sprite_width, 1, TYPE_INT);

    int (*p_gfx2d_sprite_height)(int) = gfx2d_sprite_height;
    BIND_T("gfx2d_sprite_height", p_gfx2d_sprite_height, 1, TYPE_INT);

    void (*p_gfx2d_text)(int, int, const char *, uint32_t, int) = gfx2d_text;
    BIND("gfx2d_text", p_gfx2d_text, 5);

    void (*p_gfx2d_text_shadow)(int, int, const char *, uint32_t, uint32_t, int) =
        gfx2d_text_shadow;
    BIND("gfx2d_text_shadow", p_gfx2d_text_shadow, 6);

    void (*p_gfx2d_text_outline)(int, int, const char *, uint32_t, uint32_t, int) =
        gfx2d_text_outline;
    BIND("gfx2d_text_outline", p_gfx2d_text_outline, 6);

    void (*p_gfx2d_text_wrap)(int, int, int, const char *, uint32_t, int) = gfx2d_text_wrap;
    BIND("gfx2d_text_wrap", p_gfx2d_text_wrap, 6);

    int (*p_gfx2d_text_width)(const char *, int) = gfx2d_text_width;
    BIND_T("gfx2d_text_width", p_gfx2d_text_width, 2, TYPE_INT);

    int (*p_gfx2d_text_height)(int) = gfx2d_text_height;
    BIND_T("gfx2d_text_height", p_gfx2d_text_height, 1, TYPE_INT);

    /* gfx2d filters and post-processing */
    void (*p_gfx2d_effects_init)(void) = gfx2d_effects_init;
    BIND("gfx2d_effects_init", p_gfx2d_effects_init, 0);

    void (*p_gfx2d_blur_box)(int, int, int, int, int) = gfx2d_blur_box;
    BIND("gfx2d_blur_box", p_gfx2d_blur_box, 5);

    void (*p_gfx2d_blur_box_surface)(int, int) = gfx2d_blur_box_surface;
    BIND("gfx2d_blur_box_surface", p_gfx2d_blur_box_surface, 2);

    void (*p_gfx2d_blur_gaussian)(int, int, int, int, int) = gfx2d_blur_gaussian;
    BIND("gfx2d_blur_gaussian", p_gfx2d_blur_gaussian, 5);

    void (*p_gfx2d_blur_motion)(int, int, int, int, int, int) = gfx2d_blur_motion;
    BIND("gfx2d_blur_motion", p_gfx2d_blur_motion, 6);

    void (*p_gfx2d_brightness)(int, int, int, int, int) = gfx2d_brightness;
    BIND("gfx2d_brightness", p_gfx2d_brightness, 5);

    void (*p_gfx2d_contrast)(int, int, int, int, int) = gfx2d_contrast;
    BIND("gfx2d_contrast", p_gfx2d_contrast, 5);

    void (*p_gfx2d_saturation)(int, int, int, int, int) = gfx2d_saturation;
    BIND("gfx2d_saturation", p_gfx2d_saturation, 5);

    void (*p_gfx2d_hue_shift)(int, int, int, int, int) = gfx2d_hue_shift;
    BIND("gfx2d_hue_shift", p_gfx2d_hue_shift, 5);

    void (*p_gfx2d_tint_ex)(int, int, int, int, uint32_t, int, int) = gfx2d_tint_ex;
    BIND("gfx2d_tint_ex", p_gfx2d_tint_ex, 7);

    void (*p_gfx2d_edges)(int, int, int, int, uint32_t) = gfx2d_edges;
    BIND("gfx2d_edges", p_gfx2d_edges, 5);

    void (*p_gfx2d_emboss)(int, int, int, int, int) = gfx2d_emboss;
    BIND("gfx2d_emboss", p_gfx2d_emboss, 5);

    void (*p_gfx2d_posterize)(int, int, int, int, int) = gfx2d_posterize;
    BIND("gfx2d_posterize", p_gfx2d_posterize, 5);

    void (*p_gfx2d_convolve_3x3)(int, int, int, int, int *, int) = gfx2d_convolve_3x3;
    BIND("gfx2d_convolve_3x3", p_gfx2d_convolve_3x3, 6);

    void (*p_gfx2d_convolve_5x5)(int, int, int, int, int *, int) = gfx2d_convolve_5x5;
    BIND("gfx2d_convolve_5x5", p_gfx2d_convolve_5x5, 6);

    void (*p_gfx2d_chromatic_aberration)(int, int, int, int, int) = gfx2d_chromatic_aberration;
    BIND("gfx2d_chromatic_aberration", p_gfx2d_chromatic_aberration, 5);

    void (*p_gfx2d_scanlines_ex)(int, int, int, int, int, int) = gfx2d_scanlines_ex;
    BIND("gfx2d_scanlines_ex", p_gfx2d_scanlines_ex, 6);

    void (*p_gfx2d_noise)(int, int, int, int, int, uint32_t) = gfx2d_noise;
    BIND("gfx2d_noise", p_gfx2d_noise, 6);

    /* gfx2d assets and bitmap fonts */
    void (*p_gfx2d_assets_init)(void) = gfx2d_assets_init;
    BIND("gfx2d_assets_init", p_gfx2d_assets_init, 0);

    int (*p_gfx2d_font_load)(const char *) = gfx2d_font_load;
    BIND_T("gfx2d_font_load", p_gfx2d_font_load, 1, TYPE_INT);

    void (*p_gfx2d_font_set_default)(int) = gfx2d_font_set_default;
    BIND("gfx2d_font_set_default", p_gfx2d_font_set_default, 1);

    void (*p_gfx2d_text_ex)(int, int, const char *, uint32_t, int, int) = gfx2d_text_ex;
    BIND("gfx2d_text_ex", p_gfx2d_text_ex, 6);

    void (*p_gfx2d_font_free)(int) = gfx2d_font_free;
    BIND("gfx2d_font_free", p_gfx2d_font_free, 1);

    /* gfx2d affine transforms */
    void (*p_gfx2d_transform_init)(void) = gfx2d_transform_init;
    BIND("gfx2d_transform_init", p_gfx2d_transform_init, 0);

    void (*p_gfx2d_push_transform)(void) = gfx2d_push_transform;
    BIND("gfx2d_push_transform", p_gfx2d_push_transform, 0);

    void (*p_gfx2d_pop_transform)(void) = gfx2d_pop_transform;
    BIND("gfx2d_pop_transform", p_gfx2d_pop_transform, 0);

    void (*p_gfx2d_reset_transform)(void) = gfx2d_reset_transform;
    BIND("gfx2d_reset_transform", p_gfx2d_reset_transform, 0);

    void (*p_gfx2d_translate)(int, int) = gfx2d_translate;
    BIND("gfx2d_translate", p_gfx2d_translate, 2);

    void (*p_gfx2d_rotate)(int) = gfx2d_rotate;
    BIND("gfx2d_rotate", p_gfx2d_rotate, 1);

    void (*p_gfx2d_scale)(int, int) = gfx2d_scale;
    BIND("gfx2d_scale", p_gfx2d_scale, 2);

    void (*p_gfx2d_set_matrix)(int *) = gfx2d_set_matrix;
    BIND("gfx2d_set_matrix", p_gfx2d_set_matrix, 1);

    void (*p_gfx2d_get_matrix)(int *) = gfx2d_get_matrix;
    BIND("gfx2d_get_matrix", p_gfx2d_get_matrix, 1);

    void (*p_gfx2d_transform_point)(int, int, int *, int *) = gfx2d_transform_point;
    BIND("gfx2d_transform_point", p_gfx2d_transform_point, 4);

    void (*p_gfx2d_text_transformed)(int, int, const char *, uint32_t, int) =
        gfx2d_text_transformed;
    BIND("gfx2d_text_transformed", p_gfx2d_text_transformed, 5);

    /* GUI module initialization */
    void (*p_gui_widgets_init)(void) = gui_widgets_init;
    BIND("gui_widgets_init", p_gui_widgets_init, 0);

    void (*p_gui_containers_init)(void) = gui_containers_init;
    BIND("gui_containers_init", p_gui_containers_init, 0);

    void (*p_gui_menus_init)(void) = gui_menus_init;
    BIND("gui_menus_init", p_gui_menus_init, 0);

    void (*p_gui_events_init)(void) = gui_events_init;
    BIND("gui_events_init", p_gui_events_init, 0);

    /* GUI themes */
    void (*p_gui_themes_init)(void) = gui_themes_init;
    BIND("gui_themes_init", p_gui_themes_init, 0);

    void (*p_ui_theme_set)(const ui_theme_t *) = ui_theme_set;
    BIND("ui_theme_set", p_ui_theme_set, 1);

    void (*p_ui_theme_reset_default)(void) = ui_theme_reset_default;
    BIND("ui_theme_reset_default", p_ui_theme_reset_default, 0);

    int (*p_ui_theme_load)(const char *) = ui_theme_load;
    BIND_T("ui_theme_load", p_ui_theme_load, 1, TYPE_INT);

    int (*p_ui_theme_save)(const char *) = ui_theme_save;
    BIND_T("ui_theme_save", p_ui_theme_save, 1, TYPE_INT);

    const ui_theme_t *(*p_ui_theme_windows95)(void) = cc_ui_theme_windows95;
    BIND_T("ui_theme_windows95", p_ui_theme_windows95, 0, TYPE_PTR);

    const ui_theme_t *(*p_ui_theme_dark_mode)(void) = cc_ui_theme_dark_mode;
    BIND_T("ui_theme_dark_mode", p_ui_theme_dark_mode, 0, TYPE_PTR);

    const ui_theme_t *(*p_ui_theme_pastel_dream)(void) = cc_ui_theme_pastel_dream;
    BIND_T("ui_theme_pastel_dream", p_ui_theme_pastel_dream, 0, TYPE_PTR);

    /* fontsys: TTF font system bindings (kernel-side JIT). */
    int (*p_fontsys_match)(const char *, int, int, int) = fontsys_match;
    BIND_T("fontsys_match", p_fontsys_match, 4, TYPE_INT);

    void (*p_fontsys_set_os_default)(int, int) = fontsys_set_os_default;
    BIND("fontsys_set_os_default", p_fontsys_set_os_default, 2);

    int (*p_fontsys_get_os_default_face)(void) = fontsys_get_os_default_face;
    BIND_T("fontsys_get_os_default_face", p_fontsys_get_os_default_face, 0, TYPE_INT);

    int (*p_fontsys_get_os_default_size)(void) = fontsys_get_os_default_size;
    BIND_T("fontsys_get_os_default_size", p_fontsys_get_os_default_size, 0, TYPE_INT);

    int (*p_fontsys_face_count)(void) = fontsys_face_count;
    BIND_T("fontsys_face_count", p_fontsys_face_count, 0, TYPE_INT);

    const char *(*p_fontsys_face_family)(int) = fontsys_face_family;
    BIND_T("fontsys_face_family", p_fontsys_face_family, 1, TYPE_CHAR_PTR);

    int (*p_fontsys_face_weight)(int) = fontsys_face_weight;
    BIND_T("fontsys_face_weight", p_fontsys_face_weight, 1, TYPE_INT);

    int (*p_fontsys_face_italic)(int) = fontsys_face_italic;
    BIND_T("fontsys_face_italic", p_fontsys_face_italic, 1, TYPE_INT);

    int (*p_fontsys_register_file)(const char *) = fontsys_register_file;
    BIND_T("fontsys_register_file", p_fontsys_register_file, 1, TYPE_INT);

    int (*p_fontsys_register_blob)(const char *, int, int) = fontsys_register_blob;
    BIND_T("fontsys_register_blob", p_fontsys_register_blob, 3, TYPE_INT);

    int (*p_fontsys_unregister)(int) = fontsys_unregister;
    BIND_T("fontsys_unregister", p_fontsys_unregister, 1, TYPE_INT);

    int (*p_fontsys_face_has_cp)(int, int) = fontsys_face_has_cp;
    BIND_T("fontsys_face_has_cp", p_fontsys_face_has_cp, 2, TYPE_INT);

    int (*p_fontsys_find_face_with_cp)(int) = fontsys_find_face_with_cp;
    BIND_T("fontsys_find_face_with_cp", p_fontsys_find_face_with_cp, 1, TYPE_INT);

    int (*p_fontsys_run_width)(int, int, const char *, int) = fontsys_run_width;
    BIND_T("fontsys_run_width", p_fontsys_run_width, 4, TYPE_INT);

    int (*p_fontsys_advance)(int, int, int) = fontsys_advance;
    BIND_T("fontsys_advance", p_fontsys_advance, 3, TYPE_INT);

    void (*p_fontsys_draw_run_styled)(int, int, int, int, const char *, int, uint32_t, int, int) =
        fontsys_draw_run_styled;
    BIND("fontsys_draw_run_styled", p_fontsys_draw_run_styled, 9);

    int (*p_fontsys_ascent)(int, int) = fontsys_ascent;
    BIND_T("fontsys_ascent", p_fontsys_ascent, 2, TYPE_INT);

    int (*p_fontsys_italic_extra)(int) = fontsys_italic_extra;
    BIND_T("fontsys_italic_extra", p_fontsys_italic_extra, 1, TYPE_INT);

    int (*p_fontsys_line_height)(int, int) = fontsys_line_height;
    BIND_T("fontsys_line_height", p_fontsys_line_height, 2, TYPE_INT);

    int (*p_gfx2d_glyph_advance)(char, int) = gfx2d_glyph_advance;
    BIND_T("gfx2d_glyph_advance", p_gfx2d_glyph_advance, 2, TYPE_INT);

    int (*p_gfx2d_text_width_n)(const char *, int, int) = gfx2d_text_width_n;
    BIND_T("gfx2d_text_width_n", p_gfx2d_text_width_n, 3, TYPE_INT);

    void (*p_gfx2d_text_n)(int, int, const char *, int, uint32_t, int) = gfx2d_text_n;
    BIND("gfx2d_text_n", p_gfx2d_text_n, 6);

    void (*p_gfx2d_vignette)(int) = gfx2d_vignette;
    BIND("gfx2d_vignette", p_gfx2d_vignette, 1);

    void (*p_gfx2d_pixelate)(int, int, int, int, int) = gfx2d_pixelate;
    BIND("gfx2d_pixelate", p_gfx2d_pixelate, 5);

    void (*p_gfx2d_invert)(int, int, int, int) = gfx2d_invert;
    BIND("gfx2d_invert", p_gfx2d_invert, 4);

    void (*p_gfx2d_tint)(int, int, int, int, uint32_t, int) = gfx2d_tint;
    BIND("gfx2d_tint", p_gfx2d_tint, 6);

    void (*p_gfx2d_bevel)(int, int, int, int, int) = gfx2d_bevel;
    BIND("gfx2d_bevel", p_gfx2d_bevel, 5);

    void (*p_gfx2d_panel)(int, int, int, int) = gfx2d_panel;
    BIND("gfx2d_panel", p_gfx2d_panel, 4);

    void (*p_gfx2d_titlebar)(int, int, int, int, uint32_t, uint32_t) = gfx2d_titlebar;
    BIND("gfx2d_titlebar", p_gfx2d_titlebar, 6);

    void (*p_gfx2d_copper_bars)(int, int, int, int *) = gfx2d_copper_bars;
    BIND("gfx2d_copper_bars", p_gfx2d_copper_bars, 4);

    void (*p_gfx2d_plasma)(int, int, int, int, int) = gfx2d_plasma;
    BIND("gfx2d_plasma", p_gfx2d_plasma, 5);

    void (*p_gfx2d_checkerboard)(int, int, int, int, int, uint32_t, uint32_t) = gfx2d_checkerboard;
    BIND("gfx2d_checkerboard", p_gfx2d_checkerboard, 7);

    /* gfx2d - blend modes */
    void (*p_gfx2d_blend_mode)(int) = gfx2d_blend_mode;
    BIND("gfx2d_blend_mode", p_gfx2d_blend_mode, 1);

    /* gfx2d - surfaces */
    int (*p_gfx2d_surface_alloc)(int, int) = gfx2d_surface_alloc;
    BIND_T("gfx2d_surface_alloc", p_gfx2d_surface_alloc, 2, TYPE_INT);

    void (*p_gfx2d_surface_free)(int) = gfx2d_surface_free;
    BIND("gfx2d_surface_free", p_gfx2d_surface_free, 1);

    void (*p_gfx2d_surface_fill)(int, uint32_t) = gfx2d_surface_fill;
    BIND("gfx2d_surface_fill", p_gfx2d_surface_fill, 2);

    void (*p_gfx2d_surface_set_active)(int) = gfx2d_surface_set_active;
    BIND("gfx2d_surface_set_active", p_gfx2d_surface_set_active, 1);

    void (*p_gfx2d_surface_unset_active)(void) = gfx2d_surface_unset_active;
    BIND("gfx2d_surface_unset_active", p_gfx2d_surface_unset_active, 0);

    void (*p_gfx2d_surface_blit)(int, int, int) = gfx2d_surface_blit;
    BIND("gfx2d_surface_blit", p_gfx2d_surface_blit, 3);

    void (*p_gfx2d_surface_blit_alpha)(int, int, int, int) = gfx2d_surface_blit_alpha;
    BIND("gfx2d_surface_blit_alpha", p_gfx2d_surface_blit_alpha, 4);

    void (*p_gfx2d_surface_blit_scaled)(int, int, int, int, int) = gfx2d_surface_blit_scaled;
    BIND("gfx2d_surface_blit_scaled", p_gfx2d_surface_blit_scaled, 5);

    void (*p_gfx2d_capture_screen_to_surface)(int) = gfx2d_capture_screen_to_surface;
    BIND("gfx2d_capture_screen_to_surface", p_gfx2d_capture_screen_to_surface, 1);

    /* gfx2d - tweening */
    int (*p_gfx2d_tween_linear)(int, int, int, int) = gfx2d_tween_linear;
    BIND_T("gfx2d_tween_linear", p_gfx2d_tween_linear, 4, TYPE_INT);

    int (*p_gfx2d_tween_ease_in_out)(int, int, int, int) = gfx2d_tween_ease_in_out;
    BIND_T("gfx2d_tween_ease_in_out", p_gfx2d_tween_ease_in_out, 4, TYPE_INT);

    int (*p_gfx2d_tween_bounce)(int, int, int, int) = gfx2d_tween_bounce;
    BIND_T("gfx2d_tween_bounce", p_gfx2d_tween_bounce, 4, TYPE_INT);

    int (*p_gfx2d_tween_elastic)(int, int, int, int) = gfx2d_tween_elastic;
    BIND_T("gfx2d_tween_elastic", p_gfx2d_tween_elastic, 4, TYPE_INT);

    /* gfx2d - particles */
    int (*p_gfx2d_particles_create)(void) = gfx2d_particles_create;
    BIND_T("gfx2d_particles_create", p_gfx2d_particles_create, 0, TYPE_INT);

    void (*p_gfx2d_particles_free)(int) = gfx2d_particles_free;
    BIND("gfx2d_particles_free", p_gfx2d_particles_free, 1);

    void (*p_gfx2d_particle_emit)(int, int, int, int, int, uint32_t, int) = gfx2d_particle_emit;
    BIND("gfx2d_particle_emit", p_gfx2d_particle_emit, 7);

    void (*p_gfx2d_particles_update)(int, int) = gfx2d_particles_update;
    BIND("gfx2d_particles_update", p_gfx2d_particles_update, 2);

    void (*p_gfx2d_particles_draw)(int) = gfx2d_particles_draw;
    BIND("gfx2d_particles_draw", p_gfx2d_particles_draw, 1);

    int (*p_gfx2d_particles_alive)(int) = gfx2d_particles_alive;
    BIND_T("gfx2d_particles_alive", p_gfx2d_particles_alive, 1, TYPE_INT);

    /* gfx2d - drawing tools */
    void (*p_gfx2d_tri)(int, int, int, int, int, int, uint32_t) = gfx2d_tri;
    BIND("gfx2d_tri", p_gfx2d_tri, 7);

    void (*p_gfx2d_bezier)(int, int, int, int, int, int, uint32_t) = gfx2d_bezier;
    BIND("gfx2d_bezier", p_gfx2d_bezier, 7);

    void (*p_gfx2d_tri_fill)(int, int, int, int, int, int, uint32_t) = gfx2d_tri_fill;
    BIND("gfx2d_tri_fill", p_gfx2d_tri_fill, 7);

    void (*p_gfx2d_tri_fill_gradient)(int, int, uint32_t, int, int, uint32_t, int, int, uint32_t) =
        gfx2d_tri_fill_gradient;
    BIND("gfx2d_tri_fill_gradient", p_gfx2d_tri_fill_gradient, 9);

    void (*p_gfx2d_line_thick)(int, int, int, int, int, uint32_t) = gfx2d_line_thick;
    BIND("gfx2d_line_thick", p_gfx2d_line_thick, 6);

    void (*p_gfx2d_circle_thick)(int, int, int, int, uint32_t) = gfx2d_circle_thick;
    BIND("gfx2d_circle_thick", p_gfx2d_circle_thick, 5);

    void (*p_gfx2d_line_aa)(int, int, int, int, uint32_t) = gfx2d_line_aa;
    BIND("gfx2d_line_aa", p_gfx2d_line_aa, 5);

    void (*p_gfx2d_flood_fill)(int, int, uint32_t) = gfx2d_flood_fill;
    BIND("gfx2d_flood_fill", p_gfx2d_flood_fill, 3);

    /* gfx2d - fullscreen mode */
    void (*p_gfx2d_fullscreen_enter)(void) = gfx2d_fullscreen_enter;
    BIND("gfx2d_fullscreen_enter", p_gfx2d_fullscreen_enter, 0);

    void (*p_gfx2d_fullscreen_exit)(void) = gfx2d_fullscreen_exit;
    BIND("gfx2d_fullscreen_exit", p_gfx2d_fullscreen_exit, 0);

    void (*p_gfx2d_window_reset)(int, int, int, int) = gfx2d_window_reset;
    BIND("gfx2d_window_reset", p_gfx2d_window_reset, 4);

    int (*p_gfx2d_window_frame)(const char *, int, int, int, int) = gfx2d_window_frame;
    BIND_T("gfx2d_window_frame", p_gfx2d_window_frame, 5, TYPE_INT);

    int (*p_gfx2d_window_x)(void) = gfx2d_window_x;
    BIND_T("gfx2d_window_x", p_gfx2d_window_x, 0, TYPE_INT);

    int (*p_gfx2d_window_y)(void) = gfx2d_window_y;
    BIND_T("gfx2d_window_y", p_gfx2d_window_y, 0, TYPE_INT);

    int (*p_gfx2d_window_w)(void) = gfx2d_window_w;
    BIND_T("gfx2d_window_w", p_gfx2d_window_w, 0, TYPE_INT);

    int (*p_gfx2d_window_h)(void) = gfx2d_window_h;
    BIND_T("gfx2d_window_h", p_gfx2d_window_h, 0, TYPE_INT);

    int (*p_gfx2d_window_content_x)(void) = gfx2d_window_content_x;
    BIND_T("gfx2d_window_content_x", p_gfx2d_window_content_x, 0, TYPE_INT);

    int (*p_gfx2d_window_content_y)(void) = gfx2d_window_content_y;
    BIND_T("gfx2d_window_content_y", p_gfx2d_window_content_y, 0, TYPE_INT);

    int (*p_gfx2d_window_content_w)(void) = gfx2d_window_content_w;
    BIND_T("gfx2d_window_content_w", p_gfx2d_window_content_w, 0, TYPE_INT);

    int (*p_gfx2d_window_content_h)(void) = gfx2d_window_content_h;
    BIND_T("gfx2d_window_content_h", p_gfx2d_window_content_h, 0, TYPE_INT);

    int (*p_gfx2d_app_toolbar)(const char *, int, int, int) = gfx2d_app_toolbar;
    BIND_T("gfx2d_app_toolbar", p_gfx2d_app_toolbar, 4, TYPE_INT);

    void (*p_gfx2d_minimize)(const char *) = gfx2d_minimize;
    BIND("gfx2d_minimize", p_gfx2d_minimize, 1);
    int (*p_gfx2d_should_quit)(void) = gfx2d_should_quit;
    BIND_T("gfx2d_should_quit", p_gfx2d_should_quit, 0, TYPE_INT);

    void (*p_gfx2d_draw_cursor)(void) = gfx2d_draw_cursor;
    BIND("gfx2d_draw_cursor", p_gfx2d_draw_cursor, 0);

    void (*p_gfx2d_cursor_hide)(void) = gfx2d_cursor_hide;
    BIND("gfx2d_cursor_hide", p_gfx2d_cursor_hide, 0);

    void (*p_desktop_bg_set_mode_anim)(void) = desktop_bg_set_mode_anim;
    BIND("desktop_bg_set_mode_anim", p_desktop_bg_set_mode_anim, 0);

    void (*p_desktop_bg_set_mode_solid)(uint32_t) = desktop_bg_set_mode_solid;
    BIND("desktop_bg_set_mode_solid", p_desktop_bg_set_mode_solid, 1);

    void (*p_desktop_bg_set_mode_gradient)(uint32_t, uint32_t) = desktop_bg_set_mode_gradient;
    BIND("desktop_bg_set_mode_gradient", p_desktop_bg_set_mode_gradient, 2);

    void (*p_desktop_bg_set_mode_tiled_pattern)(int, uint32_t, uint32_t) =
        desktop_bg_set_mode_tiled_pattern;
    BIND("desktop_bg_set_mode_tiled_pattern", p_desktop_bg_set_mode_tiled_pattern, 3);

    int (*p_desktop_bg_set_mode_tiled_bmp)(const char *) = desktop_bg_set_mode_tiled_bmp;
    BIND_T("desktop_bg_set_mode_tiled_bmp", p_desktop_bg_set_mode_tiled_bmp, 1, TYPE_INT);

    int (*p_desktop_bg_set_mode_bmp)(const char *) = desktop_bg_set_mode_bmp;
    BIND_T("desktop_bg_set_mode_bmp", p_desktop_bg_set_mode_bmp, 1, TYPE_INT);

    int (*p_desktop_bg_get_mode)(void) = desktop_bg_get_mode;
    BIND_T("desktop_bg_get_mode", p_desktop_bg_get_mode, 0, TYPE_INT);

    uint32_t (*p_desktop_bg_get_solid_color)(void) = desktop_bg_get_solid_color;
    BIND_T("desktop_bg_get_solid_color", p_desktop_bg_get_solid_color, 0, TYPE_UINT);

    void (*p_desktop_bg_set_anim_theme)(int) = desktop_bg_set_anim_theme;
    BIND("desktop_bg_set_anim_theme", p_desktop_bg_set_anim_theme, 1);

    int (*p_desktop_bg_get_anim_theme)(void) = desktop_bg_get_anim_theme;
    BIND_T("desktop_bg_get_anim_theme", p_desktop_bg_get_anim_theme, 0, TYPE_INT);

    int (*p_desktop_bg_get_tiled_pattern)(void) = desktop_bg_get_tiled_pattern;
    BIND_T("desktop_bg_get_tiled_pattern", p_desktop_bg_get_tiled_pattern, 0, TYPE_INT);

    int (*p_desktop_bg_get_tiled_use_bmp)(void) = desktop_bg_get_tiled_use_bmp;
    BIND_T("desktop_bg_get_tiled_use_bmp", p_desktop_bg_get_tiled_use_bmp, 0, TYPE_INT);

    /* Fixed-point math (16.16) */

    int (*p_fp_mul)(int, int) = cc_fp_mul;
    BIND_T("fp_mul", p_fp_mul, 2, TYPE_INT);

    int (*p_fp_div)(int, int) = cc_fp_div;
    BIND_T("fp_div", p_fp_div, 2, TYPE_INT);

    int (*p_fp_from_int)(int) = cc_fp_from_int;
    BIND_T("fp_from_int", p_fp_from_int, 1, TYPE_INT);

    int (*p_fp_to_int)(int) = cc_fp_to_int;
    BIND_T("fp_to_int", p_fp_to_int, 1, TYPE_INT);

    int (*p_fp_frac)(int) = cc_fp_frac;
    BIND_T("fp_frac", p_fp_frac, 1, TYPE_INT);

    int (*p_fp_one)(void) = cc_fp_one;
    BIND_T("FP_ONE", p_fp_one, 0, TYPE_INT);

    /* BMP image encoding/decoding */

    int (*p_bmp_get_info)(const char *, bmp_info_t *) = bmp_get_info;
    BIND_T("bmp_get_info", p_bmp_get_info, 2, TYPE_INT);

    int (*p_bmp_decode)(const char *, uint32_t *, uint32_t) = bmp_decode;
    BIND_T("bmp_decode", p_bmp_decode, 3, TYPE_INT);

    int (*p_bmp_encode)(const char *, const uint32_t *, uint32_t, uint32_t) = bmp_encode;
    BIND_T("bmp_encode", p_bmp_encode, 4, TYPE_INT);

    int (*p_bmp_decode_to_fb)(const char *, int, int) = bmp_decode_to_fb;
    BIND_T("bmp_decode_to_fb", p_bmp_decode_to_fb, 3, TYPE_INT);

    int (*p_bmp_decode_to_surface_fit)(const char *, int, int, int) = bmp_decode_to_surface_fit;
    BIND_T("bmp_decode_to_surface_fit", p_bmp_decode_to_surface_fit, 4, TYPE_INT);

    /* File dialogs */

    int (*p_file_dlg_open)(const char *, char *, const char *) = gfx2d_file_dialog_open;
    BIND_T("file_dialog_open", p_file_dlg_open, 3, TYPE_INT);

    int (*p_file_dlg_save)(const char *, const char *, char *, const char *) =
        gfx2d_file_dialog_save;
    BIND_T("file_dialog_save", p_file_dlg_save, 4, TYPE_INT);

    /* VFS helpers */

    int (*p_vfs_read_all)(const char *, void *, uint32_t) = vfs_read_all;
    BIND_T("vfs_read_all", p_vfs_read_all, 3, TYPE_INT);

    int (*p_vfs_write_all)(const char *, const void *, uint32_t) = vfs_write_all;
    BIND_T("vfs_write_all", p_vfs_write_all, 3, TYPE_INT);

    int (*p_vfs_read_text)(const char *, char *, uint32_t) = vfs_read_text;
    BIND_T("vfs_read_text", p_vfs_read_text, 3, TYPE_INT);

    int (*p_vfs_write_text)(const char *, const char *) = vfs_write_text;
    BIND_T("vfs_write_text", p_vfs_write_text, 2, TYPE_INT);

    int (*p_vfs_copy_file)(const char *, const char *) = vfs_copy_file;
    BIND_T("vfs_copy_file", p_vfs_copy_file, 2, TYPE_INT);

    /* String extras */

    char *(*p_strrchr)(const char *, int) = strrchr;
    BIND_T("strrchr", p_strrchr, 2, TYPE_CHAR_PTR);

    /* Dialog helpers */

    int (*p_confirm_dlg)(const char *) = gfx2d_confirm_dialog;
    BIND_T("confirm_dialog", p_confirm_dlg, 1, TYPE_INT);

    int (*p_input_dlg)(const char *, char *, int) = gfx2d_input_dialog;
    BIND_T("input_dialog", p_input_dlg, 3, TYPE_INT);

    void (*p_message_dlg)(const char *) = gfx2d_message_dialog;
    BIND("message_dialog", p_message_dlg, 1);

    int (*p_popup_menu)(int, int, const char **, int) = gfx2d_popup_menu;
    BIND_T("popup_menu", p_popup_menu, 4, TYPE_INT);

    /* Desktop icon system */
    int (*p_icon_register)(const char *, const char *, int, int) = gfx2d_icon_register;
    BIND_T("register_desktop_icon", p_icon_register, 4, TYPE_INT);

    void (*p_icon_set_desc)(int, const char *) = gfx2d_icon_set_desc;
    BIND("set_icon_desc", p_icon_set_desc, 2);

    void (*p_icon_set_type)(int, int) = gfx2d_icon_set_type;
    BIND("set_icon_type", p_icon_set_type, 2);

    void (*p_icon_set_color)(int, uint32_t) = gfx2d_icon_set_color;
    BIND("set_icon_color", p_icon_set_color, 2);

    void (*p_icon_set_drawer)(int, void (*)(int, int)) = gfx2d_icon_set_custom_drawer;
    {
        cc_function_pointer_signature_t drawer_signature;
        cc_function_pointer_signature_t setter_signature;
        int drawer_signature_handle;
        memset(&drawer_signature, 0, sizeof(drawer_signature));
        memset(drawer_signature.param_struct_indices, -1,
               sizeof(drawer_signature.param_struct_indices));
        drawer_signature.return_type = TYPE_VOID;
        drawer_signature.return_struct_index = -1;
        drawer_signature.param_count = 2;
        drawer_signature.param_types[0] = TYPE_INT;
        drawer_signature.param_types[1] = TYPE_INT;
        drawer_signature.has_param_types = 1;
        drawer_signature_handle =
            cc_retain_kernel_binding_callback_signature(cc, &drawer_signature);
        if (drawer_signature_handle < 0)
            return;

        memset(&setter_signature, 0, sizeof(setter_signature));
        memset(setter_signature.param_struct_indices, -1,
               sizeof(setter_signature.param_struct_indices));
        setter_signature.return_type = TYPE_VOID;
        setter_signature.return_struct_index = -1;
        setter_signature.param_count = 2;
        setter_signature.param_types[0] = TYPE_INT;
        setter_signature.param_types[1] = TYPE_FUNC_PTR;
        setter_signature.param_struct_indices[1] = (int8_t)drawer_signature_handle;
        setter_signature.has_param_types = 1;
        BIND_RETAINED("set_icon_drawer", p_icon_set_drawer, 2, TYPE_VOID, setter_signature);
    }

    void (*p_icon_draw_named)(const char *, int, int, uint32_t) = gfx2d_icon_draw_named;
    BIND("gfx2d_icon_draw_named", p_icon_draw_named, 4);

    int (*p_icon_find)(const char *) = gfx2d_icon_find_by_path;
    BIND_T("get_my_icon_handle", p_icon_find, 1, TYPE_INT);

    void (*p_icon_set_pos)(int, int, int) = gfx2d_icon_set_pos;
    BIND("set_icon_pos", p_icon_set_pos, 3);

    const char *(*p_icon_get_label)(int) = gfx2d_icon_get_label;
    BIND_T("get_icon_label", p_icon_get_label, 1, TYPE_CHAR_PTR);

    const char *(*p_icon_get_path)(int) = gfx2d_icon_get_path;
    BIND_T("get_icon_path", p_icon_get_path, 1, TYPE_CHAR_PTR);

    int (*p_icon_at_pos)(int, int) = gfx2d_icon_at_pos;
    BIND_T("icon_at_pos", p_icon_at_pos, 2, TYPE_INT);

    int (*p_icon_count)(void) = gfx2d_icon_count;
    BIND_T("icon_count", p_icon_count, 0, TYPE_INT);

    void (*p_icons_save)(void) = gfx2d_icons_save;
    BIND("icons_save", p_icons_save, 0);

    void (*p_cbset)(const char *, int) = cc_clipboard_set;
    BIND_FIXED("clipboard_set", p_cbset, 2, TYPE_VOID, TYPE_CHAR_PTR, TYPE_INT);

    int (*p_cbget)(void) = cc_clipboard_get;
    BIND_T("clipboard_get", p_cbget, 0, TYPE_INT);

    int (*p_cblen)(void) = cc_clipboard_len;
    BIND_T("clipboard_len", p_cblen, 0, TYPE_INT);

    void (*p_nop_get_path)(char *, char *) = cc_notepad_get_open_path;
    BIND_FIXED("notepad_get_open_path", p_nop_get_path, 2, TYPE_VOID, TYPE_CHAR_PTR, TYPE_CHAR_PTR);

    /* libm hardware fast-paths (sqrt/sin/cos/tan/atan/atan2, plus
     * f-suffixed float variants).  These functions follow the CupidC
     * kernel-binding ABI (stack args, XMM0 return) - see libm.cc.*/
    double (*p_sqrt)(double) = sqrt;
    BIND_FIXED("sqrt", p_sqrt, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_sqrtf)(float) = sqrtf;
    BIND_FIXED("sqrtf", p_sqrtf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_sin)(double) = sin;
    BIND_FIXED("sin", p_sin, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_sinf)(float) = sinf;
    BIND_FIXED("sinf", p_sinf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_cos)(double) = cos;
    BIND_FIXED("cos", p_cos, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_cosf)(float) = cosf;
    BIND_FIXED("cosf", p_cosf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_tan)(double) = tan;
    BIND_FIXED("tan", p_tan, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_tanf)(float) = tanf;
    BIND_FIXED("tanf", p_tanf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_atan)(double) = atan;
    BIND_FIXED("atan", p_atan, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_atanf)(float) = atanf;
    BIND_FIXED("atanf", p_atanf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_atan2)(double, double) = atan2;
    BIND_FIXED("atan2", p_atan2, 2, TYPE_DOUBLE, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_atan2f)(float, float) = atan2f;
    BIND_FIXED("atan2f", p_atan2f, 2, TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT);

    /* fabs/floor/ceil/round/trunc/fmod + f-variants. */
    double (*p_fabs)(double) = fabs;
    BIND_FIXED("fabs", p_fabs, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_fabsf)(float) = fabsf;
    BIND_FIXED("fabsf", p_fabsf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_floor)(double) = floor;
    BIND_FIXED("floor", p_floor, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_floorf)(float) = floorf;
    BIND_FIXED("floorf", p_floorf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_ceil)(double) = ceil;
    BIND_FIXED("ceil", p_ceil, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_ceilf)(float) = ceilf;
    BIND_FIXED("ceilf", p_ceilf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_round)(double) = round;
    BIND_FIXED("round", p_round, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_roundf)(float) = roundf;
    BIND_FIXED("roundf", p_roundf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_trunc)(double) = trunc;
    BIND_FIXED("trunc", p_trunc, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_truncf)(float) = truncf;
    BIND_FIXED("truncf", p_truncf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_fmod)(double, double) = fmod;
    BIND_FIXED("fmod", p_fmod, 2, TYPE_DOUBLE, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_fmodf)(float, float) = fmodf;
    BIND_FIXED("fmodf", p_fmodf, 2, TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT);

    /* exp/exp2/log/log2/pow + f-variants.
     *   exp2  - F2XM1 + FSCALE with FRNDINT range reduction
     *   exp   - exp2(x * log2(e))
     *   log2  - FYL2X with y=1
     *   log   - FYL2X with y=ln(2)
     *   pow   - C dispatch (y=0 -> 1; x<=0 + y!=0 -> domain error) then
     *           x87 exp/log pipeline, ST(0)->XMM0 bridged in asm wrapper.*/
    double (*p_exp)(double) = exp;
    BIND_FIXED("exp", p_exp, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_expf)(float) = expf;
    BIND_FIXED("expf", p_expf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_exp2)(double) = exp2;
    BIND_FIXED("exp2", p_exp2, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_exp2f)(float) = exp2f;
    BIND_FIXED("exp2f", p_exp2f, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_log)(double) = log;
    BIND_FIXED("log", p_log, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_logf)(float) = logf;
    BIND_FIXED("logf", p_logf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_log2)(double) = log2;
    BIND_FIXED("log2", p_log2, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_log2f)(float) = log2f;
    BIND_FIXED("log2f", p_log2f, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_pow)(double, double) = pow;
    BIND_FIXED("pow", p_pow, 2, TYPE_DOUBLE, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_powf)(float, float) = powf;
    BIND_FIXED("powf", p_powf, 2, TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT);

    /* asin/acos/sinh/cosh/tanh + f-variants.
     *   asin/acos - atan2 + sqrt; domain |x|<=1 else libm_errno=1, return 0.
     *   sinh/cosh - (exp(x) +/- exp(-x)) / 2.
     *   tanh      - (e1 - e2) / (e1 + e2).*/
    double (*p_asin)(double) = asin;
    BIND_FIXED("asin", p_asin, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_asinf)(float) = asinf;
    BIND_FIXED("asinf", p_asinf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_acos)(double) = acos;
    BIND_FIXED("acos", p_acos, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_acosf)(float) = acosf;
    BIND_FIXED("acosf", p_acosf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_sinh)(double) = sinh;
    BIND_FIXED("sinh", p_sinh, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_sinhf)(float) = sinhf;
    BIND_FIXED("sinhf", p_sinhf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_cosh)(double) = cosh;
    BIND_FIXED("cosh", p_cosh, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_coshf)(float) = coshf;
    BIND_FIXED("coshf", p_coshf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_tanh)(double) = tanh;
    BIND_FIXED("tanh", p_tanh, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_tanhf)(float) = tanhf;
    BIND_FIXED("tanhf", p_tanhf, 1, TYPE_FLOAT, TYPE_FLOAT);

    /* cbrt/hypot/nextafter + f-variants.
     *   cbrt      - bit-trick initial estimate + 3 Newton iterations of
     *               y = (2y + x/y^2)/3.
     *   hypot     - scale-safe sqrt(x^2+y^2) via max * sqrt(1+(min/max)^2).
     *   nextafter - IEEE bit-level step toward y (++/-- the integer repr).*/
    double (*p_cbrt)(double) = cbrt;
    BIND_FIXED("cbrt", p_cbrt, 1, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_cbrtf)(float) = cbrtf;
    BIND_FIXED("cbrtf", p_cbrtf, 1, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_hypot)(double, double) = hypot;
    BIND_FIXED("hypot", p_hypot, 2, TYPE_DOUBLE, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_hypotf)(float, float) = hypotf;
    BIND_FIXED("hypotf", p_hypotf, 2, TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT);

    double (*p_nextafter)(double, double) = nextafter;
    BIND_FIXED("nextafter", p_nextafter, 2, TYPE_DOUBLE, TYPE_DOUBLE, TYPE_DOUBLE);
    float (*p_nextafterf)(float, float) = nextafterf;
    BIND_FIXED("nextafterf", p_nextafterf, 2, TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT);

    /* Full networking stack */
    uint32_t (*p_net_ip)(void) = cc_net_get_ip;
    BIND_T("net_get_ip", p_net_ip, 0, TYPE_UINT);
    uint32_t (*p_net_gw)(void) = cc_net_get_gateway;
    BIND_T("net_get_gateway", p_net_gw, 0, TYPE_UINT);
    uint32_t (*p_net_dns)(void) = cc_net_get_dns;
    BIND_T("net_get_dns", p_net_dns, 0, TYPE_UINT);
    uint32_t (*p_net_mask)(void) = cc_net_get_mask;
    BIND_T("net_get_mask", p_net_mask, 0, TYPE_UINT);
    void (*p_net_mac)(uint8_t *) = cc_net_get_mac;
    BIND("net_get_mac", p_net_mac, 1);
    uint32_t (*p_net_link)(void) = cc_net_link_up;
    BIND_T("net_link_up", p_net_link, 0, TYPE_UINT);
    uint32_t (*p_net_rxp)(void) = cc_net_rx_packets;
    BIND_T("net_rx_packets", p_net_rxp, 0, TYPE_UINT);
    uint32_t (*p_net_txp)(void) = cc_net_tx_packets;
    BIND_T("net_tx_packets", p_net_txp, 0, TYPE_UINT);
    uint32_t (*p_net_rxd)(void) = cc_net_rx_drops;
    BIND_T("net_rx_drops", p_net_rxd, 0, TYPE_UINT);
    uint32_t (*p_net_txe)(void) = cc_net_tx_errors;
    BIND_T("net_tx_errors", p_net_txe, 0, TYPE_UINT);

    int (*p_ip_parse)(const char *, uint32_t *) = ip_parse;
    BIND_FIXED("ip_parse", p_ip_parse, 2, TYPE_INT, TYPE_CHAR_PTR, TYPE_UINT_PTR);
    int (*p_ipv4_send)(uint32_t, uint8_t, const uint8_t *, uint32_t) = ipv4_send;
    BIND_T("ipv4_send", p_ipv4_send, 4, TYPE_INT);
    int (*p_arp_resolve)(uint32_t, uint8_t *) = (int (*)(uint32_t, uint8_t *))arp_resolve;
    BIND_T("arp_resolve", p_arp_resolve, 2, TYPE_INT);
    void (*p_arp_dump)(void) = arp_dump;
    BIND("arp_dump", p_arp_dump, 0);
    int (*p_arp_get_entries)(uint32_t *, uint8_t (*)[6], int) = arp_get_entries;
    BIND_T("arp_get_entries", p_arp_get_entries, 3, TYPE_INT);
    int (*p_icmp_send_echo)(uint32_t, uint16_t, uint16_t, uint32_t) = icmp_send_echo;
    BIND_T("icmp_send_echo", p_icmp_send_echo, 4, TYPE_INT);
    int (*p_icmp_wait)(uint32_t, uint16_t, uint16_t, uint32_t) = icmp_wait_reply;
    BIND_T("icmp_wait_reply", p_icmp_wait, 4, TYPE_INT);
    int (*p_udp_send_raw)(uint32_t, uint16_t, uint16_t, const uint8_t *, uint32_t) = udp_send_raw;
    BIND_FIXED("udp_send_raw", p_udp_send_raw, 5, TYPE_INT, TYPE_UINT, TYPE_USHORT, TYPE_USHORT,
               TYPE_CHAR_PTR, TYPE_UINT);

    uint16_t (*p_ntohs)(uint16_t) = htons; /* htons == ntohs on LE */
    BIND_FIXED("ntohs", p_ntohs, 1, TYPE_USHORT, TYPE_USHORT);
    uint32_t (*p_ntohl)(uint32_t) = htonl;
    BIND_FIXED("ntohl", p_ntohl, 1, TYPE_UINT, TYPE_UINT);

    uint32_t (*p_proto_icmp)(void) = cc_proto_icmp;
    BIND_T("IP_PROTO_ICMP", p_proto_icmp, 0, TYPE_UINT);
    uint32_t (*p_proto_udp)(void) = cc_proto_udp;
    BIND_T("IP_PROTO_UDP", p_proto_udp, 0, TYPE_UINT);
    uint32_t (*p_proto_tcp)(void) = cc_proto_tcp;
    BIND_T("IP_PROTO_TCP", p_proto_tcp, 0, TYPE_UINT);

    /* Block devices (ATA + loopdev + USB-MSC, by blkdev index) */
    int (*p_blkdev_count)(void) = blkdev_count;
    BIND_T("blkdev_count", p_blkdev_count, 0, TYPE_INT);
    int (*p_blkdev_read)(int, uint32_t, uint32_t, void *) = cc_blkdev_read;
    BIND_T("blkdev_read", p_blkdev_read, 4, TYPE_INT);
    int (*p_blkdev_write)(int, uint32_t, uint32_t, const void *) = cc_blkdev_write;
    BIND_T("blkdev_write", p_blkdev_write, 4, TYPE_INT);
    int (*p_ata_read)(uint8_t, uint32_t, uint8_t, void *) = ata_read_sectors;
    BIND_T("ata_read_sectors", p_ata_read, 4, TYPE_INT);
    int (*p_ata_write)(uint8_t, uint32_t, uint8_t, const void *) = ata_write_sectors;
    BIND_T("ata_write_sectors", p_ata_write, 4, TYPE_INT);

    /* Keyboard direct */
    bool (*p_kbd_event)(key_event_t *) = keyboard_read_event;
    BIND_T("keyboard_read_event", p_kbd_event, 1, TYPE_INT);
    void (*p_kbd_inject)(uint8_t) = keyboard_inject_scancode;
    BIND("keyboard_inject_scancode", p_kbd_inject, 1);
    bool (*p_kbd_shift)(void) = keyboard_get_shift;
    BIND_T("keyboard_get_shift", p_kbd_shift, 0, TYPE_INT);
    bool (*p_kbd_ctrl)(void) = keyboard_get_ctrl;
    BIND_T("keyboard_get_ctrl", p_kbd_ctrl, 0, TYPE_INT);
    bool (*p_kbd_alt)(void) = keyboard_get_alt;
    BIND_T("keyboard_get_alt", p_kbd_alt, 0, TYPE_INT);
    bool (*p_kbd_caps)(void) = keyboard_get_caps_lock;
    BIND_T("keyboard_get_caps_lock", p_kbd_caps, 0, TYPE_INT);
    /* keyboard subscriber test-shim */
    int (*p_kbd_ts_start)(void) = keyboard_test_sub_start;
    BIND_T("keyboard_test_sub_start", p_kbd_ts_start, 0, TYPE_INT);
    void (*p_kbd_ts_stop)(void) = keyboard_test_sub_stop;
    BIND("keyboard_test_sub_stop", p_kbd_ts_stop, 0);
    int (*p_kbd_ts_calls)(void) = keyboard_test_sub_calls;
    BIND_T("keyboard_test_sub_calls", p_kbd_ts_calls, 0, TYPE_INT);
    int (*p_kbd_ts_sc)(void) = keyboard_test_sub_last_sc;
    BIND_T("keyboard_test_sub_last_sc", p_kbd_ts_sc, 0, TYPE_INT);
    int (*p_kbd_ts_pr)(void) = keyboard_test_sub_last_pressed;
    BIND_T("keyboard_test_sub_last_pressed", p_kbd_ts_pr, 0, TYPE_INT);

    /* Serial direct */
    int (*p_serial_rx)(void) = serial_read_char;
    BIND_T("serial_read_char", p_serial_rx, 0, TYPE_INT);
    void (*p_serial_tx)(char) = serial_write_char;
    BIND("serial_write_char", p_serial_tx, 1);
    void (*p_serial_str)(const char *) = serial_write_string;
    BIND("serial_write_string", p_serial_str, 1);
    int (*p_serial_has)(void) = serial_has_rx;
    BIND_T("serial_has_rx", p_serial_has, 0, TYPE_INT);

    /* PIT */
    void (*p_pit_freq)(uint32_t, uint32_t) = pit_set_frequency;
    BIND("pit_set_frequency", p_pit_freq, 2);
    void (*p_timer_delay)(uint32_t) = timer_delay_us;
    BIND("timer_delay_us", p_timer_delay, 1);

    /* PCI introspection (by index) */
    int (*p_pci_count)(void) = pci_device_count;
    BIND_T("pci_device_count", p_pci_count, 0, TYPE_INT);
    uint32_t (*p_pci_v)(int) = cc_pci_vendor;
    BIND_T("pci_get_vendor", p_pci_v, 1, TYPE_UINT);
    uint32_t (*p_pci_d)(int) = cc_pci_device_id;
    BIND_T("pci_get_device_id", p_pci_d, 1, TYPE_UINT);
    uint32_t (*p_pci_cl)(int) = cc_pci_class;
    BIND_T("pci_get_class", p_pci_cl, 1, TYPE_UINT);
    uint32_t (*p_pci_irq)(int) = cc_pci_irq;
    BIND_T("pci_get_irq", p_pci_irq, 1, TYPE_UINT);
    uint32_t (*p_pci_bar)(int, int) = cc_pci_bar;
    BIND_T("pci_get_bar", p_pci_bar, 2, TYPE_UINT);
    uint32_t (*p_pci_mmio)(int, int) = cc_pci_bar_is_mmio;
    BIND_T("pci_bar_is_mmio", p_pci_mmio, 2, TYPE_UINT);
    void (*p_pci_bm)(int) = cc_pci_enable_bus_master;
    BIND("pci_enable_bus_master", p_pci_bm, 1);

    /* SMP / LAPIC */
    uint32_t (*p_lapic_id)(void) = cc_lapic_get_id;
    BIND_T("lapic_get_id", p_lapic_id, 0, TYPE_UINT);
    void (*p_lapic_eoi)(void) = lapic_eoi;
    BIND("lapic_eoi", p_lapic_eoi, 0);

    /* BKL (use with care - disables IRQs) */
    void (*p_bkl_lock)(void) = bkl_lock;
    BIND("bkl_lock", p_bkl_lock, 0);
    void (*p_bkl_unlock)(void) = bkl_unlock;
    BIND("bkl_unlock", p_bkl_unlock, 0);

    /* Paging / PMM low-level */
    void (*p_paging_mmio)(uint32_t, uint32_t) = paging_map_mmio;
    BIND("paging_map_mmio", p_paging_mmio, 2);
    void *(*p_pmm_alloc_p)(void) = pmm_alloc_page;
    BIND_T("pmm_alloc_page", p_pmm_alloc_p, 0, TYPE_PTR);
    void (*p_pmm_free_p)(void *) = pmm_free_page;
    BIND("pmm_free_page", p_pmm_free_p, 1);

    /* AC97 audio smoke-test helpers */
    int (*p_ac97_present)(void) = ac97_is_present_int;
    BIND_T("ac97_is_present_int", p_ac97_present, 0, TYPE_INT);
    int (*p_ac97_smoke)(void) = ac97_smoke_sine;
    BIND_T("ac97_smoke_sine", p_ac97_smoke, 0, TYPE_INT);
    void (*p_ac97_sweep)(void) = ac97_smoke_sweep;
    BIND("ac97_smoke_sweep", p_ac97_sweep, 0);
    void (*p_ac97_pan)(void) = ac97_smoke_pan;
    BIND("ac97_smoke_pan", p_ac97_pan, 0);
    void (*p_opl_smoke)(void) = opl_smoke;
    BIND("opl_smoke", p_opl_smoke, 0);
    void (*p_audiotest_all)(void) = audiotest_all;
    BIND("audiotest_all", p_audiotest_all, 0);

    /* AC97 driver control (init / DMA arm / stop / volume / sleep) */
    int (*p_ac97_init)(void) = ac97_init;
    BIND_T("ac97_init", p_ac97_init, 0, TYPE_INT);
    void (*p_ac97_start)(void) = ac97_start;
    BIND("ac97_start", p_ac97_start, 0);
    void (*p_ac97_stop)(void) = ac97_stop;
    BIND("ac97_stop", p_ac97_stop, 0);
    void (*p_ac97_setvol)(uint8_t) = ac97_set_master_volume;
    BIND("ac97_set_master_volume", p_ac97_setvol, 1);
    void (*p_ac97_setpcm)(uint8_t) = ac97_set_pcm_volume;
    BIND("ac97_set_pcm_volume", p_ac97_setpcm, 1);
    uint8_t (*p_ac97_getmaster)(void) = ac97_get_master_volume;
    BIND_T("ac97_get_master_volume", p_ac97_getmaster, 0, TYPE_INT);
    uint8_t (*p_ac97_getpcm)(void) = ac97_get_pcm_volume;
    BIND_T("ac97_get_pcm_volume", p_ac97_getpcm, 0, TYPE_INT);
    void (*p_ac97_sleep)(uint32_t) = ac97_tsc_sleep_ms;
    BIND("ac97_tsc_sleep_ms", p_ac97_sleep, 1);

    /* MIDI / OPL3 synth (Doom MUS-style) */
    int (*p_midiopl_init)(const uint8_t *, uint32_t) = midiopl_init;
    BIND_T("midiopl_init", p_midiopl_init, 2, TYPE_INT);
    void (*p_midiopl_reset)(void) = midiopl_reset;
    BIND("midiopl_reset", p_midiopl_reset, 0);
    void (*p_midiopl_feed)(const uint8_t *, uint32_t) = midiopl_feed;
    BIND("midiopl_feed", p_midiopl_feed, 2);
    void (*p_midiopl_render)(int16_t *, uint32_t) = midiopl_render;
    BIND("midiopl_render", p_midiopl_render, 2);
    void (*p_midiopl_setvol)(uint8_t) = midiopl_set_volume;
    BIND("midiopl_set_volume", p_midiopl_setvol, 1);

    /* PCM mixer (16 slots, s16 stereo @ 22050 Hz) */
    int (*p_mixer_init)(void) = mixer_init;
    BIND_T("mixer_init", p_mixer_init, 0, TYPE_INT);
    int (*p_mixer_play)(int, const int16_t *, uint32_t, uint8_t, uint8_t, uint8_t, uint8_t) =
        mixer_play;
    BIND_T("mixer_play", p_mixer_play, 7, TYPE_INT);
    void (*p_mixer_stop)(int) = mixer_stop;
    BIND("mixer_stop", p_mixer_stop, 1);
    int (*p_mixer_active)(int) = mixer_active;
    BIND_T("mixer_active", p_mixer_active, 1, TYPE_INT);
    void (*p_mixer_setvol)(int, uint8_t, uint8_t) = mixer_set_volume;
    BIND("mixer_set_volume", p_mixer_setvol, 3);
    void (*p_mixer_fill)(int16_t *, uint32_t) = mixer_fill;
    BIND("mixer_fill", p_mixer_fill, 2);

    /* dglibc smoke test */
    int (*p_dglibc_test)(void) = dglibc_test_main;
    BIND_T("dglibc_test_main", p_dglibc_test, 0, TYPE_INT);

#undef BIND
#undef BIND_T
#undef BIND_RETAINED
#undef BIND_VARIADIC
#undef BIND_FIXED
#undef BIND_SIGNATURE
#undef BIND_LEGACY_VOID
#undef BIND_LEGACY_RESULT
}

/* Source File / Preprocessor Helpers */

#define CC_PP_MAX_OUTPUT (1024u * 1024u)
#define CC_PP_MAX_MACROS 128
#define CC_PP_MAX_MACRO_VALUE 256
#define CC_PP_MAX_INCLUDE_DEPTH 8
#define CC_PP_MAX_PATH 256
#define CC_PP_MAX_COND_DEPTH 32
#define CC_PP_MAX_EXE_FUNCS 128
#define CC_PP_MAX_SEEN_FILES 64

static char cc_pp_seen_files_storage[CC_PP_MAX_SEEN_FILES][CC_PP_MAX_PATH];

typedef struct {
    char name[CC_MAX_IDENT];
    char value[CC_PP_MAX_MACRO_VALUE];
} cc_pp_macro_t;

typedef struct {
    cc_pp_macro_t macros[CC_PP_MAX_MACROS];
    int macro_count;

    int active;
    int cond_depth;
    int cond_parent[CC_PP_MAX_COND_DEPTH];
    int cond_seen_else[CC_PP_MAX_COND_DEPTH];

    char *out;
    uint32_t out_len;
    uint32_t out_cap;

    int error;
    const char *error_msg;

    int jit_mode;
    int exe_depth;
    int exe_skipped;
    int exe_func_counter;

    char *seen_files;
    int seen_count;
} cc_pp_state_t;

static int cc_pp_is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int cc_pp_is_alpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int cc_pp_is_alnum(char c) {
    return cc_pp_is_alpha(c) || (c >= '0' && c <= '9');
}

static int cc_pp_word_eq(const char *start, const char *end, const char *word) {
    int i = 0;
    while (start + i < end && word[i]) {
        if (start[i] != word[i])
            return 0;
        i++;
    }
    return (start + i == end) && (word[i] == '\0');
}

static void cc_pp_set_error(cc_pp_state_t *pp, const char *msg) {
    if (pp->error)
        return;
    pp->error = 1;
    pp->error_msg = msg;
}

static void cc_pp_append_char(cc_pp_state_t *pp, char c) {
    if (pp->error)
        return;
    if (pp->out_len + 1u >= pp->out_cap) {
        cc_pp_set_error(pp, "expanded source too large");
        return;
    }
    pp->out[pp->out_len++] = c;
}

static void cc_pp_append_range(cc_pp_state_t *pp, const char *start, const char *end) {
    const char *p = start;
    while (!pp->error && p < end) {
        cc_pp_append_char(pp, *p++);
    }
}

static void cc_pp_append_text(cc_pp_state_t *pp, const char *s) {
    while (!pp->error && *s) {
        cc_pp_append_char(pp, *s++);
    }
}

static void cc_pp_append_uint_dec(cc_pp_state_t *pp, uint32_t v) {
    char buf[16];
    int i = 0;
    if (v == 0) {
        cc_pp_append_char(pp, '0');
        return;
    }
    while (v > 0 && i < (int)(sizeof(buf) - 1)) {
        buf[i++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (i > 0) {
        cc_pp_append_char(pp, buf[--i]);
    }
}

static const char *cc_pp_exe_body_end(const char *start, const char *end, int *depth) {
    const char *p = start;
    int in_str = 0;
    char q = '\0';
    while (p < end) {
        if (!in_str && *p == '/' && (p + 1) < end && p[1] == '/') {
            break;
        }
        if (!in_str && (*p == '"' || *p == '\'')) {
            in_str = 1;
            q = *p;
            p++;
            continue;
        }
        if (in_str) {
            if (*p == '\\' && (p + 1) < end) {
                p += 2;
                continue;
            }
            if (*p == q) {
                in_str = 0;
            }
            p++;
            continue;
        }
        if (*p == '{') {
            (*depth)++;
        } else if (*p == '}') {
            (*depth)--;
            if (*depth == 0)
                return p + 1;
        }
        p++;
    }
    return end;
}

static char *cc_read_source(const char *path, int allow_empty) {
    vfs_stat_t st;
    if (vfs_stat(path, &st) < 0) {
        print("CupidC: cannot stat ");
        print(path);
        print("\n");
        return NULL;
    }

    uint32_t size = st.size;
    if ((!allow_empty && size == 0) || size > 256 * 1024) {
        print("CupidC: file too large or empty\n");
        return NULL;
    }

    char *source = kmalloc(size + 1);
    if (!source) {
        print("CupidC: out of memory\n");
        return NULL;
    }

    if (vfs_read_all(path, source, size) != (int)size) {
        kfree(source);
        print("CupidC: could not read complete source\n");
        return NULL;
    }
    source[size] = '\0';
    if (strlen(source) != size) {
        kfree(source);
        print("CupidC: source contains a null byte\n");
        return NULL;
    }
    return source;
}

static int cc_pp_find_macro(cc_pp_state_t *pp, const char *name) {
    int i;
    for (i = 0; i < pp->macro_count; i++) {
        if (strcmp(pp->macros[i].name, name) == 0)
            return i;
    }
    return -1;
}

static void cc_pp_set_macro(cc_pp_state_t *pp, const char *name, const char *value) {
    int idx = cc_pp_find_macro(pp, name);
    if (idx < 0) {
        if (pp->macro_count >= CC_PP_MAX_MACROS) {
            cc_pp_set_error(pp, "too many #define macros");
            return;
        }
        idx = pp->macro_count++;
    }

    strncpy(pp->macros[idx].name, name, CC_MAX_IDENT - 1);
    pp->macros[idx].name[CC_MAX_IDENT - 1] = '\0';
    strncpy(pp->macros[idx].value, value, CC_PP_MAX_MACRO_VALUE - 1);
    pp->macros[idx].value[CC_PP_MAX_MACRO_VALUE - 1] = '\0';
}

/* Replace comments before interpreting directives, including skipped branches.
 * Keep newlines so parser diagnostics still refer to the source file. */
static void cc_pp_remove_comments(cc_pp_state_t *pp, char *source) {
    char *read = source;
    char *out = source;
    while (*read) {
        if (*read == '"' || *read == '\'') {
            char quote = *read;
            *out++ = *read++;
            while (*read) {
                char ch = *read++;
                *out++ = ch;
                if (ch == '\\' && *read)
                    *out++ = *read++;
                else if (ch == quote || ch == '\n')
                    break;
            }
        } else if (read[0] == '/' && read[1] == '/') {
            *out++ = ' ';
            read += 2;
            while (*read && *read != '\n')
                read++;
        } else if (read[0] == '/' && read[1] == '*') {
            *out++ = ' ';
            read += 2;
            while (*read && (read[0] != '*' || read[1] != '/')) {
                if (*read == '\n')
                    *out++ = '\n';
                read++;
            }
            if (!*read) {
                cc_pp_set_error(pp, "unterminated block comment");
                break;
            }
            read += 2;
        } else {
            *out++ = *read++;
        }
    }
    *out = '\0';
}

static int cc_pp_macro_operand(const char *p, const char *end, char *name) {
    if (p == end || !cc_pp_is_alpha(*p))
        return 0;
    const char *start = p++;
    while (p < end && cc_pp_is_alnum(*p))
        p++;
    size_t length = (size_t)(p - start);
    while (p < end && cc_pp_is_space(*p))
        p++;
    if (length >= CC_MAX_IDENT || p != end)
        return 0;
    memcpy(name, start, length);
    name[length] = '\0';
    return 1;
}

static void cc_pp_undef_macro(cc_pp_state_t *pp, const char *p, const char *end) {
    char name[CC_MAX_IDENT];
    if (!cc_pp_macro_operand(p, end, name)) {
        cc_pp_set_error(pp, "#undef requires one macro name");
        return;
    }
    int idx = cc_pp_find_macro(pp, name);
    if (idx >= 0) {
        pp->macro_count--;
        if (idx != pp->macro_count)
            pp->macros[idx] = pp->macros[pp->macro_count];
    }
}

static int cc_pp_resolve_include(const char *base_path, const char *inc_path, size_t inc_len,
                                 char *out_path) {
    const char *slash = inc_path[0] == '/' ? NULL : strrchr(base_path, '/');
    size_t dir_len = slash ? (size_t)(slash - base_path + 1) : 0;
    if (inc_len >= CC_PP_MAX_PATH || dir_len >= CC_PP_MAX_PATH - inc_len)
        return 0;
    memcpy(out_path, base_path, dir_len);
    memcpy(out_path + dir_len, inc_path, inc_len);
    out_path[dir_len + inc_len] = '\0';
    return 1;
}

static void cc_pp_expand_line(cc_pp_state_t *pp, const char *line_start, const char *line_end) {
    const char *p = line_start;
    while (!pp->error && p < line_end) {
        if (*p == '"' || *p == '\'') {
            char q = *p;
            cc_pp_append_char(pp, *p++);
            while (!pp->error && p < line_end) {
                char c = *p++;
                cc_pp_append_char(pp, c);
                if (c == '\\' && p < line_end) {
                    cc_pp_append_char(pp, *p++);
                    continue;
                }
                if (c == q)
                    break;
            }
            continue;
        }

        if (cc_pp_is_alpha(*p)) {
            char ident[CC_MAX_IDENT];
            int len = 0;
            const char *id_start = p;
            while (p < line_end && cc_pp_is_alnum(*p)) {
                if (len < CC_MAX_IDENT - 1)
                    ident[len++] = *p;
                p++;
            }
            ident[len] = '\0';

            int mi = cc_pp_find_macro(pp, ident);
            if (mi >= 0) {
                const char *val = pp->macros[mi].value;
                while (!pp->error && *val) {
                    cc_pp_append_char(pp, *val++);
                }
            } else {
                cc_pp_append_range(pp, id_start, p);
            }
            continue;
        }

        cc_pp_append_char(pp, *p++);
    }
}

static void cc_pp_exe_line(cc_pp_state_t *pp, const char *start, const char *end) {
    const char *body_end = cc_pp_exe_body_end(start, end, &pp->exe_depth);
    cc_pp_expand_line(pp, pp->jit_mode ? start : body_end, end);
}

static int cc_pp_file_seen(cc_pp_state_t *pp, const char *path);
static void cc_pp_add_seen(cc_pp_state_t *pp, const char *path);
static void cc_pp_process_file(cc_pp_state_t *pp, const char *path, int depth);

static int cc_pp_file_seen(cc_pp_state_t *pp, const char *path) {
    int i;
    for (i = 0; i < pp->seen_count; i++) {
        const char *a = pp->seen_files + (i * CC_PP_MAX_PATH);
        const char *b = path;
        while (*a && *b && *a == *b) {
            a++;
            b++;
        }
        if (*a == '\0' && *b == '\0')
            return 1;
    }
    return 0;
}

static void cc_pp_add_seen(cc_pp_state_t *pp, const char *path) {
    int i;
    char *slot;
    if (pp->seen_count >= CC_PP_MAX_SEEN_FILES)
        return;
    if (cc_pp_file_seen(pp, path))
        return;
    slot = pp->seen_files + (pp->seen_count * CC_PP_MAX_PATH);
    i = 0;
    while (path[i] && i < 255) {
        slot[i] = path[i];
        i++;
    }
    slot[i] = '\0';
    pp->seen_count++;
}

static void cc_pp_handle_directive(cc_pp_state_t *pp, const char *cur_path, const char *line_start,
                                   const char *line_end, int depth, int file_cond_depth) {
    const char *p = line_start;
    while (p < line_end && cc_pp_is_space(*p))
        p++;
    if (p >= line_end || *p != '#')
        return;
    p++; /* consume '#' */

    while (p < line_end && cc_pp_is_space(*p))
        p++;

    const char *kw_start = p;
    while (p < line_end && cc_pp_is_alpha(*p))
        p++;
    const char *kw_end = p;

    while (p < line_end && cc_pp_is_space(*p))
        p++;

    if (cc_pp_word_eq(kw_start, kw_end, "include")) {
        if (!pp->active)
            return;
        if (p >= line_end || *p != '"') {
            cc_pp_set_error(pp, "malformed #include (expected one quoted path)");
            return;
        }
        const char *inc_path = ++p;
        while (p < line_end && *p != '"')
            p++;
        if (p == line_end || p == inc_path) {
            cc_pp_set_error(pp, "malformed #include (expected one quoted path)");
            return;
        }
        size_t inc_len = (size_t)(p - inc_path);
        p++;
        while (p < line_end && cc_pp_is_space(*p))
            p++;
        if (p != line_end) {
            cc_pp_set_error(pp, "malformed #include (expected one quoted path)");
            return;
        }
        char resolved[CC_PP_MAX_PATH];
        if (!cc_pp_resolve_include(cur_path, inc_path, inc_len, resolved)) {
            cc_pp_set_error(pp, "#include path is too long");
            return;
        }
        if (cc_pp_file_seen(pp, resolved))
            return;
        cc_pp_process_file(pp, resolved, depth + 1);
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "pragma")) {
        const char *kw2_start;
        const char *kw2_end;
        if (!pp->active)
            return;
        while (p < line_end && cc_pp_is_space(*p))
            p++;
        kw2_start = p;
        while (p < line_end && cc_pp_is_alpha(*p))
            p++;
        kw2_end = p;
        if (cc_pp_word_eq(kw2_start, kw2_end, "once")) {
            cc_pp_add_seen(pp, cur_path);
        }
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "undef")) {
        if (pp->active)
            cc_pp_undef_macro(pp, p, line_end);
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "define")) {
        if (!pp->active)
            return;

        if (p >= line_end || !cc_pp_is_alpha(*p)) {
            cc_pp_set_error(pp, "malformed #define");
            return;
        }

        char name[CC_MAX_IDENT];
        int ni = 0;
        while (p < line_end && cc_pp_is_alnum(*p)) {
            if (ni < CC_MAX_IDENT - 1)
                name[ni++] = *p;
            p++;
        }
        name[ni] = '\0';

        if (p < line_end && *p == '(') {
            /* Function-like macros are not yet supported. */
            return;
        }

        while (p < line_end && cc_pp_is_space(*p))
            p++;

        const char *val_start = p;
        const char *val_end = line_end;
        while (val_end > val_start && cc_pp_is_space(*(val_end - 1)))
            val_end--;

        char value[CC_PP_MAX_MACRO_VALUE];
        int vi = 0;
        while (val_start < val_end && vi < CC_PP_MAX_MACRO_VALUE - 1) {
            value[vi++] = *val_start++;
        }
        value[vi] = '\0';
        cc_pp_set_macro(pp, name, value);
        return;
    }

    int ifdef = cc_pp_word_eq(kw_start, kw_end, "ifdef");
    if (ifdef || cc_pp_word_eq(kw_start, kw_end, "ifndef")) {
        if (pp->cond_depth >= CC_PP_MAX_COND_DEPTH) {
            cc_pp_set_error(pp, "preprocessor nesting too deep");
            return;
        }
        char name[CC_MAX_IDENT];
        if (!cc_pp_macro_operand(p, line_end, name)) {
            cc_pp_set_error(pp, ifdef ? "#ifdef requires one macro name" : "#ifndef requires one macro name");
            return;
        }
        int defined = cc_pp_find_macro(pp, name) >= 0;
        pp->cond_parent[pp->cond_depth] = pp->active;
        pp->cond_seen_else[pp->cond_depth] = 0;
        pp->active = pp->active && (ifdef ? defined : !defined);
        pp->cond_depth++;
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "else")) {
        if (pp->cond_depth == file_cond_depth) {
            cc_pp_set_error(pp, "unmatched #else");
            return;
        }
        if (p != line_end) {
            cc_pp_set_error(pp, "#else takes no operands");
            return;
        }
        int idx = pp->cond_depth - 1;
        if (pp->cond_seen_else[idx]) {
            cc_pp_set_error(pp, "duplicate #else");
            return;
        }
        pp->active = pp->cond_parent[idx] && !pp->active;
        pp->cond_seen_else[idx] = 1;
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "endif")) {
        if (pp->cond_depth == file_cond_depth) {
            cc_pp_set_error(pp, "unmatched #endif");
            return;
        }
        if (p != line_end) {
            cc_pp_set_error(pp, "#endif takes no operands");
            return;
        }
        pp->cond_depth--;
        pp->active = pp->cond_parent[pp->cond_depth];
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "exe")) {
        if (!pp->active)
            return;

        while (p < line_end && cc_pp_is_space(*p))
            p++;
        if (p >= line_end || *p != '{') {
            cc_pp_set_error(pp, "malformed #exe (expected '{')");
            return;
        }

        if (pp->jit_mode) {
            int exe_id;
            if (pp->exe_func_counter >= CC_PP_MAX_EXE_FUNCS) {
                cc_pp_set_error(pp, "too many #exe blocks");
                return;
            }
            exe_id = pp->exe_func_counter++;

            cc_pp_append_text(pp, "void __cc_exe_");
            cc_pp_append_uint_dec(pp, (uint32_t)exe_id);
            cc_pp_append_text(pp, "(void) ");
        } else {
            pp->exe_skipped = 1;
        }
        cc_pp_exe_line(pp, p, line_end);
        return;
    }
}

static void cc_pp_process_file(cc_pp_state_t *pp, const char *path, int depth) {
    if (pp->error)
        return;
    if (depth > CC_PP_MAX_INCLUDE_DEPTH) {
        cc_pp_set_error(pp, "include depth exceeded");
        return;
    }

    char *source = cc_read_source(path, depth > 0);
    if (!source) {
        cc_pp_set_error(pp, "cannot read source/include file");
        return;
    }

    cc_pp_remove_comments(pp, source);
    int file_cond_depth = pp->cond_depth;
    const char *p = source;
    while (!pp->error && *p) {
        const char *line_start = p;
        while (*p && *p != '\n')
            p++;
        const char *line_end = p;

        if (pp->exe_depth > 0) {
            cc_pp_exe_line(pp, line_start, line_end);
        } else {
            const char *s = line_start;
            while (s < line_end && cc_pp_is_space(*s))
                s++;

            if (s < line_end && *s == '#') {
                cc_pp_handle_directive(pp, path, line_start, line_end, depth, file_cond_depth);
            } else if (pp->active) {
                cc_pp_expand_line(pp, line_start, line_end);
            }
        }

        if (*p == '\n') {
            cc_pp_append_char(pp, '\n');
            p++;
        }
    }

    if (pp->exe_depth > 0)
        cc_pp_set_error(pp, "unterminated #exe block");
    if (pp->cond_depth != file_cond_depth)
        cc_pp_set_error(pp, "unterminated #ifdef/#ifndef block");
    kfree(source);
}

static char *cc_preprocess_source(const char *path, int jit_mode) {
    cc_pp_state_t pp;
    memset(&pp, 0, sizeof(pp));
    pp.seen_count = 0;
    pp.active = 1;
    pp.jit_mode = jit_mode;
    pp.out_cap = CC_PP_MAX_OUTPUT;
    pp.out = kmalloc(pp.out_cap);
    if (!pp.out) {
        print("CupidC: out of memory for preprocessor\n");
        return NULL;
    }

    pp.seen_files = (char *)cc_pp_seen_files_storage;

    cc_pp_process_file(&pp, path, 0);

    if (!pp.error) {
        cc_pp_append_char(&pp, '\0');
    }

    if (!pp.error && pp.exe_skipped) {
        print("CupidC: warning: #exe blocks skipped in AOT mode\n");
    }

    if (pp.error) {
        print("CupidC preprocess error");
        if (pp.error_msg) {
            print(": ");
            print(pp.error_msg);
        }
        print("\n");
        kfree(pp.out);
        return NULL;
    }

    return pp.out;
}

/* Compiler State Initialization */

_Static_assert(CC_JIT_CODE_BASE == CUPIDC_JIT_ARENA_START &&
                   CC_JIT_CODE_BASE + CC_MAX_CODE == CC_JIT_DATA_BASE &&
                   CC_JIT_DATA_BASE + CC_MAX_DATA == CUPIDC_JIT_ARENA_END,
               "CupidC JIT buffers must fill their reserved arena");
_Static_assert(CC_AOT_CODE_BASE == CUPIDC_EXEC_ARENA_START &&
                   CC_AOT_CODE_BASE + CC_MAX_CODE == CC_AOT_DATA_BASE &&
                   CC_AOT_DATA_BASE + CC_MAX_DATA == CUPIDC_EXEC_ARENA_END,
               "CupidC ELF buffers must fill the saved image arena");

static void *cc_allocate_scratch(size_t bytes) {
    return kmalloc(bytes);
}

static int cc_init_state(cc_state_t *cc, int jit_mode) {
    memset(cc, 0, sizeof(*cc));

    cc->jit_mode = jit_mode;
    cc->error = 0;
    cc->has_entry = 0;
    cc->patch_count = 0;
    cc->control_depth = 0;
    cc->statement_depth = 0;
    cc->allocate_scratch = cc_allocate_scratch;
    cc->release_scratch = kfree;
    cc->local_offset = 0;

    /* Allocate code and data buffers */
    cc->code = kmalloc(CC_MAX_CODE);
    cc->data = kmalloc(CC_MAX_DATA);

    if (!cc->code || !cc->data) {
        if (cc->code)
            kfree(cc->code);
        if (cc->data)
            kfree(cc->data);
        print("CupidC: out of memory for compiler buffers\n");
        return -1;
    }

    memset(cc->code, 0, CC_MAX_CODE);
    memset(cc->data, 0, CC_MAX_DATA);

    cc->code_pos = 0;
    cc->data_pos = 0;

    if (jit_mode) {
        /* JIT: code will be copied to executable region before running */
        cc->code_base = CC_JIT_CODE_BASE;
        cc->data_base = CC_JIT_DATA_BASE;
    } else {
        /* AOT: separate code and data regions so addresses are correct */
        cc->code_base = CC_AOT_CODE_BASE;
        cc->data_base = CC_AOT_DATA_BASE;
    }

    /* Initialize symbol table */
    cc_sym_init(cc);
    cc->struct_count = 0;

    /* Register kernel bindings */
    cc_register_kernel_bindings(cc);

    return 0;
}

static void cc_cleanup_state(cc_state_t *cc) {
    if (cc->code)
        kfree(cc->code);
    if (cc->data)
        kfree(cc->data);
    cc->code = NULL;
    cc->data = NULL;
}

static void repl_free_state(void) {
    if (repl_state.cc) {
        cc_cleanup_state(repl_state.cc);
        kfree(repl_state.cc);
        repl_state.cc = NULL;
    }
    repl_state.active = 0;
    repl_state.last_answer_valid = 0;
    repl_state.last_answer = 0;
    repl_state.last_eval_ms = 0;
    repl_state.last_result_is_void = 0;
    repl_state.new_answer = 0;
    repl_state.code_committed = 0;
    repl_state.data_committed = 0;
    repl_state.sym_committed = 0;
    repl_state.struct_committed = 0;
    repl_state.typedef_committed = 0;
    repl_state.patch_committed = 0;
    repl_state.stmt_count = 0;
}

static void repl_store_ans_value(int32_t value) {
    cc_symbol_t *ans_sym;
    uint32_t addr_off;
    uint32_t uvalue;

    if (!repl_state.cc)
        return;

    ans_sym = cc_sym_find(repl_state.cc, "ans");
    if (!ans_sym || ans_sym->kind != SYM_GLOBAL)
        return;

    addr_off = ans_sym->address - repl_state.cc->data_base;
    if (addr_off + 4 > CC_MAX_DATA)
        return;

    uvalue = (uint32_t)value;
    repl_state.cc->data[addr_off] = (uint8_t)(uvalue & 0xFF);
    repl_state.cc->data[addr_off + 1] = (uint8_t)((uvalue >> 8) & 0xFF);
    repl_state.cc->data[addr_off + 2] = (uint8_t)((uvalue >> 16) & 0xFF);
    repl_state.cc->data[addr_off + 3] = (uint8_t)((uvalue >> 24) & 0xFF);
}

static int repl_bootstrap(void) {
    cc_symbol_t *ans_sym;

    if (repl_state.active && repl_state.cc)
        return 0;

    if (repl_state.cc)
        repl_free_state();

    repl_state.cc = kmalloc(sizeof(cc_state_t));
    if (!repl_state.cc) {
        print("CupidC REPL: out of memory for compiler state\n");
        return -1;
    }

    if (cc_init_state(repl_state.cc, 1) < 0) {
        kfree(repl_state.cc);
        repl_state.cc = NULL;
        return -1;
    }

    ans_sym = cc_sym_add(repl_state.cc, "ans", SYM_GLOBAL, TYPE_INT);
    if (!ans_sym || repl_state.cc->data_pos + 4 > CC_MAX_DATA) {
        print("CupidC REPL: failed to initialize ans\n");
        repl_free_state();
        return -1;
    }
    ans_sym->address = repl_state.cc->data_base + repl_state.cc->data_pos;
    memset(repl_state.cc->data + repl_state.cc->data_pos, 0, 4);
    repl_state.cc->data_pos += 4;

    repl_state.code_committed = repl_state.cc->code_pos;
    repl_state.data_committed = repl_state.cc->data_pos;
    repl_state.sym_committed = repl_state.cc->sym_count;
    cc_repl_checkpoint_structs(&repl_state);
    repl_state.typedef_committed = repl_state.cc->typedef_count;
    repl_state.raw_function_pointer_signature_committed =
        repl_state.cc->raw_function_pointer_signature_count;
    repl_state.patch_committed = repl_state.cc->patch_count;
    repl_state.last_answer_valid = 0;
    repl_state.last_answer = 0;
    repl_state.last_eval_ms = 0;
    repl_state.last_result_is_void = 0;
    repl_state.new_answer = 0;
    repl_state.active = 1;
    repl_state.stmt_count = 0;
    repl_store_ans_value(0);
    return 0;
}

static void repl_restore_committed_state(void) {
    if (!repl_state.cc)
        return;

    repl_state.cc->code_pos = repl_state.code_committed;
    repl_state.cc->data_pos = repl_state.data_committed;
    repl_state.cc->sym_count = repl_state.sym_committed;
    cc_repl_restore_structs(&repl_state);
    repl_state.cc->typedef_count = repl_state.typedef_committed;
    repl_state.cc->raw_function_pointer_signature_count =
        repl_state.raw_function_pointer_signature_committed;
    repl_state.cc->patch_count = repl_state.patch_committed;
    repl_state.cc->has_entry = 0;
    repl_state.cc->entry_offset = 0;
    repl_state.cc->local_offset = 0;
    repl_state.cc->max_local_offset = 0;
    repl_state.cc->param_count = 0;
    repl_state.cc->control_depth = 0;
    repl_state.cc->statement_depth = 0;
    repl_state.cc->error = 0;
    repl_state.cc->error_msg[0] = '\0';
}

static void repl_commit_state(void) {
    if (!repl_state.cc)
        return;

    repl_state.code_committed = repl_state.cc->code_pos;
    repl_state.data_committed = repl_state.cc->data_pos;
    repl_state.sym_committed = repl_state.cc->sym_count;
    cc_repl_checkpoint_structs(&repl_state);
    repl_state.typedef_committed = repl_state.cc->typedef_count;
    repl_state.raw_function_pointer_signature_committed =
        repl_state.cc->raw_function_pointer_signature_count;
    repl_state.patch_committed = repl_state.cc->patch_count;
}

static int repl_has_unresolved_new_patches(cc_state_t *cc, int patch_start) {
    int i;

    if (!cc)
        return 0;

    for (i = patch_start; i < cc->patch_count; i++) {
        cc_patch_t *p = &cc->patches[i];
        cc_symbol_t *sym = cc_sym_find(cc, p->name);
        if (!sym)
            return 1;
        if (sym->kind == SYM_FUNC && sym->is_defined)
            continue;
        if (sym->kind == SYM_KERNEL)
            continue;
        return 1;
    }

    return 0;
}

static int repl_copy_source(const char *line, char **out_src) {
    size_t len = strlen(line);
    size_t out_len = len + 1u;
    char *src = kmalloc(out_len);
    if (!src)
        return -1;

    memcpy(src, line, len);
    src[len] = '\0';
    *out_src = src;
    return 0;
}

void repl_init(void) {
    (void)repl_bootstrap();
}

void repl_reset(void) {
    repl_free_state();
    (void)repl_bootstrap();
}

int repl_consume_prompt_result(int32_t *value, int *has_value, uint32_t *elapsed_ms) {
    if (!repl_state.new_answer)
        return 0;

    if (value)
        *value = repl_state.last_answer;
    if (has_value)
        *has_value = repl_state.last_answer_valid && !repl_state.last_result_is_void;
    if (elapsed_ms)
        *elapsed_ms = repl_state.last_eval_ms;
    repl_state.new_answer = 0;
    return 1;
}

int repl_eval(const char *line) {
    uint32_t snapshot_last_eval_ms = repl_state.last_eval_ms;
    int snapshot_last_result_is_void = repl_state.last_result_is_void;
    int snapshot_new_answer = repl_state.new_answer;

    if (!line || line[0] == '\0')
        return -1;

    if (repl_bootstrap() < 0)
        return -1;

    char *source = NULL;
    if (repl_copy_source(line, &source) < 0)
        return -1;

    cc_state_t *cc = repl_state.cc;
    uint32_t snapshot_code = repl_state.code_committed;
    uint32_t snapshot_data = repl_state.data_committed;
    int snapshot_sym = repl_state.sym_committed;
    int snapshot_struct = repl_state.struct_committed;
    int snapshot_typedef = repl_state.typedef_committed;
    int snapshot_raw_function_pointer_signature =
        repl_state.raw_function_pointer_signature_committed;
    int snapshot_patch = repl_state.patch_committed;
    int snapshot_last_answer = repl_state.last_answer;
    int snapshot_last_answer_valid = repl_state.last_answer_valid;

    cc->error = 0;
    cc->error_msg[0] = '\0';
    cc->has_entry = 0;
    cc->entry_offset = 0;
    cc->local_offset = 0;
    cc->max_local_offset = 0;
    cc->param_count = 0;
    cc->control_depth = 0;
    cc->statement_depth = 0;

    cc_lex_init(cc, source);
    int is_expr = 0;
    cc_parse_repl_line(cc, &is_expr);

    if (cc->error) {
        repl_state.code_committed = snapshot_code;
        repl_state.data_committed = snapshot_data;
        repl_state.sym_committed = snapshot_sym;
        repl_state.struct_committed = snapshot_struct;
        repl_state.typedef_committed = snapshot_typedef;
        repl_state.raw_function_pointer_signature_committed =
            snapshot_raw_function_pointer_signature;
        repl_state.patch_committed = snapshot_patch;
        repl_state.last_answer = snapshot_last_answer;
        repl_state.last_answer_valid = snapshot_last_answer_valid;
        repl_state.last_eval_ms = snapshot_last_eval_ms;
        repl_state.last_result_is_void = snapshot_last_result_is_void;
        repl_state.new_answer = snapshot_new_answer;
        repl_restore_committed_state();
        kfree(source);
        return -1;
    }

    if (!cc->has_entry) {
        repl_commit_state();
        kfree(source);
        return 0;
    }

    if (repl_has_unresolved_new_patches(cc, snapshot_patch)) {
        repl_state.code_committed = snapshot_code;
        repl_state.data_committed = snapshot_data;
        repl_state.sym_committed = snapshot_sym;
        repl_state.struct_committed = snapshot_struct;
        repl_state.typedef_committed = snapshot_typedef;
        repl_state.raw_function_pointer_signature_committed =
            snapshot_raw_function_pointer_signature;
        repl_state.patch_committed = snapshot_patch;
        repl_state.last_answer = snapshot_last_answer;
        repl_state.last_answer_valid = snapshot_last_answer_valid;
        repl_state.last_eval_ms = snapshot_last_eval_ms;
        repl_state.last_result_is_void = snapshot_last_result_is_void;
        repl_state.new_answer = snapshot_new_answer;
        repl_restore_committed_state();
        kfree(source);
        return -1;
    }

    if (cc->code_pos > CC_MAX_CODE || cc->data_pos > CC_MAX_DATA) {
        repl_state.code_committed = snapshot_code;
        repl_state.data_committed = snapshot_data;
        repl_state.sym_committed = snapshot_sym;
        repl_state.struct_committed = snapshot_struct;
        repl_state.typedef_committed = snapshot_typedef;
        repl_state.raw_function_pointer_signature_committed =
            snapshot_raw_function_pointer_signature;
        repl_state.patch_committed = snapshot_patch;
        repl_state.last_answer = snapshot_last_answer;
        repl_state.last_answer_valid = snapshot_last_answer_valid;
        repl_state.last_eval_ms = snapshot_last_eval_ms;
        repl_state.last_result_is_void = snapshot_last_result_is_void;
        repl_state.new_answer = snapshot_new_answer;
        repl_restore_committed_state();
        kfree(source);
        return -1;
    }

    if (!shell_jit_program_start("repl")) {
        repl_state.code_committed = snapshot_code;
        repl_state.data_committed = snapshot_data;
        repl_state.sym_committed = snapshot_sym;
        repl_state.struct_committed = snapshot_struct;
        repl_state.typedef_committed = snapshot_typedef;
        repl_state.raw_function_pointer_signature_committed =
            snapshot_raw_function_pointer_signature;
        repl_state.patch_committed = snapshot_patch;
        repl_state.last_answer = snapshot_last_answer;
        repl_state.last_answer_valid = snapshot_last_answer_valid;
        repl_state.last_eval_ms = snapshot_last_eval_ms;
        repl_state.last_result_is_void = snapshot_last_result_is_void;
        repl_state.new_answer = snapshot_new_answer;
        repl_restore_committed_state();
        kfree(source);
        return -1;
    }

    memcpy((void *)CC_JIT_CODE_BASE, cc->code, cc->code_pos);
    memcpy((void *)CC_JIT_DATA_BASE, cc->data, cc->data_pos);

    {
        uint32_t entry_addr = CC_JIT_CODE_BASE + cc->entry_offset;
        int32_t (*entry_fn)(void);
        uint32_t start_ms;
        uint32_t end_ms;
        memcpy(&entry_fn, &entry_addr, sizeof(entry_fn));
        start_ms = timer_get_uptime_ms();
        int32_t result = entry_fn();
        end_ms = timer_get_uptime_ms();
        shell_jit_program_end();

        if (is_expr) {
            repl_state.last_answer = result;
            repl_state.last_answer_valid = 1;
            repl_state.last_result_is_void = 0;
            repl_store_ans_value(result);
        } else {
            repl_state.last_answer = 0;
            repl_state.last_answer_valid = 0;
            repl_state.last_result_is_void = 1;
            repl_store_ans_value(0);
        }
        repl_state.last_eval_ms = end_ms - start_ms;
        repl_state.new_answer = 1;
    }

    repl_commit_state();

    kfree(source);
    return 0;
}

static int cc_name_starts_with(const char *s, const char *prefix) {
    int i = 0;
    while (prefix[i]) {
        if (s[i] != prefix[i])
            return 0;
        i++;
    }
    return 1;
}

/* JIT Mode - Compile and Execute */

int cupidc_jit_status(const char *path) {
    serial_printf("[cupidc] JIT compile: %s\n", path);

    /* Read and preprocess source file */
    serial_printf("[cupidc] preprocess begin\n");
    char *source = cc_preprocess_source(path, 1);
    if (!source) {
        serial_printf("[cupidc] preprocess failed\n");
        return -1;
    }
    serial_printf("[cupidc] preprocess done\n");

    /* Heap-allocate compiler state (~24KB - too large for stack) */
    cc_state_t *cc = kmalloc(sizeof(cc_state_t));
    if (!cc) {
        print("CupidC: out of memory for compiler state\n");
        kfree(source);
        return -1;
    }
    if (cc_init_state(cc, 1) < 0) {
        kfree(cc);
        kfree(source);
        return -1;
    }

    /* Lex + parse + generate code */
    serial_printf("[cupidc] parse begin\n");
    cc_lex_init(cc, source);
    cc_parse_program(cc);
    serial_printf("[cupidc] parse end\n");

    if (cc->error) {
        serial_printf("[cupidc] parse produced error: %s", cc->error_msg);
        print(cc->error_msg);
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return -1;
    }

    if (!cc->has_entry) {
        serial_printf("[cupidc] no entry after parse (has_entry=0)\n");
        print("CupidC: no entry point found (main or top-level statements)\n");
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return -1;
    }

    serial_printf("[cupidc] Compiled: %u bytes code, %u bytes data\n", cc->code_pos, cc->data_pos);

    /* Guard: reject programs that exceed JIT region limits */
    if (cc->code_pos > CC_MAX_CODE) {
        serial_printf("[cupidc] ERROR: code size %u exceeds max %u\n", cc->code_pos,
                      (unsigned)CC_MAX_CODE);
        print("CupidC: program too large (code overflow)\n");
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return -1;
    }
    if (cc->data_pos > CC_MAX_DATA) {
        serial_printf("[cupidc] ERROR: data size %u exceeds max %u\n", cc->data_pos,
                      (unsigned)CC_MAX_DATA);
        print("CupidC: program too large (data overflow)\n");
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return -1;
    }

    /* JIT code/data regions are permanently reserved at boot by pmm_init()
     * so the heap never allocates into them.  Just copy and execute.*/

    /* Save the current JIT regions BEFORE overwriting (for nested JIT programs).
     * This must happen before the memcpy so we preserve the previous program.*/
    if (!shell_jit_program_start(path)) {
        print("CupidC: cannot launch nested JIT program (snapshot failed)\n");
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return -1;
    }

    /* Copy code and data to execution regions */
    memcpy((void *)CC_JIT_CODE_BASE, cc->code, cc->code_pos);
    memcpy((void *)CC_JIT_DATA_BASE, cc->data, cc->data_pos);

    /* Execute compile-time #exe functions once before normal entry. */
    {
        uint32_t called_offsets[CC_PP_MAX_EXE_FUNCS];
        int called_count = 0;
        int i;
        for (i = 0; i < cc->sym_count; i++) {
            cc_symbol_t *sym = &cc->symbols[i];
            if (sym->kind != SYM_FUNC || !sym->is_defined)
                continue;
            if (!cc_name_starts_with(sym->name, "__cc_exe_"))
                continue;

            /* Dedup duplicate function symbols that share the same offset. */
            {
                int j;
                int seen = 0;
                for (j = 0; j < called_count; j++) {
                    if (called_offsets[j] == (uint32_t)sym->offset) {
                        seen = 1;
                        break;
                    }
                }
                if (seen)
                    continue;
            }

            {
                uint32_t fn_addr = CC_JIT_CODE_BASE + (uint32_t)sym->offset;
                void (*fn)(void);
                memcpy(&fn, &fn_addr, sizeof(fn));
                fn();
            }

            if (called_count < CC_PP_MAX_EXE_FUNCS) {
                called_offsets[called_count++] = (uint32_t)sym->offset;
            }
        }
    }

    /* Calculate entry point */
    uint32_t entry_addr = CC_JIT_CODE_BASE + cc->entry_offset;
    void (*entry_fn)(void);
    memcpy(&entry_fn, &entry_addr, sizeof(entry_fn));

    serial_printf("[cupidc] Executing at 0x%x\n", entry_addr);

    /* Check stack health before execution */
    stack_guard_check();

    /* Execute the program directly (JIT - synchronous) */
    entry_fn();

    /* Mark program as finished (routes GUI keyboard input back to shell) */
    shell_jit_program_end();

    /* Check stack health after execution */
    uint32_t usage_after = stack_usage_current();
    uint32_t usage_peak = stack_usage_peak();
    stack_guard_check();

    serial_printf("[cupidc] JIT execution complete (stack: %u bytes used, peak: "
                  "%u bytes)\n",
                  usage_after, usage_peak);

    /* Warn if stack usage is high */
    if (usage_peak > STACK_SIZE / 2) {
        serial_printf("[cupidc] WARNING: High stack usage detected (%u KB / %u KB)\n",
                      usage_peak / 1024, STACK_SIZE / 1024);
    }

    /* Clean up - do NOT release the JIT region; it stays reserved */
    kfree(source);
    cc_cleanup_state(cc);
    kfree(cc);
    return 0;
}

void cupidc_jit(const char *path) {
    (void)cupidc_jit_status(path);
}

/* AOT Mode - Compile to ELF Binary */

void cupidc_aot(const char *src_path, const char *out_path) {
    serial_printf("[cupidc] AOT compile: %s -> %s\n", src_path, out_path);

    /* Read and preprocess source file */
    char *source = cc_preprocess_source(src_path, 0);
    if (!source)
        return;

    /* Heap-allocate compiler state (~24KB - too large for stack) */
    cc_state_t *cc = kmalloc(sizeof(cc_state_t));
    if (!cc) {
        print("CupidC: out of memory for compiler state\n");
        kfree(source);
        return;
    }
    if (cc_init_state(cc, 0) < 0) {
        kfree(cc);
        kfree(source);
        return;
    }

    /* Lex + parse + generate code */
    cc_lex_init(cc, source);
    cc_parse_program(cc);

    if (cc->error) {
        print(cc->error_msg);
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return;
    }

    if (!cc->has_entry) {
        print("CupidC: no entry point found (main or top-level statements)\n");
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return;
    }

    print("Compiled: ");
    print_int(cc->code_pos);
    print(" bytes code, ");
    print_int(cc->data_pos);
    print(" bytes data\n");

    /* Write ELF binary */
    int r = cc_write_elf(cc, out_path);
    if (r < 0) {
        print("CupidC: failed to write output file\n");
    } else {
        print("Written to ");
        print(out_path);
        print("\n");
    }

    kfree(source);
    cc_cleanup_state(cc);
    kfree(cc);
}

void cupidc_dis(const char *src_path, dis_output_fn out_fn) {
    char *source;
    cc_state_t *cc;
    dis_sym_t syms[DIS_MAX_SYMS];
    int i;
    int nsyms = 0;

    if (!src_path || src_path[0] == '\0') {
        if (out_fn)
            out_fn("cupidc dis: invalid source path\n");
        else
            print("cupidc dis: invalid source path\n");
        return;
    }

    source = cc_preprocess_source(src_path, 1);
    if (!source)
        return;

    cc = kmalloc(sizeof(cc_state_t));
    if (!cc) {
        if (out_fn)
            out_fn("CupidC: out of memory for compiler state\n");
        else
            print("CupidC: out of memory for compiler state\n");
        kfree(source);
        return;
    }

    if (cc_init_state(cc, 1) < 0) {
        kfree(cc);
        kfree(source);
        return;
    }

    cc_lex_init(cc, source);
    cc_parse_program(cc);

    if (cc->error) {
        if (out_fn)
            out_fn(cc->error_msg);
        else
            print(cc->error_msg);
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return;
    }

    for (i = 0; i < cc->sym_count && nsyms < DIS_MAX_SYMS; i++) {
        const cc_symbol_t *sym = &cc->symbols[i];
        int k;

        if (sym->kind != SYM_FUNC || !sym->is_defined) {
            continue;
        }

        syms[nsyms].addr = CC_JIT_CODE_BASE + (uint32_t)sym->offset;
        for (k = 0; k < (int)sizeof(syms[nsyms].name) - 1; k++) {
            char c = sym->name[k];
            syms[nsyms].name[k] = c;
            if (c == '\0') {
                break;
            }
        }
        syms[nsyms].name[sizeof(syms[nsyms].name) - 1] = '\0';
        nsyms++;
    }

    dis_disassemble(cc->code, cc->code_pos, CC_JIT_CODE_BASE, syms, nsyms, out_fn);

    kfree(source);
    cc_cleanup_state(cc);
    kfree(cc);
}
