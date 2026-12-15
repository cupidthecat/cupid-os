/**
 * @file usb_hid.cc
 * @brief Translate USB HID keyboard and mouse reports.
 *
 * Driver callbacks track held keys and forward changes to the kernel input
 * drivers.
 */

#include "keyboard.h"
#include "memory.h"
#include "mouse.h"
#include "serial.h"
#include "timer.h"
#include "usb.h"

#define HID_CLASS 0x03
#define HID_SUBCLASS_BOOT 0x01
#define HID_PROTO_KBD 0x01
#define HID_PROTO_MOUSE 0x02

#define HID_SET_PROTOCOL 0x0B
#define HID_SET_IDLE 0x0A

static const uint8_t hid_to_ps2[256] = {
    [0x04] = 0x1E, [0x05] = 0x30, [0x06] = 0x2E, [0x07] = 0x20, [0x08] = 0x12,
    [0x09] = 0x21, [0x0A] = 0x22, [0x0B] = 0x23, [0x0C] = 0x17, [0x0D] = 0x24,
    [0x0E] = 0x25, [0x0F] = 0x26, [0x10] = 0x32, [0x11] = 0x31, [0x12] = 0x18,
    [0x13] = 0x19, [0x14] = 0x10, [0x15] = 0x13, [0x16] = 0x1F, [0x17] = 0x14,
    [0x18] = 0x16, [0x19] = 0x2F, [0x1A] = 0x11, [0x1B] = 0x2D, [0x1C] = 0x15,
    [0x1D] = 0x2C, [0x1E] = 0x02, [0x1F] = 0x03, [0x20] = 0x04, [0x21] = 0x05,
    [0x22] = 0x06, [0x23] = 0x07, [0x24] = 0x08, [0x25] = 0x09, [0x26] = 0x0A,
    [0x27] = 0x0B, [0x28] = 0x1C, [0x29] = 0x01, [0x2A] = 0x0E, [0x2B] = 0x0F,
    [0x2C] = 0x39, [0x2D] = 0x0C, [0x2E] = 0x0D, [0x2F] = 0x1A, [0x30] = 0x1B,
    [0x31] = 0x2B, [0x33] = 0x27, [0x34] = 0x28, [0x35] = 0x29, [0x36] = 0x33,
    [0x37] = 0x34, [0x38] = 0x35, [0x39] = 0x3A, [0x3A] = 0x3B, [0x3B] = 0x3C,
    [0x3C] = 0x3D, [0x3D] = 0x3E, [0x3E] = 0x3F, [0x3F] = 0x40, [0x40] = 0x41,
    [0x41] = 0x42, [0x42] = 0x43, [0x43] = 0x44, [0x49] = 0x52, [0x4A] = 0x47,
    [0x4B] = 0x49,                               /* Insert, Home, PgUp */
    [0x4C] = 0x53, [0x4D] = 0x4F, [0x4E] = 0x51, /* Delete, End, PgDn */
    [0x4F] = 0x4D, [0x50] = 0x4B,                /* RArrow, LArrow */
    [0x51] = 0x50, [0x52] = 0x48,                /* DArrow, UArrow */
};

/* HID codes that need a 0xE0 prefix when translated to PS/2 set 1
 * (extended scancodes - arrows, Insert/Delete/Home/End/PgUp/PgDn).*/
static const uint8_t hid_is_extended[256] = {
    [0x49] = 1, [0x4A] = 1, [0x4B] = 1, [0x4C] = 1, [0x4D] = 1,
    [0x4E] = 1, [0x4F] = 1, [0x50] = 1, [0x51] = 1, [0x52] = 1,
};

typedef struct {
    uint8_t prev_report[8];
    uint8_t cur_report[8];
    uint8_t ep_in;
    uint8_t max_packet;
    usb_device_t *dev;
    usb_transfer_t interrupt_transfer;
} hid_kbd_state_t;

/* Report callbacks and disconnects run in the serialized USB poll cycle. */
static uint8_t hid_modifier_users[4];
static uint8_t hid_key_users[256];

static bool hid_change_key_owners(uint8_t *users, bool pressed) {
    if (pressed)
        return (*users)++ == 0;
    return --(*users) == 0;
}

static bool hid_report_has_key(const uint8_t *report, int end, uint8_t key) {
    for (int i = 2; i < end; i++) {
        if (report[i] == key)
            return true;
    }
    return false;
}

static void hid_kbd_apply_report(hid_kbd_state_t *st, const uint8_t *cur) {
    uint8_t *prev = st->prev_report;
    /* Right Ctrl and Alt share the left scancodes. Each side of Shift has
     * its own scancode. GUI keys have no binding in this translation. */
    static const uint8_t masks[] = {0x11u, 0x02u, 0x44u, 0x20u};
    static const uint8_t scancodes[] = {0x1Du, 0x2Au, 0x38u, 0x36u};
    for (int i = 0; i < 4; i++) {
        bool held = (cur[0] & masks[i]) != 0;
        bool was_held = (prev[0] & masks[i]) != 0;
        if (held != was_held && hid_change_key_owners(&hid_modifier_users[i], held))
            keyboard_inject_scancode((uint8_t)(scancodes[i] | (held ? 0u : 0x80u)));
    }
    prev[0] = cur[0];

    /* ErrorRollOver, POSTFail and ErrorUndefined do not describe held keys. */
    for (int i = 2; i < 8; i++) {
        if (cur[i] >= 1u && cur[i] <= 3u)
            return;
    }

    for (int i = 2; i < 8; i++) {
        uint8_t k = prev[i];
        if (hid_to_ps2[k] && !hid_report_has_key(prev, i, k) &&
            !hid_report_has_key(cur, 8, k) && hid_change_key_owners(&hid_key_users[k], false)) {
            if (hid_is_extended[k])
                keyboard_inject_scancode(0xE0u);
            keyboard_inject_scancode((uint8_t)(hid_to_ps2[k] | 0x80u));
        }
    }
    for (int i = 2; i < 8; i++) {
        uint8_t k = cur[i];
        if (hid_to_ps2[k] && !hid_report_has_key(cur, i, k) &&
            !hid_report_has_key(prev, 8, k) && hid_change_key_owners(&hid_key_users[k], true)) {
            if (hid_is_extended[k])
                keyboard_inject_scancode(0xE0u);
            keyboard_inject_scancode(hid_to_ps2[k]);
        }
    }
    for (int i = 2; i < 8; i++)
        prev[i] = cur[i];
}

static void hid_kbd_cb(int status, usb_transfer_t *t) {
    if (status < 0)
        return;
    hid_kbd_state_t *st =
        (hid_kbd_state_t *)((uint8_t *)t->buffer - __builtin_offsetof(hid_kbd_state_t, cur_report));
    hid_kbd_apply_report(st, st->cur_report);
}

static usb_probe_result_t hid_kbd_probe(usb_device_t *dev) {
    if (dev->class_code != HID_CLASS || dev->subclass != HID_SUBCLASS_BOOT ||
        dev->protocol != HID_PROTO_KBD) {
        return USB_PROBE_NOT_SUPPORTED;
    }

    if (usb_control_retry(dev, 0x21, HID_SET_PROTOCOL, 0, 0, NULL, 0) < 0 ||
        usb_control_retry(dev, 0x21, HID_SET_IDLE, 0, 0, NULL, 0) < 0) {
        KWARN("usb_hid: keyboard setup failed");
        return USB_PROBE_RETRY;
    }

    hid_kbd_state_t *st = (hid_kbd_state_t *)kmalloc(sizeof(hid_kbd_state_t));
    if (!st)
        return USB_PROBE_RETRY;
    for (int i = 0; i < 8; i++) {
        st->prev_report[i] = 0;
        st->cur_report[i] = 0;
    }
    st->ep_in = 0x81;
    st->max_packet = 8;
    st->dev = dev;
    dev->driver_data = st;

    usb_transfer_t t;
    t.dir = USB_DIR_IN;
    t.endpoint = 1;
    t.device_addr = dev->address;
    t.max_packet = st->max_packet;
    t.speed = dev->speed;
    t.data_toggle = 0;
    t.buffer = st->cur_report;
    t.length = 8;
    t.tt_hub_addr = dev->tt_hub_addr;
    t.tt_port = dev->tt_port;
    st->interrupt_transfer = t;
    if (dev->hc->submit_interrupt(dev->hc, &st->interrupt_transfer, hid_kbd_cb) < 0) {
        KWARN("usb_hid: keyboard interrupt registration failed");
        dev->driver_data = NULL;
        kfree(st);
        return USB_PROBE_RETRY;
    }

    KINFO("usb_hid: keyboard attached addr=%u", dev->address);
    return USB_PROBE_BOUND;
}

static int hid_kbd_disconnect(usb_device_t *dev) {
    hid_kbd_state_t *st = dev->driver_data;
    if (st) {
        if (!dev->hc->cancel_interrupt ||
            dev->hc->cancel_interrupt(dev->hc, &st->interrupt_transfer) < 0) {
            KERROR("usb_hid: keyboard interrupt cancellation failed; state retained");
            return -1;
        }
        const uint8_t released[8] = {0};
        hid_kbd_apply_report(st, released);
        kfree(st);
    }
    dev->driver_data = NULL;
    KINFO("usb_hid: keyboard detached");
    return 0;
}

static usb_driver_t hid_kbd_driver = {
    .name = "usb-hid-kbd", .probe = hid_kbd_probe, .disconnect = hid_kbd_disconnect, .next = NULL};

typedef struct {
    uint8_t report[4]; /* Intellimouse-style: [buttons, dx, dy, wheel] */
    usb_device_t *dev;
    usb_transfer_t interrupt_transfer;
} hid_mouse_state_t;

static uint32_t hid_mouse_activity_reports = 0;
static uint32_t hid_mouse_last_log_ms = 0;

static void hid_mouse_cb(int status, usb_transfer_t *t) {
    if (status < 0)
        return;
    uint8_t *r = t->buffer;
    if (r[0] != 0 || r[1] != 0 || r[2] != 0 || r[3] != 0) {
        hid_mouse_activity_reports++;
        uint32_t now_ms = timer_get_uptime_ms();
        if (hid_mouse_activity_reports == 1u || now_ms - hid_mouse_last_log_ms >= 250u) {
            KINFO("usb_hid: mouse activity report=%u", hid_mouse_activity_reports);
            hid_mouse_last_log_ms = now_ms;
        }
    }
    mouse_inject_event(r[0], (int8_t)r[1], (int8_t)r[2]);
    /* Byte 3 is the wheel delta on most modern HID mice (boot protocol
     * is officially 3 bytes; 4-byte devices place wheel here). For pure
     * 3-byte devices our 4-byte buffer leaves r[3]=0 -> no spurious
     * scroll.*/
    mouse_inject_wheel((int8_t)r[3]);
    r[3] = 0;
}

static usb_probe_result_t hid_mouse_probe(usb_device_t *dev) {
    if (dev->class_code != HID_CLASS || dev->subclass != HID_SUBCLASS_BOOT ||
        dev->protocol != HID_PROTO_MOUSE) {
        return USB_PROBE_NOT_SUPPORTED;
    }

    /* QEMU's mouse report adds a signed wheel byte to the three boot
     * fields. Other report layouts may use IDs or wider axes. */
    int protocol = dev->vendor_id == 0x0627 && dev->product_id == 0x0001 ? 1 : 0;
    if (usb_control_retry(dev, 0x21, HID_SET_PROTOCOL, protocol, 0, NULL, 0) < 0 ||
        usb_control_retry(dev, 0x21, HID_SET_IDLE, 0, 0, NULL, 0) < 0) {
        KWARN("usb_hid: mouse setup failed");
        return USB_PROBE_RETRY;
    }

    hid_mouse_state_t *st = (hid_mouse_state_t *)kmalloc(sizeof(hid_mouse_state_t));
    if (!st)
        return USB_PROBE_RETRY;
    for (int i = 0; i < 4; i++)
        st->report[i] = 0;
    st->dev = dev;
    dev->driver_data = st;
    hid_mouse_activity_reports = 0;
    hid_mouse_last_log_ms = 0;

    usb_transfer_t t;
    t.dir = USB_DIR_IN;
    t.endpoint = 1;
    t.device_addr = dev->address;
    t.max_packet = 4;
    t.speed = dev->speed;
    t.data_toggle = 0;
    t.buffer = st->report;
    t.length = 4;
    t.tt_hub_addr = dev->tt_hub_addr;
    t.tt_port = dev->tt_port;
    st->interrupt_transfer = t;
    if (dev->hc->submit_interrupt(dev->hc, &st->interrupt_transfer, hid_mouse_cb) < 0) {
        KWARN("usb_hid: mouse interrupt registration failed");
        dev->driver_data = NULL;
        kfree(st);
        return USB_PROBE_RETRY;
    }

    KINFO("usb_hid: mouse attached addr=%u", dev->address);
    return USB_PROBE_BOUND;
}

static int hid_mouse_disconnect(usb_device_t *dev) {
    hid_mouse_state_t *st = dev->driver_data;
    if (st) {
        if (!dev->hc->cancel_interrupt ||
            dev->hc->cancel_interrupt(dev->hc, &st->interrupt_transfer) < 0) {
            KERROR("usb_hid: mouse interrupt cancellation failed; state retained");
            return -1;
        }
        kfree(st);
    }
    dev->driver_data = NULL;
    KINFO("usb_hid: mouse detached");
    return 0;
}

static usb_driver_t hid_mouse_driver = {.name = "usb-hid-mouse",
                                        .probe = hid_mouse_probe,
                                        .disconnect = hid_mouse_disconnect,
                                        .next = NULL};

void usb_hid_init(void);

void usb_hid_init(void) {
    usb_register_driver(&hid_kbd_driver);
    usb_register_driver(&hid_mouse_driver);
}
