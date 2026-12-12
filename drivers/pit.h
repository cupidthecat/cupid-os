/**
 * @file pit.h
 * @brief Program the interval timer and measure timestamp-counter ticks.
 *
 * Channel 0 drives scheduler interrupts. The kernel borrows channel 2
 * for calibration before the PC speaker starts.
 */

#ifndef PIT_H
#define PIT_H

#include "types.h"

#define PIT_BASE_HZ 1193182u

// PIT ports
#define PIT_CHANNEL0 0x40
#define PIT_CHANNEL1 0x41
#define PIT_CHANNEL2 0x42
#define PIT_COMMAND  0x43

// PIT command bits
#define PIT_CHANNEL0_SELECT 0x00
#define PIT_CHANNEL1_SELECT 0x40
#define PIT_CHANNEL2_SELECT 0x80
#define PIT_LOBYTE_HIBYTE   0x30
#define PIT_SQUARE_WAVE     0x06

// Function declarations
void pit_init(uint32_t channel, uint32_t frequency);
void pit_set_frequency(uint32_t channel, uint32_t frequency);
/* Measure timestamp-counter ticks over a channel 2 interval before the speaker starts. */
uint64_t pit_measure_tsc(uint16_t count);

// Configure PIT channel 0 for 200 Hz scheduler ticks (5 ms intervals)
void pit_set_scheduler_mode(void);

#endif
