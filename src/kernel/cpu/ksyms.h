/**
 * @file ksyms.h
 * @brief Declare symbol lookup and stack frame reporting.
 *
 * CupidBuild runs CupidDis and CupidObj on the first kernel link to generate
 * ksyms_data.cc. A lookup returns the function name and byte offset when
 * available. The backtrace callback also receives the raw address.
 */

#ifndef KSYMS_H
#define KSYMS_H

#include "types.h"

/* Look up the function containing addr.  On match, sets *off_out to
 * (addr - function_start) and returns the function name (NUL-term).
 * Returns NULL if no symbol contains addr or the blob is unavailable.*/
const char *ksym_lookup(uint32_t addr, uint32_t *off_out);

/* Walk the EBP frame chain starting from start_ebp, calling print_line
 * for each frame.  start_eip is printed as frame #0; thereafter return
 * addresses are read from each frame.  Caps at max_frames.*/
void ksym_backtrace(uint32_t start_ebp, uint32_t start_eip, int max_frames,
                    void (*print_line)(int frame, uint32_t addr,
                                       const char *name, uint32_t off));

#endif
