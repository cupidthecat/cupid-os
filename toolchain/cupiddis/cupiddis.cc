/**
 * @file cupiddis.cc
 * @brief Inspect raw, ELF32, and PE32 inputs for CupidDis.
 *
 * Validates requests, chooses the input reader, and prepares the
 * report for inspection or text output.
 */

#include "cupiddis_internal.h"

#include "pe32_impl.h"

static void dis_zero_report(ctool_dis_report_t *report) {
    ctool_u8 *bytes = (ctool_u8 *)report;
    ctool_u32 index;
    for (index = 0u; index < (ctool_u32)sizeof(*report); index++) {
        bytes[index] = 0u;
    }
}

static ctool_status_t dis_emit(ctool_job_t *job, ctool_string_t path, ctool_u32 code,
                               ctool_u32 column, const char *message, ctool_status_t status) {
    ctool_diagnostic_t diagnostic;
    ctool_status_t emitted;
    diagnostic.severity = CTOOL_DIAG_ERROR;
    diagnostic.code = code;
    diagnostic.path = path;
    diagnostic.line = 0u;
    diagnostic.column = column;
    diagnostic.message = ctool_string(message);
    emitted = ctool_job_emit(job, &diagnostic);
    return emitted == CTOOL_OK ? status : emitted;
}

ctool_status_t dis_bad_request(ctool_job_t *job, const ctool_source_t *source,
                                      const char *message) {
    ctool_string_t path = ctool_string("");
    if (source != (const ctool_source_t *)0) {
        path = source->path.text;
    }
    return dis_emit(job, path, CTOOL_DIS_DIAG_INVALID_REQUEST, 0u, message,
                    CTOOL_ERR_INVALID_ARGUMENT);
}

static ctool_status_t dis_inspect(ctool_job_t *job, const ctool_x86_decoder_t *decoder,
                                  const ctool_source_t *source, const ctool_dis_request_t *request,
                                  ctool_dis_report_t *report_out) {
    ctool_dis_request_t normalized_request;
    ctool_status_t status;
    ctool_u32 index;
    ctool_arena_t *arena;
    ctool_arena_mark_t mark;
    if (report_out != (ctool_dis_report_t *)0) {
        dis_zero_report(report_out);
    }
    if (job == (ctool_job_t *)0 || source == (const ctool_source_t *)0 ||
        request == (const ctool_dis_request_t *)0 || report_out == (ctool_dis_report_t *)0 ||
        (source->contents.data == (const ctool_u8 *)0 && source->contents.size != 0u) ||
        (source->path.text.data == (const char *)0 && source->path.text.size != 0u)) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if (request->views == 0u || (request->views & ~CTOOL_DIS_VIEW_ALL) != 0u) {
        return dis_bad_request(job, source, "CupidDis view selection is invalid");
    }
    if ((request->policies & ~CTOOL_DIS_POLICY_ALL) != 0u) {
        return dis_bad_request(job, source, "CupidDis policy selection is invalid");
    }
    if (request->views == CTOOL_DIS_VIEW_ALL && request->input != CTOOL_DIS_INPUT_RAW) {
        normalized_request = *request;
        normalized_request.views = request->input == CTOOL_DIS_INPUT_PE32
                                       ? CTOOL_DIS_VIEW_HEADER | CTOOL_DIS_VIEW_SECTIONS |
                                             CTOOL_DIS_VIEW_IMPORTS | CTOOL_DIS_VIEW_DISASSEMBLY
                                       : CTOOL_DIS_VIEW_HEADER | CTOOL_DIS_VIEW_SECTIONS |
                                             CTOOL_DIS_VIEW_SYMBOLS | CTOOL_DIS_VIEW_RELOCATIONS |
                                             CTOOL_DIS_VIEW_DISASSEMBLY;
        request = &normalized_request;
    }
    if (request->input == CTOOL_DIS_INPUT_RAW) {
        dis_raw_map_issue_t map_issue = DIS_RAW_MAP_VALID;
        const char *edge_issue;
        ctool_bool has_code16 = CTOOL_FALSE;
        if ((request->policies & CTOOL_DIS_POLICY_CODE_ANCHORS) != 0u) {
            return dis_bad_request(job, source,
                                   "code anchor checks require ELF32 ET_REL or ET_EXEC input");
        }
        if (request->views != CTOOL_DIS_VIEW_DISASSEMBLY) {
            return dis_bad_request(job, source, "raw input only supports disassembly");
        }
        if (request->raw_mode == CTOOL_DIS_RAW_RANGE_MAP) {
            map_issue = dis_raw_map_issue(source->contents.size, request->raw_ranges,
                                          request->raw_range_count);
            if (map_issue != DIS_RAW_MAP_VALID) {
                return dis_bad_request(job, source, dis_raw_map_message(map_issue));
            }
        } else if (dis_x86_mode_valid(request->raw_mode) == CTOOL_FALSE) {
            return dis_bad_request(job, source, "raw input requires 16-bit or 32-bit mode");
        } else if (request->raw_ranges != (const ctool_dis_raw_range_t *)0 ||
                   request->raw_range_count != 0u) {
            return dis_bad_request(job, source, "raw ranges require mapped mode");
        }
        edge_issue = dis_raw_edge_issue(source, request);
        if (edge_issue != (const char *)0) {
            return dis_bad_request(job, source, edge_issue);
        }
        if (request->raw_mode == CTOOL_X86_MODE_16) {
            has_code16 = CTOOL_TRUE;
        } else if (request->raw_mode == CTOOL_DIS_RAW_RANGE_MAP) {
            for (index = 0u; index < request->raw_range_count; index++) {
                if (request->raw_ranges[index].kind == CTOOL_DIS_RAW_RANGE_CODE16) {
                    has_code16 = CTOOL_TRUE;
                }
            }
        }
        if ((request->policies & CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS) != 0u &&
            has_code16 == CTOOL_TRUE && source->contents.size > 65536u) {
            return dis_bad_request(
                job, source, "local target checks require code16 raw input at most 65536 bytes");
        }
        if (request->label_count != 0u && request->labels == (const ctool_dis_label_t *)0) {
            return dis_bad_request(job, source, "raw label storage is missing");
        }
        for (index = 0u; index < request->label_count; index++) {
            if (request->labels[index].name.data == (const char *)0 &&
                request->labels[index].name.size != 0u) {
                return dis_bad_request(job, source, "raw label name is invalid");
            }
        }
        if (source->contents.size != 0u &&
            request->raw_base_address > DIS_U32_MAX - (source->contents.size - 1u)) {
            return dis_emit(job, source->path.text, CTOOL_DIS_DIAG_ADDRESS_OVERFLOW, 0u,
                            "raw disassembly address range overflows", CTOOL_ERR_OVERFLOW);
        }
        report_out->source = source;
        report_out->input = request->input;
        report_out->views = request->views;
        report_out->policies = request->policies;
        report_out->mode = request->raw_mode;
        report_out->base_address = request->raw_base_address;
        if (request->raw_mode == CTOOL_DIS_RAW_RANGE_MAP) {
            report_out->raw_ranges = request->raw_ranges;
            report_out->raw_range_count = request->raw_range_count;
        }
        report_out->raw_edges = request->raw_edges;
        report_out->raw_edge_count = request->raw_edge_count;
        report_out->raw_edge_metadata_present = request->raw_edge_metadata_present;
        report_out->labels = request->labels;
        report_out->label_count = request->label_count;
        arena = ctool_job_arena(job);
        mark = ctool_arena_mark(arena);
        status = dis_prepare_raw_label_order(job, report_out);
        if (status == CTOOL_OK &&
            (report_out->policies & (CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS |
                                     CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES)) != 0u) {
            status = dis_prepare_raw_policy_summaries(job, decoder, report_out);
        } else if (status == CTOOL_OK) {
            status = dis_prepare_decode_summary(job, decoder, report_out);
        }
        if (status != CTOOL_OK) {
            (void)ctool_arena_rewind(arena, mark);
            dis_zero_report(report_out);
        }
        return status;
    }
    if (request->input == CTOOL_DIS_INPUT_PE32) {
        if ((request->views & (CTOOL_DIS_VIEW_SYMBOLS | CTOOL_DIS_VIEW_RELOCATIONS)) != 0u) {
            return dis_bad_request(job, source,
                                   "PE32 input does not carry CupidDis symbols or relocations");
        }
        if ((request->policies & CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS) != 0u &&
            (request->views & CTOOL_DIS_VIEW_DISASSEMBLY) == 0u) {
            return dis_bad_request(job, source,
                                   "PE32 local target checks require the disassembly view");
        }
        if ((request->policies & CTOOL_DIS_POLICY_CODE_ANCHORS) != 0u &&
            (request->views & CTOOL_DIS_VIEW_DISASSEMBLY) == 0u) {
            return dis_bad_request(job, source,
                                   "PE32 code anchor checks require the disassembly view");
        }
        if (request->label_count != 0u || request->labels != (const ctool_dis_label_t *)0) {
            return dis_bad_request(job, source, "PE32 input cannot carry raw labels");
        }
        arena = ctool_job_arena(job);
        mark = ctool_arena_mark(arena);
        status = ctool_pe32_read(job, source, &report_out->pe32);
        if (status != CTOOL_OK) {
            dis_zero_report(report_out);
            return status;
        }
        report_out->source = source;
        report_out->input = request->input;
        report_out->views = request->views;
        report_out->policies = request->policies;
        report_out->mode = CTOOL_X86_MODE_32;
        if ((report_out->policies &
             (CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS | CTOOL_DIS_POLICY_CODE_ANCHORS)) != 0u) {
            status = dis_prepare_exec_policy_summaries(job, decoder, report_out);
        } else {
            status = dis_prepare_decode_summary(job, decoder, report_out);
        }
        if (status != CTOOL_OK) {
            (void)ctool_arena_rewind(arena, mark);
            dis_zero_report(report_out);
        }
        return status;
    }
    if (request->input != CTOOL_DIS_INPUT_ELF32) {
        return dis_bad_request(job, source, "CupidDis input kind is invalid");
    }
    if ((request->policies & CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES) != 0u ||
        request->raw_edge_metadata_present == CTOOL_TRUE ||
        request->raw_edges != (const ctool_dis_raw_edge_t *)0 || request->raw_edge_count != 0u) {
        return dis_bad_request(job, source,
                               "source control-edge checks require raw range-map input");
    }
    if ((request->views & CTOOL_DIS_VIEW_IMPORTS) != 0u) {
        return dis_bad_request(job, source, "ELF32 input does not carry PE32 imports");
    }
    if ((request->policies & CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS) != 0u &&
        (request->views & CTOOL_DIS_VIEW_DISASSEMBLY) == 0u) {
        return dis_bad_request(job, source, "ELF local target checks require the disassembly view");
    }
    if ((request->policies & CTOOL_DIS_POLICY_CODE_ANCHORS) != 0u &&
        (request->views & CTOOL_DIS_VIEW_DISASSEMBLY) == 0u) {
        return dis_bad_request(job, source, "ELF code anchor checks require the disassembly view");
    }
    if (request->label_count != 0u || request->labels != (const ctool_dis_label_t *)0) {
        return dis_bad_request(job, source, "ELF input cannot carry raw labels");
    }
    arena = ctool_job_arena(job);
    mark = ctool_arena_mark(arena);
    status = ctool_elf32_read(job, source, &report_out->elf32);
    if (status != CTOOL_OK) {
        dis_zero_report(report_out);
        return status;
    }
    if ((request->policies & CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS) != 0u &&
        report_out->elf32.file_type == CTOOL_ELF32_ET_EXEC &&
        dis_exec_programs_are_static(&report_out->elf32) == CTOOL_FALSE) {
        (void)ctool_arena_rewind(arena, mark);
        dis_zero_report(report_out);
        return dis_bad_request(job, source,
                               "executable local target checks require a static image without "
                               "PT_DYNAMIC or PT_INTERP");
    }
    if ((request->policies & CTOOL_DIS_POLICY_CODE_ANCHORS) != 0u &&
        report_out->elf32.file_type == CTOOL_ELF32_ET_EXEC &&
        dis_exec_programs_are_static(&report_out->elf32) == CTOOL_FALSE) {
        (void)ctool_arena_rewind(arena, mark);
        dis_zero_report(report_out);
        return dis_bad_request(job, source,
                               "executable code anchor checks require a static image without "
                               "PT_DYNAMIC or PT_INTERP");
    }
    if ((request->views & CTOOL_DIS_VIEW_DISASSEMBLY) != 0u) {
        for (index = 0u; index < report_out->elf32.section_count; index++) {
            const ctool_elf32_section_t *section = &report_out->elf32.sections[index];
            if (section->type == CTOOL_ELF32_SHT_PROGBITS &&
                (section->flags & CTOOL_ELF32_SHF_EXECINSTR) != 0u &&
                section->contents.size != 0u &&
                section->address > DIS_U32_MAX - (section->contents.size - 1u)) {
                (void)ctool_arena_rewind(arena, mark);
                dis_zero_report(report_out);
                return dis_emit(job, source->path.text, CTOOL_DIS_DIAG_ADDRESS_OVERFLOW,
                                section->file_offset, "ELF disassembly address range overflows",
                                CTOOL_ERR_OVERFLOW);
            }
        }
    }
    if (report_out->elf32.file_type == CTOOL_ELF32_ET_REL &&
        (request->views & (CTOOL_DIS_VIEW_SYMBOLS | CTOOL_DIS_VIEW_DISASSEMBLY)) != 0u) {
        for (index = 0u; index < report_out->elf32.symbol_count; index++) {
            const ctool_elf32_symbol_t *symbol = &report_out->elf32.symbols[index];
            const ctool_elf32_section_t *section;
            if (symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
                ((request->views & CTOOL_DIS_VIEW_SYMBOLS) == 0u &&
                 symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION)) {
                continue;
            }
            section = symbol->section_file_index < report_out->elf32.section_count
                          ? &report_out->elf32.sections[symbol->section_file_index]
                          : (const ctool_elf32_section_t *)0;
            if (section != (const ctool_elf32_section_t *)0 &&
                section->address > DIS_U32_MAX - symbol->value) {
                (void)ctool_arena_rewind(arena, mark);
                dis_zero_report(report_out);
                return dis_emit(job, source->path.text, CTOOL_DIS_DIAG_ADDRESS_OVERFLOW,
                                symbol->file_index, "ELF symbol address overflows",
                                CTOOL_ERR_OVERFLOW);
            }
        }
    }
    report_out->source = source;
    report_out->input = request->input;
    report_out->views = request->views;
    report_out->policies = request->policies;
    report_out->mode = CTOOL_X86_MODE_32;
    status = dis_prepare_report_orders(job, report_out);
    if (status == CTOOL_OK && report_out->elf32.file_type == CTOOL_ELF32_ET_REL &&
        (report_out->policies &
         (CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS | CTOOL_DIS_POLICY_CODE_ANCHORS)) != 0u) {
        status = dis_prepare_rel_policy_summaries(job, decoder, report_out);
    } else if (status == CTOOL_OK && report_out->elf32.file_type == CTOOL_ELF32_ET_EXEC &&
               (report_out->policies &
                (CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS | CTOOL_DIS_POLICY_CODE_ANCHORS)) != 0u) {
        status = dis_prepare_exec_policy_summaries(job, decoder, report_out);
    } else if (status == CTOOL_OK) {
        status = dis_prepare_decode_summary(job, decoder, report_out);
    }
    if (status != CTOOL_OK) {
        (void)ctool_arena_rewind(arena, mark);
        dis_zero_report(report_out);
    }
    return status;
}

ctool_status_t ctool_dis_inspect(ctool_job_t *job, const ctool_source_t *source,
                                 const ctool_dis_request_t *request,
                                 ctool_dis_report_t *report_out) {
    return dis_inspect(job, (const ctool_x86_decoder_t *)0, source, request, report_out);
}

ctool_status_t ctool_dis_inspect_indexed(ctool_job_t *job, const ctool_x86_decoder_t *decoder,
                                         const ctool_source_t *source,
                                         const ctool_dis_request_t *request,
                                         ctool_dis_report_t *report_out) {
    if (decoder == (const ctool_x86_decoder_t *)0) {
        if (report_out != (ctool_dis_report_t *)0) {
            dis_zero_report(report_out);
        }
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    return dis_inspect(job, decoder, source, request, report_out);
}

static ctool_bool dis_report_shape_valid(const ctool_dis_report_t *report) {
    ctool_u32 index;
    if (report->source == (const ctool_source_t *)0 ||
        (report->source->contents.data == (const ctool_u8 *)0 &&
         report->source->contents.size != 0u) ||
        (report->source->path.text.data == (const char *)0 &&
         report->source->path.text.size != 0u) ||
        report->views == 0u || (report->views & ~CTOOL_DIS_VIEW_ALL) != 0u ||
        (report->policies & ~CTOOL_DIS_POLICY_ALL) != 0u) {
        return CTOOL_FALSE;
    }
    if (report->input == CTOOL_DIS_INPUT_RAW) {
        ctool_dis_request_t edge_request;
        if ((report->policies & CTOOL_DIS_POLICY_CODE_ANCHORS) != 0u ||
            report->views != CTOOL_DIS_VIEW_DISASSEMBLY ||
            (report->label_count != 0u && report->labels == (const ctool_dis_label_t *)0) ||
            (report->source->contents.size != 0u &&
             report->base_address > DIS_U32_MAX - (report->source->contents.size - 1u))) {
            return CTOOL_FALSE;
        }
        if (report->mode == CTOOL_DIS_RAW_RANGE_MAP) {
            if (dis_raw_map_issue(report->source->contents.size, report->raw_ranges,
                                  report->raw_range_count) != DIS_RAW_MAP_VALID) {
                return CTOOL_FALSE;
            }
        } else if (dis_x86_mode_valid(report->mode) == CTOOL_FALSE ||
                   report->raw_ranges != (const ctool_dis_raw_range_t *)0 ||
                   report->raw_range_count != 0u) {
            return CTOOL_FALSE;
        }
        {
            ctool_u8 *request_bytes = (ctool_u8 *)&edge_request;
            for (index = 0u; index < (ctool_u32)sizeof(edge_request); index++) {
                request_bytes[index] = 0u;
            }
        }
        edge_request.input = CTOOL_DIS_INPUT_RAW;
        edge_request.policies = report->policies;
        edge_request.raw_mode = report->mode;
        edge_request.raw_base_address = report->base_address;
        edge_request.raw_ranges = report->raw_ranges;
        edge_request.raw_range_count = report->raw_range_count;
        edge_request.raw_edges = report->raw_edges;
        edge_request.raw_edge_count = report->raw_edge_count;
        edge_request.raw_edge_metadata_present = report->raw_edge_metadata_present;
        if (dis_raw_edge_issue(report->source, &edge_request) != (const char *)0) {
            return CTOOL_FALSE;
        }
        if ((report->policies & CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS) != 0u &&
            report->source->contents.size > 65536u) {
            if (report->mode == CTOOL_X86_MODE_16) {
                return CTOOL_FALSE;
            }
            for (index = 0u; index < report->raw_range_count; index++) {
                if (report->raw_ranges[index].kind == CTOOL_DIS_RAW_RANGE_CODE16) {
                    return CTOOL_FALSE;
                }
            }
        }
        for (index = 0u; index < report->label_count; index++) {
            if (report->labels[index].name.data == (const char *)0 &&
                report->labels[index].name.size != 0u) {
                return CTOOL_FALSE;
            }
        }
        if (report->raw_label_order_count > report->label_count ||
            (report->raw_label_order_count != 0u &&
             report->raw_label_order == (const ctool_u32 *)0)) {
            return CTOOL_FALSE;
        }
        for (index = 0u; index < report->raw_label_order_count; index++) {
            if (report->raw_label_order[index] >= report->label_count) {
                return CTOOL_FALSE;
            }
        }
        return CTOOL_TRUE;
    }
    if (report->input == CTOOL_DIS_INPUT_PE32) {
        if ((report->views & (CTOOL_DIS_VIEW_SYMBOLS | CTOOL_DIS_VIEW_RELOCATIONS)) != 0u ||
            (report->policies != 0u && (report->views & CTOOL_DIS_VIEW_DISASSEMBLY) == 0u) ||
            report->mode != CTOOL_X86_MODE_32 || report->source->contents.size < 2u ||
            report->source->contents.data[0] != (ctool_u8)'M' ||
            report->source->contents.data[1] != (ctool_u8)'Z' ||
            report->pe32.image.data != report->source->contents.data ||
            report->pe32.image.size != report->source->contents.size ||
            report->pe32.image_base != CTOOL_PE32_IMAGE_BASE ||
            report->pe32.entry_point != report->pe32.image_base + report->pe32.entry_rva ||
            report->pe32.section_count == 0u || report->pe32.section_count > 5u ||
            report->pe32.sections == (const ctool_pe32_section_t *)0 ||
            (report->pe32.import_library_count != 0u &&
             report->pe32.import_libraries == (const ctool_pe32_import_library_t *)0) ||
            (report->pe32.import_count != 0u &&
             report->pe32.imports == (const ctool_pe32_import_t *)0) ||
            report->raw_ranges != (const ctool_dis_raw_range_t *)0 ||
            report->raw_range_count != 0u || report->labels != (const ctool_dis_label_t *)0 ||
            report->label_count != 0u || report->raw_label_order != (const ctool_u32 *)0 ||
            report->raw_label_order_count != 0u || report->function_order != (const ctool_u32 *)0 ||
            report->function_order_count != 0u || report->symbol_order != (const ctool_u32 *)0 ||
            report->symbol_order_count != 0u || report->relocation_order != (const ctool_u32 *)0 ||
            report->relocation_order_count != 0u ||
            report->relocation_site_order != (const ctool_u32 *)0 ||
            report->relocation_site_order_count != 0u ||
            report->elf32.image.data != (const ctool_u8 *)0 || report->elf32.image.size != 0u) {
            return CTOOL_FALSE;
        }
        for (index = 0u; index < report->pe32.section_count; index++) {
            const ctool_pe32_section_t *section = &report->pe32.sections[index];
            if (section->file_index != index || section->name.size == 0u ||
                section->name.data == (const char *)0 || section->virtual_size == 0u ||
                (section->contents.size != 0u && section->contents.data == (const ctool_u8 *)0) ||
                (section->contents.size != 0u &&
                 (section->file_offset > report->source->contents.size ||
                  section->contents.size > report->source->contents.size - section->file_offset ||
                  section->contents.data !=
                      report->source->contents.data + section->file_offset))) {
                return CTOOL_FALSE;
            }
        }
        for (index = 0u; index < report->pe32.import_library_count; index++) {
            const ctool_pe32_import_library_t *library = &report->pe32.import_libraries[index];
            if (library->file_index != index || library->name.size == 0u ||
                library->name.data == (const char *)0 ||
                library->import_first > report->pe32.import_count ||
                library->import_count > report->pe32.import_count - library->import_first) {
                return CTOOL_FALSE;
            }
        }
        for (index = 0u; index < report->pe32.import_count; index++) {
            const ctool_pe32_import_t *import = &report->pe32.imports[index];
            if (import->file_index != index ||
                import->library_file_index >= report->pe32.import_library_count ||
                import->library_name.size == 0u || import->library_name.data == (const char *)0 ||
                import->procedure_name.size == 0u ||
                import->procedure_name.data == (const char *)0) {
                return CTOOL_FALSE;
            }
        }
        return CTOOL_TRUE;
    }
    if (report->input != CTOOL_DIS_INPUT_ELF32 || report->raw_edge_metadata_present == CTOOL_TRUE ||
        report->raw_edges != (const ctool_dis_raw_edge_t *)0 || report->raw_edge_count != 0u ||
        (report->views & CTOOL_DIS_VIEW_IMPORTS) != 0u ||
        (report->policies != 0u && (report->views & CTOOL_DIS_VIEW_DISASSEMBLY) == 0u) ||
        report->mode != CTOOL_X86_MODE_32 ||
        (report->elf32.file_type != CTOOL_ELF32_ET_REL &&
         report->elf32.file_type != CTOOL_ELF32_ET_EXEC) ||
        ((report->policies & CTOOL_DIS_POLICY_CODE_ANCHORS) != 0u &&
         report->elf32.file_type != CTOOL_ELF32_ET_EXEC) ||
        report->source->contents.size < 18u ||
        report->source->contents.data[16] != (ctool_u8)report->elf32.file_type ||
        report->source->contents.data[17] != 0u ||
        report->elf32.image.data != report->source->contents.data ||
        report->elf32.image.size != report->source->contents.size ||
        (report->elf32.program_header_count != 0u &&
         report->elf32.program_headers == (const ctool_elf32_program_header_t *)0) ||
        (report->elf32.section_count != 0u &&
         report->elf32.sections == (const ctool_elf32_section_t *)0) ||
        (report->elf32.symbol_count != 0u &&
         report->elf32.symbols == (const ctool_elf32_symbol_t *)0) ||
        (report->elf32.relocation_count != 0u &&
         report->elf32.relocations == (const ctool_elf32_relocation_t *)0) ||
        (report->views != CTOOL_DIS_VIEW_SYMBOLS &&
         (report->symbol_order != (const ctool_u32 *)0 || report->symbol_order_count != 0u)) ||
        report->symbol_order_count > report->elf32.symbol_count ||
        (report->symbol_order_count != 0u && report->symbol_order == (const ctool_u32 *)0) ||
        ((report->views & CTOOL_DIS_VIEW_DISASSEMBLY) == 0u &&
         (report->function_order != (const ctool_u32 *)0 || report->function_order_count != 0u)) ||
        report->function_order_count > report->elf32.symbol_count ||
        (report->function_order_count != 0u && report->function_order == (const ctool_u32 *)0) ||
        ((report->views & CTOOL_DIS_VIEW_RELOCATIONS) == 0u &&
         (report->relocation_order != (const ctool_u32 *)0 ||
          report->relocation_order_count != 0u)) ||
        ((report->views & CTOOL_DIS_VIEW_RELOCATIONS) != 0u &&
         report->relocation_order_count != report->elf32.relocation_count) ||
        (report->relocation_order_count != 0u &&
         report->relocation_order == (const ctool_u32 *)0) ||
        ((report->views & CTOOL_DIS_VIEW_DISASSEMBLY) == 0u &&
         (report->relocation_site_order != (const ctool_u32 *)0 ||
          report->relocation_site_order_count != 0u)) ||
        ((report->views & CTOOL_DIS_VIEW_DISASSEMBLY) != 0u &&
         report->relocation_site_order_count != report->elf32.relocation_count) ||
        (report->relocation_site_order_count != 0u &&
         report->relocation_site_order == (const ctool_u32 *)0)) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < report->elf32.program_header_count; index++) {
        if (report->elf32.program_headers[index].contents.data == (const ctool_u8 *)0 &&
            report->elf32.program_headers[index].contents.size != 0u) {
            return CTOOL_FALSE;
        }
    }
    for (index = 0u; index < report->elf32.section_count; index++) {
        const ctool_elf32_section_t *section = &report->elf32.sections[index];
        if ((section->name.data == (const char *)0 && section->name.size != 0u) ||
            (section->contents.data == (const ctool_u8 *)0 && section->contents.size != 0u) ||
            section->relocation_first > report->elf32.relocation_count ||
            section->relocation_count >
                report->elf32.relocation_count - section->relocation_first) {
            return CTOOL_FALSE;
        }
    }
    for (index = 0u; index < report->elf32.symbol_count; index++) {
        const ctool_elf32_symbol_t *symbol = &report->elf32.symbols[index];
        if ((symbol->name.data == (const char *)0 && symbol->name.size != 0u) ||
            (symbol->placement == CTOOL_ELF32_SYMBOL_DEFINED &&
             symbol->section_file_index >= report->elf32.section_count)) {
            return CTOOL_FALSE;
        }
    }
    for (index = 0u; index < report->symbol_order_count; index++) {
        if (report->symbol_order[index] >= report->elf32.symbol_count) {
            return CTOOL_FALSE;
        }
    }
    for (index = 0u; index < report->function_order_count; index++) {
        if (report->function_order[index] >= report->elf32.symbol_count) {
            return CTOOL_FALSE;
        }
    }
    for (index = 0u; index < report->elf32.relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &report->elf32.relocations[index];
        if (relocation->relocation_section_file_index >= report->elf32.section_count ||
            relocation->target_section_file_index >= report->elf32.section_count ||
            relocation->symbol_file_index >= report->elf32.symbol_count) {
            return CTOOL_FALSE;
        }
    }
    for (index = 0u; index < report->relocation_order_count; index++) {
        if (report->relocation_order[index] >= report->elf32.relocation_count) {
            return CTOOL_FALSE;
        }
    }
    for (index = 0u; index < report->relocation_site_order_count; index++) {
        if (report->relocation_site_order[index] >= report->elf32.relocation_count) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

ctool_status_t ctool_dis_render(ctool_job_t *job, const ctool_dis_report_t *report,
                                ctool_dis_text_t text, ctool_text_sink_t output) {
    ctool_status_t status = CTOOL_OK;
    if (job == (ctool_job_t *)0 || report == (const ctool_dis_report_t *)0 ||
        output.write == (ctool_status_t (*)(void *, ctool_bytes_t))0 ||
        (text != CTOOL_DIS_TEXT_CUPID && text != CTOOL_DIS_TEXT_NM) ||
        dis_report_shape_valid(report) == CTOOL_FALSE) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if (text == CTOOL_DIS_TEXT_NM) {
        if (report->input != CTOOL_DIS_INPUT_ELF32 || report->views != CTOOL_DIS_VIEW_SYMBOLS) {
            return dis_bad_request(job, report->source,
                                   "nm text requires an ELF symbols-only report");
        }
        status = dis_render_nm(report, output);
    } else {
        if ((report->views & CTOOL_DIS_VIEW_HEADER) != 0u) {
            status = dis_render_header(report, output);
        }
        if (status == CTOOL_OK && (report->views & CTOOL_DIS_VIEW_SECTIONS) != 0u) {
            status = dis_render_sections(report, output);
        }
        if (status == CTOOL_OK && (report->views & CTOOL_DIS_VIEW_SYMBOLS) != 0u) {
            status = dis_render_symbols(report, output);
        }
        if (status == CTOOL_OK && (report->views & CTOOL_DIS_VIEW_RELOCATIONS) != 0u) {
            status = dis_render_relocations(report, output);
        }
        if (status == CTOOL_OK && (report->views & CTOOL_DIS_VIEW_IMPORTS) != 0u) {
            status = dis_render_imports(report, output);
        }
        if (status == CTOOL_OK && (report->views & CTOOL_DIS_VIEW_DISASSEMBLY) != 0u) {
            status = dis_render_disassembly(job, report, output);
        }
    }
    if (status != CTOOL_OK) {
        ctool_status_t emitted = dis_emit(job, report->source->path.text, CTOOL_DIS_DIAG_OUTPUT, 0u,
                                          "CupidDis could not complete report output", status);
        if (emitted != status) {
            return emitted;
        }
    }
    return status;
}
