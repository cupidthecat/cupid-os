/**
 * @file ctool_kernel.h
 * @brief Declare the kernel adapter for toolchain jobs.
 *
 * Kernel tools use the job configuration for allocation and diagnostics.
 * The file callbacks let a publisher inspect, read and replace VFS files.
 */

#ifndef CUPID_TOOLCHAIN_KERNEL_ADAPTER_H
#define CUPID_TOOLCHAIN_KERNEL_ADAPTER_H

#include "ctool.h"

ctool_job_config_t ctool_kernel_job_config(ctool_limits_t limits);
ctool_status_t ctool_kernel_inspect(void *context, ctool_string_t path, ctool_bool *exists_out);
ctool_status_t ctool_kernel_read_file(void *context, ctool_string_t path,
                                      ctool_mut_bytes_t destination, ctool_u32 *size_out);
ctool_status_t ctool_kernel_write_all(void *context, ctool_string_t path, ctool_bytes_t contents);
ctool_status_t ctool_kernel_replace(void *context, ctool_string_t source, ctool_string_t destination);
ctool_status_t ctool_kernel_remove(void *context, ctool_string_t path);
void ctool_kernel_selftest(void);

#endif
