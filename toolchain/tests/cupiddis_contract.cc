/**
 * @file cupiddis_contract.cc
 * @brief Run the CupidDis contract and check relocatable objects.
 *
 * The driver dispatches raw and executable tests, checks ELF32 relocations
 * and symbols, and provides shared output and diagnostic helpers.
 */

#include "cupiddis/contract.h"
#include "elf32.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ctool_status_t capture_write(void *context, ctool_bytes_t text) {
    capture_t *capture = (capture_t *)context;
    if (capture->emit_job != (ctool_job_t *)0 && capture->emitted == CTOOL_FALSE) {
        ctool_diagnostic_t diagnostic;
        ctool_status_t status;
        diagnostic.severity = CTOOL_DIAG_NOTE;
        diagnostic.code = 0x0500fff0u;
        diagnostic.path = ctool_string("/sink");
        diagnostic.line = 0u;
        diagnostic.column = 0u;
        diagnostic.message = ctool_string("sink allocation survives rendering");
        status = ctool_job_emit(capture->emit_job, &diagnostic);
        if (status != CTOOL_OK) {
            return status;
        }
        capture->emitted = CTOOL_TRUE;
    }
    if (capture->fail_after != 0u && capture->size + text.size > capture->fail_after) {
        return CTOOL_ERR_IO;
    }
    if (text.size > (ctool_u32)sizeof(capture->bytes) - capture->size - 1u) {
        return CTOOL_ERR_LIMIT;
    }
    if (text.size != 0u) {
        (void)memcpy(capture->bytes + capture->size, text.data, text.size);
    }
    capture->size += text.size;
    capture->bytes[capture->size] = '\0';
    return CTOOL_OK;
}

static ctool_status_t invalid_sink_write(void *context, ctool_bytes_t text) {
    (void)context;
    (void)text;
    return CTOOL_ERR_INVALID_ARGUMENT;
}

ctool_text_sink_t dis_test_capture_sink(capture_t *capture) {
    ctool_text_sink_t sink;
    sink.context = capture;
    sink.write = capture_write;
    return sink;
}

int dis_test_check_status(ctool_status_t actual, ctool_status_t expected, const char *operation) {
    if (actual != expected) {
        (void)fprintf(stderr, "%s: expected %s, got %s\n", operation, ctool_status_name(expected),
                      ctool_status_name(actual));
        return 0;
    }
    return 1;
}

int dis_test_contains(const capture_t *capture, const char *needle, const char *operation) {
    if (strstr(capture->bytes, needle) == (char *)0) {
        (void)fprintf(stderr, "%s: missing `%s` in:\n%s", operation, needle, capture->bytes);
        return 0;
    }
    return 1;
}

ctool_u32 dis_test_count_occurrences(const capture_t *capture, const char *needle) {
    const char *cursor = capture->bytes;
    size_t needle_size = strlen(needle);
    ctool_u32 count = 0u;
    while (needle_size != 0u && (cursor = strstr(cursor, needle)) != (char *)0) {
        count++;
        cursor += needle_size;
    }
    return count;
}

int dis_test_is_zeroed(const void *value, size_t size) {
    const unsigned char *bytes = (const unsigned char *)value;
    size_t index;
    for (index = 0u; index < size; index++) {
        if (bytes[index] != 0u) {
            return 0;
        }
    }
    return 1;
}

int dis_test_check_diagnostic(const ctool_job_t *job, ctool_u32 index, ctool_u32 code,
                            const char *message, const char *operation) {
    const ctool_diagnostic_t *diagnostic = ctool_job_diagnostic(job, index);
    if (diagnostic == (const ctool_diagnostic_t *)0 || diagnostic->code != code ||
        strcmp(diagnostic->message.data, message) != 0) {
        (void)fprintf(stderr, "%s: diagnostic differs\n", operation);
        return 0;
    }
    return 1;
}

int dis_test_open_job(ctool_host_adapter_t *adapter, ctool_job_t **job) {
    ctool_job_config_t config;
    ctool_status_t status = ctool_host_adapter_init(adapter, ".");
    if (!dis_test_check_status(status, CTOOL_OK, "host adapter init")) {
        return 0;
    }
    config = ctool_host_job_config(adapter, ctool_default_limits());
    status = ctool_job_open(&config, job);
    return dis_test_check_status(status, CTOOL_OK, "job open");
}

ctool_dis_request_t dis_test_raw_request(ctool_x86_mode_t mode, ctool_u32 base_address) {
    ctool_dis_request_t request;
    (void)memset(&request, 0, sizeof(request));
    request.input = CTOOL_DIS_INPUT_RAW;
    request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
    request.raw_mode = mode;
    request.raw_base_address = base_address;
    return request;
}

int dis_test_decode_ownership_counts_equal(const ctool_dis_decode_summary_t *left,
                                         const ctool_dis_decode_summary_t *right) {
    return left->known_count == right->known_count && left->unknown_count == right->unknown_count &&
           left->invalid_count == right->invalid_count &&
           left->truncated_count == right->truncated_count &&
           left->executable_relocation_count == right->executable_relocation_count &&
           left->unmatched_executable_relocation_count ==
               right->unmatched_executable_relocation_count;
}

int dis_test_summaries_equal(const ctool_dis_decode_summary_t *left,
                           const ctool_dis_decode_summary_t *right) {
    return left->known_count == right->known_count && left->unknown_count == right->unknown_count &&
                   left->invalid_count == right->invalid_count &&
                   left->truncated_count == right->truncated_count &&
                   left->executable_relocation_count == right->executable_relocation_count &&
                   left->unmatched_executable_relocation_count ==
                       right->unmatched_executable_relocation_count &&
                   left->direct_relative_target_count == right->direct_relative_target_count &&
                   left->direct_relative_outside_image_count ==
                       right->direct_relative_outside_image_count &&
                   left->direct_relative_outside_section_count ==
                       right->direct_relative_outside_section_count &&
                   left->direct_relative_data_count == right->direct_relative_data_count &&
                   left->direct_relative_wrong_mode_count ==
                       right->direct_relative_wrong_mode_count &&
                   left->direct_relative_mid_instruction_count ==
                       right->direct_relative_mid_instruction_count &&
                   left->code_anchor_count == right->code_anchor_count &&
                   left->code_anchor_outside_executable_count ==
                       right->code_anchor_outside_executable_count &&
                   left->code_anchor_mid_instruction_count ==
                       right->code_anchor_mid_instruction_count &&
                   left->source_control_edge_count == right->source_control_edge_count &&
                   left->source_control_edge_local_count ==
                       right->source_control_edge_local_count &&
                   left->source_control_edge_external_count ==
                       right->source_control_edge_external_count &&
                   left->source_control_edge_unprovable_count ==
                       right->source_control_edge_unprovable_count &&
                   left->source_control_edge_invalid_count ==
                       right->source_control_edge_invalid_count &&
                   left->source_control_edge_source_mismatch_count ==
                       right->source_control_edge_source_mismatch_count &&
                   left->source_control_edge_target_mismatch_count ==
                       right->source_control_edge_target_mismatch_count &&
                   left->source_control_edge_target_mode_mismatch_count ==
                       right->source_control_edge_target_mode_mismatch_count
               ? 1
               : 0;
}

static int check_unowned_absolute_memory_relocation(ctool_job_t *job, const ctool_source_t *source,
                                                    const ctool_dis_request_t *request,
                                                    ctool_u64 executable_count,
                                                    const char *operation) {
    ctool_dis_report_t report;
    capture_t capture;
    ctool_status_t status;
    (void)memset(&capture, 0, sizeof(capture));
    status = ctool_dis_inspect(job, source, request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, operation) ||
        report.decode_summary.executable_relocation_count != executable_count ||
        report.decode_summary.unmatched_executable_relocation_count != 1u ||
        !dis_test_contains(&capture, "dword [0x0]", operation) ||
        strstr(capture.bytes, "dword [external]") != (char *)0) {
        (void)fprintf(stderr, "%s claimed operand ownership\n", operation);
        return 0;
    }
    return 1;
}

static int run_indexed(void) {
    static const ctool_u8 clean[] = {0x90u, 0xc3u};
    static const ctool_u8 mixed[] = {0x90u, 0x0fu, 0xffu, 0xc0u, 0x66u, 0x66u, 0x90u, 0x0fu};

    static const struct {
        const char *path;
        const ctool_u8 *bytes;
        ctool_u32 size;
    } inputs[] = {{"/clean.bin", clean, (ctool_u32)sizeof(clean)},
                  {"/mixed.bin", mixed, (ctool_u32)sizeof(mixed)}};

    ctool_host_adapter_t owner_adapter;
    ctool_host_adapter_t caller_adapter;
    ctool_job_t *owner_job;
    ctool_job_t *caller_job;
    const ctool_x86_decoder_t *decoder;
    ctool_dis_request_t request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
    ctool_dis_report_t exhaustive;
    ctool_dis_report_t indexed;
    ctool_source_t source;
    ctool_status_t status;
    ctool_u32 input;
    if (!dis_test_open_job(&owner_adapter, &owner_job)) {
        return 1;
    }
    status = ctool_x86_decoder_prepare(owner_job, &decoder);
    if (!dis_test_check_status(status, CTOOL_OK, "indexed inspector decoder prepare") ||
        !dis_test_open_job(&caller_adapter, &caller_job)) {
        ctool_job_close(owner_job);
        return 1;
    }
    for (input = 0u; input < (ctool_u32)(sizeof(inputs) / sizeof(inputs[0])); input++) {
        source.path.text = ctool_string(inputs[input].path);
        source.contents = ctool_bytes(inputs[input].bytes, inputs[input].size);
        status = ctool_dis_inspect(caller_job, &source, &request, &exhaustive);
        if (status == CTOOL_OK) {
            status = ctool_dis_inspect_indexed(caller_job, decoder, &source, &request, &indexed);
        }
        if (!dis_test_check_status(status, CTOOL_OK, "indexed inspector reuse") ||
            !dis_test_summaries_equal(&exhaustive.decode_summary, &indexed.decode_summary)) {
            (void)fprintf(stderr, "indexed inspector summary differs for %s\n", inputs[input].path);
            ctool_job_close(caller_job);
            ctool_job_close(owner_job);
            return 1;
        }
    }
    (void)memset(&indexed, 0xa5, sizeof(indexed));
    status = ctool_dis_inspect_indexed(caller_job, (const ctool_x86_decoder_t *)0, &source,
                                       &request, &indexed);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "indexed inspector null decoder") ||
        !dis_test_is_zeroed(&indexed, sizeof(indexed))) {
        ctool_job_close(caller_job);
        ctool_job_close(owner_job);
        return 1;
    }
    ctool_job_close(caller_job);
    ctool_job_close(owner_job);
    (void)puts("indexed: ok");
    return 0;
}

int dis_test_target_summary_matches(const ctool_dis_decode_summary_t *summary, ctool_u64 total,
                                  ctool_u64 outside_image, ctool_u64 outside_section,
                                  ctool_u64 data, ctool_u64 wrong_mode, ctool_u64 mid_instruction,
                                  const char *operation) {
    if (summary->direct_relative_target_count != total ||
        summary->direct_relative_outside_image_count != outside_image ||
        summary->direct_relative_outside_section_count != outside_section ||
        summary->direct_relative_data_count != data ||
        summary->direct_relative_wrong_mode_count != wrong_mode ||
        summary->direct_relative_mid_instruction_count != mid_instruction) {
        (void)fprintf(stderr,
                      "%s: target summary differs: "
                      "%llu/%llu/%llu/%llu/%llu/%llu\n",
                      operation, (unsigned long long)summary->direct_relative_target_count,
                      (unsigned long long)summary->direct_relative_outside_image_count,
                      (unsigned long long)summary->direct_relative_outside_section_count,
                      (unsigned long long)summary->direct_relative_data_count,
                      (unsigned long long)summary->direct_relative_wrong_mode_count,
                      (unsigned long long)summary->direct_relative_mid_instruction_count);
        return 0;
    }
    return 1;
}

static int build_local_target_object(ctool_job_t *job, const ctool_u8 *text, ctool_u32 text_size,
                                     ctool_buffer_t **buffer_out) {
    ctool_elf32_section_spec_t section;
    ctool_elf32_object_spec_t object;
    ctool_status_t status =
        ctool_job_open_buffer(job, 256u, ctool_default_limits().output_bytes, buffer_out);
    if (status != CTOOL_OK) {
        return 0;
    }
    (void)memset(&section, 0, sizeof(section));
    section.name = ctool_string(".text");
    section.type = CTOOL_ELF32_SHT_PROGBITS;
    section.flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR;
    section.alignment = 1u;
    section.size = text_size;
    section.contents = ctool_bytes(text, text_size);
    (void)memset(&object, 0, sizeof(object));
    object.sections = &section;
    object.section_count = 1u;
    status = ctool_elf32_write(job, &object, *buffer_out);
    if (status != CTOOL_OK) {
        ctool_buffer_close(*buffer_out);
        *buffer_out = (ctool_buffer_t *)0;
        return 0;
    }
    return 1;
}

static int build_relocated_local_target_object(ctool_job_t *job, ctool_buffer_t **buffer_out) {
    static const ctool_u8 text[] = {0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0xc3u};
    ctool_elf32_section_spec_t section;
    ctool_elf32_symbol_spec_t symbol;
    ctool_elf32_relocation_spec_t relocation;
    ctool_elf32_object_spec_t object;
    ctool_status_t status =
        ctool_job_open_buffer(job, 256u, ctool_default_limits().output_bytes, buffer_out);
    if (status != CTOOL_OK) {
        return 0;
    }
    (void)memset(&section, 0, sizeof(section));
    section.name = ctool_string(".text");
    section.type = CTOOL_ELF32_SHT_PROGBITS;
    section.flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR;
    section.alignment = 1u;
    section.size = (ctool_u32)sizeof(text);
    section.contents = ctool_bytes(text, (ctool_u32)sizeof(text));
    (void)memset(&symbol, 0, sizeof(symbol));
    symbol.name = ctool_string("external");
    symbol.binding = CTOOL_ELF32_BIND_GLOBAL;
    symbol.type = CTOOL_ELF32_SYMBOL_FUNCTION;
    symbol.visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbol.placement = CTOOL_ELF32_SYMBOL_UNDEFINED;
    symbol.section = CTOOL_ELF32_NO_SECTION;
    relocation.target_section = 0u;
    relocation.offset = 1u;
    relocation.symbol = 0u;
    relocation.type = CTOOL_ELF32_R_386_PC32;
    relocation.addend = -4;
    (void)memset(&object, 0, sizeof(object));
    object.sections = &section;
    object.section_count = 1u;
    object.symbols = &symbol;
    object.symbol_count = 1u;
    object.relocations = &relocation;
    object.relocation_count = 1u;
    status = ctool_elf32_write(job, &object, *buffer_out);
    if (status != CTOOL_OK) {
        ctool_buffer_close(*buffer_out);
        *buffer_out = (ctool_buffer_t *)0;
        return 0;
    }
    return 1;
}

static int build_two_section_local_target_object(ctool_job_t *job, ctool_buffer_t **buffer_out) {
    static const ctool_u8 first_text[] = {0x90u, 0x90u, 0x90u, 0xc3u};
    static const ctool_u8 second_text[] = {0xebu, 0x01u, 0xb8u, 0x00u, 0x00u, 0x00u, 0x00u, 0xc3u};
    ctool_elf32_section_spec_t sections[2];
    ctool_elf32_object_spec_t object;
    ctool_status_t status =
        ctool_job_open_buffer(job, 256u, ctool_default_limits().output_bytes, buffer_out);
    if (status != CTOOL_OK) {
        return 0;
    }
    (void)memset(sections, 0, sizeof(sections));
    sections[0].name = ctool_string(".text.first");
    sections[0].type = CTOOL_ELF32_SHT_PROGBITS;
    sections[0].flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR;
    sections[0].alignment = 1u;
    sections[0].size = (ctool_u32)sizeof(first_text);
    sections[0].contents = ctool_bytes(first_text, (ctool_u32)sizeof(first_text));
    sections[1].name = ctool_string(".text.second");
    sections[1].type = CTOOL_ELF32_SHT_PROGBITS;
    sections[1].flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR;
    sections[1].alignment = 1u;
    sections[1].size = (ctool_u32)sizeof(second_text);
    sections[1].contents = ctool_bytes(second_text, (ctool_u32)sizeof(second_text));
    (void)memset(&object, 0, sizeof(object));
    object.sections = sections;
    object.section_count = 2u;
    status = ctool_elf32_write(job, &object, *buffer_out);
    if (status != CTOOL_OK) {
        ctool_buffer_close(*buffer_out);
        *buffer_out = (ctool_buffer_t *)0;
        return 0;
    }
    return 1;
}

static int run_targets(void) {
    static const ctool_u8 valid32[] = {0xebu, 0x01u, 0x90u, 0xc3u};
    static const ctool_u8 middle32[] = {0xebu, 0x01u, 0xb8u, 0x00u, 0x00u, 0x00u, 0x00u, 0xc3u};
    static const ctool_u8 outside32[] = {0xebu, 0x7fu};
    static const ctool_u8 mapped[] = {0xebu, 0x00u, 0x90u, 0xc3u};
    static const ctool_u8 cross_data[] = {0xebu, 0x02u, 0x11u, 0x22u, 0xc3u};
    static const ctool_u8 wrap16[] = {0xebu, 0x00u, 0xc3u};
    static const ctool_u8 direct_far_indirect[] = {0xebu, 0xfeu, 0xeau, 0x00u, 0x00u, 0x00u,
                                                   0x00u, 0x08u, 0x00u, 0xffu, 0xd0u};
    static const ctool_u8 direct_families[] = {0xebu, 0x00u, 0xe9u, 0x00u, 0x00u, 0x00u, 0x00u,
                                               0xe8u, 0x00u, 0x00u, 0x00u, 0x00u, 0x74u, 0x00u,
                                               0x0fu, 0x85u, 0x00u, 0x00u, 0x00u, 0x00u, 0xc3u};
    static const ctool_u8 source_edge_valid[] = {0xebu, 0x00u, 0xc3u, 0xc3u};
    static const ctool_u8 source_edge_changed[] = {0xebu, 0x01u, 0xc3u, 0xc3u};
    static const ctool_u8 source_edge_middle[] = {0xebu, 0x01u, 0xb8u, 0x00u, 0x00u, 0x00u, 0x00u};
    static const ctool_u8 source_edge_cross_mode[] = {0x66u, 0xeau, 0x00u, 0x00u,
                                                      0x10u, 0x00u, 0x08u, 0x00u};
    static const ctool_u8 source_edge_maximum[] = {0xeau, 0xffu, 0xffu, 0xffu, 0xffu, 0x08u, 0x00u};
    static ctool_u8 oversized_code16[65537];
    static ctool_u8 elf_code_fixture[16384];
    static ctool_u8 elf_allocation_fixture[24576];
    ctool_u32 elf_allocation_fixture_size = 0u;
    static const ctool_dis_raw_range_t data_ranges[] = {{0u, CTOOL_DIS_RAW_RANGE_CODE32},
                                                        {2u, CTOOL_DIS_RAW_RANGE_DATA}};
    static const ctool_dis_raw_range_t wrong_mode_ranges[] = {{0u, CTOOL_DIS_RAW_RANGE_CODE32},
                                                              {2u, CTOOL_DIS_RAW_RANGE_CODE16}};
    static const ctool_dis_raw_range_t cross_data_ranges[] = {{0u, CTOOL_DIS_RAW_RANGE_CODE32},
                                                              {2u, CTOOL_DIS_RAW_RANGE_DATA},
                                                              {4u, CTOOL_DIS_RAW_RANGE_CODE32}};
    static const ctool_dis_raw_range_t source_edge_ranges[] = {{0u, CTOOL_DIS_RAW_RANGE_CODE32}};
    static const ctool_dis_raw_range_t source_edge_ranges16[] = {{0u, CTOOL_DIS_RAW_RANGE_CODE16}};
    static const ctool_dis_raw_edge_t source_edges[] = {{0u, CTOOL_DIS_RAW_EDGE_RELATIVE,
                                                         CTOOL_DIS_RAW_EDGE_LOCAL, 2u, 0x1002u,
                                                         CTOOL_X86_MODE_32, 0u}};
    static const ctool_dis_raw_edge_t middle_edges[] = {{0u, CTOOL_DIS_RAW_EDGE_RELATIVE,
                                                         CTOOL_DIS_RAW_EDGE_LOCAL, 3u, 0x1003u,
                                                         CTOOL_X86_MODE_32, 0u}};
    static const ctool_dis_raw_edge_t duplicate_edges[] = {
        {0u, CTOOL_DIS_RAW_EDGE_RELATIVE, CTOOL_DIS_RAW_EDGE_LOCAL, 2u, 0x1002u, CTOOL_X86_MODE_32,
         0u},
        {0u, CTOOL_DIS_RAW_EDGE_RELATIVE, CTOOL_DIS_RAW_EDGE_LOCAL, 2u, 0x1002u, CTOOL_X86_MODE_32,
         0u}};
    static const ctool_dis_raw_edge_t inside_external_edge[] = {
        {0u, CTOOL_DIS_RAW_EDGE_RELATIVE, CTOOL_DIS_RAW_EDGE_EXTERNAL, CTOOL_DIS_RAW_EDGE_NO_TARGET,
         0x1002u, CTOOL_X86_MODE_32, 0u}};
    static const ctool_dis_raw_edge_t wrapped_edge[] = {{0u, CTOOL_DIS_RAW_EDGE_RELATIVE,
                                                         CTOOL_DIS_RAW_EDGE_LOCAL, 2u, 0x10001u,
                                                         CTOOL_X86_MODE_16, 0u}};
    static const ctool_dis_raw_edge_t cross_mode_edge[] = {
        {0u, CTOOL_DIS_RAW_EDGE_FAR, CTOOL_DIS_RAW_EDGE_EXTERNAL, CTOOL_DIS_RAW_EDGE_NO_TARGET,
         0x00100000u, CTOOL_X86_MODE_32, 8u}};
    static const ctool_dis_raw_edge_t maximum_edge[] = {
        {0u, CTOOL_DIS_RAW_EDGE_FAR, CTOOL_DIS_RAW_EDGE_EXTERNAL, CTOOL_DIS_RAW_EDGE_NO_TARGET,
         0xffffffffu, CTOOL_X86_MODE_32, 8u}};

    static const struct {
        const char *path;
        const ctool_u8 *bytes;
        ctool_u32 size;
        ctool_x86_mode_t mode;
        ctool_u32 base;
        const ctool_dis_raw_range_t *ranges;
        ctool_u32 range_count;
        ctool_u64 target_count;
        ctool_u64 outside_image;
        ctool_u64 data;
        ctool_u64 wrong_mode;
        ctool_u64 mid_instruction;
    } cases[] = {{"/valid32.bin", valid32, (ctool_u32)sizeof(valid32), CTOOL_X86_MODE_32, 0u,
                  (const ctool_dis_raw_range_t *)0, 0u, 1u, 0u, 0u, 0u, 0u},
                 {"/middle32.bin", middle32, (ctool_u32)sizeof(middle32), CTOOL_X86_MODE_32, 0u,
                  (const ctool_dis_raw_range_t *)0, 0u, 1u, 0u, 0u, 0u, 1u},
                 {"/outside32.bin", outside32, (ctool_u32)sizeof(outside32), CTOOL_X86_MODE_32, 0u,
                  (const ctool_dis_raw_range_t *)0, 0u, 1u, 1u, 0u, 0u, 0u},
                 {"/data32.bin", mapped, (ctool_u32)sizeof(mapped), CTOOL_DIS_RAW_RANGE_MAP, 0u,
                  data_ranges, 2u, 1u, 0u, 1u, 0u, 0u},
                 {"/wrong-mode.bin", mapped, (ctool_u32)sizeof(mapped), CTOOL_DIS_RAW_RANGE_MAP, 0u,
                  wrong_mode_ranges, 2u, 1u, 0u, 0u, 1u, 0u},
                 {"/cross-data.bin", cross_data, (ctool_u32)sizeof(cross_data),
                  CTOOL_DIS_RAW_RANGE_MAP, 0u, cross_data_ranges, 3u, 1u, 0u, 0u, 0u, 0u},
                 {"/wrap16.bin", wrap16, (ctool_u32)sizeof(wrap16), CTOOL_X86_MODE_16, 0xfffeu,
                  (const ctool_dis_raw_range_t *)0, 0u, 1u, 0u, 0u, 0u, 0u},
                 {"/direct-far-indirect.bin", direct_far_indirect,
                  (ctool_u32)sizeof(direct_far_indirect), CTOOL_X86_MODE_32, 0u,
                  (const ctool_dis_raw_range_t *)0, 0u, 1u, 0u, 0u, 0u, 0u},
                 {"/direct-families.bin", direct_families, (ctool_u32)sizeof(direct_families),
                  CTOOL_X86_MODE_32, 0u, (const ctool_dis_raw_range_t *)0, 0u, 5u, 0u, 0u, 0u, 0u}};

    ctool_host_adapter_t adapter;
    ctool_job_t *job;
    ctool_u32 index;
    if (!dis_test_open_job(&adapter, &job)) {
        return 1;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cases) / sizeof(cases[0])); index++) {
        ctool_source_t source;
        ctool_dis_request_t request = dis_test_raw_request(cases[index].mode, cases[index].base);
        ctool_dis_report_t report;
        ctool_status_t status;
        source.path.text = ctool_string(cases[index].path);
        source.contents = ctool_bytes(cases[index].bytes, cases[index].size);
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        request.raw_ranges = cases[index].ranges;
        request.raw_range_count = cases[index].range_count;
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, cases[index].path) ||
            !dis_test_target_summary_matches(&report.decode_summary, cases[index].target_count,
                                    cases[index].outside_image, 0u, cases[index].data,
                                    cases[index].wrong_mode, cases[index].mid_instruction,
                                    cases[index].path)) {
            ctool_job_close(job);
            return 1;
        }
    }
    {
        ctool_host_adapter_t edge_adapter;
        ctool_job_t *edge_job;
        ctool_source_t source;
        ctool_dis_request_t request = dis_test_raw_request(CTOOL_DIS_RAW_RANGE_MAP, 0x1000u);
        ctool_dis_report_t report;
        ctool_dis_report_t indexed_report;
        ctool_dis_decode_summary_t edge_only_summary;
        const ctool_x86_decoder_t *decoder;
        ctool_status_t status;
        if (!dis_test_open_job(&edge_adapter, &edge_job)) {
            ctool_job_close(job);
            return 1;
        }
        request.policies = CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES;
        request.raw_ranges = source_edge_ranges;
        request.raw_range_count = 1u;
        request.raw_edges = source_edges;
        request.raw_edge_count = 1u;
        request.raw_edge_metadata_present = CTOOL_TRUE;
        source.path.text = ctool_string("/source-edge.bin");
        source.contents = ctool_bytes(source_edge_valid, (ctool_u32)sizeof(source_edge_valid));
        status = ctool_dis_inspect(edge_job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "valid source control edge") ||
            report.decode_summary.source_control_edge_count != 1u ||
            report.decode_summary.source_control_edge_local_count != 1u ||
            report.decode_summary.source_control_edge_invalid_count != 0u) {
            (void)fprintf(stderr, "valid source control-edge summary differs\n");
            ctool_job_close(edge_job);
            ctool_job_close(job);
            return 1;
        }
        edge_only_summary = report.decode_summary;
        request.policies =
            CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS | CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES;
        status = ctool_dis_inspect(edge_job, &source, &request, &report);
        if (status == CTOOL_OK) {
            status = ctool_x86_decoder_prepare(edge_job, &decoder);
        }
        if (status == CTOOL_OK) {
            status =
                ctool_dis_inspect_indexed(edge_job, decoder, &source, &request, &indexed_report);
        }
        if (!dis_test_check_status(status, CTOOL_OK, "combined raw target and source-edge policies") ||
            !dis_test_decode_ownership_counts_equal(&edge_only_summary, &report.decode_summary) ||
            report.decode_summary.direct_relative_target_count != 1u ||
            report.decode_summary.direct_relative_outside_image_count != 0u ||
            report.decode_summary.direct_relative_data_count != 0u ||
            report.decode_summary.direct_relative_wrong_mode_count != 0u ||
            report.decode_summary.direct_relative_mid_instruction_count != 0u ||
            report.decode_summary.source_control_edge_count != 1u ||
            report.decode_summary.source_control_edge_invalid_count != 0u ||
            !dis_test_summaries_equal(&report.decode_summary, &indexed_report.decode_summary)) {
            (void)fprintf(stderr, "combined raw policy summary differs\n");
            ctool_job_close(edge_job);
            ctool_job_close(job);
            return 1;
        }
        request.policies = CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES;

        source.contents = ctool_bytes(source_edge_changed, (ctool_u32)sizeof(source_edge_changed));
        status = ctool_dis_inspect(edge_job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "changed source control edge") ||
            report.decode_summary.source_control_edge_invalid_count != 1u ||
            report.decode_summary.source_control_edge_target_mismatch_count != 1u) {
            (void)fprintf(stderr, "changed source control-edge summary differs\n");
            ctool_job_close(edge_job);
            ctool_job_close(job);
            return 1;
        }

        source.contents = ctool_bytes(source_edge_middle, (ctool_u32)sizeof(source_edge_middle));
        request.raw_edges = middle_edges;
        status = ctool_dis_inspect(edge_job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "middle-instruction source edge") ||
            report.decode_summary.source_control_edge_invalid_count != 1u ||
            report.decode_summary.source_control_edge_target_mismatch_count != 1u) {
            (void)fprintf(stderr, "middle-instruction source control edge differs\n");
            ctool_job_close(edge_job);
            ctool_job_close(job);
            return 1;
        }

        source.contents = ctool_bytes(source_edge_valid, (ctool_u32)sizeof(source_edge_valid));
        request.raw_edges = duplicate_edges;
        request.raw_edge_count = 2u;
        (void)memset(&report, 0xa5, sizeof(report));
        status = ctool_dis_inspect(edge_job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "duplicate source control edges") ||
            report.source != (const ctool_source_t *)0) {
            (void)fprintf(stderr, "duplicate source control-edge check differs\n");
            ctool_job_close(edge_job);
            ctool_job_close(job);
            return 1;
        }

        request.raw_edges = inside_external_edge;
        request.raw_edge_count = 1u;
        status = ctool_dis_inspect(edge_job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT,
                          "in-image external source control edge") ||
            report.source != (const ctool_source_t *)0) {
            (void)fprintf(stderr, "in-image external edge check differs\n");
            ctool_job_close(edge_job);
            ctool_job_close(job);
            return 1;
        }

        source.path.text = ctool_string("/wrapped-source-edge.bin");
        source.contents = ctool_bytes(wrap16, (ctool_u32)sizeof(wrap16));
        request.raw_base_address = 0xffffu;
        request.raw_ranges = source_edge_ranges16;
        request.raw_edges = wrapped_edge;
        status = ctool_dis_inspect(edge_job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "wrapped source control edge") ||
            report.decode_summary.source_control_edge_invalid_count != 0u) {
            (void)fprintf(stderr, "wrapped source control edge differs\n");
            ctool_job_close(edge_job);
            ctool_job_close(job);
            return 1;
        }

        source.path.text = ctool_string("/cross-mode-source-edge.bin");
        source.contents =
            ctool_bytes(source_edge_cross_mode, (ctool_u32)sizeof(source_edge_cross_mode));
        request.raw_base_address = 0x8000u;
        request.raw_edges = cross_mode_edge;
        status = ctool_dis_inspect(edge_job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "cross-mode external source edge") ||
            report.decode_summary.source_control_edge_invalid_count != 0u) {
            (void)fprintf(stderr, "cross-mode external source edge differs\n");
            ctool_job_close(edge_job);
            ctool_job_close(job);
            return 1;
        }

        source.path.text = ctool_string("/maximum-source-edge.bin");
        source.contents = ctool_bytes(source_edge_maximum, (ctool_u32)sizeof(source_edge_maximum));
        request.raw_base_address = 0u;
        request.raw_ranges = source_edge_ranges;
        request.raw_edges = maximum_edge;
        status = ctool_dis_inspect(edge_job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "maximum external source edge") ||
            report.decode_summary.source_control_edge_invalid_count != 0u) {
            (void)fprintf(stderr, "maximum external source edge differs\n");
            ctool_job_close(edge_job);
            ctool_job_close(job);
            return 1;
        }

        source.path.text = ctool_string("/source-edge.bin");
        source.contents = ctool_bytes(source_edge_valid, (ctool_u32)sizeof(source_edge_valid));
        request.raw_base_address = 0x1000u;
        request.raw_edges = source_edges;
        request.raw_edge_count = 1u;
        status = ctool_dis_inspect(edge_job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "source control-edge same-job recovery") ||
            report.decode_summary.source_control_edge_invalid_count != 0u) {
            (void)fprintf(stderr, "source control-edge same-job recovery differs\n");
            ctool_job_close(edge_job);
            ctool_job_close(job);
            return 1;
        }
        ctool_job_close(edge_job);
    }
    {
        ctool_buffer_t *object_bytes = (ctool_buffer_t *)0;
        ctool_source_t source;
        ctool_dis_request_t request;
        ctool_dis_report_t report;
        capture_t capture;
        ctool_status_t status;
        if (!build_local_target_object(job, valid32, (ctool_u32)sizeof(valid32), &object_bytes)) {
            ctool_job_close(job);
            return 1;
        }
        source.path.text = ctool_string("/valid-local-target.o");
        source.contents = ctool_buffer_view(object_bytes);
        (void)memset(&request, 0, sizeof(request));
        request.input = CTOOL_DIS_INPUT_ELF32;
        request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        status = ctool_dis_inspect(job, &source, &request, &report);
        (void)memset(&capture, 0, sizeof(capture));
        if (status == CTOOL_OK) {
            status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
        }
        if (!dis_test_check_status(status, CTOOL_OK, "ELF local target policy") ||
            report.elf32.file_type != CTOOL_ELF32_ET_REL ||
            report.policies != CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS ||
            !dis_test_target_summary_matches(&report.decode_summary, 1u, 0u, 0u, 0u, 0u, 0u,
                                    "ELF local target policy") ||
            !dis_test_contains(&capture, "[disassembly .text]", "ELF local target rendering")) {
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        {
            ctool_dis_report_t invalid_report = report;
            invalid_report.elf32.file_type = CTOOL_ELF32_ET_EXEC;
            (void)memset(&capture, 0, sizeof(capture));
            status = ctool_dis_render(job, &invalid_report, CTOOL_DIS_TEXT_CUPID,
                                      dis_test_capture_sink(&capture));
            if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT,
                              "forged executable local target report") ||
                capture.size != 0u) {
                ctool_buffer_close(object_bytes);
                ctool_job_close(job);
                return 1;
            }
        }
        ctool_buffer_close(object_bytes);
    }
    {
        ctool_buffer_t *object_bytes = (ctool_buffer_t *)0;
        ctool_source_t source;
        ctool_dis_request_t request;
        ctool_dis_report_t report;
        ctool_status_t status;
        if (!build_two_section_local_target_object(job, &object_bytes)) {
            ctool_job_close(job);
            return 1;
        }
        source.path.text = ctool_string("/two-section-local-target.o");
        source.contents = ctool_buffer_view(object_bytes);
        (void)memset(&request, 0, sizeof(request));
        request.input = CTOOL_DIS_INPUT_ELF32;
        request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "two-section ELF local target policy") ||
            report.decode_summary.known_count != 7u ||
            !dis_test_target_summary_matches(&report.decode_summary, 1u, 0u, 0u, 0u, 0u, 1u,
                                    "two-section ELF local target policy")) {
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        ctool_buffer_close(object_bytes);
    }
    {
        ctool_host_adapter_t view_adapter;
        ctool_job_t *view_job;
        ctool_buffer_t *object_bytes = (ctool_buffer_t *)0;
        ctool_source_t source;
        ctool_dis_request_t request;
        ctool_dis_report_t report;
        ctool_status_t status;
        if (!dis_test_open_job(&view_adapter, &view_job) ||
            !build_local_target_object(view_job, valid32, (ctool_u32)sizeof(valid32),
                                       &object_bytes)) {
            ctool_job_close(job);
            return 1;
        }
        source.path.text = ctool_string("/missing-local-target-view.o");
        source.contents = ctool_buffer_view(object_bytes);
        (void)memset(&request, 0, sizeof(request));
        request.input = CTOOL_DIS_INPUT_ELF32;
        request.views = CTOOL_DIS_VIEW_HEADER;
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        (void)memset(&report, 0xa5, sizeof(report));
        status = ctool_dis_inspect(view_job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "ELF local target view") ||
            !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(view_job) != 1u ||
            !dis_test_check_diagnostic(view_job, 0u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                              "ELF local target checks require the disassembly view",
                              "ELF local target view diagnostic")) {
            ctool_buffer_close(object_bytes);
            ctool_job_close(view_job);
            ctool_job_close(job);
            return 1;
        }
        ctool_buffer_close(object_bytes);
        ctool_job_close(view_job);
    }
    {
        static const struct {
            const char *path;
            const ctool_u8 *bytes;
            ctool_u32 size;
            ctool_u64 outside_section;
            ctool_u64 mid_instruction;
        } elf_cases[] = {
            {"/outside-local-target.o", outside32, (ctool_u32)sizeof(outside32), 1u, 0u},
            {"/middle-local-target.o", middle32, (ctool_u32)sizeof(middle32), 0u, 1u},
            {"/far-indirect-local-target.o", direct_far_indirect,
             (ctool_u32)sizeof(direct_far_indirect), 0u, 0u}};

        for (index = 0u; index < (ctool_u32)(sizeof(elf_cases) / sizeof(elf_cases[0])); index++) {
            ctool_buffer_t *object_bytes = (ctool_buffer_t *)0;
            ctool_source_t source;
            ctool_dis_request_t request;
            ctool_dis_report_t report;
            ctool_status_t status;
            if (!build_local_target_object(job, elf_cases[index].bytes, elf_cases[index].size,
                                           &object_bytes)) {
                ctool_job_close(job);
                return 1;
            }
            source.path.text = ctool_string(elf_cases[index].path);
            source.contents = ctool_buffer_view(object_bytes);
            (void)memset(&request, 0, sizeof(request));
            request.input = CTOOL_DIS_INPUT_ELF32;
            request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
            request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
            status = ctool_dis_inspect(job, &source, &request, &report);
            if (!dis_test_check_status(status, CTOOL_OK, elf_cases[index].path) ||
                !dis_test_target_summary_matches(&report.decode_summary, 1u, 0u,
                                        elf_cases[index].outside_section, 0u, 0u,
                                        elf_cases[index].mid_instruction, elf_cases[index].path)) {
                ctool_buffer_close(object_bytes);
                ctool_job_close(job);
                return 1;
            }
            ctool_buffer_close(object_bytes);
        }
    }
    {
        ctool_buffer_t *object_bytes = (ctool_buffer_t *)0;
        ctool_source_t source;
        ctool_dis_request_t request;
        ctool_dis_report_t report;
        ctool_status_t status;
        if (!build_relocated_local_target_object(job, &object_bytes)) {
            ctool_job_close(job);
            return 1;
        }
        source.path.text = ctool_string("/relocated-external-target.o");
        source.contents = ctool_buffer_view(object_bytes);
        (void)memset(&request, 0, sizeof(request));
        request.input = CTOOL_DIS_INPUT_ELF32;
        request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "relocated ELF local target policy") ||
            report.decode_summary.executable_relocation_count != 1u ||
            report.decode_summary.unmatched_executable_relocation_count != 0u ||
            !dis_test_target_summary_matches(&report.decode_summary, 0u, 0u, 0u, 0u, 0u, 0u,
                                    "relocated ELF local target policy")) {
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        ctool_buffer_close(object_bytes);
    }
    {
        ctool_source_t source;
        ctool_dis_request_t request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
        ctool_dis_report_t report;
        ctool_status_t status;
        source.path.text = ctool_string("/invalid-policy.bin");
        source.contents = ctool_bytes(valid32, (ctool_u32)sizeof(valid32));
        request.policies = 0x80000000u;
        (void)memset(&report, 0xa5, sizeof(report));
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "unknown local target policy") ||
            !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 1u ||
            !dis_test_check_diagnostic(job, 0u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                              "CupidDis policy selection is invalid",
                              "unknown policy diagnostic")) {
            ctool_job_close(job);
            return 1;
        }

        request.input = CTOOL_DIS_INPUT_ELF32;
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        (void)memset(&report, 0xa5, sizeof(report));
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_INPUT, "malformed ELF local target policy") ||
            !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 2u ||
            !dis_test_check_diagnostic(job, 1u, CTOOL_ELF32_DIAG_BAD_HEADER, "ELF32 header is truncated",
                              "malformed ELF policy diagnostic")) {
            ctool_job_close(job);
            return 1;
        }

        source.path.text = ctool_string("/empty-policy.bin");
        source.contents = ctool_bytes((const void *)0, 0u);
        request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "empty local target policy") ||
            report.decode_summary.direct_relative_target_count != 0u ||
            report.decode_summary.known_count != 0u) {
            ctool_job_close(job);
            return 1;
        }

        source.path.text = ctool_string("/oversized-code16.bin");
        source.contents = ctool_bytes(oversized_code16, (ctool_u32)sizeof(oversized_code16));
        request = dis_test_raw_request(CTOOL_X86_MODE_16, 0u);
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        (void)memset(&report, 0xa5, sizeof(report));
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "oversized code16 local targets") ||
            !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 3u ||
            !dis_test_check_diagnostic(job, 2u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                              "local target checks require code16 raw input at most 65536 bytes",
                              "oversized code16 policy diagnostic")) {
            ctool_job_close(job);
            return 1;
        }

        source.path.text = ctool_string("/policy-recovery.bin");
        source.contents = ctool_bytes(valid32, (ctool_u32)sizeof(valid32));
        request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "local target policy recovery") ||
            report.policies != CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS ||
            !dis_test_target_summary_matches(&report.decode_summary, 1u, 0u, 0u, 0u, 0u, 0u,
                                    "local target policy recovery")) {
            ctool_job_close(job);
            return 1;
        }
        {
            ctool_dis_report_t invalid_report = report;
            capture_t capture;
            invalid_report.policies = 0x80000000u;
            (void)memset(&capture, 0, sizeof(capture));
            status = ctool_dis_render(job, &invalid_report, CTOOL_DIS_TEXT_CUPID,
                                      dis_test_capture_sink(&capture));
            if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT,
                              "forged local target policy report") ||
                capture.size != 0u || ctool_job_diagnostic_count(job) != 3u) {
                ctool_job_close(job);
                return 1;
            }
        }
    }
    {
        ctool_buffer_t *object_bytes = (ctool_buffer_t *)0;
        ctool_bytes_t object_view;
        if (!build_local_target_object(job, elf_code_fixture, (ctool_u32)sizeof(elf_code_fixture),
                                       &object_bytes)) {
            ctool_job_close(job);
            return 1;
        }
        object_view = ctool_buffer_view(object_bytes);
        if (object_view.size > (ctool_u32)sizeof(elf_allocation_fixture)) {
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(elf_allocation_fixture, object_view.data, object_view.size);
        elf_allocation_fixture_size = object_view.size;
        ctool_buffer_close(object_bytes);
    }
    ctool_job_close(job);
    {
        static ctool_u8 allocation_fixture[1024];
        ctool_host_adapter_t limited_adapter;
        ctool_job_config_t config;
        ctool_limits_t limits = ctool_default_limits();
        ctool_source_t source;
        ctool_dis_request_t request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
        ctool_dis_report_t report;
        ctool_status_t status = ctool_host_adapter_init(&limited_adapter, ".");
        job = (ctool_job_t *)0;
        limits.arena_block_bytes = 64u;
        limits.arena_bytes = 64u;
        config = ctool_host_job_config(&limited_adapter, limits);
        if (status == CTOOL_OK) {
            status = ctool_job_open(&config, &job);
        }
        if (!dis_test_check_status(status, CTOOL_OK, "limited local target job")) {
            return 1;
        }
        source.path.text = ctool_string("/local-target-limit.bin");
        source.contents = ctool_bytes(allocation_fixture, (ctool_u32)sizeof(allocation_fixture));
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        (void)memset(&report, 0xa5, sizeof(report));
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_LIMIT, "local target instruction map limit") ||
            !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 0u) {
            ctool_job_close(job);
            return 1;
        }
        request.policies = 0u;
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "local target allocation recovery") ||
            report.decode_summary.known_count != 512u ||
            report.decode_summary.direct_relative_target_count != 0u) {
            ctool_job_close(job);
            return 1;
        }
        ctool_job_close(job);
    }
    {
        ctool_host_adapter_t limited_adapter;
        ctool_job_config_t config;
        ctool_limits_t limits = ctool_default_limits();
        ctool_source_t source;
        ctool_dis_request_t request;
        ctool_dis_report_t report;
        ctool_status_t status = ctool_host_adapter_init(&limited_adapter, ".");
        job = (ctool_job_t *)0;
        limits.arena_block_bytes = 512u;
        limits.arena_bytes = 2047u;
        config = ctool_host_job_config(&limited_adapter, limits);
        if (status == CTOOL_OK) {
            status = ctool_job_open(&config, &job);
        }
        if (!dis_test_check_status(status, CTOOL_OK, "limited ELF local target job")) {
            return 1;
        }
        source.path.text = ctool_string("/local-target-limit.o");
        source.contents = ctool_bytes(elf_allocation_fixture, elf_allocation_fixture_size);
        (void)memset(&request, 0, sizeof(request));
        request.input = CTOOL_DIS_INPUT_ELF32;
        request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        (void)memset(&report, 0xa5, sizeof(report));
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_LIMIT, "ELF local target instruction map limit") ||
            !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 0u) {
            ctool_job_close(job);
            return 1;
        }
        request.policies = 0u;
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "ELF local target allocation recovery") ||
            report.decode_summary.known_count != 8192u ||
            report.decode_summary.direct_relative_target_count != 0u) {
            ctool_job_close(job);
            return 1;
        }
        ctool_job_close(job);
    }
    (void)puts("targets: ok");
    return 0;
}

void dis_test_put_le32(ctool_u8 *bytes, ctool_u32 offset, ctool_u32 value) {
    bytes[offset] = (ctool_u8)(value & 0xffu);
    bytes[offset + 1u] = (ctool_u8)((value >> 8u) & 0xffu);
    bytes[offset + 2u] = (ctool_u8)((value >> 16u) & 0xffu);
    bytes[offset + 3u] = (ctool_u8)((value >> 24u) & 0xffu);
}

ctool_u32 dis_test_get_le32(const ctool_u8 *bytes, ctool_u32 offset) {
    return (ctool_u32)bytes[offset] | ((ctool_u32)bytes[offset + 1u] << 8u) |
           ((ctool_u32)bytes[offset + 2u] << 16u) | ((ctool_u32)bytes[offset + 3u] << 24u);
}

static int build_object(ctool_job_t *job, ctool_buffer_t **buffer_out) {
    static const ctool_u8 text[] = {0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0xa1u, 0u, 0u,   0u,
                                    0u,    0x8du, 0x15u, 0u,    0u,    0u,    0u, 0xc3u};
    static const ctool_u8 data[] = {1u, 2u, 3u, 4u};
    ctool_elf32_section_spec_t sections[2];
    ctool_elf32_symbol_spec_t symbols[7];
    ctool_elf32_relocation_spec_t relocations[4];
    ctool_elf32_object_spec_t object;
    ctool_status_t status =
        ctool_job_open_buffer(job, 256u, ctool_default_limits().output_bytes, buffer_out);
    if (status != CTOOL_OK) {
        return 0;
    }
    (void)memset(sections, 0, sizeof(sections));
    sections[0].name = ctool_string(".text");
    sections[0].type = CTOOL_ELF32_SHT_PROGBITS;
    sections[0].flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR;
    sections[0].alignment = 16u;
    sections[0].size = (ctool_u32)sizeof(text);
    sections[0].contents = ctool_bytes(text, (ctool_u32)sizeof(text));
    sections[1].name = ctool_string(".data");
    sections[1].type = CTOOL_ELF32_SHT_PROGBITS;
    sections[1].flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE;
    sections[1].alignment = 4u;
    sections[1].size = (ctool_u32)sizeof(data);
    sections[1].contents = ctool_bytes(data, (ctool_u32)sizeof(data));

    (void)memset(symbols, 0, sizeof(symbols));
    symbols[0].name = ctool_string("later");
    symbols[0].binding = CTOOL_ELF32_BIND_GLOBAL;
    symbols[0].type = CTOOL_ELF32_SYMBOL_FUNCTION;
    symbols[0].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[0].placement = CTOOL_ELF32_SYMBOL_DEFINED;
    symbols[0].section = 0u;
    symbols[0].value = 16u;
    symbols[0].size = 1u;
    symbols[1].name = ctool_string("entry");
    symbols[1].binding = CTOOL_ELF32_BIND_GLOBAL;
    symbols[1].type = CTOOL_ELF32_SYMBOL_FUNCTION;
    symbols[1].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[1].placement = CTOOL_ELF32_SYMBOL_DEFINED;
    symbols[1].section = 0u;
    symbols[1].value = 0u;
    symbols[1].size = 16u;
    symbols[2].name = ctool_string("external");
    symbols[2].binding = CTOOL_ELF32_BIND_GLOBAL;
    symbols[2].type = CTOOL_ELF32_SYMBOL_NOTYPE;
    symbols[2].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[2].placement = CTOOL_ELF32_SYMBOL_UNDEFINED;
    symbols[2].section = CTOOL_ELF32_NO_SECTION;
    symbols[3].name = ctool_string("");
    symbols[3].binding = CTOOL_ELF32_BIND_LOCAL;
    symbols[3].type = CTOOL_ELF32_SYMBOL_SECTION;
    symbols[3].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[3].placement = CTOOL_ELF32_SYMBOL_DEFINED;
    symbols[3].section = 0u;
    symbols[4].name = ctool_string("weak_data");
    symbols[4].binding = CTOOL_ELF32_BIND_WEAK;
    symbols[4].type = CTOOL_ELF32_SYMBOL_OBJECT;
    symbols[4].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[4].placement = CTOOL_ELF32_SYMBOL_DEFINED;
    symbols[4].section = 0u;
    symbols[4].value = 15u;
    symbols[4].size = 1u;
    symbols[5].name = ctool_string("weak_import");
    symbols[5].binding = CTOOL_ELF32_BIND_WEAK;
    symbols[5].type = CTOOL_ELF32_SYMBOL_OBJECT;
    symbols[5].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[5].placement = CTOOL_ELF32_SYMBOL_UNDEFINED;
    symbols[5].section = CTOOL_ELF32_NO_SECTION;
    symbols[6].name = ctool_string("alias_before_entry");
    symbols[6].binding = CTOOL_ELF32_BIND_GLOBAL;
    symbols[6].type = CTOOL_ELF32_SYMBOL_FUNCTION;
    symbols[6].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[6].placement = CTOOL_ELF32_SYMBOL_DEFINED;
    symbols[6].section = 0u;
    symbols[6].value = 0u;
    symbols[6].size = 16u;

    relocations[0].target_section = 0u;
    relocations[0].offset = 1u;
    relocations[0].symbol = 2u;
    relocations[0].type = CTOOL_ELF32_R_386_PC32;
    relocations[0].addend = -4;
    relocations[1].target_section = 0u;
    relocations[1].offset = 6u;
    relocations[1].symbol = 2u;
    relocations[1].type = CTOOL_ELF32_R_386_32;
    relocations[1].addend = 0;
    relocations[2].target_section = 0u;
    relocations[2].offset = 12u;
    relocations[2].symbol = 3u;
    relocations[2].type = CTOOL_ELF32_R_386_32;
    relocations[2].addend = 144;
    relocations[3].target_section = 1u;
    relocations[3].offset = 0u;
    relocations[3].symbol = 2u;
    relocations[3].type = CTOOL_ELF32_R_386_32;
    relocations[3].addend = 0;
    object.sections = sections;
    object.section_count = 2u;
    object.symbols = symbols;
    object.symbol_count = 7u;
    object.relocations = relocations;
    object.relocation_count = 4u;
    status = ctool_elf32_write(job, &object, *buffer_out);
    if (status != CTOOL_OK) {
        ctool_buffer_close(*buffer_out);
        *buffer_out = (ctool_buffer_t *)0;
        return 0;
    }
    return 1;
}

static int build_merge_object(ctool_job_t *job, ctool_buffer_t **buffer_out) {
    static const ctool_u8 constant[] = {0x78u, 0x56u, 0x34u, 0x12u};
    static const ctool_u8 strings[] = {'o', 'n', 'e', 0u, 't', 'w', 'o', 0u};
    ctool_elf32_section_spec_t sections[2];
    ctool_elf32_object_spec_t object;
    ctool_status_t status =
        ctool_job_open_buffer(job, 256u, ctool_default_limits().output_bytes, buffer_out);
    if (status != CTOOL_OK) {
        return 0;
    }
    (void)memset(sections, 0, sizeof(sections));
    sections[0].name = ctool_string(".rodata.cst4");
    sections[0].type = CTOOL_ELF32_SHT_PROGBITS;
    sections[0].flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_MERGE;
    sections[0].alignment = 4u;
    sections[0].entry_size = 4u;
    sections[0].size = (ctool_u32)sizeof(constant);
    sections[0].contents = ctool_bytes(constant, (ctool_u32)sizeof(constant));
    sections[1].name = ctool_string(".rodata.str1.1");
    sections[1].type = CTOOL_ELF32_SHT_PROGBITS;
    sections[1].flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_MERGE | CTOOL_ELF32_SHF_STRINGS;
    sections[1].alignment = 1u;
    sections[1].entry_size = 1u;
    sections[1].size = (ctool_u32)sizeof(strings);
    sections[1].contents = ctool_bytes(strings, (ctool_u32)sizeof(strings));
    (void)memset(&object, 0, sizeof(object));
    object.sections = sections;
    object.section_count = 2u;
    status = ctool_elf32_write(job, &object, *buffer_out);
    if (status != CTOOL_OK) {
        ctool_buffer_close(*buffer_out);
        *buffer_out = (ctool_buffer_t *)0;
        return 0;
    }
    return 1;
}

static int run_object(void) {
    ctool_host_adapter_t adapter;
    ctool_job_t *job;
    ctool_buffer_t *object_bytes;
    ctool_source_t source;
    ctool_dis_request_t request;
    ctool_dis_report_t report;
    capture_t capture;
    ctool_status_t status;
    if (!dis_test_open_job(&adapter, &job) || !build_object(job, &object_bytes)) {
        return 1;
    }
    source.path.text = ctool_string("/fixture.o");
    source.contents = ctool_buffer_view(object_bytes);
    (void)memset(&request, 0, sizeof(request));
    request.input = CTOOL_DIS_INPUT_ELF32;
    request.views = CTOOL_DIS_VIEW_ALL;
    (void)memset(&capture, 0, sizeof(capture));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "object inspection") ||
        !dis_test_contains(&capture, "ELF32 REL i386", "ELF header") ||
        !dis_test_contains(&capture, "[sections]", "section heading") ||
        !dis_test_contains(&capture, ".text", "text section") ||
        !dis_test_contains(&capture, "[symbols]", "symbol heading") ||
        !dis_test_contains(&capture, "entry", "function symbol") ||
        !dis_test_contains(&capture, "[relocations]", "relocation heading") ||
        !dis_test_contains(&capture, "R_386_PC32", "relocation type") ||
        !dis_test_contains(&capture, "R_386_32", "absolute relocation type") ||
        !dis_test_contains(&capture, "call external-4", "relocation overlay") ||
        !dis_test_contains(&capture, "dword [external]", "memory relocation overlay") ||
        !dis_test_contains(&capture, "lea edx, [.text+144]", "section-symbol memory relocation overlay") ||
        !dis_test_contains(&capture, "R_386_32 .text+144", "section-symbol relocation row") ||
        !dis_test_contains(&capture, "[disassembly .text]", "section disassembly")) {
        ctool_buffer_close(object_bytes);
        ctool_job_close(job);
        return 1;
    }
    if (report.elf32.section_count == 0u || report.elf32.symbol_count == 0u ||
        report.elf32.relocation_count != 4u || report.decode_summary.known_count != 4u ||
        report.decode_summary.unknown_count != 0u || report.decode_summary.invalid_count != 0u ||
        report.decode_summary.truncated_count != 0u ||
        report.decode_summary.executable_relocation_count != 3u ||
        report.decode_summary.unmatched_executable_relocation_count != 0u) {
        (void)fprintf(stderr, "typed object report is incomplete\n");
        ctool_buffer_close(object_bytes);
        ctool_job_close(job);
        return 1;
    }
    {
        ctool_buffer_t *merge_bytes;
        if (!build_merge_object(job, &merge_bytes)) {
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        source.path.text = ctool_string("/merge.o");
        source.contents = ctool_buffer_view(merge_bytes);
        request.views = CTOOL_DIS_VIEW_SECTIONS;
        (void)memset(&capture, 0, sizeof(capture));
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (status == CTOOL_OK) {
            status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
        }
        if (!dis_test_check_status(status, CTOOL_OK, "merge section inspection") ||
            !dis_test_contains(&capture, ".rodata.cst4 type=PROGBITS flags=AM", "merge section flag") ||
            !dis_test_contains(&capture, ".rodata.str1.1 type=PROGBITS flags=AMS", "string section flags")) {
            ctool_buffer_close(merge_bytes);
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        ctool_buffer_close(merge_bytes);
        source.path.text = ctool_string("/fixture.o");
        source.contents = ctool_buffer_view(object_bytes);
        request.views = CTOOL_DIS_VIEW_ALL;
    }
    {
        ctool_dis_report_t header_report;
        request.views = CTOOL_DIS_VIEW_HEADER;
        status = ctool_dis_inspect(job, &source, &request, &header_report);
        request.views = CTOOL_DIS_VIEW_ALL;
        if (!dis_test_check_status(status, CTOOL_OK, "header-only index gating") ||
            header_report.symbol_order_count != 0u || header_report.function_order_count != 0u ||
            header_report.relocation_order_count != 0u ||
            header_report.relocation_site_order_count != 0u ||
            header_report.decode_summary.known_count != 0u ||
            header_report.decode_summary.unknown_count != 0u ||
            header_report.decode_summary.invalid_count != 0u ||
            header_report.decode_summary.truncated_count != 0u ||
            header_report.decode_summary.executable_relocation_count != 0u ||
            header_report.decode_summary.unmatched_executable_relocation_count != 0u) {
            (void)fprintf(stderr, "header-only report built unused indexes\n");
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
    }
    {
        ctool_bytes_t bytes = ctool_buffer_view(object_bytes);
        ctool_u8 *copy = (ctool_u8 *)malloc((size_t)bytes.size);
        ctool_u8 header[40];
        ctool_u32 section_headers;
        ctool_u32 rel_text_header;
        ctool_u32 rel_data_header;
        char *text_row;
        char *data_row;
        if (copy == (ctool_u8 *)0) {
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(copy, bytes.data, (size_t)bytes.size);
        section_headers = dis_test_get_le32(copy, 32u);
        rel_text_header = section_headers + 3u * 40u;
        rel_data_header = section_headers + 4u * 40u;
        (void)memcpy(header, copy + rel_text_header, sizeof(header));
        (void)memcpy(copy + rel_text_header, copy + rel_data_header, sizeof(header));
        (void)memcpy(copy + rel_data_header, header, sizeof(header));
        source.contents = ctool_bytes(copy, bytes.size);
        request.views = CTOOL_DIS_VIEW_RELOCATIONS;
        (void)memset(&capture, 0, sizeof(capture));
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (status == CTOOL_OK) {
            status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
        }
        text_row = strstr(capture.bytes, "[.rel.text:0]");
        data_row = strstr(capture.bytes, "[.rel.data:0]");
        free(copy);
        if (!dis_test_check_status(status, CTOOL_OK, "serialized relocation order") ||
            text_row == (char *)0 || data_row == (char *)0 || data_row > text_row) {
            (void)fprintf(stderr, "relocation rows do not follow file order\n");
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
    }
    {
        ctool_dis_report_t invalid_report = report;
        invalid_report.elf32.sections = (const ctool_elf32_section_t *)0;
        (void)memset(&capture, 0, sizeof(capture));
        status =
            ctool_dis_render(job, &invalid_report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "forged object report") ||
            capture.size != 0u) {
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
    }
    {
        ctool_bytes_t bytes = ctool_buffer_view(object_bytes);
        ctool_u8 *copy = (ctool_u8 *)malloc((size_t)bytes.size);
        ctool_u32 section_headers;
        ctool_u32 relocation_header;
        ctool_u32 relocation_offset;
        ctool_u32 info_offset;
        ctool_u32 info;
        if (copy == (ctool_u8 *)0) {
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(copy, bytes.data, (size_t)bytes.size);
        section_headers = dis_test_get_le32(copy, 32u);
        relocation_header = section_headers + 3u * 40u;
        relocation_offset = dis_test_get_le32(copy, relocation_header + 16u);
        info_offset = relocation_offset + 8u + 4u;
        info = dis_test_get_le32(copy, info_offset);
        dis_test_put_le32(copy, info_offset, (info & 0xffffff00u) | CTOOL_ELF32_R_386_PC32);
        source.contents = ctool_bytes(copy, bytes.size);
        request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
        if (!check_unowned_absolute_memory_relocation(job, &source, &request, 3u,
                                                      "incompatible relocation inspection")) {
            free(copy);
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        dis_test_put_le32(copy, info_offset, (info & 0xffffff00u) | 0x7fu);
        if (!check_unowned_absolute_memory_relocation(job, &source, &request, 3u,
                                                      "unknown relocation inspection")) {
            free(copy);
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        free(copy);
    }
    {
        ctool_bytes_t bytes = ctool_buffer_view(object_bytes);
        ctool_u8 *copy = (ctool_u8 *)malloc((size_t)bytes.size);
        if (copy == (ctool_u8 *)0) {
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(copy, bytes.data, (size_t)bytes.size);
        dis_test_put_le32(copy, dis_test_get_le32(copy, 32u) + 40u + 12u, 0xfffffffeu);
        source.contents = ctool_bytes(copy, bytes.size);
        request.views = CTOOL_DIS_VIEW_HEADER;
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "metadata-only overflowing code address")) {
            free(copy);
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        request.views = CTOOL_DIS_VIEW_SYMBOLS;
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_OVERFLOW, "overflowing object symbol address") ||
            report.source != (const ctool_source_t *)0 || ctool_job_diagnostic_count(job) != 1u ||
            !dis_test_check_diagnostic(job, 0u, CTOOL_DIS_DIAG_ADDRESS_OVERFLOW,
                              "ELF symbol address overflows", "symbol overflow diagnostic")) {
            free(copy);
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
        request.views = CTOOL_DIS_VIEW_ALL;
        status = ctool_dis_inspect(job, &source, &request, &report);
        free(copy);
        if (!dis_test_check_status(status, CTOOL_ERR_OVERFLOW, "overflowing object code address") ||
            report.source != (const ctool_source_t *)0 || ctool_job_diagnostic_count(job) != 2u ||
            !dis_test_check_diagnostic(job, 1u, CTOOL_DIS_DIAG_ADDRESS_OVERFLOW,
                              "ELF disassembly address range overflows",
                              "object overflow diagnostic")) {
            ctool_buffer_close(object_bytes);
            ctool_job_close(job);
            return 1;
        }
    }
    ctool_buffer_close(object_bytes);
    ctool_job_close(job);
    (void)puts("object: ok");
    return 0;
}

static int run_nm(void) {
    ctool_host_adapter_t adapter;
    ctool_job_t *job;
    ctool_buffer_t *object_bytes;
    ctool_source_t source;
    ctool_dis_request_t request;
    ctool_dis_report_t report;
    capture_t capture;
    ctool_status_t status;
    if (!dis_test_open_job(&adapter, &job) || !build_object(job, &object_bytes)) {
        return 1;
    }
    source.path.text = ctool_string("/fixture.o");
    source.contents = ctool_buffer_view(object_bytes);
    (void)memset(&request, 0, sizeof(request));
    request.input = CTOOL_DIS_INPUT_ELF32;
    request.views = CTOOL_DIS_VIEW_SYMBOLS;
    (void)memset(&capture, 0, sizeof(capture));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_NM, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "nm rendering") ||
        strcmp(capture.bytes, "00000000 T entry\n         U external\n         v weak_import\n"
                              "00000000 T alias_before_entry\n"
                              "0000000F V weak_data\n00000010 T later\n") != 0) {
        (void)fprintf(stderr, "unexpected nm output:\n%s", capture.bytes);
        ctool_buffer_close(object_bytes);
        ctool_job_close(job);
        return 1;
    }
    (void)memset(&capture, 0, sizeof(capture));
    capture.emit_job = job;
    status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_NM, dis_test_capture_sink(&capture));
    if (!dis_test_check_status(status, CTOOL_OK, "reentrant nm sink") || capture.emitted == CTOOL_FALSE ||
        ctool_job_diagnostic_count(job) != 1u ||
        !dis_test_check_diagnostic(job, 0u, 0x0500fff0u, "sink allocation survives rendering",
                          "reentrant sink diagnostic")) {
        ctool_buffer_close(object_bytes);
        ctool_job_close(job);
        return 1;
    }
    ctool_buffer_close(object_bytes);
    ctool_job_close(job);
    (void)puts("nm: ok");
    return 0;
}

static int run_errors(void) {
    static const ctool_u8 code[] = {0x90u};
    ctool_host_adapter_t adapter;
    ctool_job_t *job;
    ctool_source_t source;
    ctool_dis_request_t request;
    ctool_dis_report_t report;
    capture_t capture;
    ctool_status_t status;
    capture.size = 0u;
    if (!dis_test_open_job(&adapter, &job)) {
        return 1;
    }
    source.path.text = ctool_string("/invalid.bin");
    source.contents = ctool_bytes(code, (ctool_u32)sizeof(code));
    {
        ctool_source_t invalid_source = source;
        invalid_source.path.text.data = (const char *)0;
        invalid_source.path.text.size = 1u;
        request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
        status = ctool_dis_inspect(job, &invalid_source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "invalid source path") ||
            report.source != (const ctool_source_t *)0 || ctool_job_diagnostic_count(job) != 0u) {
            ctool_job_close(job);
            return 1;
        }
    }
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
    request.views = CTOOL_DIS_VIEW_HEADER;
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "raw metadata request") ||
        report.source != (const ctool_source_t *)0 || ctool_job_diagnostic_count(job) != 1u ||
        !dis_test_check_diagnostic(job, 0u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "raw input only supports disassembly", "raw metadata diagnostic")) {
        ctool_job_close(job);
        return 1;
    }
    request = dis_test_raw_request((ctool_x86_mode_t)64, 0u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "invalid raw mode") ||
        ctool_job_diagnostic_count(job) != 2u ||
        !dis_test_check_diagnostic(job, 1u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "raw input requires 16-bit or 32-bit mode",
                          "invalid raw mode diagnostic")) {
        ctool_job_close(job);
        return 1;
    }
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
    request.label_count = 1u;
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "missing raw labels") ||
        ctool_job_diagnostic_count(job) != 3u ||
        !dis_test_check_diagnostic(job, 2u, CTOOL_DIS_DIAG_INVALID_REQUEST, "raw label storage is missing",
                          "missing raw labels diagnostic")) {
        ctool_job_close(job);
        return 1;
    }
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        ctool_dis_report_t invalid_report = report;
        invalid_report.label_count = 1u;
        invalid_report.labels = (const ctool_dis_label_t *)0;
        (void)memset(&capture, 0, sizeof(capture));
        status =
            ctool_dis_render(job, &invalid_report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "forged raw report") ||
        capture.size != 0u || ctool_job_diagnostic_count(job) != 3u) {
        ctool_job_close(job);
        return 1;
    }
    {
        ctool_source_t invalid_source = source;
        ctool_dis_report_t invalid_report = report;
        invalid_source.path.text.data = (const char *)0;
        invalid_source.path.text.size = 1u;
        invalid_report.source = &invalid_source;
        (void)memset(&capture, 0, sizeof(capture));
        status =
            ctool_dis_render(job, &invalid_report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "forged source path") ||
            capture.size != 0u || ctool_job_diagnostic_count(job) != 3u) {
            ctool_job_close(job);
            return 1;
        }
    }
    status = ctool_dis_inspect(job, &source, &request, &report);
    (void)memset(&capture, 0, sizeof(capture));
    capture.fail_after = 1u;
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_ERR_IO, "failing output sink") ||
        ctool_job_diagnostic_count(job) != 4u ||
        !dis_test_check_diagnostic(job, 3u, CTOOL_DIS_DIAG_OUTPUT,
                          "CupidDis could not complete report output", "output diagnostic")) {
        ctool_job_close(job);
        return 1;
    }
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        ctool_text_sink_t invalid_output;
        invalid_output.context = (void *)0;
        invalid_output.write = invalid_sink_write;
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, invalid_output);
    }
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "invalid-argument output sink") ||
        ctool_job_diagnostic_count(job) != 5u ||
        !dis_test_check_diagnostic(job, 4u, CTOOL_DIS_DIAG_OUTPUT,
                          "CupidDis could not complete report output",
                          "invalid-argument output diagnostic")) {
        ctool_job_close(job);
        return 1;
    }
    ctool_job_close(job);
    (void)puts("errors: ok");
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        (void)fprintf(stderr, "usage: cupiddis-contract MODE\n");
        return 2;
    }
    if (strcmp(argv[1], "raw") == 0) {
        return dis_test_run_raw();
    }
    if (strcmp(argv[1], "map") == 0) {
        return dis_test_run_raw_map_text();
    }
    if (strcmp(argv[1], "indexed") == 0) {
        return run_indexed();
    }
    if (strcmp(argv[1], "targets") == 0) {
        return run_targets();
    }
    if (strcmp(argv[1], "object") == 0) {
        return run_object();
    }
    if (strcmp(argv[1], "exec") == 0) {
        return dis_test_run_exec();
    }
    if (strcmp(argv[1], "anchors") == 0) {
        return dis_test_run_anchors();
    }
    if (strcmp(argv[1], "nm") == 0) {
        return run_nm();
    }
    if (strcmp(argv[1], "pe32") == 0) {
        return dis_test_run_pe32();
    }
    if (strcmp(argv[1], "errors") == 0) {
        return run_errors();
    }
    (void)fprintf(stderr, "unknown mode: %s\n", argv[1]);
    return 2;
}
