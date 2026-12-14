/**
 * @file jpeg.h
 * @brief Declare the in-memory JPEG decoder.
 *
 * The decoder reconstructs image blocks and converts component samples to
 * XRGB pixels. The reader accepts SOF0 and SOF1 frames with eight-bit
 * samples and one or three components.
 */

#ifndef JPEG_H
#define JPEG_H

#include "types.h"

#define JPEG_OK         0
#define JPEG_EINVAL    -1
#define JPEG_EFORMAT   -2
#define JPEG_ENOMEM    -3
#define JPEG_ESTREAM   -4

/**
 * Decode a complete JPEG byte stream into a freshly-allocated XRGB buffer.
 *
 * On success returns JPEG_OK and writes:
 *   *out_pixels - heap pointer to width*height uint32_t pixels
 *                 (caller frees with kfree)
 *   *out_w, *out_h - image dimensions
*/
int jpeg_decode_mem(const uint8_t *data, uint32_t len,
                    uint32_t **out_pixels, int *out_w, int *out_h);

#endif /* JPEG_H */
