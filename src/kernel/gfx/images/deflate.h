/**
 * @file deflate.h
 * @brief Declare raw DEFLATE decompression.
 *
 * The decoder handles stored blocks and compressed blocks with fixed or
 * dynamic Huffman codes.
 */

#ifndef DEFLATE_H
#define DEFLATE_H

#include "types.h"

#define KDEFLATE_OK   0
#define KDEFLATE_ERR -1

/* Decode raw DEFLATE bytes (no zlib wrapper) into a caller-provided
 * output buffer. out_len is the expected uncompressed size; under- or
 * over-runs are reported as KDEFLATE_ERR.
 *
 * Returns KDEFLATE_OK on success, KDEFLATE_ERR on any malformed input
 * or buffer mismatch.*/
int kdeflate_raw(const uint8_t *src, uint32_t src_len,
                 uint8_t *out, uint32_t out_len);

#endif /* DEFLATE_H */
