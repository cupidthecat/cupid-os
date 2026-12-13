/**
 * @file as.h
 * @brief Declare the in-kernel CupidASM commands and JIT address ranges.
 *
 * The shell can run a source file immediately or save its assembled output.
 * Boot code calls the self-test to check the bindings and raw image map.
 */

#ifndef AS_H
#define AS_H

#include "types.h"

#define AS_MAX_CODE (1024u * 1024u)
#define AS_MAX_DATA (1024u * 1024u)

#define AS_JIT_CODE_BASE 0x01A00000u
#define AS_JIT_DATA_BASE 0x01B00000u

void as_jit(const char *path);
void as_aot(const char *src_path, const char *out_path);
void as_write_artifact(const char *src_path, const char *out_path,
                       const char *map_path, uint32_t format);
void as_kernel_selftest(void);

#endif
