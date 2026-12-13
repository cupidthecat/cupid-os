/**
 * @file cupidasm.cc
 * @brief Assemble a CupidASM source into a flat image or ELF object.
 *
 * Validates the request, prepares symbols and diagnostics, and selects
 * the layout and output path.
 */

#include "cupidasm_internal.h"

static void asm_zero_result(ctool_asm_result_t *result) {
    result->artifact = (ctool_asm_artifact_kind_t)0;
    result->bytes.data = (const ctool_u8 *)0;
    result->bytes.size = 0u;
    result->regions = (const ctool_asm_region_t *)0;
    result->region_count = 0u;
    result->has_entry = CTOOL_FALSE;
    result->entry_symbol.data = (const char *)0;
    result->entry_symbol.size = 0u;
    result->entry_address = 0u;
    result->raw_ranges = (const ctool_asm_raw_range_t *)0;
    result->raw_range_count = 0u;
    result->raw_edges = (const ctool_asm_raw_edge_t *)0;
    result->raw_edge_count = 0u;
    result->raw_origin = 0u;
}

void asm_fail(asm_context_t *context, ctool_status_t status, ctool_u32 code, ctool_u32 line,
                     ctool_u32 column, const char *message) {
    if (context->failure_status != CTOOL_OK) {
        return;
    }
    context->failure_status = status;
    context->failure_code = code;
    context->failure_line = line;
    context->failure_column = column;
    context->failure_path = context->active_path;
    context->failure_message = message;
}

static ctool_status_t asm_publish_failure(asm_context_t *context) {
    ctool_diagnostic_t diagnostic;
    ctool_status_t emitted;
    if (context->failure_status == CTOOL_OK) {
        return CTOOL_OK;
    }
    diagnostic.severity = CTOOL_DIAG_ERROR;
    diagnostic.code = context->failure_code;
    diagnostic.path = context->failure_path;
    diagnostic.line = context->failure_line;
    diagnostic.column = context->failure_column;
    diagnostic.message = ctool_string(context->failure_message);
    emitted = ctool_job_emit(context->job, &diagnostic);
    return emitted == CTOOL_OK ? context->failure_status : emitted;
}

static ctool_status_t asm_copy_name(asm_context_t *context, ctool_string_t name,
                                    ctool_string_t *copy_out) {
    return ctool_arena_copy_string(ctool_job_arena(context->job), name, copy_out);
}

static asm_section_t *asm_find_section(asm_context_t *context, ctool_string_t name) {
    asm_section_t *section = context->sections;
    while (section != (asm_section_t *)0) {
        if (asm_string_equal(section->name, name) == CTOOL_TRUE) {
            return section;
        }
        section = section->next;
    }
    return (asm_section_t *)0;
}

asm_section_t *asm_get_section(asm_context_t *context, ctool_string_t spelling,
                                      ctool_u32 line, ctool_u32 column) {
    asm_section_t *section = asm_find_section(context, spelling);
    ctool_status_t status;
    if (section != (asm_section_t *)0) {
        return section;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*section),
                                    (ctool_u32)sizeof(void *), (void **)&section);
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, line, column,
                 "CupidASM section storage limit exceeded");
        return (asm_section_t *)0;
    }
    status = asm_copy_name(context, spelling, &section->name);
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, line, column,
                 "CupidASM section name storage limit exceeded");
        return (asm_section_t *)0;
    }
    section->type = CTOOL_ELF32_SHT_PROGBITS;
    section->alignment = 1u;
    if (asm_string_equal_case(spelling, ".text") == CTOOL_TRUE) {
        section->flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR;
        section->alignment = 16u;
    } else if (asm_string_equal_case(spelling, ".data") == CTOOL_TRUE) {
        section->flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE;
        section->alignment = 4u;
    } else if (asm_string_equal_case(spelling, ".rodata") == CTOOL_TRUE) {
        section->flags = CTOOL_ELF32_SHF_ALLOC;
        section->alignment = 4u;
    } else if (asm_string_equal_case(spelling, ".bss") == CTOOL_TRUE) {
        section->type = CTOOL_ELF32_SHT_NOBITS;
        section->flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE;
        section->alignment = 4u;
    }
    section->index = context->section_count;
    context->section_count++;
    if (context->section_tail == (asm_section_t *)0) {
        context->sections = section;
    } else {
        context->section_tail->next = section;
    }
    context->section_tail = section;
    return section;
}

asm_symbol_t *asm_find_symbol(asm_context_t *context, ctool_string_t name) {
    asm_symbol_t *symbol = context->symbols;
    while (symbol != (asm_symbol_t *)0) {
        ctool_bool equal = context->request->case_insensitive_symbols == CTOOL_TRUE
                               ? asm_string_equal_folded(symbol->name, name)
                               : asm_string_equal(symbol->name, name);
        if (equal == CTOOL_TRUE) {
            return symbol;
        }
        symbol = symbol->next;
    }
    return (asm_symbol_t *)0;
}

ctool_status_t asm_qualified_name(asm_context_t *context, ctool_string_t spelling,
                                         ctool_string_t *name_out) {
    ctool_u32 size;
    char *storage;
    ctool_u32 index;
    if (spelling.size == 0u || spelling.data == (const char *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if (spelling.data[0] != '.') {
        return asm_copy_name(context, spelling, name_out);
    }
    if (context->current_global.size == 0u) {
        return CTOOL_ERR_INPUT;
    }
    if (context->current_global.size > ASM_U32_MAX - spelling.size) {
        return CTOOL_ERR_OVERFLOW;
    }
    size = context->current_global.size + spelling.size;
    if (ctool_arena_alloc(ctool_job_arena(context->job), size + 1u, 1u, (void **)&storage) !=
        CTOOL_OK) {
        return CTOOL_ERR_NO_MEMORY;
    }
    for (index = 0u; index < context->current_global.size; index++) {
        storage[index] = context->current_global.data[index];
    }
    for (index = 0u; index < spelling.size; index++) {
        storage[context->current_global.size + index] = spelling.data[index];
    }
    storage[size] = '\0';
    name_out->data = storage;
    name_out->size = size;
    return CTOOL_OK;
}

asm_symbol_t *asm_intern_symbol(asm_context_t *context, ctool_string_t spelling,
                                       ctool_u32 line, ctool_u32 column) {
    ctool_string_t name;
    asm_symbol_t *symbol;
    ctool_status_t status = asm_qualified_name(context, spelling, &name);
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_SYNTAX, line, column,
                 "local label has no non-local scope");
        return (asm_symbol_t *)0;
    }
    symbol = asm_find_symbol(context, name);
    if (symbol != (asm_symbol_t *)0) {
        return symbol;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*symbol),
                                    (ctool_u32)sizeof(void *), (void **)&symbol);
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, line, column,
                 "CupidASM symbol storage limit exceeded");
        return (asm_symbol_t *)0;
    }
    symbol->name = name;
    symbol->path = context->active_path;
    symbol->next = context->symbols;
    context->symbols = symbol;
    return symbol;
}

static ctool_bool asm_definition_name_is_valid(ctool_string_t name) {
    ctool_u32 index;
    if (name.data == (const char *)0 || name.size == 0u || name.data[0] == '.' ||
        asm_character_is_alpha(name.data[0]) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    for (index = 1u; index < name.size; index++) {
        if (asm_character_is_alnum(name.data[index]) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_status_t asm_install_definitions(asm_context_t *context) {
    ctool_u32 index;
    for (index = 0u; index < context->request->definition_count; index++) {
        const ctool_asm_definition_t *definition = &context->request->definitions[index];
        asm_symbol_t *symbol;
        if (asm_definition_name_is_valid(definition->name) == CTOOL_FALSE ||
            (definition->kind != CTOOL_ASM_DEFINE_CONSTANT &&
             definition->kind != CTOOL_ASM_DEFINE_ABSOLUTE)) {
            asm_fail(context, CTOOL_ERR_INVALID_ARGUMENT, CTOOL_ASM_DIAG_INVALID_REQUEST, 0u, 0u,
                     "invalid CupidASM request definition");
            return CTOOL_ERR_INVALID_ARGUMENT;
        }
        symbol = asm_intern_symbol(context, definition->name, 0u, 0u);
        if (symbol == (asm_symbol_t *)0) {
            return context->failure_status;
        }
        if (symbol->declared == CTOOL_TRUE) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_DUPLICATE_SYMBOL, 0u, 0u,
                     "duplicate CupidASM request definition");
            return CTOOL_ERR_INPUT;
        }
        symbol->declared = CTOOL_TRUE;
        symbol->kind = definition->kind == CTOOL_ASM_DEFINE_CONSTANT ? ASM_SYMBOL_CONSTANT
                                                                     : ASM_SYMBOL_ABSOLUTE;
        symbol->value = (ctool_u64)definition->value;
        symbol->resolved = CTOOL_TRUE;
    }
    return CTOOL_OK;
}

asm_statement_t *asm_append_statement(asm_context_t *context, asm_statement_kind_t kind,
                                             ctool_u32 line, ctool_u32 column) {
    asm_statement_t *statement;
    ctool_status_t status =
        ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*statement),
                               (ctool_u32)sizeof(void *), (void **)&statement);
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, line, column,
                 "CupidASM statement storage limit exceeded");
        return (asm_statement_t *)0;
    }
    statement->kind = kind;
    statement->path = context->active_path;
    statement->line = line;
    statement->column = column;
    statement->mode = context->mode;
    statement->section = context->current_section;
    if (context->request->artifact == CTOOL_ASM_ARTIFACT_RAW && kind != ASM_STATEMENT_EQU &&
        context->raw_source_section == (asm_section_t *)0) {
        context->raw_source_section = context->current_section;
    }
    if (context->statement_tail == (asm_statement_t *)0) {
        context->statements = statement;
    } else {
        context->statement_tail->next = statement;
    }
    context->statement_tail = statement;
    return statement;
}

ctool_status_t asm_select_entry(asm_context_t *context, ctool_asm_result_t *result) {
    ctool_u32 index;
    if (context->request->entry_candidate_count == 0u) {
        return CTOOL_OK;
    }
    for (index = 0u; index < context->request->entry_candidate_count; index++) {
        ctool_string_t name = context->request->entry_candidates[index];
        asm_symbol_t *symbol;
        if (asm_definition_name_is_valid(name) == CTOOL_FALSE) {
            asm_fail(context, CTOOL_ERR_INVALID_ARGUMENT, CTOOL_ASM_DIAG_INVALID_REQUEST, 0u, 0u,
                     "invalid assembly entry candidate");
            return CTOOL_ERR_INVALID_ARGUMENT;
        }
        symbol = asm_find_symbol(context, name);
        if (symbol != (asm_symbol_t *)0 && symbol->declared == CTOOL_TRUE &&
            symbol->kind == ASM_SYMBOL_LABEL && symbol->section != (asm_section_t *)0 &&
            asm_section_is_code(symbol->section) == CTOOL_TRUE) {
            result->has_entry = CTOOL_TRUE;
            result->entry_symbol = symbol->name;
            if (context->request->artifact == CTOOL_ASM_ARTIFACT_FIXED_IMAGE) {
                result->entry_address = symbol->section->load_address + (ctool_u32)symbol->value;
            } else {
                symbol->global = CTOOL_TRUE;
            }
            return CTOOL_OK;
        }
    }
    asm_fail(context, CTOOL_ERR_NOT_FOUND, CTOOL_ASM_DIAG_ENTRY, 0u, 0u,
             "none of the assembly entry candidates is defined in code");
    return CTOOL_ERR_NOT_FOUND;
}

static ctool_status_t asm_validate_request(const ctool_source_t *source,
                                           const ctool_asm_request_t *request,
                                           const ctool_buffer_t *output,
                                           ctool_asm_result_t *result) {
    ctool_bytes_t existing;
    if (source == (const ctool_source_t *)0 || request == (const ctool_asm_request_t *)0 ||
        output == (const ctool_buffer_t *)0 || result == (ctool_asm_result_t *)0 ||
        source->path.text.data == (const char *)0 || source->path.text.size == 0u ||
        source->path.text.data[0] != '/' ||
        (source->contents.data == (const ctool_u8 *)0 && source->contents.size != 0u)) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    existing = ctool_buffer_view(output);
    if (existing.size != 0u) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if ((request->artifact != CTOOL_ASM_ARTIFACT_RAW &&
         request->artifact != CTOOL_ASM_ARTIFACT_ELF32_REL &&
         request->artifact != CTOOL_ASM_ARTIFACT_FIXED_IMAGE) ||
        (request->initial_mode != CTOOL_X86_MODE_16 &&
         request->initial_mode != CTOOL_X86_MODE_32) ||
        (request->artifact == CTOOL_ASM_ARTIFACT_ELF32_REL &&
         request->as.elf32_rel.reserved != 0u) ||
        (request->definition_count != 0u &&
         request->definitions == (const ctool_asm_definition_t *)0) ||
        (request->include_root_count != 0u && request->include_roots == (const ctool_path_t *)0) ||
        (request->entry_candidate_count != 0u &&
         request->entry_candidates == (const ctool_string_t *)0) ||
        (request->artifact == CTOOL_ASM_ARTIFACT_FIXED_IMAGE &&
         (request->as.fixed.code.maximum_bytes == 0u ||
          request->as.fixed.data.maximum_bytes == 0u))) {
        return CTOOL_ERR_UNSUPPORTED;
    }
    return CTOOL_OK;
}

ctool_status_t ctool_asm_assemble(ctool_job_t *job, const ctool_source_t *source,
                                  const ctool_asm_request_t *request, ctool_buffer_t *output,
                                  ctool_asm_result_t *result_out) {
    asm_context_t context;
    ctool_status_t status;
    if (result_out != (ctool_asm_result_t *)0) {
        asm_zero_result(result_out);
    }
    if (job == (ctool_job_t *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    status = asm_validate_request(source, request, output, result_out);
    if (status != CTOOL_OK) {
        ctool_diagnostic_t diagnostic;
        diagnostic.severity = CTOOL_DIAG_ERROR;
        diagnostic.code = CTOOL_ASM_DIAG_INVALID_REQUEST;
        diagnostic.path =
            source != (const ctool_source_t *)0 ? source->path.text : ctool_string("/cupidasm");
        diagnostic.line = 0u;
        diagnostic.column = 0u;
        diagnostic.message = ctool_string("invalid CupidASM assembly request");
        (void)ctool_job_emit(job, &diagnostic);
        return status;
    }
    context.job = job;
    context.source = source;
    context.request = request;
    context.statements = (asm_statement_t *)0;
    context.statement_tail = (asm_statement_t *)0;
    context.symbols = (asm_symbol_t *)0;
    context.sections = (asm_section_t *)0;
    context.section_tail = (asm_section_t *)0;
    context.current_section = (asm_section_t *)0;
    context.raw_source_section = (asm_section_t *)0;
    context.section_count = 0u;
    context.current_global.data = (const char *)0;
    context.current_global.size = 0u;
    context.mode = request->initial_mode;
    context.origin =
        request->artifact == CTOOL_ASM_ARTIFACT_RAW ? request->as.raw.initial_origin : 0u;
    context.have_origin = CTOOL_FALSE;
    context.include_depth = 0u;
    context.conditional_depth = 0u;
    context.conditional_base = 0u;
    context.failure_status = CTOOL_OK;
    context.failure_code = 0u;
    context.failure_line = 0u;
    context.failure_column = 0u;
    context.failure_path = source->path.text;
    context.active_path = source->path.text;
    context.failure_message = "CupidASM assembly failed";

    status = asm_install_definitions(&context);
    if (status == CTOOL_OK) {
        context.current_section = asm_get_section(&context, ctool_string(".text"), 1u, 1u);
        if (context.current_section == (asm_section_t *)0) {
            status = context.failure_status;
        } else {
            status = asm_parse_source(&context);
        }
    }

    if (status == CTOOL_OK) {
        status = asm_layout(&context);
    }
    if (status == CTOOL_OK) {
        if (request->artifact == CTOOL_ASM_ARTIFACT_RAW) {
            status = asm_emit_raw(&context, output);
            if (status == CTOOL_OK) {
                status = asm_publish_raw_ranges(&context, result_out);
            }
            if (status == CTOOL_OK) {
                status =
                    asm_publish_raw_edges(&context, ctool_buffer_view(output).size, result_out);
            }
        } else if (request->artifact == CTOOL_ASM_ARTIFACT_ELF32_REL) {
            status = asm_emit_object(&context, output, result_out);
        } else {
            status = asm_emit_fixed(&context, output, result_out);
        }
    }
    if (status != CTOOL_OK) {
        (void)ctool_buffer_rewind(output, 0u);
        asm_zero_result(result_out);
        return context.failure_status != CTOOL_OK ? asm_publish_failure(&context) : status;
    }
    result_out->artifact = request->artifact;
    result_out->bytes = ctool_buffer_view(output);
    if (request->artifact == CTOOL_ASM_ARTIFACT_RAW) {
        result_out->regions = (const ctool_asm_region_t *)0;
        result_out->region_count = 0u;
        result_out->has_entry = CTOOL_FALSE;
        result_out->entry_symbol.data = (const char *)0;
        result_out->entry_symbol.size = 0u;
        result_out->entry_address = 0u;
        result_out->raw_origin = context.origin;
    } else {
        result_out->raw_ranges = (const ctool_asm_raw_range_t *)0;
        result_out->raw_range_count = 0u;
        result_out->raw_edges = (const ctool_asm_raw_edge_t *)0;
        result_out->raw_edge_count = 0u;
        result_out->raw_origin = 0u;
    }
    return CTOOL_OK;
}
