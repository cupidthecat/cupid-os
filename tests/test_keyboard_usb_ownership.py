import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile
import unittest

from tests.checkout import source_file


ROOT = Path(__file__).resolve().parents[1]

PRELUDE = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define KINFO(...) ((void)0)
#define KWARN(...) ((void)0)
#define KERROR(...) ((void)0)
#define SHELL_OUTPUT_GUI 1
#define GUI_KEY_QUEUE_SIZE 16

struct registers { int unused; };
typedef struct { int key_head, key_tail, key_queue[GUI_KEY_QUEUE_SIZE]; } window_t;
static uint8_t ps2_byte;
static int pending_ack;
static uint8_t inb(int port) {
    if (port == 0x64) return pending_ack ? 1 : 0;
    if (pending_ack) {
        pending_ack = 0;
        return 0xfa;
    }
    return ps2_byte;
}
static void outb(int port, int value) {
    if (port == 0x60 && value == 0xf4) pending_ack = 1;
}
static void irq_install_handler(int irq, void (*handler)(struct registers *)) {
    (void)irq;
    (void)handler;
}
static int serial_read_char(void) { return -1; }
static int shell_get_output_mode(void) { return 0; }
static int shell_jit_program_is_running(void) { return 0; }
static char shell_jit_program_getchar(void) { return 0; }
static window_t *gui_get_focused_window(void) { return NULL; }
static void process_yield(void) { abort(); }

typedef struct {
    uint8_t dir, endpoint, device_addr, max_packet, speed, data_toggle;
    uint8_t tt_hub_addr, tt_port;
    void *buffer;
    unsigned int length;
} usb_transfer_t;
typedef void (*callback_t)(int, usb_transfer_t *);
typedef struct usb_hc {
    int (*submit_interrupt)(struct usb_hc *, usb_transfer_t *, callback_t);
    int (*cancel_interrupt)(struct usb_hc *, usb_transfer_t *);
} usb_hc_t;
typedef struct {
    usb_hc_t *hc;
    uint8_t class_code, subclass, protocol, address, speed, tt_hub_addr, tt_port;
    void *driver_data;
} usb_device_t;
typedef enum { USB_PROBE_NOT_SUPPORTED = -1, USB_PROBE_BOUND, USB_PROBE_RETRY } usb_probe_result_t;
typedef struct { const char *name; usb_probe_result_t (*probe)(usb_device_t *);
                 int (*disconnect)(usb_device_t *); void *next; } usb_driver_t;
enum { USB_DIR_IN };
static void *kmalloc(size_t size) { return malloc(size); }
static void kfree(void *ptr) { free(ptr); }
static int usb_control_retry(usb_device_t *dev, int type, int req, int val,
                             int index, void *data, int size) {
    (void)dev; (void)type; (void)req; (void)val; (void)index; (void)data; (void)size;
    return 0;
}
#define getchar fixture_getchar
"""

CHECKS = r"""
static bool reject_cancel;
static int submit(usb_hc_t *hc, usb_transfer_t *transfer, callback_t callback) {
    (void)hc;
    assert(transfer->length == 8 && callback == hid_kbd_cb);
    return 0;
}
static int cancel(usb_hc_t *hc, usb_transfer_t *transfer) {
    (void)hc;
    assert(transfer->buffer);
    return reject_cancel ? -1 : 0;
}
static void report(usb_device_t *dev, uint8_t modifiers, uint8_t first, uint8_t second) {
    hid_kbd_state_t *st = dev->driver_data;
    const uint8_t bytes[8] = {modifiers, 0, first, second};
    memcpy(st->cur_report, bytes, 8);
    hid_kbd_cb(0, &st->interrupt_transfer);
}
static void ps2(uint8_t code) {
    ps2_byte = code;
    keyboard_handler(NULL);
}
static void next_character(char expected) {
    key_event_t key;
    assert(keyboard_read_event(&key) && key.character == expected);
}
int main(void) {
    keyboard_init();
    assert(!pending_ack);
    usb_hc_t hc = {submit, cancel};
    usb_device_t a = {.hc = &hc, .class_code = 3, .subclass = 1, .protocol = 1};
    usb_device_t b = a;
    assert(hid_kbd_driver.probe(&a) == USB_PROBE_BOUND);
    assert(hid_kbd_driver.probe(&b) == USB_PROBE_BOUND);

    report(&a, 0x01, 0, 0);
    assert(keyboard_get_ctrl());
    assert(hid_kbd_driver.disconnect(&a) == 0);
    assert(!keyboard_get_ctrl());
    assert(hid_kbd_driver.probe(&a) == USB_PROBE_BOUND);

    report(&a, 0x11, 0, 0);
    report(&a, 0x10, 0, 0);
    assert(keyboard_get_ctrl());
    report(&b, 0x01, 0, 0);
    assert(hid_kbd_driver.disconnect(&a) == 0);
    assert(keyboard_get_ctrl());
    report(&b, 0, 4, 0);
    assert(!keyboard_get_ctrl());
    next_character('a');

    ps2(0x1d);
    report(&b, 0x01, 0, 0);
    assert(hid_kbd_driver.disconnect(&b) == 0);
    assert(keyboard_get_ctrl());
    ps2(0xe0);
    ps2(0x1d);
    ps2(0x9d);
    assert(keyboard_get_ctrl());
    ps2(0xe0);
    ps2(0x9d);
    assert(!keyboard_get_ctrl());

    assert(hid_kbd_driver.probe(&a) == USB_PROBE_BOUND);
    assert(hid_kbd_driver.probe(&b) == USB_PROBE_BOUND);
    report(&a, 0x06, 0x3a, 0x3a);
    report(&b, 0x40, 0x3a, 0);
    assert(keyboard_get_shift() && keyboard_get_alt() && keyboard_get_function_key(1));
    reject_cancel = true;
    assert(hid_kbd_driver.disconnect(&a) < 0);
    assert(a.driver_data && keyboard_get_shift() && keyboard_get_alt());
    reject_cancel = false;
    report(&a, 0x06, 1, 1);
    assert(hid_kbd_driver.disconnect(&a) == 0);
    assert(!keyboard_get_shift() && keyboard_get_alt() && keyboard_get_function_key(1));
    ps2(0x3b);
    assert(hid_kbd_driver.disconnect(&b) == 0);
    assert(!keyboard_get_alt() && keyboard_get_function_key(1));
    ps2(0xbb);
    assert(!keyboard_get_function_key(1));

    keyboard_discard_events();
    keyboard_inject_scancode(0xe0);
    ps2(0x1e);
    keyboard_inject_scancode(0x48);
    next_character('a');
    key_event_t arrow;
    assert(keyboard_read_event(&arrow) && arrow.scancode == 0x48 && arrow.character == 0);
    return 0;
}
"""


def contract_source(keyboard, hid):
    types = source_file(ROOT, "src/kernel/core/types.h").read_text(encoding="utf-8")
    types = types[types.index("#define KEYBOARD_BUFFER_SIZE"):types.index("// Timer calibration")]
    header = source_file(ROOT, "src/drivers/keyboard/keyboard.h").read_text(encoding="utf-8")
    def without_includes(text):
        return re.sub(r"^#include [^\n]+\n", "", text, flags=re.M)

    hid = hid[hid.index("#define HID_CLASS"):hid.index("typedef struct {\n    uint8_t report[4]")]
    return PRELUDE + types + without_includes(header) + without_includes(keyboard) + hid + CHECKS


class UsbKeyboardOwnershipTests(unittest.TestCase):
    def test_boot_reports_and_ps2_events_preserve_other_owners_across_detach(self):
        source = contract_source(
            source_file(ROOT, "src/drivers/keyboard/keyboard.cc").read_text(encoding="utf-8"),
            source_file(ROOT, "src/drivers/usb/usb_hid.cc").read_text(encoding="utf-8"),
        )
        compiler = shlex.split(os.environ.get("CC", "clang" if os.name == "nt" else "cc"))
        with tempfile.TemporaryDirectory(prefix="cupid-usb-keyboard-") as temporary:
            build = Path(temporary)
            fixture = build / "keyboard.cc"
            fixture.write_text(source, encoding="utf-8")
            executable = build / ("keyboard.exe" if os.name == "nt" else "keyboard")
            built = subprocess.run(
                [*compiler, "-std=c11", "-x", "c", "-Wall", "-Wextra", "-Werror",
                 str(fixture), "-o", str(executable)], capture_output=True, text=True, timeout=30,
            )
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            result = subprocess.run([str(executable)], capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
