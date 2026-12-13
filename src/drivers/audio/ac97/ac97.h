/**
 * @file ac97.h
 * @brief Declare the kernel AC97 playback interface.
 *
 * The driver supplies audio buffers to the controller and exposes volume
 * controls and playback tests.
 */

#ifndef KERNEL_AUDIO_AC97_H
#define KERNEL_AUDIO_AC97_H

#include "types.h"

/* ac97_init - probe PCI bus, configure codec, set up BDL ring,
 * install IRQ handler. Returns 0 on success, negative on failure
 * (no device / unsupported codec). Audio runs silent on failure;
 * caller does not have to abort.
*/
int  ac97_init(void);

/* Set fill callback. Called from the AC97 IRQ tail to refill
 * the buffer that just emptied. Buffer is s16-stereo @ 22050 Hz,
 * `frames` is the per-buffer frame count (1024 frames).
 *
 * Callback runs under BKL with IRQs disabled. Keep it bounded.
*/
void ac97_set_fill_callback(void (*fill)(int16_t *buf, uint32_t frames));

void ac97_start(void);            /* arm DMA */
void ac97_stop(void);             /* mute + halt DMA */
void ac97_set_master_volume(uint8_t pct);  /* 0-100 */
void ac97_set_pcm_volume(uint8_t pct);     /* 0-100 */
uint8_t ac97_get_master_volume(void);      /* 0-100, 0 if absent */
uint8_t ac97_get_pcm_volume(void);         /* 0-100, 0 if absent */
bool ac97_is_present(void);

/* TSC-based busy-wait for ms milliseconds. IRQ-state independent. */
void ac97_tsc_sleep_ms(uint32_t ms);

/* CupidC-friendly wrappers (bool and function pointers not usable from CupidC) */
int  ac97_is_present_int(void);   /* returns 0 or 1 */
int  ac97_smoke_sine(void);       /* sets fill CB, plays 440 Hz triangle 2 s, logs [PASS] */
void ac97_smoke_sweep(void);      /* 8-freq sweep 50->8000 Hz, 500 ms each, logs [PASS] */
void ac97_smoke_pan(void);        /* 1 kHz for 4 s with L↔R panning ramps, logs [PASS] */
void audiotest_all(void);         /* runs sine+sweep+pan+opl in sequence, logs [PASS] audiotest all */

#endif
