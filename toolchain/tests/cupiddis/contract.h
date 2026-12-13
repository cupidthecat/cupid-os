/**
 * @file contract.h
 * @brief Share CupidDis test fixtures and mode entry points.
 *
 * The driver owns job setup, captured output and summary checks. The raw
 * and image tests share these helpers and return a process exit status.
 */

#ifndef CUPIDDIS_TEST_CONTRACT_H
#define CUPIDDIS_TEST_CONTRACT_H

#include "ctool.h"
#include "ctool_host.h"
#include "cupiddis.h"

#include <stddef.h>

typedef struct {
    char bytes[32768];
    ctool_u32 size;
    ctool_u32 fail_after;
    ctool_job_t *emit_job;
    ctool_bool emitted;
} capture_t;

ctool_text_sink_t dis_test_capture_sink(capture_t *capture);
int dis_test_check_status(ctool_status_t actual, ctool_status_t expected, const char *operation);
int dis_test_contains(const capture_t *capture, const char *needle, const char *operation);
ctool_u32 dis_test_count_occurrences(const capture_t *capture, const char *needle);
int dis_test_is_zeroed(const void *value, size_t size);
int dis_test_check_diagnostic(const ctool_job_t *job, ctool_u32 index, ctool_u32 code,
                            const char *message, const char *operation);
int dis_test_open_job(ctool_host_adapter_t *adapter, ctool_job_t **job);
ctool_dis_request_t dis_test_raw_request(ctool_x86_mode_t mode, ctool_u32 base_address);
int dis_test_decode_ownership_counts_equal(const ctool_dis_decode_summary_t *left,
                                         const ctool_dis_decode_summary_t *right);
int dis_test_summaries_equal(const ctool_dis_decode_summary_t *left,
                           const ctool_dis_decode_summary_t *right);
int dis_test_target_summary_matches(const ctool_dis_decode_summary_t *summary, ctool_u64 total,
                                  ctool_u64 outside_image, ctool_u64 outside_section,
                                  ctool_u64 data, ctool_u64 wrong_mode, ctool_u64 mid_instruction,
                                  const char *operation);
void dis_test_put_le32(ctool_u8 *bytes, ctool_u32 offset, ctool_u32 value);
ctool_u32 dis_test_get_le32(const ctool_u8 *bytes, ctool_u32 offset);

int dis_test_run_raw(void);
int dis_test_run_raw_map_text(void);
int dis_test_run_anchors(void);
int dis_test_run_exec(void);
int dis_test_run_pe32(void);

#endif
