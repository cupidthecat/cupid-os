/**
 * @file raw_contract.cc
 * @brief Check raw instruction streams and address maps.
 *
 * Exercise mode transitions, map parsing and rendering. Failed parses and
 * allocation failures must leave the caller with an empty map.
 */

#include "contract.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char active_boot_initial_mode[] = " [org 0x7c00]\n"
                                               "[bits 16]\n";

static const char active_boot_mode_transition[] = "; 32-bit protected mode entry\n"
                                                  "[bits 32]\n"
                                                  "init_pm:\n"
                                                  "    mov ax, DATA_SEG\n"
                                                  "    mov ds, ax\n"
                                                  "    mov es, ax\n"
                                                  "    mov fs, ax\n"
                                                  "    mov gs, ax\n"
                                                  "    mov ss, ax\n";

static const char active_boot_mode_return[] = "; GDT\n"
                                              "[bits 16]\n"
                                              "gdt_start:\n";

static const char active_smp_initial_mode[] = "BITS 16\n"
                                              "ORG 0x8000\n\n"
                                              "ap_start:\n";

static const char active_smp_mode_transition[] = "times 0x210 - ($ - $$) db 0\n\n"
                                                 "BITS 32\n"
                                                 "pm32:\n"
                                                 "    mov ax, 0x10\n"
                                                 "    mov ds, ax\n"
                                                 "    mov es, ax\n"
                                                 "    mov fs, ax\n"
                                                 "    mov ss, ax\n";

static int source_contains_fragment(ctool_bytes_t source, const char *fragment) {
    ctool_string_t expected = ctool_string(fragment);
    ctool_u32 start;
    for (start = 0u; start < source.size; start++) {
        ctool_u32 source_index = start;
        ctool_u32 expected_index = 0u;
        while (source_index < source.size && expected_index < expected.size) {
            if (source.data[source_index] == (ctool_u8)'\r' && source_index + 1u < source.size &&
                source.data[source_index + 1u] == (ctool_u8)'\n' &&
                expected.data[expected_index] == '\n') {
                source_index++;
            }
            if (source.data[source_index] !=
                (ctool_u8)(unsigned char)expected.data[expected_index]) {
                break;
            }
            source_index++;
            expected_index++;
        }
        if (expected_index == expected.size) {
            return 1;
        }
    }
    return expected.size == 0u ? 1 : 0;
}

static int active_mode_transitions_are_unchanged(void) {
    static const char *const roots[] = {".", ".."};
    ctool_u32 root_index;
    for (root_index = 0u; root_index < (ctool_u32)(sizeof(roots) / sizeof(roots[0]));
         root_index++) {
        ctool_host_adapter_t adapter;
        ctool_job_config_t config;
        ctool_job_t *job = (ctool_job_t *)0;
        ctool_path_t path;
        ctool_source_t boot_source;
        ctool_source_t smp_source;
        ctool_status_t status = ctool_host_adapter_init(&adapter, roots[root_index]);
        if (status == CTOOL_OK) {
            config = ctool_host_job_config(&adapter, ctool_default_limits());
            status = ctool_job_open(&config, &job);
        }
        path.text = ctool_string("/src/boot/boot.asm");
        if (status == CTOOL_OK) {
            status = ctool_job_load_source(job, &path, &boot_source);
        }
        path.text = ctool_string("/src/kernel/smp/smp_trampoline.S");
        if (status == CTOOL_OK) {
            status = ctool_job_load_source(job, &path, &smp_source);
        }
        if (status == CTOOL_OK) {
            int boot_initial =
                source_contains_fragment(boot_source.contents, active_boot_initial_mode);
            int boot_transition =
                source_contains_fragment(boot_source.contents, active_boot_mode_transition);
            int boot_return =
                source_contains_fragment(boot_source.contents, active_boot_mode_return);
            int smp_initial =
                source_contains_fragment(smp_source.contents, active_smp_initial_mode);
            int smp_transition =
                source_contains_fragment(smp_source.contents, active_smp_mode_transition);
            ctool_job_close(job);
            if (boot_initial != 0 && boot_transition != 0 && boot_return != 0 && smp_initial != 0 &&
                smp_transition != 0) {
                return 1;
            }
            (void)fprintf(stderr,
                          "active raw-mode transition guard changed: "
                          "boot=%d/%d/%d smp=%d/%d\n",
                          boot_initial, boot_transition, boot_return, smp_initial, smp_transition);
            return 0;
        }
        if (job != (ctool_job_t *)0) {
            ctool_job_close(job);
        }
    }
    (void)fprintf(stderr, "cannot load active raw-mode transition sources\n");
    return 0;
}

int dis_test_run_raw(void) {
    static const ctool_u8 raw16[] = {0xb8u, 0x34u, 0x12u, 0xc3u};
    static const ctool_u8 raw32[] = {0xb8u, 0x78u, 0x56u, 0x34u, 0x12u, 0xc3u};
    static const ctool_u8 conditional32[] = {
        0x0fu, 0x40u, 0xc1u, 0x0fu, 0x41u, 0xc1u, 0x0fu, 0x42u, 0xc1u, 0x0fu, 0x43u, 0xc1u, 0x0fu,
        0x44u, 0xc1u, 0x0fu, 0x45u, 0xc1u, 0x0fu, 0x46u, 0xc1u, 0x0fu, 0x47u, 0xc1u, 0x0fu, 0x48u,
        0xc1u, 0x0fu, 0x49u, 0xc1u, 0x0fu, 0x4au, 0xc1u, 0x0fu, 0x4bu, 0xc1u, 0x0fu, 0x4cu, 0xc1u,
        0x0fu, 0x4du, 0xc1u, 0x0fu, 0x4eu, 0xc1u, 0x0fu, 0x4fu, 0xc1u, 0x0fu, 0x45u, 0x43u, 0x7fu};
    static const char *const conditional32_text[] = {
        "cmovo eax, ecx", "cmovno eax, ecx", "cmovb eax, ecx",  "cmovae eax, ecx",
        "cmove eax, ecx", "cmovne eax, ecx", "cmovbe eax, ecx", "cmova eax, ecx",
        "cmovs eax, ecx", "cmovns eax, ecx", "cmovp eax, ecx",  "cmovnp eax, ecx",
        "cmovl eax, ecx", "cmovge eax, ecx", "cmovle eax, ecx", "cmovg eax, ecx"};
    static const ctool_u8 conditional16[] = {0x0fu, 0x45u, 0xc1u, 0x66u, 0x0fu, 0x4fu, 0xc1u};
    static const ctool_u8 parity_setcc[] = {0x0fu, 0x94u, 0xc0u, 0x0fu, 0x9bu, 0xc2u, 0x20u, 0xd0u,
                                            0x0fu, 0xb6u, 0xc0u, 0x0fu, 0x95u, 0xc0u, 0x0fu, 0x9au,
                                            0xc2u, 0x08u, 0xd0u, 0x0fu, 0xb6u, 0xc0u, 0xc3u};
    static const ctool_u8 immediate_imul32[] = {0x69u, 0xc1u, 0x28u, 0x02u, 0x00u, 0x00u, 0x6bu,
                                                0xb4u, 0x8bu, 0x78u, 0x56u, 0x34u, 0x12u, 0xf9u,
                                                0x66u, 0x69u, 0xc1u, 0x34u, 0x12u};
    static const ctool_u8 immediate_imul16[] = {0x69u, 0xc1u, 0x34u, 0x12u, 0x66u, 0x69u,
                                                0x40u, 0x7fu, 0x78u, 0x56u, 0x34u, 0x12u};
    static const ctool_u8 immediate_imul_recovery[] = {0xf0u, 0x6bu, 0xc1u, 0x02u,
                                                       0x69u, 0xc1u, 0x34u};
    static const ctool_u8 padding_nops32[] = {0x66u, 0x90u, 0x0fu, 0x1fu, 0x00u, 0x66u,
                                              0x2eu, 0x0fu, 0x1fu, 0x84u, 0x00u, 0x00u,
                                              0x00u, 0x00u, 0x00u, 0xc3u};
    static const ctool_u8 padding_nop_recovery[] = {0xf0u, 0x0fu, 0x1fu, 0x00u, 0x0fu, 0x1fu};
    static const ctool_u8 clang_padding_nops[] = {
        0x66u, 0x66u, 0x2eu, 0x0fu, 0x1fu, 0x84u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x66u, 0x66u, 0x66u, 0x2eu, 0x0fu, 0x1fu, 0x84u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x66u, 0x66u, 0x66u, 0x66u, 0x2eu, 0x0fu, 0x1fu, 0x84u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x66u, 0x66u, 0x66u, 0x66u, 0x66u, 0x2eu, 0x0fu, 0x1fu,
        0x84u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x66u, 0x66u, 0x66u, 0x66u, 0x66u,
        0x66u, 0x2eu, 0x0fu, 0x1fu, 0x84u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xc3u};
    static const ctool_u8 clang_padding_near_miss[] = {0x66u, 0x66u, 0x90u, 0xc3u};
    static const ctool_u8 mixed_mode[] = {0xb8u, 0x34u, 0x12u, 0x00u, 0x00u, 0x90u, 0xc3u, 0xb8u,
                                          0x78u, 0x56u, 0x34u, 0x12u, 0xb8u, 0xcdu, 0xabu, 0xc3u};
    static const ctool_u8 return_cleanup[] = {0xc2u, 0x04u, 0x00u};
    static const ctool_u8 direct[] = {0xa1u, 0u, 0u, 0u, 0xf0u, 0xc3u};
    static const ctool_u8 relative[] = {0xebu, 0u, 0xc3u};
    static const ctool_u8 relative16_short[] = {0xebu, 0u};
    static const ctool_u8 relative16_near[] = {0xe9u, 0u, 0u};
    static const ctool_u8 relative16_wide[] = {0x66u, 0xe9u, 0u, 0u, 0u, 0u};
    static const ctool_u8 recovery[] = {0xf0u, 0x0fu, 0x45u, 0xc1u, 0x0fu, 0x4fu};
    static const ctool_u8 decode_summary[] = {0x90u, 0x0fu, 0xffu, 0xc0u, 0x66u, 0x66u, 0x90u,
                                              0x0fu, 0x0fu, 0xffu, 0x66u, 0x66u, 0x0fu};
    ctool_host_adapter_t adapter;
    ctool_job_t *job;
    ctool_source_t source;
    ctool_dis_request_t request;
    ctool_dis_report_t report;
    ctool_dis_label_t labels[2];
    ctool_dis_raw_range_t mixed_ranges[4];
    ctool_dis_raw_range_t invalid_ranges[3];
    ctool_dis_raw_range_t changed_ranges[4];
    ctool_dis_raw_range_t summary_ranges[2];
    capture_t capture;
    capture_t repeat;
    ctool_status_t status;
    ctool_u32 index;
    if (!dis_test_open_job(&adapter, &job)) {
        return 1;
    }
    if (!active_mode_transitions_are_unchanged()) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/boot.bin");
    source.contents = ctool_bytes(raw16, (ctool_u32)sizeof(raw16));
    request = dis_test_raw_request(CTOOL_X86_MODE_16, 0x7c00u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "raw16 inspection") ||
        !dis_test_contains(&capture, "[disassembly raw]\n", "raw16 heading") ||
        !dis_test_contains(&capture, "00007C00", "raw16 base") ||
        !dis_test_contains(&capture, "mov ax, 0x1234", "raw16 operands") ||
        !dis_test_contains(&capture, "ret", "raw16 return")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/code.bin");
    source.contents = ctool_bytes(raw32, (ctool_u32)sizeof(raw32));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0x00400000u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "raw32 inspection") ||
        !dis_test_contains(&capture, "00400000", "raw32 base") ||
        !dis_test_contains(&capture, "mov eax, 0x12345678", "raw32 operands")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/conditional32.bin");
    source.contents = ctool_bytes(conditional32, (ctool_u32)sizeof(conditional32));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0x00401000u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "conditional move raw32 inspection")) {
        ctool_job_close(job);
        return 1;
    }
    for (index = 0u;
         index < (ctool_u32)(sizeof(conditional32_text) / sizeof(conditional32_text[0])); index++) {
        if (!dis_test_contains(&capture, conditional32_text[index], conditional32_text[index])) {
            ctool_job_close(job);
            return 1;
        }
    }
    if (!dis_test_contains(&capture, "cmovne eax, dword [ebx+0x7F]", "conditional move memory source")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/conditional16.bin");
    source.contents = ctool_bytes(conditional16, (ctool_u32)sizeof(conditional16));
    request = dis_test_raw_request(CTOOL_X86_MODE_16, 0x00007d00u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "conditional move raw16 inspection") ||
        !dis_test_contains(&capture, "cmovne ax, cx", "16-bit conditional move") ||
        !dis_test_contains(&capture, "cmovg eax, ecx", "16-bit wide conditional move")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/parity-setcc.bin");
    source.contents = ctool_bytes(parity_setcc, (ctool_u32)sizeof(parity_setcc));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0x00401800u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "parity SETcc inspection") ||
        !dis_test_contains(&capture, "sete al", "parity SETcc equality predicate") ||
        !dis_test_contains(&capture, "setnp dl", "parity SETcc ordered guard") ||
        !dis_test_contains(&capture, "and al, dl", "parity SETcc ordered merge") ||
        !dis_test_contains(&capture, "setne al", "parity SETcc inequality predicate") ||
        !dis_test_contains(&capture, "setp dl", "parity SETcc unordered guard") ||
        !dis_test_contains(&capture, "or al, dl", "parity SETcc unordered merge") ||
        !dis_test_contains(&capture, "movzx eax, al", "parity SETcc normalization") ||
        !dis_test_contains(&capture, "ret", "parity SETcc following instruction") ||
        strstr(capture.bytes, "db 0x0F") != (char *)0) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/immediate-imul32.bin");
    source.contents = ctool_bytes(immediate_imul32, (ctool_u32)sizeof(immediate_imul32));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0x00402000u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    (void)memset(&repeat, 0, sizeof(repeat));
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&repeat));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "immediate IMUL raw32 inspection") ||
        !dis_test_contains(&capture, "imul eax, ecx, 0x228", "immediate IMUL full-width rendering") ||
        !dis_test_contains(&capture, "imul esi, dword [ebx+ecx*4+0x12345678], 0xFFFFFFF9",
                  "immediate IMUL sign-extended memory rendering") ||
        !dis_test_contains(&capture, "imul ax, cx, 0x1234", "immediate IMUL 16-bit override rendering") ||
        capture.size != repeat.size ||
        memcmp(capture.bytes, repeat.bytes, (size_t)capture.size) != 0) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/immediate-imul16.bin");
    source.contents = ctool_bytes(immediate_imul16, (ctool_u32)sizeof(immediate_imul16));
    request = dis_test_raw_request(CTOOL_X86_MODE_16, 0x00007e00u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "immediate IMUL raw16 inspection") ||
        !dis_test_contains(&capture, "imul ax, cx, 0x1234", "immediate IMUL 16-bit default rendering") ||
        !dis_test_contains(&capture, "imul eax, dword [bx+si+0x7F], 0x12345678",
                  "immediate IMUL 32-bit override rendering")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/immediate-imul-recovery.bin");
    source.contents =
        ctool_bytes(immediate_imul_recovery, (ctool_u32)sizeof(immediate_imul_recovery));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0x00403000u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "immediate IMUL recovery inspection") ||
        !dis_test_contains(&capture, "db 0xF0", "immediate IMUL illegal prefix rendering") ||
        !dis_test_contains(&capture, "imul eax, ecx, 0x2", "immediate IMUL recovery rendering") ||
        !dis_test_contains(&capture, "db 0x69, 0xC1, 0x34", "immediate IMUL truncated tail rendering")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/padding-nops32.bin");
    source.contents = ctool_bytes(padding_nops32, (ctool_u32)sizeof(padding_nops32));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0x00404000u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "padding NOP raw inspection") ||
        !dis_test_contains(&capture, "00404000", "operand-size NOP address") ||
        !dis_test_contains(&capture, "00404002", "memory NOP address") ||
        !dis_test_contains(&capture, "nop dword [eax]", "memory NOP rendering") ||
        !dis_test_contains(&capture, "00404005", "compiler NOP address") ||
        !dis_test_contains(&capture, "nop word [cs:eax+eax+0x0]", "compiler NOP rendering") ||
        !dis_test_contains(&capture, "0040400F", "padding NOP following return") ||
        strstr(capture.bytes, "db 0x66") != (char *)0) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/padding-nop-recovery.bin");
    source.contents = ctool_bytes(padding_nop_recovery, (ctool_u32)sizeof(padding_nop_recovery));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0x00405000u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "padding NOP recovery inspection") ||
        !dis_test_contains(&capture, "db 0xF0", "padding NOP illegal prefix rendering") ||
        !dis_test_contains(&capture, "nop dword [eax]", "padding NOP recovery rendering") ||
        !dis_test_contains(&capture, "db 0x0F, 0x1F", "padding NOP truncated tail rendering")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/clang-padding-nops.bin");
    source.contents = ctool_bytes(clang_padding_nops, (ctool_u32)sizeof(clang_padding_nops));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0x00406000u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "Clang padding raw inspection") ||
        !dis_test_contains(&capture, "00406000", "two-prefix padding address") ||
        !dis_test_contains(&capture, "0040600B", "three-prefix padding address") ||
        !dis_test_contains(&capture, "00406017", "four-prefix padding address") ||
        !dis_test_contains(&capture, "00406024", "five-prefix padding address") ||
        !dis_test_contains(&capture, "00406032", "six-prefix padding address") ||
        !dis_test_contains(&capture, "00406041", "Clang padding following return") ||
        dis_test_count_occurrences(&capture, "nop word [cs:eax+eax+0x0]") != 5u ||
        strstr(capture.bytes, "db 0x66") != (char *)0) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/clang-padding-near-miss.bin");
    source.contents =
        ctool_bytes(clang_padding_near_miss, (ctool_u32)sizeof(clang_padding_near_miss));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0x00406100u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "Clang padding near-miss inspection") ||
        !dis_test_contains(&capture, "00406100", "near-miss invalid address") ||
        !dis_test_contains(&capture, "db 0x66", "near-miss invalid byte") ||
        !dis_test_contains(&capture, "00406101", "near-miss recovery address") ||
        !dis_test_contains(&capture, "00406103", "near-miss following return")) {
        ctool_job_close(job);
        return 1;
    }

    mixed_ranges[0].offset = 0u;
    mixed_ranges[0].kind = CTOOL_DIS_RAW_RANGE_CODE16;
    mixed_ranges[1].offset = 3u;
    mixed_ranges[1].kind = CTOOL_DIS_RAW_RANGE_DATA;
    mixed_ranges[2].offset = 7u;
    mixed_ranges[2].kind = CTOOL_DIS_RAW_RANGE_CODE32;
    mixed_ranges[3].offset = 12u;
    mixed_ranges[3].kind = CTOOL_DIS_RAW_RANGE_CODE16;
    labels[0].address = 0x00007c05u;
    labels[0].name = ctool_string("table_value");
    labels[1].address = 0x00007c07u;
    labels[1].name = ctool_string("protected_mode");
    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/mixed-mode.bin");
    source.contents = ctool_bytes(mixed_mode, (ctool_u32)sizeof(mixed_mode));
    request = dis_test_raw_request(CTOOL_DIS_RAW_RANGE_MAP, 0x00007c00u);
    request.raw_ranges = mixed_ranges;
    request.raw_range_count = 4u;
    request.labels = labels;
    request.label_count = 2u;
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    (void)memset(&repeat, 0, sizeof(repeat));
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&repeat));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "mixed-mode raw inspection") ||
        report.mode != CTOOL_DIS_RAW_RANGE_MAP || report.raw_ranges != mixed_ranges ||
        report.raw_range_count != 4u ||
        !dis_test_contains(&capture, "00007C00", "mixed-mode 16-bit address") ||
        !dis_test_contains(&capture, "mov ax, 0x1234", "mixed-mode 16-bit operand") ||
        !dis_test_contains(&capture, "00007C03", "mixed-mode data address") ||
        !dis_test_contains(&capture, "db 0x00, 0x00", "mixed-mode first data row") ||
        !dis_test_contains(&capture, "00007C05 <table_value>:", "mixed-mode data label") ||
        !dis_test_contains(&capture, "db 0x90, 0xC3", "mixed-mode second data row") ||
        strstr(capture.bytes, "add byte") != (char *)0 ||
        !dis_test_contains(&capture, "00007C07 <protected_mode>:", "mixed-mode boundary label") ||
        !dis_test_contains(&capture, "00007C07", "mixed-mode 32-bit address") ||
        !dis_test_contains(&capture, "mov eax, 0x12345678", "mixed-mode 32-bit operand") ||
        !dis_test_contains(&capture, "00007C0C", "mixed-mode return address") ||
        !dis_test_contains(&capture, "mov ax, 0xABCD", "mixed-mode return to 16-bit") ||
        capture.size != repeat.size ||
        memcmp(capture.bytes, repeat.bytes, (size_t)capture.size) != 0) {
        ctool_job_close(job);
        return 1;
    }

    request = dis_test_raw_request(CTOOL_DIS_RAW_RANGE_MAP, 0x00007c00u);
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "zero-range raw range map") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 1u ||
        !dis_test_check_diagnostic(job, 0u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "raw range map requires at least one range",
                          "zero-range map diagnostic")) {
        ctool_job_close(job);
        return 1;
    }

    request.raw_range_count = 1u;
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "missing raw range-map storage") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 2u ||
        !dis_test_check_diagnostic(job, 1u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "raw range map storage is missing",
                          "missing range-map storage diagnostic")) {
        ctool_job_close(job);
        return 1;
    }

    invalid_ranges[0].offset = 0u;
    invalid_ranges[0].kind = CTOOL_DIS_RAW_RANGE_CODE16;
    request.raw_ranges = invalid_ranges;
    source.contents = ctool_bytes((const void *)0, 0u);
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "empty mapped raw input") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 3u ||
        !dis_test_check_diagnostic(job, 2u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "raw range map requires nonempty input",
                          "empty range-map input diagnostic")) {
        ctool_job_close(job);
        return 1;
    }

    source.contents = ctool_bytes(mixed_mode, (ctool_u32)sizeof(mixed_mode));
    invalid_ranges[0].offset = 1u;
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "nonzero raw range-map start") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 4u ||
        !dis_test_check_diagnostic(job, 3u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "raw range map must start at offset zero",
                          "range-map start diagnostic")) {
        ctool_job_close(job);
        return 1;
    }

    invalid_ranges[0].offset = 0u;
    invalid_ranges[0].kind = (ctool_dis_raw_range_kind_t)64;
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "invalid raw range kind") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 5u ||
        !dis_test_check_diagnostic(job, 4u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "raw range kind must be code16, code32, or data",
                          "raw range kind diagnostic")) {
        ctool_job_close(job);
        return 1;
    }

    invalid_ranges[0].kind = CTOOL_DIS_RAW_RANGE_CODE16;
    invalid_ranges[1].offset = (ctool_u32)sizeof(mixed_mode);
    invalid_ranges[1].kind = CTOOL_DIS_RAW_RANGE_CODE32;
    request.raw_range_count = 2u;
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "raw range outside input") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 6u ||
        !dis_test_check_diagnostic(job, 5u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "raw range start is outside input", "raw range boundary diagnostic")) {
        ctool_job_close(job);
        return 1;
    }

    invalid_ranges[1].offset = 3u;
    invalid_ranges[2].offset = 3u;
    invalid_ranges[2].kind = CTOOL_DIS_RAW_RANGE_CODE16;
    request.raw_range_count = 3u;
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "duplicate raw range offset") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 7u ||
        !dis_test_check_diagnostic(job, 6u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "raw range starts must increase without overlap",
                          "duplicate or overlapping raw range diagnostic")) {
        ctool_job_close(job);
        return 1;
    }

    invalid_ranges[1].offset = 8u;
    invalid_ranges[2].offset = 3u;
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "decreasing raw range offsets") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 8u ||
        !dis_test_check_diagnostic(job, 7u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "raw range starts must increase without overlap",
                          "decreasing or overlapping raw range diagnostic")) {
        ctool_job_close(job);
        return 1;
    }

    source.contents = ctool_bytes(mixed_mode, 2u);
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "raw range-map range limit") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 9u ||
        !dis_test_check_diagnostic(job, 8u, CTOOL_DIS_DIAG_INVALID_REQUEST,
                          "raw range map has too many ranges",
                          "raw range-map range limit diagnostic")) {
        ctool_job_close(job);
        return 1;
    }

    source.contents = ctool_bytes(mixed_mode, (ctool_u32)sizeof(mixed_mode));
    request = dis_test_raw_request(CTOOL_DIS_RAW_RANGE_MAP, 0x00007c00u);
    request.raw_ranges = mixed_ranges;
    request.raw_range_count = 4u;
    status = ctool_dis_inspect(job, &source, &request, &report);
    (void)memset(&capture, 0, sizeof(capture));
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "raw mode-map recovery") ||
        ctool_job_diagnostic_count(job) != 9u ||
        !dis_test_contains(&capture, "mov eax, 0x12345678", "recovered mapped raw output")) {
        ctool_job_close(job);
        return 1;
    }
    {
        ctool_dis_report_t invalid_report = report;
        invalid_report.raw_range_count = 0u;
        (void)memset(&capture, 0, sizeof(capture));
        status =
            ctool_dis_render(job, &invalid_report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "mutated raw mode-map report") ||
            capture.size != 0u || ctool_job_diagnostic_count(job) != 9u) {
            ctool_job_close(job);
            return 1;
        }
    }
    {
        ctool_dis_report_t invalid_report = report;
        for (index = 0u; index < 4u; index++) {
            changed_ranges[index] = mixed_ranges[index];
        }
        changed_ranges[1].kind = (ctool_dis_raw_range_kind_t)64;
        invalid_report.raw_ranges = changed_ranges;
        (void)memset(&capture, 0, sizeof(capture));
        status =
            ctool_dis_render(job, &invalid_report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
        if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "mutated raw range-kind report") ||
            capture.size != 0u || ctool_job_diagnostic_count(job) != 9u) {
            ctool_job_close(job);
            return 1;
        }
    }

    request = dis_test_raw_request(CTOOL_X86_MODE_16, 0x00007c00u);
    request.raw_ranges = mixed_ranges;
    request.raw_range_count = 4u;
    (void)memset(&report, 0xa5, sizeof(report));
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "fixed raw mode with range data") ||
        !dis_test_is_zeroed(&report, sizeof(report)) || ctool_job_diagnostic_count(job) != 10u ||
        !dis_test_check_diagnostic(job, 9u, CTOOL_DIS_DIAG_INVALID_REQUEST, "raw ranges require mapped mode",
                          "fixed raw mode range diagnostic")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/return-cleanup.bin");
    source.contents = ctool_bytes(return_cleanup, (ctool_u32)sizeof(return_cleanup));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "return cleanup inspection") ||
        !dis_test_contains(&capture, "ret 0x4", "return cleanup operand")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/direct.bin");
    source.contents = ctool_bytes(direct, (ctool_u32)sizeof(direct));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "direct-address inspection") ||
        !dis_test_contains(&capture, "dword [0xF0000000]", "high-bit direct address")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/relative.bin");
    source.contents = ctool_bytes(relative, (ctool_u32)sizeof(relative));
    labels[0].address = 0x00400002u;
    labels[0].name = ctool_string("target");
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0x00400000u);
    request.labels = labels;
    request.label_count = 1u;
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "relative-label inspection") ||
        !dis_test_contains(&capture, "jmp 0x00400002", "relative target") ||
        !dis_test_contains(&capture, "00400002 <target>:", "raw label")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/relative16-short.bin");
    source.contents = ctool_bytes(relative16_short, (ctool_u32)sizeof(relative16_short));
    request = dis_test_raw_request(CTOOL_X86_MODE_16, 0xffffu);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "16-bit short wrap") ||
        !dis_test_contains(&capture, "jmp 0x00000001", "16-bit short target")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/relative16-near.bin");
    source.contents = ctool_bytes(relative16_near, (ctool_u32)sizeof(relative16_near));
    request = dis_test_raw_request(CTOOL_X86_MODE_16, 0xffffu);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "16-bit near wrap") ||
        !dis_test_contains(&capture, "jmp 0x00000002", "16-bit near target")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/relative16-wide.bin");
    source.contents = ctool_bytes(relative16_wide, (ctool_u32)sizeof(relative16_wide));
    request = dis_test_raw_request(CTOOL_X86_MODE_16, 0xffffu);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "16-bit rel32 target") ||
        !dis_test_contains(&capture, "jmp 0x00010005", "16-bit rel32 target")) {
        ctool_job_close(job);
        return 1;
    }

    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/recovery.bin");
    source.contents = ctool_bytes(recovery, (ctool_u32)sizeof(recovery));
    request = dis_test_raw_request(CTOOL_X86_MODE_32, 0u);
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "raw recovery") ||
        !dis_test_contains(&capture, "db 0xF0", "illegal prefix byte") ||
        !dis_test_contains(&capture, "cmovne eax, ecx", "conditional move recovery") ||
        !dis_test_contains(&capture, "0x0F, 0x4F", "conditional move truncated tail")) {
        ctool_job_close(job);
        return 1;
    }

    summary_ranges[0].offset = 0u;
    summary_ranges[0].kind = CTOOL_DIS_RAW_RANGE_CODE32;
    summary_ranges[1].offset = 8u;
    summary_ranges[1].kind = CTOOL_DIS_RAW_RANGE_DATA;
    (void)memset(&capture, 0, sizeof(capture));
    source.path.text = ctool_string("/decode-summary.bin");
    source.contents = ctool_bytes(decode_summary, (ctool_u32)sizeof(decode_summary));
    request = dis_test_raw_request(CTOOL_DIS_RAW_RANGE_MAP, 0x00407000u);
    request.raw_ranges = summary_ranges;
    request.raw_range_count = 2u;
    status = ctool_dis_inspect(job, &source, &request, &report);
    if (status == CTOOL_OK) {
        status = ctool_dis_render(job, &report, CTOOL_DIS_TEXT_CUPID, dis_test_capture_sink(&capture));
    }
    if (!dis_test_check_status(status, CTOOL_OK, "typed decode summary") ||
        report.decode_summary.known_count != 3u || report.decode_summary.unknown_count != 1u ||
        report.decode_summary.invalid_count != 1u || report.decode_summary.truncated_count != 1u ||
        report.decode_summary.executable_relocation_count != 0u ||
        report.decode_summary.unmatched_executable_relocation_count != 0u ||
        !dis_test_contains(&capture, "00407001:  0F  db 0x0F", "unknown decode boundary") ||
        !dis_test_contains(&capture, "00407002:  FF C0  inc eax", "unknown decode recovery") ||
        !dis_test_contains(&capture, "00407004:  66  db 0x66", "invalid decode boundary") ||
        !dis_test_contains(&capture, "00407005:  66 90  nop", "invalid decode recovery") ||
        !dis_test_contains(&capture, "00407007:  0F  db 0x0F", "truncated decode boundary") ||
        !dis_test_contains(&capture, "00407008:  0F FF 66 66 0F", "declared data rendering")) {
        (void)fprintf(stderr, "decode summary differs: %llu/%llu/%llu/%llu\n",
                      (unsigned long long)report.decode_summary.known_count,
                      (unsigned long long)report.decode_summary.unknown_count,
                      (unsigned long long)report.decode_summary.invalid_count,
                      (unsigned long long)report.decode_summary.truncated_count);
        ctool_job_close(job);
        return 1;
    }

    ctool_job_close(job);
    (void)puts("raw: ok");
    return 0;
}

static int raw_map_is_empty(const ctool_dis_raw_map_t *map) {
    return map->image_size == 0u && map->base_address == 0u &&
           map->ranges == (const ctool_dis_raw_range_t *)0 && map->range_count == 0u &&
           map->edges == (const ctool_dis_raw_edge_t *)0 && map->edge_count == 0u &&
           map->edge_metadata_present == CTOOL_FALSE;
}

static int raw_map_mark_matches(ctool_arena_mark_t left, ctool_arena_mark_t right) {
    return left.owner == right.owner && left.block == right.block && left.used == right.used &&
           left.generation == right.generation;
}

static int expect_raw_map_parse_failure(ctool_job_t *job, ctool_bytes_t text,
                                        ctool_status_t expected, const char *expected_message,
                                        const char *operation) {
    static const char recovery[] = "cupid.raw-map.v1\nsize 1\nbase 0\nrange 0 code32";
    ctool_arena_t *arena = ctool_job_arena(job);
    ctool_arena_mark_t mark = ctool_arena_mark(arena);
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(job);
    ctool_dis_raw_map_t map;
    const char *message = "previous map message";
    ctool_status_t status;
    (void)memset(&map, 0xa5, sizeof(map));
    status = ctool_dis_parse_raw_map(job, text, &map, &message);
    if (!dis_test_check_status(status, expected, operation) || !raw_map_is_empty(&map) ||
        message == (const char *)0 || strcmp(message, expected_message) != 0 ||
        !raw_map_mark_matches(mark, ctool_arena_mark(arena)) ||
        ctool_job_diagnostic_count(job) != diagnostic_count) {
        (void)fprintf(stderr, "%s: output, message, or rollback differs\n", operation);
        return 0;
    }
    status = ctool_dis_parse_raw_map(job, ctool_bytes(recovery, (ctool_u32)sizeof(recovery) - 1u),
                                     &map, &message);
    if (!dis_test_check_status(status, CTOOL_OK, "raw map same-job recovery") ||
        message != (const char *)0 || map.image_size != 1u || map.base_address != 0u ||
        map.range_count != 1u || map.ranges == (const ctool_dis_raw_range_t *)0 ||
        map.ranges[0].offset != 0u || map.ranges[0].kind != CTOOL_DIS_RAW_RANGE_CODE32 ||
        map.edges != (const ctool_dis_raw_edge_t *)0 || map.edge_count != 0u ||
        map.edge_metadata_present != CTOOL_FALSE ||
        ctool_job_diagnostic_count(job) != diagnostic_count) {
        return 0;
    }
    status = ctool_arena_rewind(arena, mark);
    return dis_test_check_status(status, CTOOL_OK, "raw map recovery rewind") &&
           raw_map_mark_matches(mark, ctool_arena_mark(arena));
}

typedef struct {
    ctool_allocator_t backing;
    ctool_u32 calls;
    ctool_u32 fail_at;
} raw_map_allocator_t;

static void *raw_map_allocate(void *context, ctool_u32 bytes) {
    raw_map_allocator_t *allocator = (raw_map_allocator_t *)context;
    allocator->calls++;
    if (allocator->fail_at != 0u && allocator->calls == allocator->fail_at) {
        return (void *)0;
    }
    return allocator->backing.allocate(allocator->backing.context, bytes);
}

static void raw_map_release(void *context, void *allocation, ctool_u32 bytes) {
    raw_map_allocator_t *allocator = (raw_map_allocator_t *)context;
    allocator->backing.release(allocator->backing.context, allocation, bytes);
}

static const char raw_map_v2_fixture[] = "cupid.raw-map.v2\n"
                                         "size 16\n"
                                         "base 0x1000\n"
                                         "range 0 code16\n"
                                         "range 4 data\n"
                                         "range 8 code32\n"
                                         "edges 4\n"
                                         "edge 0 relative local 2 0x1002 16 0\n"
                                         "edge 2 far local 8 0x1008 32 8\n"
                                         "edge 8 far external - 0xffffffff 32 8\n"
                                         "edge 10 indirect unprovable - - unknown -\n";

static int run_raw_map_resource_failure(ctool_bool fail_allocation) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_limits_t limits = ctool_default_limits();
    ctool_job_t *job = (ctool_job_t *)0;
    raw_map_allocator_t allocator;
    ctool_u8 *sentinel = (ctool_u8 *)0;
    ctool_status_t status = ctool_host_adapter_init(&adapter, ".");
    if (!dis_test_check_status(status, CTOOL_OK, "raw map resource adapter")) {
        return 1;
    }
    limits.arena_block_bytes = 32u;
    limits.arena_bytes = fail_allocation == CTOOL_TRUE ? 256u : 32u;
    config = ctool_host_job_config(&adapter, limits);
    allocator.backing = config.allocator;
    allocator.calls = 0u;
    allocator.fail_at = 0u;
    if (fail_allocation == CTOOL_TRUE) {
        config.allocator.context = &allocator;
        config.allocator.allocate = raw_map_allocate;
        config.allocator.release = raw_map_release;
    }
    status = ctool_job_open(&config, &job);
    if (status == CTOOL_OK) {
        status = ctool_arena_alloc(ctool_job_arena(job), 4u, 1u, (void **)&sentinel);
    }
    if (!dis_test_check_status(status, CTOOL_OK, "raw map retained arena allocation")) {
        ctool_job_close(job);
        return 1;
    }
    (void)memset(sentinel, 0x5a, 4u);
    if (fail_allocation == CTOOL_TRUE) {
        allocator.fail_at = allocator.calls + 1u;
    }
    /* The three ranges fit after the sentinel; the edge array needs a new block. */
    if (!expect_raw_map_parse_failure(
            job, ctool_bytes(raw_map_v2_fixture, (ctool_u32)sizeof(raw_map_v2_fixture) - 1u),
            fail_allocation == CTOOL_TRUE ? CTOOL_ERR_NO_MEMORY : CTOOL_ERR_LIMIT,
            "raw range map exceeds the host limit",
            fail_allocation == CTOOL_TRUE ? "raw map edge allocation failure"
                                          : "raw map edge arena limit") ||
        sentinel[0] != 0x5au || sentinel[1] != 0x5au || sentinel[2] != 0x5au ||
        sentinel[3] != 0x5au ||
        (fail_allocation == CTOOL_TRUE && allocator.calls != allocator.fail_at)) {
        ctool_job_close(job);
        return 1;
    }
    ctool_job_close(job);
    return 0;
}

#define TEST_RAW_MAP_V1 "cupid.raw-map.v1\nsize 8\nbase 0x1000\n"
#define TEST_RAW_MAP_V2 "cupid.raw-map.v2\nsize 8\nbase 0x1000\n"

int dis_test_run_raw_map_text(void) {
    static const struct {
        const char *operation;
        const char *text;
        const char *message;
    } failures[] = {
        {"empty raw map text", "", "raw range map has an unsupported schema"},
        {"unsupported raw map schema", "cupid.raw-map.v3\n",
         "raw range map has an unsupported schema"},
        {"raw map schema must be first", "size 8\ncupid.raw-map.v1\n",
         "raw range map has an unsupported schema"},
        {"extra schema field", "cupid.raw-map.v1 extra\n",
         "raw range map has an unsupported schema"},
        {"missing map size", "cupid.raw-map.v1\nbase 0\nrange 0 code32",
         "raw range map requires one size"},
        {"zero map size", "cupid.raw-map.v1\nsize 0\n", "raw range map requires one nonzero size"},
        {"overflow map size", "cupid.raw-map.v1\nsize 4294967296\n",
         "raw range map requires one nonzero size"},
        {"signed map size", "cupid.raw-map.v1\nsize -1\n",
         "raw range map requires one nonzero size"},
        {"missing hexadecimal digits", "cupid.raw-map.v1\nsize 0x\n",
         "raw range map requires one nonzero size"},
        {"duplicate map size", TEST_RAW_MAP_V1 "size 8\nrange 0 code32",
         "raw range map requires one nonzero size"},
        {"extra size field", "cupid.raw-map.v1\nsize 8 extra\n",
         "raw range map requires one nonzero size"},
        {"missing map base", "cupid.raw-map.v1\nsize 8\nrange 0 code32",
         "raw range map requires one base address"},
        {"overflow map base", "cupid.raw-map.v1\nbase 0x100000000\n",
         "raw range map requires one base address"},
        {"duplicate map base", TEST_RAW_MAP_V1 "base 0\nrange 0 code32",
         "raw range map requires one base address"},
        {"blank map line", TEST_RAW_MAP_V1 "\nrange 0 code32",
         "raw range map contains an invalid line"},
        {"too many map fields", TEST_RAW_MAP_V1 "range 0 code32 a b c d e f",
         "raw range map contains an invalid line"},
        {"unknown map record", TEST_RAW_MAP_V1 "label 0 name",
         "raw range map contains an unknown record"},
        {"missing map ranges", TEST_RAW_MAP_V1, "raw range map requires at least one range"},
        {"missing range kind", TEST_RAW_MAP_V1 "range 0",
         "raw range map contains an invalid range start"},
        {"invalid range number", TEST_RAW_MAP_V1 "range 0xg code32",
         "raw range map contains an invalid range start"},
        {"invalid range kind", TEST_RAW_MAP_V1 "range 0 code64",
         "raw range kind must be code16, code32, or data"},
        {"nonzero first range", TEST_RAW_MAP_V1 "range 1 code32",
         "raw range map must start at offset zero"},
        {"range at image end", TEST_RAW_MAP_V1 "range 0 code32\nrange 8 data",
         "raw range start is outside the mapped image"},
        {"duplicate range start", TEST_RAW_MAP_V1 "range 0 code32\nrange 0 data",
         "raw range starts must increase"},
        {"decreasing range start", TEST_RAW_MAP_V1 "range 0 code32\nrange 4 data\nrange 2 code16",
         "raw range starts must increase"},
        {"v1 edge count", TEST_RAW_MAP_V1 "range 0 code32\nedges 0",
         "raw range map v2 requires one edge count"},
        {"v1 edge record", TEST_RAW_MAP_V1 "range 0 code32\nedge 0 relative local 2 0x1002 32 0",
         "raw range map contains an invalid edge source"},
        {"v2 missing edge count", TEST_RAW_MAP_V2 "range 0 code32",
         "raw range map v2 requires one edge count"},
        {"v2 duplicate edge count", TEST_RAW_MAP_V2 "range 0 code32\nedges 0\nedges 0",
         "raw range map v2 requires one edge count"},
        {"v2 overflowing edge count", TEST_RAW_MAP_V2 "range 0 code32\nedges 4294967296",
         "raw range map v2 requires one edge count"},
        {"v2 missing edge record", TEST_RAW_MAP_V2 "range 0 code32\nedges 1",
         "raw range map edge count does not match its records"},
        {"v2 excess edge record",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 0\nedge 0 relative local 2 0x1002 32 0",
         "raw range map edge count does not match its records"},
        {"invalid edge source number",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge -1 relative local 2 0x1002 32 0",
         "raw range map contains an invalid edge source"},
        {"missing edge field",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 relative local 2 0x1002 32",
         "raw range map contains an invalid edge source"},
        {"invalid edge kind",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 return local 2 0x1002 32 0",
         "raw edge kind must be relative, far, or indirect"},
        {"invalid edge class",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 relative inferred 2 0x1002 32 0",
         "raw edge class must be local, external, or unprovable"},
        {"invalid edge mode",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 relative local 2 0x1002 64 0",
         "raw range map contains an invalid edge target"},
        {"overflowing edge address",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 far external - 0x100000000 32 8",
         "raw range map contains an invalid edge target"},
        {"unknown local target",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 relative local - 0x1002 32 0",
         "raw range map edge fields disagree with their class"},
        {"duplicate edge sources",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 2\nedge 0 relative local 2 0x1002 32 0\n"
                         "edge 0 relative local 2 0x1002 32 0",
         "raw edge sources must increase without overlap"},
        {"decreasing edge sources",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 2\nedge 2 relative local 2 0x1002 32 0\n"
                         "edge 1 relative local 2 0x1002 32 0",
         "raw edge sources must increase without overlap"},
        {"edge source at image end",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 8 relative local 2 0x1002 32 0",
         "raw edge source is outside the mapped image"},
        {"edge source in data",
         TEST_RAW_MAP_V2 "range 0 data\nedges 1\nedge 0 relative local 2 0x1002 32 0",
         "raw edge source must be inside code"},
        {"local address mismatch",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 relative local 2 0x1003 32 0",
         "raw local edge target is inconsistent"},
        {"local target at image end",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 relative local 8 0x1008 32 0",
         "raw local edge target is inconsistent"},
        {"local address overflow",
         "cupid.raw-map.v2\nsize 8\nbase 0xffffffff\n"
         "range 0 code32\nedges 1\nedge 0 relative local 1 0 32 0",
         "raw local edge target is inconsistent"},
        {"local target in data",
         TEST_RAW_MAP_V2 "range 0 code32\nrange 4 data\nedges 1\n"
                         "edge 0 relative local 4 0x1004 32 0",
         "raw local edge target mode disagrees with ranges"},
        {"local target mode mismatch",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 relative local 2 0x1002 16 0",
         "raw local edge target mode disagrees with ranges"},
        {"relative local segment",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 relative local 2 0x1002 32 8",
         "raw local edge segment is inconsistent"},
        {"external target offset",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 far external 0 0x2000 32 8",
         "raw range map edge fields disagree with their class"},
        {"external target inside image",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 far external - 0x1002 32 8",
         "raw external edge target is inside the mapped image"},
        {"relative external segment",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 relative external - 0x2000 32 8",
         "raw external edge target is inconsistent"},
        {"unprovable direct edge",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 relative unprovable - - unknown -",
         "raw unprovable edge target must be unknown"},
        {"unprovable known address",
         TEST_RAW_MAP_V2 "range 0 code32\nedges 1\nedge 0 indirect unprovable - 0x2000 unknown -",
         "raw range map edge fields disagree with their class"}};

    static char maximum_text[CTOOL_DIS_RAW_MAP_MAX_BYTES + 1u];
    static const char maximum_prefix[] = "cupid.raw-map.v1\nsize 1\nbase 0\nrange 0 code32";
    static const char embedded_nul[] = "cupid.raw-map.v1\nsize 8\nbase 0\nrange 0 code32\0extra";
    char v1_text[] = "\tcupid.raw-map.v1 \r\nsize\t8\r\nbase 0X7C00\r\n"
                     "range 0 code16\r\nrange 2 data\r\nrange 4 code32";
    static const char v2_empty[] =
        "cupid.raw-map.v2\nrange 0 data\nbase 4294967295\nsize 1\nedges 0";
    ctool_host_adapter_t adapter;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_dis_raw_map_t v1;
    ctool_dis_raw_map_t v2;
    ctool_dis_raw_map_t map;
    ctool_arena_mark_t mark;
    const char *message = "previous map message";
    ctool_status_t status;
    ctool_u32 index;
    if (!dis_test_open_job(&adapter, &job)) {
        return 1;
    }
    status = ctool_dis_parse_raw_map(job, ctool_bytes(v1_text, (ctool_u32)sizeof(v1_text) - 1u),
                                     &v1, &message);
    if (!dis_test_check_status(status, CTOOL_OK, "v1 CRLF map without final newline") ||
        message != (const char *)0 || v1.image_size != 8u || v1.base_address != 0x7c00u ||
        v1.range_count != 3u || v1.ranges == (const ctool_dis_raw_range_t *)0 ||
        v1.ranges[0].offset != 0u || v1.ranges[0].kind != CTOOL_DIS_RAW_RANGE_CODE16 ||
        v1.ranges[1].offset != 2u || v1.ranges[1].kind != CTOOL_DIS_RAW_RANGE_DATA ||
        v1.ranges[2].offset != 4u || v1.ranges[2].kind != CTOOL_DIS_RAW_RANGE_CODE32 ||
        v1.edges != (const ctool_dis_raw_edge_t *)0 || v1.edge_count != 0u ||
        v1.edge_metadata_present != CTOOL_FALSE) {
        ctool_job_close(job);
        return 1;
    }
    (void)memset(v1_text, 'x', sizeof(v1_text));
    status = ctool_dis_parse_raw_map(
        job, ctool_bytes(raw_map_v2_fixture, (ctool_u32)sizeof(raw_map_v2_fixture) - 1u), &v2,
        &message);
    if (!dis_test_check_status(status, CTOOL_OK, "v2 mixed ranges and all edge classes") ||
        message != (const char *)0 || v2.image_size != 16u || v2.base_address != 0x1000u ||
        v2.range_count != 3u || v2.ranges == (const ctool_dis_raw_range_t *)0 ||
        v2.edge_count != 4u || v2.edges == (const ctool_dis_raw_edge_t *)0 ||
        v2.edge_metadata_present != CTOOL_TRUE || v2.ranges[0].offset != 0u ||
        v2.ranges[0].kind != CTOOL_DIS_RAW_RANGE_CODE16 || v2.ranges[1].offset != 4u ||
        v2.ranges[1].kind != CTOOL_DIS_RAW_RANGE_DATA || v2.ranges[2].offset != 8u ||
        v2.ranges[2].kind != CTOOL_DIS_RAW_RANGE_CODE32 || v2.edges[0].source_offset != 0u ||
        v2.edges[0].kind != CTOOL_DIS_RAW_EDGE_RELATIVE ||
        v2.edges[0].class_id != CTOOL_DIS_RAW_EDGE_LOCAL || v2.edges[0].target_offset != 2u ||
        v2.edges[0].target_address != 0x1002u || v2.edges[0].target_mode != CTOOL_X86_MODE_16 ||
        v2.edges[0].target_segment != 0u || v2.edges[1].source_offset != 2u ||
        v2.edges[1].kind != CTOOL_DIS_RAW_EDGE_FAR ||
        v2.edges[1].class_id != CTOOL_DIS_RAW_EDGE_LOCAL || v2.edges[1].target_offset != 8u ||
        v2.edges[1].target_address != 0x1008u || v2.edges[1].target_mode != CTOOL_X86_MODE_32 ||
        v2.edges[1].target_segment != 8u || v2.edges[2].source_offset != 8u ||
        v2.edges[2].kind != CTOOL_DIS_RAW_EDGE_FAR ||
        v2.edges[2].class_id != CTOOL_DIS_RAW_EDGE_EXTERNAL ||
        v2.edges[2].target_offset != CTOOL_DIS_RAW_EDGE_NO_TARGET ||
        v2.edges[2].target_address != 0xffffffffu || v2.edges[2].target_mode != CTOOL_X86_MODE_32 ||
        v2.edges[2].target_segment != 8u || v2.edges[3].source_offset != 10u ||
        v2.edges[3].kind != CTOOL_DIS_RAW_EDGE_INDIRECT ||
        v2.edges[3].class_id != CTOOL_DIS_RAW_EDGE_UNPROVABLE ||
        v2.edges[3].target_offset != CTOOL_DIS_RAW_EDGE_NO_TARGET ||
        v2.edges[3].target_address != CTOOL_DIS_RAW_EDGE_NO_TARGET ||
        v2.edges[3].target_mode != (ctool_x86_mode_t)0 ||
        v2.edges[3].target_segment != CTOOL_DIS_RAW_EDGE_NO_TARGET) {
        ctool_job_close(job);
        return 1;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_dis_parse_raw_map(job, ctool_bytes(v2_empty, (ctool_u32)sizeof(v2_empty) - 1u),
                                     &map, &message);
    if (!dis_test_check_status(status, CTOOL_OK, "v2 zero edges and unordered headers") ||
        message != (const char *)0 || map.image_size != 1u || map.base_address != 0xffffffffu ||
        map.range_count != 1u || map.ranges == (const ctool_dis_raw_range_t *)0 ||
        map.ranges[0].kind != CTOOL_DIS_RAW_RANGE_DATA ||
        map.edges != (const ctool_dis_raw_edge_t *)0 || map.edge_count != 0u ||
        map.edge_metadata_present != CTOOL_TRUE ||
        !dis_test_check_status(ctool_arena_rewind(ctool_job_arena(job), mark), CTOOL_OK,
                      "zero-edge map rewind")) {
        ctool_job_close(job);
        return 1;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(failures) / sizeof(failures[0])); index++) {
        if (!expect_raw_map_parse_failure(
                job, ctool_bytes(failures[index].text, (ctool_u32)strlen(failures[index].text)),
                CTOOL_ERR_INPUT, failures[index].message, failures[index].operation)) {
            ctool_job_close(job);
            return 1;
        }
    }
    if (!expect_raw_map_parse_failure(
            job, ctool_bytes(embedded_nul, (ctool_u32)sizeof(embedded_nul) - 1u), CTOOL_ERR_INPUT,
            "raw range kind must be code16, code32, or data", "embedded NUL in bounded map text") ||
        !expect_raw_map_parse_failure(job, ctool_bytes((const void *)0, 1u),
                                      CTOOL_ERR_INVALID_ARGUMENT, "invalid raw range map request",
                                      "null nonempty map text")) {
        ctool_job_close(job);
        return 1;
    }
    (void)memset(&map, 0xa5, sizeof(map));
    message = "previous map message";
    status =
        ctool_dis_parse_raw_map((ctool_job_t *)0, ctool_bytes(maximum_prefix, 1u), &map, &message);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "null raw map job") ||
        !raw_map_is_empty(&map) || message == (const char *)0 ||
        strcmp(message, "invalid raw range map request") != 0) {
        ctool_job_close(job);
        return 1;
    }
    status = ctool_dis_parse_raw_map(job, ctool_bytes(maximum_prefix, 1u), (ctool_dis_raw_map_t *)0,
                                     &message);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "null raw map output") ||
        message == (const char *)0 || strcmp(message, "invalid raw range map request") != 0) {
        ctool_job_close(job);
        return 1;
    }
    (void)memset(&map, 0xa5, sizeof(map));
    status = ctool_dis_parse_raw_map(job, ctool_bytes(maximum_prefix, 1u), &map, (const char **)0);
    if (!dis_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "null map message output") ||
        !raw_map_is_empty(&map)) {
        ctool_job_close(job);
        return 1;
    }
    (void)memset(maximum_text, ' ', sizeof(maximum_text));
    (void)memcpy(maximum_text, maximum_prefix, sizeof(maximum_prefix) - 1u);
    status = ctool_dis_parse_raw_map(job, ctool_bytes(maximum_text, CTOOL_DIS_RAW_MAP_MAX_BYTES),
                                     &map, &message);
    if (!dis_test_check_status(status, CTOOL_OK, "raw map exact maximum text size") ||
        message != (const char *)0 || map.range_count != 1u ||
        map.ranges == (const ctool_dis_raw_range_t *)0 || map.image_size != 1u ||
        !dis_test_check_status(ctool_arena_rewind(ctool_job_arena(job), mark), CTOOL_OK,
                      "maximum map rewind") ||
        !expect_raw_map_parse_failure(
            job, ctool_bytes(maximum_text, CTOOL_DIS_RAW_MAP_MAX_BYTES + 1u), CTOOL_ERR_LIMIT,
            "raw range map exceeds the host limit", "raw map maximum text plus one")) {
        ctool_job_close(job);
        return 1;
    }
    if (v1.ranges[0].kind != CTOOL_DIS_RAW_RANGE_CODE16 || v1.ranges[1].offset != 2u ||
        v1.ranges[2].kind != CTOOL_DIS_RAW_RANGE_CODE32 ||
        v2.edges[2].target_address != 0xffffffffu ||
        v2.edges[3].class_id != CTOOL_DIS_RAW_EDGE_UNPROVABLE ||
        !raw_map_mark_matches(mark, ctool_arena_mark(ctool_job_arena(job))) ||
        ctool_job_diagnostic_count(job) != 0u) {
        (void)fprintf(stderr, "raw map retained job-owned arrays changed\n");
        ctool_job_close(job);
        return 1;
    }
    ctool_job_close(job);
    if (run_raw_map_resource_failure(CTOOL_FALSE) != 0 ||
        run_raw_map_resource_failure(CTOOL_TRUE) != 0) {
        return 1;
    }
    (void)puts("map: ok");
    return 0;
}

#undef TEST_RAW_MAP_V1
#undef TEST_RAW_MAP_V2
