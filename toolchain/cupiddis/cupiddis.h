/**
 * @file cupiddis.h
 * @brief Declare CupidDis inspection and rendering.
 *
 * Structured reports separate decoding and validation from text output and
 * support explicit raw image maps.
 */

#ifndef CUPID_TOOLCHAIN_CUPIDDIS_H
#define CUPID_TOOLCHAIN_CUPIDDIS_H

#include "ctool.h"
#include "elf32.h"
#include "pe32.h"
#include "x86.h"

/* Platform-neutral inspection seam shared by the hosted and kernel CupidDis
 * drivers.  Parsing and decoding stay behind this interface; reports retain
 * typed file metadata so in-process consumers never need to scrape text. */

typedef enum {
  CTOOL_DIS_INPUT_RAW = 0,
  CTOOL_DIS_INPUT_ELF32,
  CTOOL_DIS_INPUT_PE32
} ctool_dis_input_t;

#define CTOOL_DIS_VIEW_HEADER 0x00000001u
#define CTOOL_DIS_VIEW_SECTIONS 0x00000002u
#define CTOOL_DIS_VIEW_SYMBOLS 0x00000004u
#define CTOOL_DIS_VIEW_RELOCATIONS 0x00000008u
#define CTOOL_DIS_VIEW_DISASSEMBLY 0x00000010u
#define CTOOL_DIS_VIEW_IMPORTS 0x00000020u
#define CTOOL_DIS_VIEW_ALL 0x0000003fu

/* Raw, relocatable ELF32, linked ELF32, and static PE32 callers can ask
 * CupidDis to classify constant direct relative targets. ELF and PE requests
 * must include the disassembly view.
 * Inspection still succeeds for structurally valid code, so a caller that
 * enforces this policy rejects a report when the input-specific invalid target
 * counters below are nonzero. */
#define CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS 0x00000001u
/* Static ELF32 and PE32 callers can also ask CupidDis to classify code anchors
 * against decoded instruction starts. Relocatable ELF checks every defined
 * function symbol in an executable PROGBITS section. Linked ELF checks the
 * entry point and each defined function symbol against file-backed executable
 * load regions. PE checks the entry point because the bounded profile carries
 * no symbol table. Invalid anchors use the typed counters below. */
#define CTOOL_DIS_POLICY_CODE_ANCHORS 0x00000002u
/* Raw callers can bind each represented call or jump to the source-resolved
 * edge metadata published beside the range map. */
#define CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES 0x00000004u
#define CTOOL_DIS_POLICY_ALL                                               \
  (CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS | CTOOL_DIS_POLICY_CODE_ANCHORS | \
   CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES)

typedef enum {
  CTOOL_DIS_TEXT_CUPID = 0,
  CTOOL_DIS_TEXT_NM
} ctool_dis_text_t;

typedef struct {
  ctool_u32 address;
  ctool_string_t name;
} ctool_dis_label_t;

#define CTOOL_DIS_RAW_RANGE_MAP ((ctool_x86_mode_t)0)
/* Compatibility alias for the former map selector. */
#define CTOOL_DIS_RAW_MODE_MAP CTOOL_DIS_RAW_RANGE_MAP

typedef enum {
  CTOOL_DIS_RAW_RANGE_CODE16 = 1,
  CTOOL_DIS_RAW_RANGE_CODE32,
  CTOOL_DIS_RAW_RANGE_DATA
} ctool_dis_raw_range_kind_t;

/* A mapped raw request starts with one range at offset zero.  Later ranges
 * change the code or data kind at strictly increasing byte offsets.  The
 * caller owns boundary selection.  A fixed-mode request leaves the range
 * pointer null and the count zero. */
typedef struct {
  ctool_u32 offset;
  ctool_dis_raw_range_kind_t kind;
} ctool_dis_raw_range_t;

typedef enum {
  CTOOL_DIS_RAW_EDGE_RELATIVE = 1,
  CTOOL_DIS_RAW_EDGE_FAR,
  CTOOL_DIS_RAW_EDGE_INDIRECT
} ctool_dis_raw_edge_kind_t;

typedef enum {
  CTOOL_DIS_RAW_EDGE_LOCAL = 1,
  CTOOL_DIS_RAW_EDGE_EXTERNAL,
  CTOOL_DIS_RAW_EDGE_UNPROVABLE
} ctool_dis_raw_edge_class_t;

#define CTOOL_DIS_RAW_EDGE_NO_TARGET 0xffffffffu

typedef struct {
  ctool_u32 source_offset;
  ctool_dis_raw_edge_kind_t kind;
  ctool_dis_raw_edge_class_t class_id;
  ctool_u32 target_offset;
  ctool_u32 target_address;
  ctool_x86_mode_t target_mode;
  ctool_u32 target_segment;
} ctool_dis_raw_edge_t;

#define CTOOL_DIS_RAW_MAP_MAX_BYTES 1048576u

/* Parsed v1/v2 text metadata. Arrays belong to the parsing job's arena and
 * remain valid until that arena is rewound or the job closes. The text bytes
 * are not borrowed. Callers must match image_size to the raw image they load. */
typedef struct {
  ctool_u32 image_size;
  ctool_u32 base_address;
  const ctool_dis_raw_range_t *ranges;
  ctool_u32 range_count;
  const ctool_dis_raw_edge_t *edges;
  ctool_u32 edge_count;
  ctool_bool edge_metadata_present;
} ctool_dis_raw_map_t;

/* On failure map_out is zero and operation allocations are rewound.
 * message_out receives a static error string, or null on success. */
ctool_status_t ctool_dis_parse_raw_map(ctool_job_t *job,
                                      ctool_bytes_t contents,
                                      ctool_dis_raw_map_t *map_out,
                                      const char **message_out);

/* Decode counts cover code regions selected for disassembly.  Bytes in
 * declared raw DATA ranges and non-executable object regions are not decoded
 * or counted. Relocation counts cover relocations whose targets are executable
 * ET_REL sections.  An unmatched relocation does not name a compatible
 * four-byte field in a decoded instruction.  Direct-relative target counts
 * are populated only when the matching policy is selected.  Outside-image and
 * data counts belong to raw or linked ET_EXEC input; for ET_EXEC they mean an
 * address outside every load region or inside loaded bytes without file-backed
 * executable code.  Outside-section counts belong to ET_REL.  Far pointers
 * and register or memory targets are outside that policy. */
typedef struct {
  ctool_u64 known_count;
  ctool_u64 unknown_count;
  ctool_u64 invalid_count;
  ctool_u64 truncated_count;
  ctool_u64 executable_relocation_count;
  ctool_u64 unmatched_executable_relocation_count;
  ctool_u64 direct_relative_target_count;
  ctool_u64 direct_relative_outside_image_count;
  ctool_u64 direct_relative_data_count;
  ctool_u64 direct_relative_wrong_mode_count;
  ctool_u64 direct_relative_mid_instruction_count;
  ctool_u64 direct_relative_outside_section_count;
  ctool_u64 code_anchor_count;
  ctool_u64 code_anchor_outside_executable_count;
  ctool_u64 code_anchor_mid_instruction_count;
  ctool_u64 source_control_edge_count;
  ctool_u64 source_control_edge_local_count;
  ctool_u64 source_control_edge_external_count;
  ctool_u64 source_control_edge_unprovable_count;
  ctool_u64 source_control_edge_invalid_count;
  ctool_u64 source_control_edge_source_mismatch_count;
  ctool_u64 source_control_edge_target_mismatch_count;
  ctool_u64 source_control_edge_target_mode_mismatch_count;
} ctool_dis_decode_summary_t;

typedef struct {
  ctool_dis_input_t input;
  ctool_u32 views;
  ctool_u32 policies;
  ctool_x86_mode_t raw_mode;
  ctool_u32 raw_base_address;
  const ctool_dis_raw_range_t *raw_ranges;
  ctool_u32 raw_range_count;
  const ctool_dis_raw_edge_t *raw_edges;
  ctool_u32 raw_edge_count;
  ctool_bool raw_edge_metadata_present;
  const ctool_dis_label_t *labels;
  ctool_u32 label_count;
} ctool_dis_request_t;

typedef struct {
  const ctool_source_t *source;
  ctool_dis_input_t input;
  ctool_u32 views;
  ctool_u32 policies;
  ctool_x86_mode_t mode;
  ctool_u32 base_address;
  const ctool_dis_raw_range_t *raw_ranges;
  ctool_u32 raw_range_count;
  const ctool_dis_raw_edge_t *raw_edges;
  ctool_u32 raw_edge_count;
  ctool_bool raw_edge_metadata_present;
  const ctool_dis_label_t *labels;
  ctool_u32 label_count;
  const ctool_u32 *raw_label_order;
  ctool_u32 raw_label_order_count;
  ctool_elf32_object_t elf32;
  ctool_pe32_image_t pe32;
  const ctool_u32 *function_order;
  ctool_u32 function_order_count;
  const ctool_u32 *symbol_order;
  ctool_u32 symbol_order_count;
  const ctool_u32 *relocation_order;
  ctool_u32 relocation_order_count;
  const ctool_u32 *relocation_site_order;
  ctool_u32 relocation_site_order_count;
  ctool_dis_decode_summary_t decode_summary;
} ctool_dis_report_t;

typedef enum {
  CTOOL_DIS_DIAG_INVALID_REQUEST = 0x05000001u,
  CTOOL_DIS_DIAG_ADDRESS_OVERFLOW = 0x05000002u,
  CTOOL_DIS_DIAG_OUTPUT = 0x05000003u
} ctool_dis_diag_code_t;

ctool_status_t ctool_dis_inspect(ctool_job_t *job,
                                  const ctool_source_t *source,
                                  const ctool_dis_request_t *request,
                                  ctool_dis_report_t *report_out);
ctool_status_t ctool_dis_inspect_indexed(
    ctool_job_t *job, const ctool_x86_decoder_t *decoder,
    const ctool_source_t *source, const ctool_dis_request_t *request,
    ctool_dis_report_t *report_out);
ctool_status_t ctool_dis_render(ctool_job_t *job,
                                 const ctool_dis_report_t *report,
                                 ctool_dis_text_t text,
                                 ctool_text_sink_t output);

/* The source descriptor and bytes, raw mode ranges, raw control edges, raw
 * labels and their names, and all ELF or PE names and payload views are
 * borrowed and must outlive rendering. ELF and PE metadata arrays and every
 * raw/function/symbol/relocation order array are owned by the inspecting job's
 * arena, so that job must also outlive rendering.  Only an unmodified report
 * returned successfully by ctool_dis_inspect may be passed to
 * ctool_dis_render.
 *
 * Inspection failures zero report_out and rewind allocations made by the
 * operation.  Indexed inspection borrows an immutable prepared decoder that
 * must outlive the call.  Rendering is streaming and deterministic; a failing
 * output adapter may already have accepted an earlier prefix. */

#endif
