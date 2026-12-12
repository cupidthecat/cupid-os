/**
 * @file cupiddis_guest.cc
 * @brief Inspect guest binaries and write a CupidDis text report.
 *
 * Jobs default to ELF32. PE32 reports include imports, while raw inputs
 * use the requested 16-bit or 32-bit decoding mode.
 */

#include "cupiddis.h"
#include "shared/guest/guest_build.h"

#define DISASSEMBLER_JOB "/home/cupiddis.job"
#define DISASSEMBLER_PENDING "/home/.cupiddis-pending.txt"
#define DISASSEMBLER_TEMP_PENDING "/tmp/.cupiddis-pending.txt"
#define DISASSEMBLER_JOB_BYTES (CUPID_GUEST_PATH_JOB_BYTES + sizeof("raw32\n"))
#define DISASSEMBLER_SOURCE_BYTES (16u * 1024u * 1024u)
#define DISASSEMBLER_ARENA_BYTES (96u * 1024u * 1024u)

static ctool_status_t append_report(void *context, ctool_bytes_t bytes) {
    return ctool_buffer_append((ctool_buffer_t *)context, bytes);
}

static ctool_status_t render_report(ctool_invocation_t *invocation, void *context) {
    const ctool_dis_request_t *request = (const ctool_dis_request_t *)context;
    ctool_dis_report_t report = {0};
    ctool_status_t status = ctool_dis_inspect(invocation->job, invocation->input, request, &report);
    if (status != CTOOL_OK)
        return status;
    ctool_text_sink_t sink = {invocation->output, append_report};
    return ctool_dis_render(invocation->job, &report, CTOOL_DIS_TEXT_CUPID, sink);
}

static int read_disassembler_job(cupid_syscall_table_t *sys, const cupid_guest_request_t *job,
                                   char *file, ctool_invocation_request_t *invocation,
                                   ctool_dis_request_t *request) {
    int size = cupid_guest_read_request(sys, job, file, DISASSEMBLER_JOB_BYTES);
    if (size <= 0 || (ctool_u32)size >= DISASSEMBLER_JOB_BYTES)
        return 0;

    char *cursor = file;
    char *end = file + size;
    ctool_path_t paths[2];
    if (!cupid_guest_read_path_lines(sys, &cursor, end, paths, 2u) ||
        strcmp(paths[0].text.data, paths[1].text.data) == 0 ||
        strcmp(paths[1].text.data, DISASSEMBLER_PENDING) == 0 ||
        strcmp(paths[1].text.data, DISASSEMBLER_TEMP_PENDING) == 0)
        return 0;
    *invocation = (ctool_invocation_request_t){paths[0].text, paths[1].text};
    const char *format = cursor == end ? "elf32" : cupid_guest_next_job_line(&cursor, end);
    if (!format || cursor != end)
        return 0;
    if (strcmp(format, "elf32") == 0) {
        request->input = CTOOL_DIS_INPUT_ELF32;
        request->views = CTOOL_DIS_VIEW_HEADER | CTOOL_DIS_VIEW_SECTIONS | CTOOL_DIS_VIEW_SYMBOLS |
                         CTOOL_DIS_VIEW_RELOCATIONS | CTOOL_DIS_VIEW_DISASSEMBLY;
    } else if (strcmp(format, "pe32") == 0) {
        request->input = CTOOL_DIS_INPUT_PE32;
        request->views = CTOOL_DIS_VIEW_HEADER | CTOOL_DIS_VIEW_SECTIONS | CTOOL_DIS_VIEW_IMPORTS |
                         CTOOL_DIS_VIEW_DISASSEMBLY;
    } else if (strcmp(format, "raw16") == 0 || strcmp(format, "raw32") == 0) {
        request->input = CTOOL_DIS_INPUT_RAW;
        request->views = CTOOL_DIS_VIEW_DISASSEMBLY;
        request->raw_mode = strcmp(format, "raw16") == 0 ? CTOOL_X86_MODE_16 : CTOOL_X86_MODE_32;
    } else {
        return 0;
    }
    return 1;
}

ctool_status_t cupid_guest_disassemble_job(cupid_syscall_table_t *sys, const cupid_guest_request_t *job) {
    if (!sys || sys->version != CUPID_SYSCALL_VERSION || sys->table_size < sizeof(*sys))
        return CTOOL_ERR_INVALID_ARGUMENT;
    cupid_init(sys);
    char file[DISASSEMBLER_JOB_BYTES];
    ctool_invocation_request_t invocation;
    ctool_dis_request_t request = {0};
    if (!read_disassembler_job(sys, job, file, &invocation, &request)) {
        sys->serial_write_string("[cupiddis-guest] invalid request\n");
        return CTOOL_ERR_INPUT;
    }

    cupid_guest_io_t io = {
        .sys = sys, .input_prefix = ctool_string(""), .pending_path = DISASSEMBLER_PENDING
    };
    ctool_job_config_t config = cupid_guest_job_config(&io);
    config.limits.source_bytes = DISASSEMBLER_SOURCE_BYTES;
    config.limits.arena_bytes = DISASSEMBLER_ARENA_BYTES;
    ctool_invocation_result_t result = {0};
    ctool_status_t status = ctool_invoke(&config, &invocation, render_report, &request, &result);
    cupid_guest_job_drain_cache(&io);
    if (status == CTOOL_OK && !result.output_committed)
        status = CTOOL_ERR_IO;
    if (status == CTOOL_OK) {
        sys->serial_write_string("[cupiddis-guest] wrote ");
        sys->serial_write_string(invocation.output_path.data);
    } else {
        sys->serial_write_string("[cupiddis-guest] inspection failed: ");
        sys->serial_write_string(ctool_status_name(status));
    }
    sys->serial_write_string("\n");
    return status;
}

void cupiddis_guest_run(cupid_syscall_table_t *sys) {
    cupid_guest_disassemble_job(sys, &(cupid_guest_request_t){.path = DISASSEMBLER_JOB});
}
