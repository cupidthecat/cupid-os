/**
 * @file usb_ehci_quiescence_contract.cc
 * @brief Check when EHCI can reclaim transfer buffers.
 *
 * Mock the schedule and halt status bits to cover delayed and failed
 * stops. A transfer can finish while the controller is stopping.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define PAGE_SIZE 4096u
#define KERROR(...) ((void)0)
#define USB_DIR_OUT 0u
#define USB_DIR_IN 1u
#define USB_DIR_SETUP 2u
#define USB_SPEED_FULL 1u
#define USB_SPEED_HIGH 3u

#include "ehci_layout.inc"

typedef struct {
    uint8_t dir;
    uint8_t endpoint;
    uint8_t device_addr;
    uint8_t max_packet;
    uint8_t speed;
    uint8_t data_toggle;
    uint8_t *buffer;
    uint32_t length;
    uint8_t tt_hub_addr;
    uint8_t tt_port;
} usb_transfer_t;

typedef struct {
    void *driver_data;
} usb_hc_t;

enum completion { COMPLETE_ON_START, COMPLETE_ON_STOP, STAY_ACTIVE };

typedef struct {
    enum completion completion;
    uint32_t command;
    uint32_t status;
    uint32_t elapsed_us;
    uint32_t halt_at_us;
    uint32_t halt_requests;
    uint32_t clear_writes_after_halt;
    uint32_t resume_command;
    uint32_t submissions;
    bool recovery_pending;
    bool stop_async_normally;
    bool transfer_selected;
    bool stall_after_transfer;
    bool locked;
    ehci_transfer_dma_t *transfer_dma;
    ehci_qh_t *async_head;
    uint8_t outbound[3];
} ehci_ctrl_t;

static ehci_ctrl_t *controller;
static uint32_t ehci_op_read(ehci_ctrl_t *c, uint32_t reg);
static void ehci_op_write(ehci_ctrl_t *c, uint32_t reg, uint32_t value);
static void timer_delay_us(uint32_t delay);

#include "ehci_quiescence.inc"

static void ehci_submit_lock(ehci_ctrl_t *c) {
    c->locked = true;
}

static void ehci_submit_unlock(ehci_ctrl_t *c) {
    c->locked = false;
}

#include "ehci_submit.inc"

static uint32_t ehci_op_read(ehci_ctrl_t *c, uint32_t reg) {
    return reg == EHCI_OP_USBCMD ? c->command : c->status;
}

static void complete_request(ehci_ctrl_t *c) {
    ehci_transfer_dma_t *dma = c->transfer_dma;
    c->submissions++;
    if ((dma->qtd.token & (3u << 8u)) == EHCI_QTD_PID_IN) {
        dma->data[0] = 0x25u;
        dma->data[1] = 0x51u;
        dma->qtd.token = 1u << 16u;
    } else {
        memcpy(c->outbound, dma->data, sizeof(c->outbound));
        dma->qtd.token = 0;
    }
    dma->qh.overlay_token = EHCI_QTD_TOGGLE;
    if (c->stall_after_transfer)
        c->stop_async_normally = false;
}

static void ehci_op_write(ehci_ctrl_t *c, uint32_t reg, uint32_t value) {
    if (reg == EHCI_OP_ASYNCLISTADDR) {
        c->transfer_selected = value == (uint32_t)(uintptr_t)&c->transfer_dma->qh;
        return;
    }

    if ((c->command & EHCI_CMD_RUN) && !(value & EHCI_CMD_RUN))
        c->halt_requests++;
    if ((c->status & EHCI_STS_HALTED) && !(value & EHCI_CMD_ASYNC_EN))
        c->clear_writes_after_halt++;
    c->command = value;
    if ((value & (EHCI_CMD_RUN | EHCI_CMD_ASYNC_EN)) == (EHCI_CMD_RUN | EHCI_CMD_ASYNC_EN)) {
        c->status = EHCI_STS_ASYNC;
        if (c->transfer_selected && c->completion == COMPLETE_ON_START)
            complete_request(c);
    }
}

static void timer_delay_us(uint32_t delay) {
    controller->elapsed_us += delay;
    if (controller->halt_requests && controller->elapsed_us >= controller->halt_at_us) {
        controller->status = EHCI_STS_HALTED;
    } else if (controller->stop_async_normally && !(controller->command & EHCI_CMD_ASYNC_EN)) {
        if (controller->transfer_selected && controller->completion == COMPLETE_ON_STOP)
            complete_request(controller);
        controller->status &= ~EHCI_STS_ASYNC;
    }
}

static ehci_ctrl_t request(uint32_t halt_at_us, bool stop_async_normally) {
    ehci_ctrl_t state = {
        .command = EHCI_CMD_RUN | EHCI_CMD_ASYNC_EN,
        .status = EHCI_STS_ASYNC,
        .halt_at_us = halt_at_us,
        .stop_async_normally = stop_async_normally,
    };
    return state;
}

static bool check_async_stop(void) {
    ehci_ctrl_t fast = request(UINT32_MAX, true);
    controller = &fast;
    if (!ehci_quiesce_async(&fast) || fast.halt_requests != 0u || fast.elapsed_us > 50u) {
        (void)fprintf(stderr, "ordinary async stop did not complete directly\n");
        return false;
    }

    ehci_ctrl_t stuck = request(UINT32_MAX, false);
    controller = &stuck;
    if (ehci_quiesce_async(&stuck) || stuck.halt_requests != 1u ||
        stuck.clear_writes_after_halt != 0u) {
        (void)fprintf(stderr, "unproved halt released DMA ownership\n");
        return false;
    }

    ehci_ctrl_t delayed = request(EHCI_QUIESCE_TIMEOUT_US + 12000u, false);
    controller = &delayed;
    if (!ehci_quiesce_async(&delayed) || delayed.halt_requests != 1u ||
        delayed.clear_writes_after_halt != 1u || (delayed.status & EHCI_STS_ASYNC) ||
        !(delayed.status & EHCI_STS_HALTED)) {
        (void)fprintf(stderr, "delayed halt still unproved after %u microseconds\n",
                      delayed.elapsed_us);
        return false;
    }
    return true;
}

static bool check_transfer_storage(void) {
    static _Alignas(PAGE_SIZE) ehci_transfer_dma_t dma;
    static ehci_qh_t idle;
    ehci_ctrl_t state = request(UINT32_MAX, true);
    state.transfer_dma = &dma;
    state.async_head = &idle;
    controller = &state;
    usb_hc_t hc = {.driver_data = &state};
    uint8_t caller[3] = {7u, 11u, 15u};
    usb_transfer_t transfer = {
        .dir = USB_DIR_SETUP, .buffer = caller, .length = sizeof(caller),
        .max_packet = 8u, .speed = USB_SPEED_HIGH,
    };
    if (ehci_submit_sync(&hc, &transfer, 2u) != 0 || state.locked ||
        state.submissions != 1u || transfer.data_toggle != 1u ||
        dma.qtd.buf_page[0] != (uint32_t)(uintptr_t)dma.data ||
        memcmp(state.outbound, caller, sizeof(caller)) != 0) {
        (void)fprintf(stderr, "outbound transfer did not use controller-owned storage\n");
        return false;
    }

    transfer.dir = USB_DIR_IN;
    transfer.data_toggle = 0u;
    state.stall_after_transfer = true;
    if (ehci_submit_sync(&hc, &transfer, 2u) != -3 || state.locked ||
        !state.recovery_pending || state.submissions != 2u ||
        caller[0] != 7u || caller[1] != 11u || caller[2] != 15u ||
        transfer.data_toggle != 0u) {
        (void)fprintf(stderr, "a transfer with unproved DMA ownership changed caller state\n");
        return false;
    }
    dma.data[0] = 0xb7u;
    if (ehci_submit_sync(&hc, &transfer, 2u) != -3 || state.submissions != 2u ||
        !state.transfer_selected || dma.data[0] != 0xb7u) {
        (void)fprintf(stderr, "DMA storage was reused before the controller halted\n");
        return false;
    }

    state.status = EHCI_STS_HALTED;
    state.stall_after_transfer = false;
    state.stop_async_normally = true;
    if (ehci_submit_sync(&hc, &transfer, 2u) != 0 || state.recovery_pending ||
        state.submissions != 3u || state.command != (EHCI_CMD_RUN | EHCI_CMD_ASYNC_EN) ||
        caller[0] != 0x25u || caller[1] != 0x51u || caller[2] != 15u) {
        (void)fprintf(stderr, "confirmed halt did not recover the controller or preserve the short-read tail\n");
        return false;
    }

    transfer.data_toggle = 0u;
    state.completion = STAY_ACTIVE;
    caller[0] = 0xb7u;
    if (ehci_submit_sync(&hc, &transfer, 2u) != -1 || state.locked ||
        caller[0] != 0xb7u || transfer.data_toggle != 0u || state.submissions != 3u) {
        (void)fprintf(stderr, "an active descriptor changed caller state\n");
        return false;
    }

    state.completion = COMPLETE_ON_STOP;
    if (ehci_submit_sync(&hc, &transfer, 2u) != 0 || state.locked ||
        caller[0] != 0x25u || caller[1] != 0x51u || caller[2] != 15u ||
        transfer.data_toggle != 1u || state.submissions != 4u) {
        (void)fprintf(stderr, "a transfer that completed while stopping was lost\n");
        return false;
    }

    transfer.length = sizeof(dma.data) + 1u;
    if (ehci_submit_sync(&hc, &transfer, 2u) != -1 || state.submissions != 4u) {
        (void)fprintf(stderr, "an overlong request reached the hardware\n");
        return false;
    }
    return true;
}

int main(void) {
    return check_async_stop() && check_transfer_storage() ? 0 : 1;
}
