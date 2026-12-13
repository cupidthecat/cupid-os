/**
 * @file cupiddis_internal.h
 * @brief Declare internal interfaces for CupidDis inspection and reporting.
 *
 * Shares report readers, code checks, ordering, and text output operations.
 */

#ifndef CUPID_TOOLCHAIN_CUPIDDIS_INTERNAL_H
#define CUPID_TOOLCHAIN_CUPIDDIS_INTERNAL_H

#include "cupiddis.h"

#define DIS_U32_MAX 4294967295u
#define DIS_ELF32_SHT_NULL 0u
#define DIS_ELF32_SHT_SYMTAB 2u
#define DIS_ELF32_SHT_STRTAB 3u
#define DIS_ELF32_SHT_REL 9u
#define DIS_ELF32_PT_GNU_STACK 0x6474e551u
typedef struct {
  const ctool_dis_report_t *report;
  ctool_u32 section_file_index;
  ctool_u32 claimed_count;
  ctool_u32 claimed_indices[CTOOL_X86_MAX_FIELDS];
  ctool_u64 matched_count;
} dis_relocation_ownership_t;

typedef enum {
  DIS_RAW_MAP_VALID = 0,
  DIS_RAW_MAP_NO_RANGES,
  DIS_RAW_MAP_MISSING_STORAGE,
  DIS_RAW_MAP_EMPTY_INPUT,
  DIS_RAW_MAP_TOO_MANY_RANGES,
  DIS_RAW_MAP_NONZERO_START,
  DIS_RAW_MAP_INVALID_KIND,
  DIS_RAW_MAP_OUTSIDE_INPUT,
  DIS_RAW_MAP_UNORDERED
} dis_raw_map_issue_t;

typedef struct {
  ctool_u32 address;
  ctool_u32 memory_size;
  ctool_bytes_t contents;
} dis_exec_region_t;

ctool_status_t dis_bad_request(ctool_job_t *job, const ctool_source_t *source,
                               const char *message);

ctool_bool dis_x86_mode_valid(ctool_x86_mode_t mode);
ctool_x86_mode_t dis_raw_range_mode(ctool_dis_raw_range_kind_t kind);
dis_raw_map_issue_t dis_raw_map_issue(ctool_u32 source_size,
                                      const ctool_dis_raw_range_t *ranges,
                                      ctool_u32 range_count);
const char *dis_raw_map_message(dis_raw_map_issue_t issue);
const char *dis_raw_edge_issue(const ctool_source_t *source,
                               const ctool_dis_request_t *request);
ctool_status_t
dis_prepare_raw_policy_summaries(ctool_job_t *job,
                                 const ctool_x86_decoder_t *decoder,
                                 ctool_dis_report_t *report);

ctool_u32 dis_find_field_relocation(const ctool_dis_report_t *report,
                                    ctool_u32 section_file_index,
                                    ctool_u32 logical_address,
                                    ctool_u32 instruction_offset,
                                    const ctool_x86_field_t *field,
                                    const ctool_u8 *relocation_claimed);
ctool_i32 dis_signed_bits(ctool_u32 value);
ctool_u32 dis_relative_target(ctool_u32 logical_address,
                              const ctool_x86_decoded_t *decoded,
                              const ctool_x86_operand_t *operand);
void dis_instruction_start_set(ctool_u8 *starts, ctool_u32 offset);
ctool_bool dis_instruction_start_get(const ctool_u8 *starts, ctool_u32 offset);
ctool_status_t
dis_prepare_rel_policy_summaries(ctool_job_t *job,
                                 const ctool_x86_decoder_t *decoder,
                                 ctool_dis_report_t *report);
ctool_bool dis_exec_programs_are_static(const ctool_elf32_object_t *object);
ctool_status_t
dis_prepare_exec_policy_summaries(ctool_job_t *job,
                                  const ctool_x86_decoder_t *decoder,
                                  ctool_dis_report_t *report);
ctool_status_t dis_summarize_region(ctool_job_t *job,
                                    const ctool_x86_decoder_t *decoder,
                                    ctool_bytes_t bytes, ctool_x86_mode_t mode,
                                    dis_relocation_ownership_t *ownership,
                                    ctool_dis_decode_summary_t *summary,
                                    ctool_u8 *instruction_starts,
                                    ctool_u32 map_base);
ctool_status_t dis_prepare_decode_summary(ctool_job_t *job,
                                          const ctool_x86_decoder_t *decoder,
                                          ctool_dis_report_t *report);

ctool_status_t dis_literal(ctool_text_sink_t output, const char *text);
ctool_status_t dis_string(ctool_text_sink_t output, ctool_string_t text);
ctool_status_t dis_decimal(ctool_text_sink_t output, ctool_u32 value);
ctool_status_t dis_hex_fixed(ctool_text_sink_t output, ctool_u32 value,
                             ctool_u32 digits);
ctool_status_t dis_hex_u32(ctool_text_sink_t output, ctool_u32 value);
ctool_status_t dis_hex_value(ctool_text_sink_t output, ctool_u32 value);
ctool_status_t dis_space(ctool_text_sink_t output);
const ctool_elf32_section_t *dis_section(const ctool_elf32_object_t *object,
                                         ctool_u32 file_index);
const ctool_elf32_symbol_t *dis_symbol(const ctool_elf32_object_t *object,
                                       ctool_u32 file_index);
ctool_status_t dis_render_header(const ctool_dis_report_t *report,
                                 ctool_text_sink_t output);
ctool_status_t dis_render_sections(const ctool_dis_report_t *report,
                                   ctool_text_sink_t output);
ctool_status_t dis_render_imports(const ctool_dis_report_t *report,
                                  ctool_text_sink_t output);
ctool_status_t dis_render_symbols(const ctool_dis_report_t *report,
                                  ctool_text_sink_t output);
ctool_status_t dis_render_symbol_addend(ctool_text_sink_t output,
                                        const ctool_elf32_object_t *object,
                                        const ctool_elf32_symbol_t *symbol,
                                        ctool_bool addend_known,
                                        ctool_i32 addend);
ctool_status_t dis_render_relocations(const ctool_dis_report_t *report,
                                      ctool_text_sink_t output);
ctool_status_t dis_render_nm(const ctool_dis_report_t *report,
                             ctool_text_sink_t output);

ctool_u32 dis_symbol_address(const ctool_elf32_object_t *object,
                             const ctool_elf32_symbol_t *symbol);
ctool_status_t dis_render_disassembly(ctool_job_t *job,
                                      const ctool_dis_report_t *report,
                                      ctool_text_sink_t output);

char dis_nm_type(const ctool_elf32_object_t *object,
                 const ctool_elf32_symbol_t *symbol);
ctool_status_t dis_prepare_raw_label_order(ctool_job_t *job,
                                           ctool_dis_report_t *report);
ctool_status_t dis_prepare_report_orders(ctool_job_t *job,
                                         ctool_dis_report_t *report);

#endif
