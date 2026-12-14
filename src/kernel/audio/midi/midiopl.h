/**
 * @file midiopl.h
 * @brief Declare MIDI-to-OPL3 controls and rendering.
 *
 * The synthesizer accepts MIDI events and renders samples with configurable
 * volume.
 */

#ifndef KERNEL_AUDIO_MIDIOPL_H
#define KERNEL_AUDIO_MIDIOPL_H

#include "types.h"

/* Parse GENMIDI lump and configure synth. Returns 0 on success. */
int  midiopl_init(const uint8_t *genmidi_lump, uint32_t lump_len);
/* Select one or two detected OPL2 chips. Bit 8 of the register selects
 * the second chip. Passing NULL restores software OPL3. */
void midiopl_set_opl2(void (*write_register)(uint16_t, uint8_t), bool second_chip);

/* Release voices and reset MIDI channels for a new song or loop. */
void midiopl_reset(void);

/* Push a MIDI byte stream into the synth. Running-status aware. */
void midiopl_feed(const uint8_t *bytes, uint32_t len);

/* Pull synth output: frames * 2 s16 stereo samples @ 22050 Hz.
 * Drives Nuked-OPL3 native @ 49716 Hz internally and resamples.*/
void midiopl_render(int16_t *out_stereo, uint32_t frames);

void midiopl_set_volume(uint8_t vol_0_127);

#endif /* KERNEL_AUDIO_MIDIOPL_H */
