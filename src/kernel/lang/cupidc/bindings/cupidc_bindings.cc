/**
 * @file cupidc_bindings.cc
 * @brief Register kernel functions in the CupidC symbol table.
 *
 * The kernel adapters translate calls from compiled programs to native
 * services. Desktop bindings run between the console and math groups
 * so symbol indices stay the same across JIT, AOT and REPL sessions.
 */

#include "cupidc_bindings.h"
#include "arp.h"
#include "ata.h"
#include "audio/ac97.h"
#include "audio/midiopl.h"
#include "audio/mixer.h"
#include "audio/opl_smoke.h"
#include "bkl.h"
#include "blockcache.h"
#include "blockdev.h"
#include "calendar.h"
#include "chacha20.h"
#include "csprng.h"
#include "dns.h"
#include "doom/dglibc.h"
#include "ed25519.h"
#include "exec.h"
#include "fat16.h"
#include "hmac.h"
#include "icmp.h"
#include "ip.h"
#include "kernel.h"
#include "keyboard.h"
#include "lapic.h"
#include "libm.h"
#include "math.h"
#include "memory.h"
#include "net_if.h"
#include "panic.h"
#include "pci.h"
#include "percpu.h"
#include "pit.h"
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
#include "swap.h"
#include "timer.h"
#include "udp.h"
#include "usb.h"
#include "vfs.h"
#include "x25519.h"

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

int cc_bind_typed(cc_state_t *cc, const char *name, uint32_t address,
                  int count, cc_type_t result, int variadic, const cc_type_t *params) {
    cc_function_pointer_signature_t signature;
    if (count < 0 || count > CC_MAX_PARAMS) {
        cc_error(cc, "invalid kernel binding parameter count");
        return 0;
    }
    memset(&signature, 0, sizeof(signature));
    memset(signature.param_struct_indices, -1, sizeof(signature.param_struct_indices));
    signature.return_type = result;
    signature.return_struct_index = -1;
    signature.param_count = count;
    signature.has_param_types = 1;
    signature.is_variadic = variadic;
    for (int i = 0; i < count; i++)
        signature.param_types[i] = (uint8_t)params[i];
    return cc_register_kernel_binding(cc, name, address, &signature);
}

int cc_register_kernel_bindings(cc_state_t *cc) {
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

    if (!cc_register_desktop_bindings(cc))
        return 0;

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

    return 1;
}
