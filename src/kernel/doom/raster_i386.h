/**
 * @file raster_i386.h
 * @brief Declare the i386 drawing and fixed-point routines for Doom.
 *
 * The renderer supplies clipped coordinates, texture steps and lookup
 * tables. The display backend expands palette indices to doubled pixels.
 */
#ifndef DOOM_RASTER_I386_H
#define DOOM_RASTER_I386_H

#include "types.h"

/* The caller clips the destination and supplies the Doom texture and palette tables. */
void doom_raster_column(uint8_t *destination, const uint8_t *texture, const uint8_t *light,
                        uint32_t position, uint32_t step, int stride, int count);
void doom_raster_span(uint8_t *destination, const uint8_t *texture, const uint8_t *light,
                      uint32_t position, uint32_t step, int count);

void doom_expand_rgba2x(uint32_t *destination, const uint8_t *source, const uint32_t *palette,
                        int width, int height);

int doom_fixed_multiply(int a, int b);
/* The caller checks the divisor and quotient range. */
int doom_fixed_divide_in_range(int a, int b);

#endif
