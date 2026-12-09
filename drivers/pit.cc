/**
 * @file pit.cc
 * @brief Configure the three programmable interval timer channels.
 * This file implements the Intel 8253/8254 PIT configuration and control:
 * - Supports all 3 PIT channels (0-2):
 *   - Channel 0: System timer (default 100Hz)
 *   - Channel 1: DRAM refresh (legacy)
 *   - Channel 2: PC speaker control
 * - Configurable frequency per channel (1Hz to 1.193182MHz)
 * - Square wave generation mode (mode 3)
 * - Uses standard PIT base frequency of 1.193182 MHz
 * - 16-bit counter per channel
 * - Interrupt generation on channel 0 (IRQ0)
 */

#include "pit.h"
#include "ports.h"

/**
 * Initialize a PIT channel with the specified frequency
 *
 * @param channel: PIT channel number (0-2)
 * @param frequency: Desired frequency in Hz (1-1193182)
 *
 * Configures the specified PIT channel to generate square waves
 * at the requested frequency. Channel 0 is typically used as
 * the system timer, channel 1 is unused, and channel 2 can
 * control the PC speaker.
 */
void pit_init(uint32_t channel, uint32_t frequency) {
    pit_set_frequency(channel, frequency);
}

/**
 * Set the operating frequency for a PIT channel
 *
 * @param channel: PIT channel number (0-2)
 * @param frequency: Desired frequency in Hz (1-1193182)
 *
 * Programs the specified PIT channel to generate square waves at
 * the requested frequency. The PIT uses a base frequency of
 * 1.193182 MHz which is divided to achieve the target frequency.
 * Each channel can be independently configured.
 *
 * The actual frequency achieved may differ slightly from the
 * requested frequency due to integer division of the base
 * frequency.
 */
void pit_set_frequency(uint32_t channel, uint32_t frequency) {
    if (channel > 2 || frequency == 0)
        return; // Invalid channel or bad freq

    // Calculate divisor from base PIT frequency
    uint32_t divisor = PIT_BASE_HZ / frequency;

    // Set up command byte for square wave mode
    uint8_t command = 0;
    switch (channel) {
        case 0:
            command = PIT_CHANNEL0_SELECT | PIT_LOBYTE_HIBYTE | PIT_SQUARE_WAVE;
            break;
        case 1:
            command = PIT_CHANNEL1_SELECT | PIT_LOBYTE_HIBYTE | PIT_SQUARE_WAVE;
            break;
        case 2:
            command = PIT_CHANNEL2_SELECT | PIT_LOBYTE_HIBYTE | PIT_SQUARE_WAVE;
            break;
    }

    // Program the PIT
    outb(PIT_COMMAND, command);
    outb((uint16_t)(PIT_CHANNEL0 + channel), (uint8_t)(divisor & 0xFF));        // Low byte
    outb((uint16_t)(PIT_CHANNEL0 + channel), (uint8_t)((divisor >> 8) & 0xFF)); // High byte
}

static inline uint64_t rdtsc(void) {
    uint32_t low, high;
    __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
    return ((uint64_t)high << 32) | low;
}

/* Use channel 2 before the PC speaker starts. OUT stays high after the
 * one-shot completes, so a delayed poll cannot miss the terminal count. */
uint64_t pit_measure_tsc(uint16_t count) {
    enum { SPEAKER_PORT = 0x61u, GATE2 = 1u, SPEAKER_DATA = 2u, OUT2 = 0x20u };
    uint8_t saved = inb(SPEAKER_PORT);
    uint8_t muted = (uint8_t)(saved & ~(GATE2 | SPEAKER_DATA));
    outb(SPEAKER_PORT, muted);

    /* Channel 2, low then high byte, interrupt on terminal count. */
    outb(PIT_COMMAND, PIT_CHANNEL2_SELECT | PIT_LOBYTE_HIBYTE);
    outb(PIT_CHANNEL2, (uint8_t)count);
    outb(PIT_CHANNEL2, (uint8_t)(count >> 8));
    outb(SPEAKER_PORT, (uint8_t)(muted | GATE2));
    uint64_t start = rdtsc();
    while ((inb(SPEAKER_PORT) & OUT2) == 0u)
        __asm__ volatile("pause");
    uint64_t elapsed = rdtsc() - start;
    outb(SPEAKER_PORT, (uint8_t)(saved & ~GATE2));
    return elapsed;
}

/**
 * Configure PIT channel 0 for 200Hz scheduler mode (5ms time slices)
 *
 * Sets channel 0 to fire IRQ0 every 5ms for smoother desktop and
 * lower input latency (was 100Hz / 10ms).
 */
void pit_set_scheduler_mode(void) {
    pit_set_frequency(0, 200);
}
