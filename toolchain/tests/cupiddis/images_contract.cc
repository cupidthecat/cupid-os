/**
 * @file images_contract.cc
 * @brief Check executable targets and image reports.
 *
 * Build ELF32 fixtures with local targets and code anchors, then check
 * PE32 inspection against the Windows seed and malformed images.
 */

#include "contract.h"
#include "elf32.h"
#include "pe32.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int open_seed_job(ctool_host_adapter_t *adapter, ctool_job_t **job, ctool_source_t *source) {
    static const char *const roots[] = {".", ".."};
    ctool_u32 root_index;
    for (root_index = 0u; root_index < (ctool_u32)(sizeof(roots) / sizeof(roots[0]));
         root_index++) {
        ctool_limits_t limits = ctool_default_limits();
        ctool_job_config_t config;
        ctool_path_t path;
        ctool_status_t status = ctool_host_adapter_init(adapter, roots[root_index]);
        limits.arena_bytes = 128u * 1024u * 1024u;
        if (status == CTOOL_OK) {
            config = ctool_host_job_config(adapter, limits);
            status = ctool_job_open(&config, job);
        }
        path.text = ctool_string("/bootstrap/seeds/i386-windows/cupidld.exe");
        if (status == CTOOL_OK) {
            status = ctool_job_load_source(*job, &path, source);
        }
        if (status == CTOOL_OK) {
            return 1;
        }
        if (*job != (ctool_job_t *)0) {
            ctool_job_close(*job);
            *job = (ctool_job_t *)0;
        }
    }
    (void)fprintf(stderr, "cannot load checked PE32 seed\n");
    return 0;
}

static int build_code_anchor_object(ctool_job_t *job,
                                    ctool_elf32_symbol_placement_t candidate_placement,
                                    ctool_u32 candidate_section, ctool_u32 candidate_value,
                                    ctool_buffer_t **buffer_out) {
    static const ctool_u8 text[] = {0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0xc3u};
    static const ctool_u8 data[] = {0xc3u};
    ctool_elf32_section_spec_t sections[2];
    ctool_elf32_symbol_spec_t symbols[5];
    ctool_elf32_relocation_spec_t relocation;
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
    sections[0].alignment = 1u;
    sections[0].size = (ctool_u32)sizeof(text);
    sections[0].contents = ctool_bytes(text, (ctool_u32)sizeof(text));
    sections[1].name = ctool_string(".data");
    sections[1].type = CTOOL_ELF32_SHT_PROGBITS;
    sections[1].flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE;
    sections[1].alignment = 1u;
    sections[1].size = (ctool_u32)sizeof(data);
    sections[1].contents = ctool_bytes(data, (ctool_u32)sizeof(data));

    (void)memset(symbols, 0, sizeof(symbols));
    symbols[0].name = ctool_string("entry");
    symbols[0].binding = CTOOL_ELF32_BIND_GLOBAL;
    symbols[0].type = CTOOL_ELF32_SYMBOL_FUNCTION;
    symbols[0].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[0].placement = CTOOL_ELF32_SYMBOL_DEFINED;
    symbols[0].section = 0u;
    symbols[0].value = 0u;
    symbols[1].name = ctool_string("tail");
    symbols[1].binding = CTOOL_ELF32_BIND_LOCAL;
    symbols[1].type = CTOOL_ELF32_SYMBOL_FUNCTION;
    symbols[1].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[1].placement = CTOOL_ELF32_SYMBOL_DEFINED;
    symbols[1].section = 0u;
    symbols[1].value = 5u;
    symbols[2].name = ctool_string("external");
    symbols[2].binding = CTOOL_ELF32_BIND_GLOBAL;
    symbols[2].type = CTOOL_ELF32_SYMBOL_FUNCTION;
    symbols[2].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[2].placement = CTOOL_ELF32_SYMBOL_UNDEFINED;
    symbols[2].section = CTOOL_ELF32_NO_SECTION;
    symbols[3].name = ctool_string("ordinary");
    symbols[3].binding = CTOOL_ELF32_BIND_GLOBAL;
    symbols[3].type = CTOOL_ELF32_SYMBOL_NOTYPE;
    symbols[3].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[3].placement = CTOOL_ELF32_SYMBOL_DEFINED;
    symbols[3].section = 0u;
    symbols[3].value = 1u;
    symbols[4].name = ctool_string("candidate");
    symbols[4].binding = CTOOL_ELF32_BIND_GLOBAL;
    symbols[4].type = CTOOL_ELF32_SYMBOL_FUNCTION;
    symbols[4].visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbols[4].placement = candidate_placement;
    symbols[4].section = candidate_placement == CTOOL_ELF32_SYMBOL_DEFINED ? candidate_section
                                                                           : CTOOL_ELF32_NO_SECTION;
    symbols[4].value = candidate_value;

    relocation.target_section = 0u;
    relocation.offset = 1u;
    relocation.symbol = 2u;
    relocation.type = CTOOL_ELF32_R_386_PC32;
    relocation.addend = -4;
    object.sections = sections;
    object.section_count = 2u;
    object.symbols = symbols;
    object.symbol_count = 5u;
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

static void put_le16(ctool_u8 *bytes, ctool_u32 offset, ctool_u16 value) {
    bytes[offset] = (ctool_u8)(value & 0xffu);
    bytes[offset + 1u] = (ctool_u8)((value >> 8u) & 0xffu);
}

typedef struct {
    ctool_u32 address;
    ctool_u32 flags;
    const ctool_u8 *contents;
    ctool_u32 file_size;
    ctool_u32 memory_size;
} exec_fixture_segment_t;

static ctool_u32 build_exec_fixture(ctool_u8 *image, ctool_u32 capacity,
                                    const exec_fixture_segment_t *segments,
                                    ctool_u32 segment_count) {
    ctool_u32 header_size = 52u;
    ctool_u32 program_header_size = 32u;
    ctool_u32 payload_offset;
    ctool_u32 image_size;
    ctool_u32 index;
    if (image == (ctool_u8 *)0 || segments == (const exec_fixture_segment_t *)0 ||
        segment_count == 0u || capacity < header_size ||
        segment_count > (capacity - header_size) / program_header_size) {
        return 0u;
    }
    payload_offset = header_size + segment_count * program_header_size;
    image_size = payload_offset;
    for (index = 0u; index < segment_count; index++) {
        if (segments[index].file_size > segments[index].memory_size ||
            segments[index].file_size > capacity - image_size) {
            return 0u;
        }
        image_size += segments[index].file_size;
    }
    (void)memset(image, 0, image_size);
    image[0] = 0x7fu;
    image[1] = (ctool_u8)'E';
    image[2] = (ctool_u8)'L';
    image[3] = (ctool_u8)'F';
    image[4] = 1u;
    image[5] = 1u;
    image[6] = 1u;
    put_le16(image, 16u, (ctool_u16)CTOOL_ELF32_ET_EXEC);
    put_le16(image, 18u, 3u);
    dis_test_put_le32(image, 20u, 1u);
    dis_test_put_le32(image, 24u, segments[0].address);
    dis_test_put_le32(image, 28u, header_size);
    put_le16(image, 40u, (ctool_u16)header_size);
    put_le16(image, 42u, (ctool_u16)program_header_size);
    put_le16(image, 44u, (ctool_u16)segment_count);
    for (index = 0u; index < segment_count; index++) {
        ctool_u32 header = header_size + index * program_header_size;
        dis_test_put_le32(image, header, CTOOL_ELF32_PT_LOAD);
        dis_test_put_le32(image, header + 4u, payload_offset);
        dis_test_put_le32(image, header + 8u, segments[index].address);
        dis_test_put_le32(image, header + 12u, segments[index].address);
        dis_test_put_le32(image, header + 16u, segments[index].file_size);
        dis_test_put_le32(image, header + 20u, segments[index].memory_size);
        dis_test_put_le32(image, header + 24u, segments[index].flags);
        dis_test_put_le32(image, header + 28u, 1u);
        if (segments[index].file_size != 0u) {
            (void)memcpy(image + payload_offset, segments[index].contents,
                         segments[index].file_size);
        }
        payload_offset += segments[index].file_size;
    }
    return image_size;
}

static ctool_u32 build_exec_anchor_fixture(ctool_u8 *image, ctool_u32 capacity) {
    static const ctool_u8 text[] = {0xb8u, 0x78u, 0x56u, 0x34u, 0x12u, 0xc3u};
    static const char strtab[] = "\0entry\0alias\0ignored\0";
    static const char shstrtab[] = "\0.text\0.symtab\0.strtab\0.shstrtab\0";
    const ctool_u32 section_headers = 212u;
    const ctool_u32 image_size = section_headers + 5u * 40u;
    ctool_u32 header;
    if (image == (ctool_u8 *)0 || capacity < image_size) {
        return 0u;
    }
    (void)memset(image, 0, image_size);
    image[0] = 0x7fu;
    image[1] = (ctool_u8)'E';
    image[2] = (ctool_u8)'L';
    image[3] = (ctool_u8)'F';
    image[4] = 1u;
    image[5] = 1u;
    image[6] = 1u;
    put_le16(image, 16u, (ctool_u16)CTOOL_ELF32_ET_EXEC);
    put_le16(image, 18u, 3u);
    dis_test_put_le32(image, 20u, 1u);
    dis_test_put_le32(image, 24u, 0x00100000u);
    dis_test_put_le32(image, 28u, 52u);
    dis_test_put_le32(image, 32u, section_headers);
    put_le16(image, 40u, 52u);
    put_le16(image, 42u, 32u);
    put_le16(image, 44u, 1u);
    put_le16(image, 46u, 40u);
    put_le16(image, 48u, 5u);
    put_le16(image, 50u, 4u);

    dis_test_put_le32(image, 52u, CTOOL_ELF32_PT_LOAD);
    dis_test_put_le32(image, 56u, 84u);
    dis_test_put_le32(image, 60u, 0x00100000u);
    dis_test_put_le32(image, 64u, 0x00100000u);
    dis_test_put_le32(image, 68u, (ctool_u32)sizeof(text));
    dis_test_put_le32(image, 72u, 8u);
    dis_test_put_le32(image, 76u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X);
    dis_test_put_le32(image, 80u, 4u);
    (void)memcpy(image + 84u, text, sizeof(text));
    (void)memcpy(image + 90u, strtab, sizeof(strtab));

    dis_test_put_le32(image, 128u, 1u);
    dis_test_put_le32(image, 132u, 0x00100000u);
    dis_test_put_le32(image, 136u, (ctool_u32)sizeof(text));
    image[140u] = 0x12u;
    put_le16(image, 142u, 1u);
    dis_test_put_le32(image, 144u, 7u);
    dis_test_put_le32(image, 148u, 0x00100000u);
    image[156u] = 0x12u;
    put_le16(image, 158u, 1u);
    dis_test_put_le32(image, 160u, 13u);
    dis_test_put_le32(image, 164u, 0x00100001u);
    dis_test_put_le32(image, 168u, 1u);
    image[172u] = 0x11u;
    put_le16(image, 174u, 1u);
    (void)memcpy(image + 176u, shstrtab, sizeof(shstrtab));

    header = section_headers + 40u;
    dis_test_put_le32(image, header, 1u);
    dis_test_put_le32(image, header + 4u, CTOOL_ELF32_SHT_PROGBITS);
    dis_test_put_le32(image, header + 8u, CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR);
    dis_test_put_le32(image, header + 12u, 0x00100000u);
    dis_test_put_le32(image, header + 16u, 84u);
    dis_test_put_le32(image, header + 20u, (ctool_u32)sizeof(text));
    dis_test_put_le32(image, header + 32u, 4u);

    header = section_headers + 80u;
    dis_test_put_le32(image, header, 7u);
    dis_test_put_le32(image, header + 4u, 2u);
    dis_test_put_le32(image, header + 16u, 112u);
    dis_test_put_le32(image, header + 20u, 64u);
    dis_test_put_le32(image, header + 24u, 3u);
    dis_test_put_le32(image, header + 28u, 1u);
    dis_test_put_le32(image, header + 32u, 4u);
    dis_test_put_le32(image, header + 36u, 16u);

    header = section_headers + 120u;
    dis_test_put_le32(image, header, 15u);
    dis_test_put_le32(image, header + 4u, 3u);
    dis_test_put_le32(image, header + 16u, 90u);
    dis_test_put_le32(image, header + 20u, (ctool_u32)sizeof(strtab));
    dis_test_put_le32(image, header + 32u, 1u);

    header = section_headers + 160u;
    dis_test_put_le32(image, header, 23u);
    dis_test_put_le32(image, header + 4u, 3u);
    dis_test_put_le32(image, header + 16u, 176u);
    dis_test_put_le32(image, header + 20u, (ctool_u32)sizeof(shstrtab));
    dis_test_put_le32(image, header + 32u, 1u);
    return image_size;
}

int dis_test_run_anchors(void) {
    ctool_u8 image[512];
    ctool_u32 image_size = build_exec_anchor_fixture(image, (ctool_u32)sizeof(image));
    ctool_host_adapter_t adapter;
    ctool_job_t *job;
    ctool_source_t source;
    ctool_dis_request_t request;
    ctool_dis_report_t report;
    ctool_dis_report_t indexed_report;
    ctool_dis_decode_summary_t anchor_only_summary;
    const ctool_x86_decoder_t *decoder;
    ctool_status_t status;
    if (image_size == 0u || !dis_test_open_job(&adapter, &job)) {
        return 1;
    }
    source.path.text = ctool_string("/code-anchors.elf");
    source.contents = ctool_bytes(image, image_size);
    (void)memset(&request, 0, sizeof(request));
    request.input = CTOOL_DIS_INPUT_ELF32;
    request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
    request.policies = CTOOL_DIS_POLICY_CODE_ANCHORS;
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_OK, "valid executable code anchors") ||
        report.policies != CTOOL_DIS_POLICY_CODE_ANCHORS ||
        report.decode_summary.code_anchor_count != 3u ||
        report.decode_summary.code_anchor_outside_executable_count != 0u ||
        report.decode_summary.code_anchor_mid_instruction_count != 0u ||
        report.decode_summary.known_count != 2u || ctool_job_diagnostic_count(job) != 0u) {
        ctool_job_close(job);
        return 1;
    }
    status = ctool_x86_decoder_prepare(job, &decoder);
    if (status == CTOOL_OK) {
        status = ctool_dis_inspect_indexed(job, decoder, &source, &request, &indexed_report);
    }
    if (!dis_test_check_status(status, CTOOL_OK, "indexed executable code anchors") ||
        !dis_test_summaries_equal(&report.decode_summary, &indexed_report.decode_summary)) {
        ctool_job_close(job);
        return 1;
    }
    anchor_only_summary = report.decode_summary;
    request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS | CTOOL_DIS_POLICY_CODE_ANCHORS;
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_inspect_indexed(job, decoder, &source, &request, &indexed_report);
    }
    if (!dis_test_check_status(status, CTOOL_OK, "combined executable code policies") ||
        report.decode_summary.code_anchor_count != 3u ||
        report.decode_summary.direct_relative_target_count != 0u ||
        !dis_test_summaries_equal(&anchor_only_summary, &report.decode_summary) ||
        !dis_test_summaries_equal(&report.decode_summary, &indexed_report.decode_summary)) {
        ctool_job_close(job);
        return 1;
    }
    request.policies = CTOOL_DIS_POLICY_CODE_ANCHORS;

    put_le16(image, 158u, 0u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_OK, "undefined function is not an anchor") ||
        report.decode_summary.code_anchor_count != 2u) {
        ctool_job_close(job);
        return 1;
    }
    put_le16(image, 158u, 0xfff1u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_OK, "absolute function is not an anchor") ||
        report.decode_summary.code_anchor_count != 2u) {
        ctool_job_close(job);
        return 1;
    }
    put_le16(image, 158u, 1u);

    dis_test_put_le32(image, 24u, 0x00100001u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_OK, "mid-instruction entry anchor") ||
        report.decode_summary.code_anchor_count != 3u ||
        report.decode_summary.code_anchor_outside_executable_count != 0u ||
        report.decode_summary.code_anchor_mid_instruction_count != 1u) {
        ctool_job_close(job);
        return 1;
    }

    dis_test_put_le32(image, 24u, 0x00100000u);
    dis_test_put_le32(image, 148u, 0x00100001u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_OK, "mid-instruction function anchor") ||
        report.decode_summary.code_anchor_count != 3u ||
        report.decode_summary.code_anchor_outside_executable_count != 0u ||
        report.decode_summary.code_anchor_mid_instruction_count != 1u) {
        ctool_job_close(job);
        return 1;
    }

    dis_test_put_le32(image, 148u, 0x00100000u);
    dis_test_put_le32(image, 24u, 0x00200000u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_OK, "outside executable entry anchor") ||
        report.decode_summary.code_anchor_count != 3u ||
        report.decode_summary.code_anchor_outside_executable_count != 1u ||
        report.decode_summary.code_anchor_mid_instruction_count != 0u) {
        ctool_job_close(job);
        return 1;
    }

    dis_test_put_le32(image, 24u, 0x00100006u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_OK, "memory-only entry anchor") ||
        report.decode_summary.code_anchor_count != 3u ||
        report.decode_summary.code_anchor_outside_executable_count != 1u ||
        report.decode_summary.code_anchor_mid_instruction_count != 0u) {
        ctool_job_close(job);
        return 1;
    }

    dis_test_put_le32(image, 24u, 0x00100000u);
    request.views = CTOOL_DIS_VIEW_HEADER;
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "code anchor view requirement") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 1u ||
        !dis_test_check_diagnostic(job, 0u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "ELF code anchor checks require the disassembly view",
                          "code anchor view diagnostic")) {
        ctool_job_close(job);
        return 1;
    }

    request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
    dis_test_put_le32(image, 52u, CTOOL_ELF32_PT_INTERP);
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "dynamic code anchor policy") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 2u ||
        !dis_test_check_diagnostic(job, 1u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "executable code anchor checks require a static image without "
                          "PT_DYNAMIC or PT_INTERP",
                          "dynamic code anchor diagnostic")) {
        ctool_job_close(job);
        return 1;
    }
    ctool_job_close(job);
    {
        static const ctool_u8 text[] = {0xc3u};
        ctool_buffer_t *valid_object = (ctool_buffer_t *)0;
        ctool_buffer_t *middle_object = (ctool_buffer_t *)0;
        ctool_buffer_t *outside_object = (ctool_buffer_t *)0;
        ctool_buffer_t *absolute_object = (ctool_buffer_t *)0;
        ctool_dis_report_t baseline_report;
        ctool_dis_request_t invalid_request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
        if (!dis_test_open_job(&adapter, &job)) {
            return 1;
        }
        source.path.text = ctool_string("/raw-code-anchor.bin");
        source.contents = ctool_bytes(text, (ctool_u32)sizeof(text));
        invalid_request.policies = CTOOL_DIS_POLICY_CODE_ANCHORS;
        (void)memset(&report, 0xa5, sizeof(report));
        status = ctool_dis_inspect(job, &source, &invalid_request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "raw code anchor policy") ||
            !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 1u ||
            !dis_test_check_diagnostic(job, 0u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                              "code anchor checks require ELF32 ET_REL or ET_EXEC input",
                              "raw code anchor diagnostic")) {
            ctool_job_close(job);
            return 1;
        }
        if (!build_code_anchor_object(job, CTOOL_ELF32_SYMBOL_DEFINED, 0u, 0u, &valid_object) ||
            !build_code_anchor_object(job, CTOOL_ELF32_SYMBOL_DEFINED, 0u, 1u, &middle_object) ||
            !build_code_anchor_object(job, CTOOL_ELF32_SYMBOL_DEFINED, 1u, 0u, &outside_object) ||
            !build_code_anchor_object(job, CTOOL_ELF32_SYMBOL_ABSOLUTE, 0u, 0u, &absolute_object)) {
            ctool_job_close(job);
            return 1;
        }
        source.path.text = ctool_string("/relocatable-code-anchor.o");
        source.contents = ctool_buffer_view(valid_object);
        (void)memset(&invalid_request, 0, sizeof(invalid_request));
        invalid_request.input = CTOOL_DIS_INPUT_ELF32;
        invalid_request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
        status = ctool_dis_inspect(job, &source, &invalid_request, &baseline_report);
        invalid_request.policies =
            CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS | CTOOL_DIS_POLICY_CODE_ANCHORS;
        if (status == CTOOL_OK) {
            status = ctool_dis_inspect(job, &source, &invalid_request, &report);
        }
        if (!dis_test_check_status(status, CTOOL_OK, "relocatable code anchors") ||
            !dis_test_decode_ownership_counts_equal(&baseline_report.decode_summary,
                                           &report.decode_summary) ||
            report.decode_summary.code_anchor_count != 3u ||
            report.decode_summary.code_anchor_outside_executable_count != 0u ||
            report.decode_summary.code_anchor_mid_instruction_count != 0u ||
            report.decode_summary.direct_relative_target_count != 0u ||
            report.decode_summary.executable_relocation_count != 1u ||
            report.decode_summary.unmatched_executable_relocation_count != 0u ||
            ctool_job_diagnostic_count(job) != 1u) {
            ctool_buffer_close(absolute_object);
            ctool_buffer_close(outside_object);
            ctool_buffer_close(middle_object);
            ctool_buffer_close(valid_object);
            ctool_job_close(job);
            return 1;
        }
        status = ctool_x86_decoder_prepare(job, &decoder);
        if (status == CTOOL_OK) {
            status =
                ctool_dis_inspect_indexed(job, decoder, &source, &invalid_request, &indexed_report);
        }
        if (!dis_test_check_status(status, CTOOL_OK, "indexed relocatable code anchors") ||
            !dis_test_summaries_equal(&report.decode_summary, &indexed_report.decode_summary)) {
            ctool_buffer_close(absolute_object);
            ctool_buffer_close(outside_object);
            ctool_buffer_close(middle_object);
            ctool_buffer_close(valid_object);
            ctool_job_close(job);
            return 1;
        }
        invalid_request.policies = CTOOL_DIS_POLICY_CODE_ANCHORS;
        source.path.text = ctool_string("/relocated-field-anchor.o");
        source.contents = ctool_buffer_view(middle_object);
        status = ctool_dis_inspect(job, &source, &invalid_request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "relocated field code anchor") ||
            report.decode_summary.code_anchor_count != 3u ||
            report.decode_summary.code_anchor_outside_executable_count != 0u ||
            report.decode_summary.code_anchor_mid_instruction_count != 1u) {
            ctool_buffer_close(absolute_object);
            ctool_buffer_close(outside_object);
            ctool_buffer_close(middle_object);
            ctool_buffer_close(valid_object);
            ctool_job_close(job);
            return 1;
        }
        source.path.text = ctool_string("/data-function-anchor.o");
        source.contents = ctool_buffer_view(outside_object);
        status = ctool_dis_inspect(job, &source, &invalid_request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "data function code anchor") ||
            report.decode_summary.code_anchor_count != 3u ||
            report.decode_summary.code_anchor_outside_executable_count != 1u ||
            report.decode_summary.code_anchor_mid_instruction_count != 0u) {
            ctool_buffer_close(absolute_object);
            ctool_buffer_close(outside_object);
            ctool_buffer_close(middle_object);
            ctool_buffer_close(valid_object);
            ctool_job_close(job);
            return 1;
        }
        source.path.text = ctool_string("/absolute-function-anchor.o");
        source.contents = ctool_buffer_view(absolute_object);
        status = ctool_dis_inspect(job, &source, &invalid_request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "absolute function code anchor") ||
            report.decode_summary.code_anchor_count != 3u ||
            report.decode_summary.code_anchor_outside_executable_count != 1u ||
            report.decode_summary.code_anchor_mid_instruction_count != 0u) {
            ctool_buffer_close(absolute_object);
            ctool_buffer_close(outside_object);
            ctool_buffer_close(middle_object);
            ctool_buffer_close(valid_object);
            ctool_job_close(job);
            return 1;
        }
        ctool_buffer_close(absolute_object);
        ctool_buffer_close(outside_object);
        ctool_buffer_close(middle_object);
        ctool_buffer_close(valid_object);
        ctool_job_close(job);
    }
    {
        ctool_u8 large_code[8192];
        ctool_u8 large_image[8276];
        exec_fixture_segment_t large_segment;
        ctool_u32 large_image_size;
        ctool_host_adapter_t limited_adapter;
        ctool_job_config_t config;
        ctool_limits_t limits = ctool_default_limits();
        ctool_dis_request_t limited_request;
        ctool_dis_report_t limited_report;
        ctool_status_t limited_status = ctool_host_adapter_init(&limited_adapter, ".");
        (void)memset(large_code, 0x90, sizeof(large_code));
        large_segment.address = 0x00400000u;
        large_segment.flags = CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X;
        large_segment.contents = large_code;
        large_segment.file_size = (ctool_u32)sizeof(large_code);
        large_segment.memory_size = (ctool_u32)sizeof(large_code);
        large_image_size =
            build_exec_fixture(large_image, (ctool_u32)sizeof(large_image), &large_segment, 1u);
        job = (ctool_job_t *)0;
        limits.arena_block_bytes = 512u;
        limits.arena_bytes = 1023u;
        config = ctool_host_job_config(&limited_adapter, limits);
        if (limited_status == CTOOL_OK) {
            limited_status = ctool_job_open(&config, &job);
        }
        if (!dis_test_check_status(limited_status, CTOOL_OK, "limited executable code anchor job") ||
            large_image_size == 0u) {
            return 1;
        }
        source.path.text = ctool_string("/code-anchor-limit.elf");
        source.contents = ctool_bytes(large_image, large_image_size);
        (void)memset(&limited_request, 0, sizeof(limited_request));
        limited_request.input = CTOOL_DIS_INPUT_ELF32;
        limited_request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
        limited_request.policies = CTOOL_DIS_POLICY_CODE_ANCHORS;
        (void)memset(&limited_report, 0xa5, sizeof(limited_report));
        limited_status = ctool_dis_inspect(job, &source, &limited_request, &limited_report);
        if (!dis_test_check_status(limited_status, CTOOL_ERR_LIMIT,
                          "executable code anchor instruction map limit") ||
            !dis_test_is_zeroed(&limited_report, sizeof(limited_report)) ||
            ctool_job_diagnostic_count(job) != 0u) {
            ctool_job_close(job);
            return 1;
        }
        limited_request.policies = 0u;
        limited_status = ctool_dis_inspect(job, &source, &limited_request, &limited_report);
        if (!dis_test_check_status(limited_status, CTOOL_OK, "executable code anchor allocation recovery") ||
            limited_report.decode_summary.known_count != 8192u ||
            limited_report.decode_summary.code_anchor_count != 0u) {
            ctool_job_close(job);
            return 1;
        }
        ctool_job_close(job);
    }
    (void)puts("anchors: ok");
    return 0;
}

static int check_exec_target_case(ctool_job_t *job, const char *path,
                                  const exec_fixture_segment_t *segments, ctool_u32 segment_count,
                                  ctool_u64 total, ctool_u64 outside_load, ctool_u64 non_executable,
                                  ctool_u64 mid_instruction) {
    ctool_u8 image[512];
    ctool_u32 image_size =
        build_exec_fixture(image, (ctool_u32)sizeof(image), segments, segment_count);
    ctool_source_t source;
    ctool_dis_request_t request;
    ctool_dis_report_t report;
    ctool_status_t status;
    if (image_size == 0u) {
        (void)fprintf(stderr, "%s: executable fixture could not be built\n", path);
        return 0;
    }
    source.path.text = ctool_string(path);
    source.contents = ctool_bytes(image, image_size);
    (void)memset(&request, 0, sizeof(request));
    request.input = CTOOL_DIS_INPUT_ELF32;
    request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
    request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
    status = ctool_dis_inspect(job, &source, &request, &report);
    return dis_test_check_status(status, CTOOL_OK, path) && report.elf32.file_type == CTOOL_ELF32_ET_EXEC &&
                   dis_test_target_summary_matches(&report.decode_summary, total, outside_load, 0u,
                                          non_executable, 0u, mid_instruction, path)
               ? 1
               : 0;
}

int dis_test_run_exec(void) {
    static const ctool_u8 valid_first[] = {0xebu, 0x01u, 0x90u, 0xc3u, 0xe9u,
                                           0xf7u, 0x00u, 0x00u, 0x00u};
    static const ctool_u8 valid_second[] = {0xc3u};
    static const exec_fixture_segment_t valid_segments[] = {
        {0x00400000u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X, valid_first,
         (ctool_u32)sizeof(valid_first), (ctool_u32)sizeof(valid_first)},
        {0x00400100u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X, valid_second,
         (ctool_u32)sizeof(valid_second), (ctool_u32)sizeof(valid_second)}};
    static const ctool_u8 outside_code[] = {0xe9u, 0xfbu, 0x02u, 0x00u, 0x00u, 0xc3u};
    static const exec_fixture_segment_t outside_segments[] = {
        {0x00400000u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X, outside_code,
         (ctool_u32)sizeof(outside_code), (ctool_u32)sizeof(outside_code)}};
    static const ctool_u8 data_target_code[] = {0xe9u, 0xfbu, 0x01u, 0x00u, 0x00u, 0xc3u};
    static const ctool_u8 loaded_data[] = {0u};
    static const exec_fixture_segment_t data_target_segments[] = {
        {0x00400000u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X, data_target_code,
         (ctool_u32)sizeof(data_target_code), (ctool_u32)sizeof(data_target_code)},
        {0x00400200u, CTOOL_ELF32_PF_R, loaded_data, (ctool_u32)sizeof(loaded_data),
         (ctool_u32)sizeof(loaded_data)}};
    static const ctool_u8 executable_bss_target_code[] = {0xe9u, 0xfbu, 0x00u, 0x00u, 0x00u, 0xc3u};
    static const exec_fixture_segment_t executable_bss_target_segments[] = {
        {0x00400000u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X, executable_bss_target_code,
         (ctool_u32)sizeof(executable_bss_target_code), 0x101u}};
    static const ctool_u8 middle_code[] = {0xebu, 0xffu, 0xc3u};
    static const exec_fixture_segment_t middle_segments[] = {
        {0x00400000u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X, middle_code,
         (ctool_u32)sizeof(middle_code), (ctool_u32)sizeof(middle_code)}};
    static const ctool_u8 far_indirect_code[] = {0xeau, 0x00u, 0x01u, 0x40u, 0x00u,
                                                 0x08u, 0x00u, 0xffu, 0xd0u, 0xc3u};
    static const exec_fixture_segment_t far_indirect_segments[] = {
        {0x00400000u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X, far_indirect_code,
         (ctool_u32)sizeof(far_indirect_code), (ctool_u32)sizeof(far_indirect_code)}};
    static const ctool_u8 overlap_first[] = {0x90u, 0xc3u};
    static const ctool_u8 overlap_second[] = {0xc3u};
    static const exec_fixture_segment_t overlap_segments[] = {
        {0x00400000u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X, overlap_first,
         (ctool_u32)sizeof(overlap_first), (ctool_u32)sizeof(overlap_first)},
        {0x00400001u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X, overlap_second,
         (ctool_u32)sizeof(overlap_second), (ctool_u32)sizeof(overlap_second)}};
    static const ctool_u8 unsupported_program_code[] = {0xc3u};
    static const ctool_u8 unsupported_program_data[] = {'/', 'l', 'd', '.', 's', 'o', 0u};
    static const exec_fixture_segment_t unsupported_program_segments[] = {
        {0x00400000u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X, unsupported_program_code,
         (ctool_u32)sizeof(unsupported_program_code), (ctool_u32)sizeof(unsupported_program_code)},
        {0x00400100u, CTOOL_ELF32_PF_R, unsupported_program_data,
         (ctool_u32)sizeof(unsupported_program_data), (ctool_u32)sizeof(unsupported_program_data)}};
    ctool_u8 image[122];
    ctool_host_adapter_t adapter;
    ctool_job_t *job;
    ctool_source_t source;
    ctool_dis_request_t request;
    ctool_dis_report_t report;
    capture_t capture;
    ctool_status_t status;
    (void)memset(image, 0, sizeof(image));
    image[0] = 0x7fu;
    image[1] = (ctool_u8)'E';
    image[2] = (ctool_u8)'L';
    image[3] = (ctool_u8)'F';
    image[4] = 1u;
    image[5] = 1u;
    image[6] = 1u;
    put_le16(image, 16u, 2u);
    put_le16(image, 18u, 3u);
    dis_test_put_le32(image, 20u, 1u);
    dis_test_put_le32(image, 24u, 0x00400000u);
    dis_test_put_le32(image, 28u, 52u);
    put_le16(image, 40u, 52u);
    put_le16(image, 42u, 32u);
    put_le16(image, 44u, 2u);
    dis_test_put_le32(image, 52u, CTOOL_ELF32_PT_LOAD);
    dis_test_put_le32(image, 56u, 116u);
    dis_test_put_le32(image, 60u, 0x00400000u);
    dis_test_put_le32(image, 64u, 0x00400000u);
    dis_test_put_le32(image, 68u, 6u);
    dis_test_put_le32(image, 72u, 6u);
    dis_test_put_le32(image, 76u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X);
    dis_test_put_le32(image, 80u, 4u);
    dis_test_put_le32(image, 84u, 0x6474e551u);
    dis_test_put_le32(image, 108u, CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_W);
    dis_test_put_le32(image, 112u, 16u);
    image[116] = 0xb8u;
    image[117] = 0x78u;
    image[118] = 0x56u;
    image[119] = 0x34u;
    image[120] = 0x12u;
    image[121] = 0xc3u;
    if (!dis_test_open_job(&adapter, &job)) {
        return 1;
    }
    source.path.text = ctool_string("/program.elf");
    source.contents = ctool_bytes(image, (ctool_u32)sizeof(image));
    (void)memset(&request, 0, sizeof(request));
    request.input = CTOOL_DIS_INPUT_ELF32;
    request.views = CTOOL_DIS_VIEW_HEADER | CTOOL_DIS_VIEW_DISASSEMBLY;
    request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_OK, "executable local target policy") ||
        report.elf32.file_type != CTOOL_ELF32_ET_EXEC ||
        !dis_test_target_summary_matches(&report.decode_summary, 0u, 0u, 0u, 0u, 0u, 0u,
                                "executable local target policy") ||
        ctool_job_diagnostic_count(job) != 0u) {
        ctool_job_close(job);
        return 1;
    }
    (void)memset(&capture, 0, sizeof(capture));
    status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    if (!dis_test_check_status(status, CTOOL_OK, "executable local target report validation") ||
        capture.size == 0u) {
        ctool_job_close(job);
        return 1;
    }
    request.policies = 0u;
    (void)memset(&capture, 0, sizeof(capture));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "executable inspection") ||
        report.elf32.file_type != CTOOL_ELF32_ET_EXEC || report.elf32.program_header_count != 2u ||
        report.decode_summary.known_count != 2u || report.decode_summary.unknown_count != 0u ||
        report.decode_summary.invalid_count != 0u || report.decode_summary.truncated_count != 0u ||
        report.decode_summary.executable_relocation_count != 0u ||
        report.decode_summary.unmatched_executable_relocation_count != 0u ||
        !dis_test_contains(&capture, "ELF32 EXEC i386", "executable header") ||
        !dis_test_contains(&capture, "[program headers]", "program headers") ||
        !dis_test_contains(&capture, "] GNU_STACK off=", "GNU stack header type") ||
        !dis_test_contains(&capture, "[disassembly LOAD#0]", "load disassembly") ||
        !dis_test_contains(&capture, "00400000", "load address") ||
        !dis_test_contains(&capture, "mov eax, 0x12345678", "executable code")) {
        ctool_job_close(job);
        return 1;
    }
    if (!check_exec_target_case(job, "/valid-exec-target.elf", valid_segments,
                                (ctool_u32)(sizeof(valid_segments) / sizeof(valid_segments[0])), 2u,
                                0u, 0u, 0u) ||
        !check_exec_target_case(job, "/outside-exec-target.elf", outside_segments,
                                (ctool_u32)(sizeof(outside_segments) / sizeof(outside_segments[0])),
                                1u, 1u, 0u, 0u) ||
        !check_exec_target_case(
            job, "/data-exec-target.elf", data_target_segments,
            (ctool_u32)(sizeof(data_target_segments) / sizeof(data_target_segments[0])), 1u, 0u, 1u,
            0u) ||
        !check_exec_target_case(job, "/executable-bss-target.elf", executable_bss_target_segments,
                                (ctool_u32)(sizeof(executable_bss_target_segments) /
                                            sizeof(executable_bss_target_segments[0])),
                                1u, 0u, 1u, 0u) ||
        !check_exec_target_case(job, "/middle-exec-target.elf", middle_segments,
                                (ctool_u32)(sizeof(middle_segments) / sizeof(middle_segments[0])),
                                1u, 0u, 0u, 1u) ||
        !check_exec_target_case(
            job, "/far-indirect-exec-target.elf", far_indirect_segments,
            (ctool_u32)(sizeof(far_indirect_segments) / sizeof(far_indirect_segments[0])), 0u, 0u,
            0u, 0u)) {
        ctool_job_close(job);
        return 1;
    }
    {
        ctool_u8 overlap_image[256];
        ctool_u32 overlap_size =
            build_exec_fixture(overlap_image, (ctool_u32)sizeof(overlap_image), overlap_segments,
                               (ctool_u32)(sizeof(overlap_segments) / sizeof(overlap_segments[0])));
        source.path.text = ctool_string("/overlapping-exec-target.elf");
        source.contents = ctool_bytes(overlap_image, overlap_size);
        request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        (void)memset(&report, 0xa5, sizeof(report));
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT,
                          "overlapping executable local target regions") ||
            !dis_test_is_zeroed(&report, sizeof(report)) || overlap_size == 0u ||
            ctool_job_diagnostic_count(job) != 1u ||
            !dis_test_check_diagnostic(job, 0u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                              "executable local target checks require non-overlapping "
                              "executable load regions",
                              "overlapping executable local target diagnostic")) {
            ctool_job_close(job);
            return 1;
        }
    }
    {
        static const ctool_u32 unsupported_types[] = {CTOOL_ELF32_PT_DYNAMIC,
                                                      CTOOL_ELF32_PT_INTERP};
        ctool_u32 unsupported_index;
        for (unsupported_index = 0u; unsupported_index < (ctool_u32)(sizeof(unsupported_types) /
                                                                     sizeof(unsupported_types[0]));
             unsupported_index++) {
            ctool_u8 unsupported_image[256];
            ctool_u32 unsupported_size =
                build_exec_fixture(unsupported_image, (ctool_u32)sizeof(unsupported_image),
                                   unsupported_program_segments,
                                   (ctool_u32)(sizeof(unsupported_program_segments) /
                                               sizeof(unsupported_program_segments[0])));
            dis_test_put_le32(unsupported_image, 84u, unsupported_types[unsupported_index]);
            source.path.text =
                ctool_string(unsupported_types[unsupported_index] == CTOOL_ELF32_PT_DYNAMIC
                                 ? "/dynamic-exec-target.elf"
                                 : "/interpreter-exec-target.elf");
            source.contents = ctool_bytes(unsupported_image, unsupported_size);
            request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
            request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
            (void)memset(&report, 0xa5, sizeof(report));
            status = ctool_dis_inspect(job, &source, &request, &report);
            if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT,
                              "dynamic executable local target policy") ||
                unsupported_size == 0u || !dis_test_is_zeroed(&report, sizeof(report)) ||
                ctool_job_diagnostic_count(job) != unsupported_index + 2u ||
                !dis_test_check_diagnostic(job, unsupported_index + 1u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                                  "executable local target checks require a static image "
                                  "without PT_DYNAMIC or PT_INTERP",
                                  "dynamic executable local target diagnostic")) {
                ctool_job_close(job);
                return 1;
            }
        }
    }
    source.path.text = ctool_string("/program.elf");
    source.contents = ctool_bytes(image, (ctool_u32)sizeof(image));
    request.views = CTOOL_DIS_VIEW_SYMBOLS;
    request.policies = 0u;
    (void)memset(&capture, 0, sizeof(capture));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_NM, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "stripped executable nm") || capture.size != 0u) {
        (void)fprintf(stderr, "stripped executable emitted nm rows\n");
        ctool_job_close(job);
        return 1;
    }
    ctool_job_close(job);
    {
        ctool_u8 large_code[8192];
        ctool_u8 large_image[8276];
        exec_fixture_segment_t large_segment;
        ctool_u32 large_image_size;
        ctool_host_adapter_t limited_adapter;
        ctool_job_config_t config;
        ctool_limits_t limits = ctool_default_limits();
        ctool_source_t limited_source;
        ctool_dis_request_t limited_request;
        ctool_dis_report_t limited_report;
        ctool_status_t limited_status = ctool_host_adapter_init(&limited_adapter, ".");
        (void)memset(large_code, 0x90, sizeof(large_code));
        large_segment.address = 0x00400000u;
        large_segment.flags = CTOOL_ELF32_PF_R | CTOOL_ELF32_PF_X;
        large_segment.contents = large_code;
        large_segment.file_size = (ctool_u32)sizeof(large_code);
        large_segment.memory_size = (ctool_u32)sizeof(large_code);
        large_image_size =
            build_exec_fixture(large_image, (ctool_u32)sizeof(large_image), &large_segment, 1u);
        job = (ctool_job_t *)0;
        limits.arena_block_bytes = 512u;
        limits.arena_bytes = 1023u;
        config = ctool_host_job_config(&limited_adapter, limits);
        if (limited_status == CTOOL_OK) {
            limited_status = ctool_job_open(&config, &job);
        }
        if (!dis_test_check_status(limited_status, CTOOL_OK, "limited executable local target job") ||
            large_image_size == 0u) {
            return 1;
        }
        limited_source.path.text = ctool_string("/local-target-limit.elf");
        limited_source.contents = ctool_bytes(large_image, large_image_size);
        (void)memset(&limited_request, 0, sizeof(limited_request));
        limited_request.input = CTOOL_DIS_INPUT_ELF32;
        limited_request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
        limited_request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        (void)memset(&limited_report, 0xa5, sizeof(limited_report));
        limited_status = ctool_dis_inspect(job, &limited_source, &limited_request, &limited_report);
        if (!dis_test_check_status(limited_status, CTOOL_ERR_LIMIT,
                          "executable local target instruction map limit") ||
            !dis_test_is_zeroed(&limited_report, sizeof(limited_report)) ||
            ctool_job_diagnostic_count(job) != 0u) {
            ctool_job_close(job);
            return 1;
        }
        limited_request.policies = 0u;
        limited_status = ctool_dis_inspect(job, &limited_source, &limited_request, &limited_report);
        if (!dis_test_check_status(limited_status, CTOOL_OK,
                          "executable local target allocation recovery") ||
            limited_report.decode_summary.known_count != 8192u ||
            limited_report.decode_summary.direct_relative_target_count != 0u) {
            ctool_job_close(job);
            return 1;
        }
        ctool_job_close(job);
    }
    (void)puts("exec: ok");
    return 0;
}

static int expect_pe32_read_failure(ctool_job_t *job, const ctool_source_t *source,
                                    ctool_status_t expected, ctool_u32 code, const char *message,
                                    const char *operation) {
    ctool_pe32_image_t image;
    ctool_u32 diagnostic_index = ctool_job_diagnostic_count(job);
    ctool_status_t status = ctool_pe32_read(job, source, &image);
    if (!dis_test_check_status(status, expected, operation) || !dis_test_is_zeroed(&image, sizeof(image)) ||
        ctool_job_diagnostic_count(job) != diagnostic_index + 1u ||
        !dis_test_check_diagnostic(job, diagnostic_index, code, message, operation)) {
        return 0;
    }
    return 1;
}

static ctool_u32 build_large_memory_pe32(ctool_u8 *output, ctool_u32 capacity,
                                         ctool_bytes_t reference) {
    ctool_u32 text_header = 376u;
    ctool_u32 bss_header = text_header + 40u;
    if (output == (ctool_u8 *)0 || capacity < 1024u || reference.size < 376u) {
        return 0u;
    }
    (void)memcpy(output, reference.data, 376u);
    (void)memset(output + 376u, 0, 1024u - 376u);
    put_le16(output, 132u + 2u, 2u);
    dis_test_put_le32(output, 152u + 4u, 0x200u);
    dis_test_put_le32(output, 152u + 8u, 0u);
    dis_test_put_le32(output, 152u + 12u, 0x7fffe001u);
    dis_test_put_le32(output, 152u + 16u, 0x1000u);
    dis_test_put_le32(output, 152u + 20u, 0x1000u);
    dis_test_put_le32(output, 152u + 24u, 0x2000u);
    dis_test_put_le32(output, 152u + 56u, 0x80001000u);
    dis_test_put_le32(output, 152u + 60u, 0x200u);
    (void)memset(output + 152u + 96u, 0, 16u * 8u);
    (void)memcpy(output + text_header, ".text", 5u);
    dis_test_put_le32(output, text_header + 8u, 1u);
    dis_test_put_le32(output, text_header + 12u, 0x1000u);
    dis_test_put_le32(output, text_header + 16u, 0x200u);
    dis_test_put_le32(output, text_header + 20u, 0x200u);
    dis_test_put_le32(output, text_header + 36u,
             CTOOL_PE32_SCN_CODE | CTOOL_PE32_SCN_EXECUTE | CTOOL_PE32_SCN_READ);
    (void)memcpy(output + bss_header, ".bss", 4u);
    dis_test_put_le32(output, bss_header + 8u, 0x7fffe001u);
    dis_test_put_le32(output, bss_header + 12u, 0x2000u);
    dis_test_put_le32(output, bss_header + 36u,
             CTOOL_PE32_SCN_UNINITIALIZED_DATA | CTOOL_PE32_SCN_READ | CTOOL_PE32_SCN_WRITE);
    output[0x200u] = 0xc3u;
    return 1024u;
}

int dis_test_run_pe32(void) {
    ctool_host_adapter_t adapter;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_source_t source;
    ctool_pe32_image_t image;
    ctool_dis_request_t request;
    ctool_dis_report_t report;
    ctool_dis_report_t baseline_report;
    ctool_dis_report_t indexed_report;
    const ctool_x86_decoder_t *decoder;
    capture_t capture;
    ctool_u8 *damaged;
    ctool_status_t status;
    if (!open_seed_job(&adapter, &job, &source)) {
        return 1;
    }
    status = ctool_pe32_read(job, &source, &image);
    if (!dis_test_check_status(status, CTOOL_OK, "checked PE32 seed read") || image.section_count == 0u ||
        image.import_count == 0u || image.import_library_count == 0u ||
        image.entry_point < 0x00401000u) {
        ctool_job_close(job);
        return 1;
    }
    (void)memset(&request, 0, sizeof(request));
    request.input = CTOOL_DIS_INPUT_PE32;
    request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
    status = ctool_dis_inspect(job, &source, &request, &baseline_report);
    request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS | CTOOL_DIS_POLICY_CODE_ANCHORS;
    if (status == CTOOL_OK) {
        status = ctool_dis_inspect(job, &source, &request, &report);
    }
    if (status == CTOOL_OK) {
        status = ctool_x86_decoder_prepare(job, &decoder);
    }
    if (status == CTOOL_OK) {
        status = ctool_dis_inspect_indexed(job, decoder, &source, &request, &indexed_report);
    }
    if (!dis_test_check_status(status, CTOOL_OK, "checked PE32 seed inspection") ||
        report.pe32.section_count != image.section_count ||
        report.pe32.import_count != image.import_count ||
        !dis_test_decode_ownership_counts_equal(&baseline_report.decode_summary, &report.decode_summary) ||
        !dis_test_summaries_equal(&report.decode_summary, &indexed_report.decode_summary) ||
        report.decode_summary.code_anchor_count != 1u ||
        report.decode_summary.code_anchor_outside_executable_count != 0u ||
        report.decode_summary.code_anchor_mid_instruction_count != 0u) {
        ctool_job_close(job);
        return 1;
    }
    request.views = CTOOL_DIS_VIEW_HEADER | CTOOL_DIS_VIEW_SECTIONS | CTOOL_DIS_VIEW_IMPORTS;
    request.policies = 0u;
    (void)memset(&capture, 0, sizeof(capture));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "checked PE32 seed rendering") ||
        !dis_test_contains(&capture, "PE32 i386", "PE32 header") ||
        !dis_test_contains(&capture, "[sections]", "PE32 sections") ||
        !dis_test_contains(&capture, "[imports]", "PE32 imports")) {
        ctool_job_close(job);
        return 1;
    }
    damaged = (ctool_u8 *)malloc((size_t)source.contents.size);
    if (damaged == (ctool_u8 *)0) {
        ctool_job_close(job);
        return 1;
    }
    {
        ctool_source_t invalid = source;
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        invalid.contents = ctool_bytes(damaged, 64u);
        if (!expect_pe32_read_failure(
                job, &invalid, CTOOL_ERR_INPUT, CTOOL_PE32_DIAG_BAD_DOS_HEADER,
                "PE32 DOS header is truncated", "truncated PE32 DOS header")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        invalid.contents = ctool_bytes(damaged, source.contents.size);
        damaged[2] ^= 1u;
        if (!expect_pe32_read_failure(
                job, &invalid, CTOOL_ERR_UNSUPPORTED, CTOOL_PE32_DIAG_BAD_DOS_HEADER,
                "PE32 DOS stub is not the CupidLD profile", "malformed PE32 DOS header")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        invalid.contents = ctool_bytes(damaged, 140u);
        if (!expect_pe32_read_failure(job, &invalid, CTOOL_ERR_INPUT, CTOOL_PE32_DIAG_BAD_SIGNATURE,
                                      "PE32 signature or COFF header is truncated",
                                      "truncated PE32 COFF header")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        invalid.contents = ctool_bytes(damaged, source.contents.size);
        put_le16(damaged, 132u, 0u);
        if (!expect_pe32_read_failure(
                job, &invalid, CTOOL_ERR_UNSUPPORTED, CTOOL_PE32_DIAG_UNSUPPORTED_COFF,
                "PE32 COFF header is outside the CupidLD profile", "malformed PE32 COFF header")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        invalid.contents = ctool_bytes(damaged, 200u);
        if (!expect_pe32_read_failure(
                job, &invalid, CTOOL_ERR_INPUT, CTOOL_PE32_DIAG_BAD_OPTIONAL_HEADER,
                "PE32 optional header is truncated", "truncated PE32 optional header")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        invalid.contents = ctool_bytes(damaged, source.contents.size);
        put_le16(damaged, 152u, 0x020bu);
        if (!expect_pe32_read_failure(
                job, &invalid, CTOOL_ERR_UNSUPPORTED, CTOOL_PE32_DIAG_BAD_OPTIONAL_HEADER,
                "PE optional header is not PE32", "malformed PE32 optional header")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
    }
    {
        ctool_source_t invalid = source;
        ctool_u32 second_section = 376u + 40u;
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        dis_test_put_le32(damaged, second_section + 12u, 0x1000u);
        invalid.contents = ctool_bytes(damaged, source.contents.size);
        if (!expect_pe32_read_failure(job, &invalid, CTOOL_ERR_INPUT, CTOOL_PE32_DIAG_BAD_SECTION,
                                      "PE32 section virtual ranges overlap",
                                      "overlapping PE32 sections")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        dis_test_put_le32(damaged, 376u + 20u, source.contents.size);
        if (!expect_pe32_read_failure(job, &invalid, CTOOL_ERR_INPUT, CTOOL_PE32_DIAG_BAD_SECTION,
                                      "PE32 section file range is invalid",
                                      "out-of-bounds PE32 section")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        dis_test_put_le32(damaged, 152u + 16u, image.image_size);
        if (!expect_pe32_read_failure(job, &invalid, CTOOL_ERR_INPUT, CTOOL_PE32_DIAG_BAD_ENTRY,
                                      "PE32 entry is not file-backed executable code",
                                      "out-of-range PE32 entry")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        invalid.contents = ctool_bytes(
            damaged, build_large_memory_pe32(damaged, source.contents.size, source.contents));
        if (invalid.contents.size == 0u ||
            !expect_pe32_read_failure(
                job, &invalid, CTOOL_ERR_UNSUPPORTED, CTOOL_PE32_DIAG_BAD_OPTIONAL_HEADER,
                "PE32 image exceeds CupidLD's 2 GiB RVA range", "oversized PE32 memory image")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
    }
    {
        ctool_source_t invalid = source;
        const ctool_pe32_section_t *idata = (const ctool_pe32_section_t *)0;
        ctool_u32 descriptor_offset;
        ctool_u32 idata_end;
        ctool_u32 lookup_offset;
        ctool_u32 iat_size_offset = 152u + 96u + 12u * 8u + 4u;
        ctool_u32 section_index;
        for (section_index = 0u; section_index < image.section_count; section_index++) {
            if (image.sections[section_index].kind == CTOOL_PE32_SECTION_IDATA) {
                idata = &image.sections[section_index];
            }
        }
        if (idata == (const ctool_pe32_section_t *)0 || image.import_library_count == 0u ||
            image.import_count == 0u) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        descriptor_offset = idata->file_offset;
        idata_end = idata->file_offset + idata->virtual_size;
        lookup_offset =
            idata->file_offset + (image.import_libraries[0].lookup_rva - idata->virtual_address);
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        dis_test_put_le32(damaged, descriptor_offset + 4u, 1u);
        invalid.contents = ctool_bytes(damaged, source.contents.size);
        if (!expect_pe32_read_failure(job, &invalid, CTOOL_ERR_UNSUPPORTED,
                                      CTOOL_PE32_DIAG_BAD_IMPORT,
                                      "stateful PE32 import descriptors are unsupported",
                                      "invalid PE32 import descriptor")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        dis_test_put_le32(damaged, 152u + 96u + 1u * 8u + 4u, ((idata->virtual_size / 20u) + 2u) * 20u);
        if (!expect_pe32_read_failure(job, &invalid, CTOOL_ERR_INPUT, CTOOL_PE32_DIAG_BAD_IMPORT,
                                      "PE32 import directory is out of range",
                                      "out-of-range PE32 import directory")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        dis_test_put_le32(damaged, descriptor_offset, image.import_libraries[0].lookup_rva + 4u);
        if (!expect_pe32_read_failure(job, &invalid, CTOOL_ERR_INPUT, CTOOL_PE32_DIAG_BAD_IMPORT,
                                      "PE32 import lookup tables are not canonical",
                                      "misordered PE32 lookup table")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        dis_test_put_le32(damaged, iat_size_offset, image.iat_directory_size - 4u);
        if (!expect_pe32_read_failure(job, &invalid, CTOOL_ERR_INPUT, CTOOL_PE32_DIAG_BAD_DIRECTORY,
                                      "PE32 IAT directory does not match its tables",
                                      "invalid PE32 IAT extent")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        dis_test_put_le32(damaged, lookup_offset, dis_test_get_le32(damaged, lookup_offset) | 0x80000000u);
        if (!expect_pe32_read_failure(
                job, &invalid, CTOOL_ERR_UNSUPPORTED, CTOOL_PE32_DIAG_BAD_IMPORT,
                "ordinal PE32 imports are unsupported", "ordinal PE32 import")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        status = ctool_pe32_read(job, &source, &report.pe32);
        if (!dis_test_check_status(status, CTOOL_OK, "PE32 post-allocation recovery") ||
            report.pe32.import_count != image.import_count) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        {
            const ctool_pe32_import_library_t *last_library =
                &image.import_libraries[image.import_library_count - 1u];
            ctool_u32 terminal = idata->file_offset +
                                 (last_library->lookup_rva - idata->virtual_address) +
                                 last_library->import_count * 4u;
            (void)memcpy(damaged, source.contents.data, source.contents.size);
            (void)memset(damaged + terminal, 1, idata_end - terminal);
            if (!expect_pe32_read_failure(job, &invalid, CTOOL_ERR_INPUT,
                                          CTOOL_PE32_DIAG_BAD_IMPORT,
                                          "PE32 import lookup table is unterminated or empty",
                                          "unterminated PE32 lookup table")) {
                free(damaged);
                ctool_job_close(job);
                return 1;
            }
        }
        {
            const ctool_pe32_import_t *last_import = &image.imports[image.import_count - 1u];
            ctool_u32 name_offset =
                idata->file_offset + (last_import->hint_name_rva - idata->virtual_address) + 2u;
            ctool_u32 terminator = name_offset + last_import->procedure_name.size;
            (void)memcpy(damaged, source.contents.data, source.contents.size);
            (void)memset(damaged + terminator, (int)'A', idata_end - terminator);
            if (!expect_pe32_read_failure(job, &invalid, CTOOL_ERR_INPUT,
                                          CTOOL_PE32_DIAG_BAD_IMPORT,
                                          "PE32 import hint or procedure name is invalid",
                                          "unterminated PE32 procedure name")) {
                free(damaged);
                ctool_job_close(job);
                return 1;
            }
        }
    }
    {
        ctool_source_t changed = source;
        ctool_u32 text_offset = image.sections[0].file_offset;
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        damaged[text_offset] = 0x0fu;
        damaged[text_offset + 1u] = 0xffu;
        changed.contents = ctool_bytes(damaged, source.contents.size);
        (void)memset(&request, 0, sizeof(request));
        request.input = CTOOL_DIS_INPUT_PE32;
        request.views = CTOOL_DIS_VIEW_DISASSEMBLY;
        status = ctool_dis_inspect(job, &changed, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "unknown PE32 opcode") ||
            report.decode_summary.unknown_count == 0u) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        damaged[text_offset] = 0xe9u;
        damaged[text_offset + 1u] = 0xfbu;
        damaged[text_offset + 2u] = 0xffu;
        damaged[text_offset + 3u] = 0xffu;
        damaged[text_offset + 4u] = 0x7fu;
        request.policies = CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS;
        status = ctool_dis_inspect(job, &changed, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "invalid PE32 local target") ||
            report.decode_summary.direct_relative_target_count == 0u ||
            report.decode_summary.direct_relative_outside_image_count == 0u) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        dis_test_put_le32(damaged, 152u + 16u, image.sections[0].virtual_address + 2u);
        request.policies = CTOOL_DIS_POLICY_CODE_ANCHORS;
        status = ctool_dis_inspect(job, &changed, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "invalid PE32 entry anchor") ||
            report.decode_summary.code_anchor_count != 1u ||
            report.decode_summary.code_anchor_mid_instruction_count != 1u) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
    }
    {
        ctool_source_t invalid = source;
        ctool_dis_report_t invalid_report;
        (void)memcpy(damaged, source.contents.data, source.contents.size);
        invalid.contents = ctool_bytes(damaged, 64u);
        (void)memset(&request, 0, sizeof(request));
        request.input = CTOOL_DIS_INPUT_PE32;
        request.views = CTOOL_DIS_VIEW_HEADER;
        status = ctool_dis_inspect(job, &invalid, &request, &report);
        if (!dis_test_check_status(status, CTOOL_ERR_INPUT, "PE32 inspection rollback") ||
            !dis_test_is_zeroed(&report, sizeof(report))) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        status = ctool_dis_inspect(job, &source, &request, &report);
        if (!dis_test_check_status(status, CTOOL_OK, "PE32 same-process recovery")) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
        invalid_report = report;
        invalid_report.pe32.sections = (const ctool_pe32_section_t *)0;
        (void)memset(&capture, 0, sizeof(capture));
        status =
            ctool_dis_render(job, &invalid_report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "forged PE32 report") ||
            capture.size != 0u) {
            free(damaged);
            ctool_job_close(job);
            return 1;
        }
    }
    free(damaged);
    ctool_job_close(job);
    (void)puts("pe32: ok");
    return 0;
}
