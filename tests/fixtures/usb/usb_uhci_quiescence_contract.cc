/**
 * @file usb_uhci_quiescence_contract.cc
 * @brief Check UHCI descriptor lifetime and transfer results.
 *
 * Track allocations while the mocked controller stops. The driver must
 * observe a halt before it frees descriptors or advances the data toggle.
 */

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "uhci_layout.inc"

#define TEST_TD_STALL (1u << 22)

typedef struct {
    void *driver_data;
} usb_hc_t;

enum { USB_DIR_SETUP, USB_DIR_IN, USB_DIR_OUT, USB_SPEED_LOW };

typedef struct {
    unsigned int dir;
    unsigned int speed;
    uint8_t device_addr;
    uint8_t endpoint;
    uint8_t data_toggle;
    uint8_t max_packet;
    uint8_t *buffer;
    uint32_t length;
} usb_transfer_t;

typedef struct {
    uint16_t io_base;
    uhci_qh_t *skel_qh;
    bool submit_failed;
} uhci_ctrl_t;

enum completion {
    DURING_POLL,
    DURING_HALT,
    ERROR_DURING_HALT,
    TERMINAL_ONLY,
    PENDING
};

static struct {
    uhci_td_t td;
    unsigned char alignment_space[16];
} descriptors[2];
static uhci_qh_t queue;
static enum completion outcome;
static size_t allocated;
static size_t freed;
static bool running;
static bool locked;

static uint16_t inw(uint16_t port) {
    if (port == UHCI_USBCMD) {
        return running ? UHCI_CMD_RS : 0u;
    }

    assert(port == UHCI_USBSTS && !running);
    assert(queue.elem_link == UHCI_TD_TERMINATE);
    if (outcome == DURING_HALT) {
        for (size_t index = 0; index < allocated; index++) {
            descriptors[index].td.ctrl_sts = 0u;
        }
    } else if (outcome == ERROR_DURING_HALT) {
        descriptors[allocated - 1].td.ctrl_sts = TEST_TD_STALL;
    } else if (outcome == TERMINAL_ONLY) {
        descriptors[allocated - 1].td.ctrl_sts = 0u;
    }
    return UHCI_STS_HALTED;
}

static void outw(uint16_t port, uint16_t value) {
    assert(port == UHCI_USBCMD && locked);
    running = (value & UHCI_CMD_RS) != 0u;
}

static void timer_delay_us(uint32_t delay) {
    assert(delay != 0u && running && locked);
    if (outcome == DURING_POLL) {
        for (size_t index = 0; index < allocated; index++) {
            descriptors[index].td.ctrl_sts = 0u;
        }
    }
}

static void *kmalloc(size_t size) {
    assert(size <= sizeof(descriptors[0]) && allocated < 2u);
    return &descriptors[allocated++].td;
}

static void kfree(void *ptr) {
    assert(!running && locked && ptr == &descriptors[freed].td);
    freed++;
}

static void uhci_submit_lock(uhci_ctrl_t *controller) {
    (void)controller;
    assert(!locked);
    locked = true;
}

static void uhci_submit_unlock(uhci_ctrl_t *controller) {
    (void)controller;
    assert(locked);
    locked = false;
}

static void kernel_panic(const char *message) {
    (void)message;
    abort();
}

#define KERROR(message) abort()

#include "uhci_quiescence.inc"
#include "uhci_submit.inc"

static void check(enum completion when, uint32_t length, int status, uint8_t toggle) {
    allocated = 0;
    freed = 0;
    running = true;
    outcome = when;
    uhci_ctrl_t controller = {.skel_qh = &queue};
    usb_hc_t hc = {.driver_data = &controller};
    uint8_t data[16] = {0};
    usb_transfer_t transfer = {
        .dir = USB_DIR_IN, .max_packet = 8, .buffer = data, .length = length
    };

    assert(uhci_submit_sync(&hc, &transfer, 1) == status);
    assert(transfer.data_toggle == toggle);
    assert(allocated == length / transfer.max_packet && freed == allocated);
    assert(!locked && running && queue.elem_link == UHCI_TD_TERMINATE);
}

int main(void) {
    check(DURING_POLL, 8, 0, 1);
    check(DURING_HALT, 8, 0, 1);
    check(DURING_HALT, 16, 0, 0);
    check(ERROR_DURING_HALT, 8, -2, 0);
    check(TERMINAL_ONLY, 16, -1, 0);
    check(PENDING, 8, -1, 0);
    return 0;
}
