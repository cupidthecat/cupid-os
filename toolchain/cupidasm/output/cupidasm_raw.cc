/**
 * @file cupidasm_raw.cc
 * @brief Write flat CupidASM images and source layout records.
 *
 * Writes aligned sections and records the ranges and control transfers
 * used by raw-image inspection.
 */

#include "cupidasm_internal.h"

static ctool_asm_raw_range_kind_t asm_raw_statement_kind(const asm_statement_t *statement) {
    if (statement->kind == ASM_STATEMENT_INSTRUCTION) {
        return statement->mode == CTOOL_X86_MODE_16 ? CTOOL_ASM_RAW_RANGE_CODE16
                                                    : CTOOL_ASM_RAW_RANGE_CODE32;
    }
    return CTOOL_ASM_RAW_RANGE_DATA;
}

ctool_status_t asm_publish_raw_ranges(asm_context_t *context, ctool_asm_result_t *result) {
    asm_statement_t *statement = context->statements;
    ctool_u32 count = 0u;
    ctool_u32 last_end = 0u;
    ctool_asm_raw_range_kind_t previous = (ctool_asm_raw_range_kind_t)0;
    ctool_asm_raw_range_t *ranges;
    ctool_status_t status;
    while (statement != (asm_statement_t *)0) {
        if (statement->size != 0u) {
            ctool_asm_raw_range_kind_t kind = asm_raw_statement_kind(statement);
            if (statement->offset != last_end || kind != previous) {
                count++;
            }
            last_end = statement->offset + statement->size;
            previous = kind;
        }
        statement = statement->next;
    }
    if (count == 0u) {
        result->raw_ranges = (const ctool_asm_raw_range_t *)0;
        result->raw_range_count = 0u;
        return CTOOL_OK;
    }
    status =
        ctool_arena_alloc_zero(ctool_job_arena(context->job), count, (ctool_u32)sizeof(*ranges),
                               (ctool_u32)sizeof(void *), (void **)&ranges);
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, 0u, 0u,
                 "raw range metadata exceeds the job limit");
        return status;
    }
    statement = context->statements;
    count = 0u;
    last_end = 0u;
    previous = (ctool_asm_raw_range_kind_t)0;
    while (statement != (asm_statement_t *)0) {
        if (statement->size != 0u) {
            ctool_asm_raw_range_kind_t kind = asm_raw_statement_kind(statement);
            if (statement->offset != last_end || kind != previous) {
                ranges[count].offset = statement->offset;
                ranges[count].kind = kind;
                count++;
            }
            last_end = statement->offset + statement->size;
            previous = kind;
        }
        statement = statement->next;
    }
    result->raw_ranges = ranges;
    result->raw_range_count = count;
    return CTOOL_OK;
}

static ctool_bool asm_statement_has_raw_control_edge(const asm_statement_t *statement) {
    const asm_operand_t *operand;
    if (statement->kind != ASM_STATEMENT_INSTRUCTION ||
        statement->as.instruction.operand_count == 0u) {
        return CTOOL_FALSE;
    }
    operand = &statement->as.instruction.operands[0];
    if (operand->kind == ASM_OPERAND_EXPRESSION &&
        asm_mnemonic_is_direct_branch(statement->as.instruction.mnemonic) == CTOOL_TRUE) {
        return CTOOL_TRUE;
    }
    if (statement->as.instruction.mnemonic != CTOOL_X86_MN_CALL &&
        statement->as.instruction.mnemonic != CTOOL_X86_MN_JMP) {
        return CTOOL_FALSE;
    }
    return operand->kind == ASM_OPERAND_FAR_POINTER || operand->kind == ASM_OPERAND_REGISTER ||
                   operand->kind == ASM_OPERAND_MEMORY
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_x86_mode_t asm_raw_target_mode(const ctool_asm_result_t *result,
                                            ctool_u32 target_offset) {
    ctool_u32 index;
    ctool_asm_raw_range_kind_t kind = CTOOL_ASM_RAW_RANGE_DATA;
    for (index = 0u; index < result->raw_range_count; index++) {
        if (result->raw_ranges[index].offset > target_offset) {
            break;
        }
        kind = result->raw_ranges[index].kind;
    }
    if (kind == CTOOL_ASM_RAW_RANGE_CODE16) {
        return CTOOL_X86_MODE_16;
    }
    if (kind == CTOOL_ASM_RAW_RANGE_CODE32) {
        return CTOOL_X86_MODE_32;
    }
    return (ctool_x86_mode_t)0;
}

static void asm_set_raw_edge_target(asm_context_t *context, ctool_asm_result_t *result,
                                    ctool_u32 source_size, ctool_u32 target_address,
                                    ctool_x86_mode_t external_mode, ctool_asm_raw_edge_t *edge) {
    if (target_address >= context->origin && target_address - context->origin < source_size) {
        edge->class_id = CTOOL_ASM_RAW_EDGE_LOCAL;
        edge->target_offset = target_address - context->origin;
        edge->target_mode = asm_raw_target_mode(result, edge->target_offset);
    } else {
        edge->class_id = CTOOL_ASM_RAW_EDGE_EXTERNAL;
        edge->target_offset = CTOOL_ASM_RAW_EDGE_NO_TARGET;
        edge->target_mode = external_mode;
    }
    edge->target_address = target_address;
}

ctool_status_t asm_publish_raw_edges(asm_context_t *context, ctool_u32 source_size,
                                            ctool_asm_result_t *result) {
    asm_statement_t *statement = context->statements;
    ctool_u32 count = 0u;
    ctool_asm_raw_edge_t *edges;
    ctool_status_t status;
    while (statement != (asm_statement_t *)0) {
        if (asm_statement_has_raw_control_edge(statement) == CTOOL_TRUE) {
            if (count == ASM_U32_MAX) {
                asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LIMIT, statement->line,
                         statement->column, "raw control-edge metadata exceeds the 32-bit limit");
                return CTOOL_ERR_OVERFLOW;
            }
            count++;
        }
        statement = statement->next;
    }
    if (count == 0u) {
        result->raw_edges = (const ctool_asm_raw_edge_t *)0;
        result->raw_edge_count = 0u;
        return CTOOL_OK;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), count, (ctool_u32)sizeof(*edges),
                                    (ctool_u32)sizeof(void *), (void **)&edges);
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, 0u, 0u,
                 "raw control-edge metadata exceeds the job limit");
        return status;
    }
    statement = context->statements;
    count = 0u;
    while (statement != (asm_statement_t *)0) {
        const asm_operand_t *operand;
        ctool_asm_raw_edge_t *edge;
        ctool_u32 target_address;
        if (asm_statement_has_raw_control_edge(statement) == CTOOL_FALSE) {
            statement = statement->next;
            continue;
        }
        operand = &statement->as.instruction.operands[0];
        edge = &edges[count++];
        edge->source_offset = statement->offset;
        edge->target_offset = CTOOL_ASM_RAW_EDGE_NO_TARGET;
        edge->target_address = CTOOL_ASM_RAW_EDGE_NO_TARGET;
        edge->target_mode = (ctool_x86_mode_t)0;
        edge->target_segment = CTOOL_ASM_RAW_EDGE_NO_TARGET;
        if (operand->kind == ASM_OPERAND_EXPRESSION) {
            status = asm_expression_raw_value(context, operand->expression, statement->offset,
                                              &target_address);
            if (status != CTOOL_OK) {
                return status;
            }
            edge->kind = CTOOL_ASM_RAW_EDGE_RELATIVE;
            edge->target_segment = 0u;
            asm_set_raw_edge_target(context, result, source_size, target_address, statement->mode,
                                    edge);
        } else if (operand->kind == ASM_OPERAND_FAR_POINTER) {
            ctool_u32 segment;
            status = asm_expression_raw_value(context, operand->second_expression,
                                              statement->offset, &target_address);
            if (status == CTOOL_OK) {
                status = asm_expression_raw_value(context, operand->expression, statement->offset,
                                                  &segment);
            }
            if (status != CTOOL_OK) {
                return status;
            }
            edge->kind = CTOOL_ASM_RAW_EDGE_FAR;
            edge->target_segment = segment;
            asm_set_raw_edge_target(
                context, result, source_size, target_address,
                operand->width_bits != 0u ? (ctool_x86_mode_t)operand->width_bits : statement->mode,
                edge);
        } else {
            edge->kind = CTOOL_ASM_RAW_EDGE_INDIRECT;
            edge->class_id = CTOOL_ASM_RAW_EDGE_UNPROVABLE;
        }
        statement = statement->next;
    }
    result->raw_edges = edges;
    result->raw_edge_count = count;
    return CTOOL_OK;
}

ctool_bool asm_section_is_code(const asm_section_t *section) {
    return (section->flags & CTOOL_ELF32_SHF_EXECINSTR) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_status_t asm_align_u32(ctool_u32 value, ctool_u32 alignment, ctool_u32 *aligned_out) {
    ctool_u32 remainder;
    ctool_u32 addition;
    if (alignment == 0u || (alignment & (alignment - 1u)) != 0u) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    remainder = value & (alignment - 1u);
    addition = remainder == 0u ? 0u : alignment - remainder;
    if (value > ASM_U32_MAX - addition) {
        return CTOOL_ERR_OVERFLOW;
    }
    *aligned_out = value + addition;
    return CTOOL_OK;
}

ctool_status_t asm_fixed_layout_sections(asm_context_t *context, ctool_u32 *code_file_out,
                                                ctool_u32 *code_memory_out,
                                                ctool_u32 *data_file_out,
                                                ctool_u32 *data_memory_out) {
    asm_section_t *section = context->sections;
    ctool_u32 code_used = 0u;
    ctool_u32 code_file = 0u;
    ctool_u32 data_used = 0u;
    ctool_u32 data_file = 0u;
    while (section != (asm_section_t *)0) {
        ctool_bool code = asm_section_is_code(section);
        ctool_u32 *used = code == CTOOL_TRUE ? &code_used : &data_used;
        ctool_u32 *file = code == CTOOL_TRUE ? &code_file : &data_file;
        ctool_u32 base = code == CTOOL_TRUE ? context->request->as.fixed.code.base_address
                                            : context->request->as.fixed.data.base_address;
        ctool_u32 current;
        ctool_u32 aligned_address;
        ctool_u32 aligned;
        ctool_status_t status;
        if (base > ASM_U32_MAX - *used) {
            asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, 0u, 0u,
                     "fixed image section address overflows");
            return CTOOL_ERR_OVERFLOW;
        }
        current = base + *used;
        status = asm_align_u32(current, section->alignment, &aligned_address);
        if (status != CTOOL_OK) {
            asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, 0u, 0u,
                     "fixed image section address overflows");
            return CTOOL_ERR_OVERFLOW;
        }
        aligned = aligned_address - base;
        section->load_address = aligned_address;
        if (section->size == 0u) {
            section = section->next;
            continue;
        }
        if (aligned > ASM_U32_MAX - section->size || base > ASM_U32_MAX - aligned) {
            asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, 0u, 0u,
                     "fixed image section address overflows");
            return CTOOL_ERR_OVERFLOW;
        }
        *used = aligned + section->size;
        if (section->type == CTOOL_ELF32_SHT_PROGBITS) {
            *file = *used;
        }
        section = section->next;
    }
    if (code_used > context->request->as.fixed.code.maximum_bytes ||
        data_used > context->request->as.fixed.data.maximum_bytes) {
        asm_fail(context, CTOOL_ERR_LIMIT, CTOOL_ASM_DIAG_LAYOUT, 0u, 0u,
                 "fixed image exceeds its requested region limit");
        return CTOOL_ERR_LIMIT;
    }
    if (code_used != 0u && data_used != 0u) {
        ctool_u32 code_base = context->request->as.fixed.code.base_address;
        ctool_u32 data_base = context->request->as.fixed.data.base_address;
        ctool_u32 code_end;
        ctool_u32 data_end;
        if (code_base > ASM_U32_MAX - code_used || data_base > ASM_U32_MAX - data_used) {
            asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, 0u, 0u,
                     "fixed image region address overflows");
            return CTOOL_ERR_OVERFLOW;
        }
        code_end = code_base + code_used;
        data_end = data_base + data_used;
        if (code_base < data_end && data_base < code_end) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_LAYOUT, 0u, 0u,
                     "fixed image code and data regions overlap");
            return CTOOL_ERR_INPUT;
        }
    }
    section = context->sections;
    while (section != (asm_section_t *)0) {
        if (asm_section_is_code(section) == CTOOL_TRUE) {
            section->output_offset =
                section->load_address - context->request->as.fixed.code.base_address;
        } else {
            section->output_offset =
                code_file + section->load_address - context->request->as.fixed.data.base_address;
        }
        section = section->next;
    }
    {
        asm_symbol_t *symbol = context->symbols;
        while (symbol != (asm_symbol_t *)0) {
            if (symbol->kind == ASM_SYMBOL_ABSOLUTE && symbol->definition != (asm_expr_t *)0) {
                symbol->resolved = CTOOL_FALSE;
            }
            symbol = symbol->next;
        }
    }
    *code_file_out = code_file;
    *code_memory_out = code_used;
    *data_file_out = data_file;
    *data_memory_out = data_used;
    return CTOOL_OK;
}

static ctool_status_t asm_fixed_data_value(asm_context_t *context, const asm_expr_t *expression,
                                           const asm_statement_t *statement,
                                           ctool_u32 current_offset, ctool_u64 *value_out) {
    asm_linear_expression_t linear;
    ctool_status_t status = asm_linearize_expression(context, expression, current_offset, &linear);
    if (status != CTOOL_OK) {
        return status;
    }
    if (linear.negative != (asm_symbol_t *)0) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_NON_RELOCATABLE_EXPRESSION,
                 expression->line, expression->column,
                 "fixed data has an unresolved negative symbol");
        return CTOOL_ERR_INPUT;
    }
    if (linear.positive != (asm_symbol_t *)0) {
        if (linear.positive->declared == CTOOL_FALSE || linear.positive->kind != ASM_SYMBOL_LABEL ||
            linear.positive->section == (asm_section_t *)0) {
            asm_fail(context, CTOOL_ERR_NOT_FOUND, CTOOL_ASM_DIAG_UNDEFINED_SYMBOL,
                     expression->line, expression->column,
                     "fixed data contains an unresolved symbol");
            return CTOOL_ERR_NOT_FOUND;
        }
        if (linear.constant > ASM_U64_MAX - (ctool_u64)linear.positive->section->load_address ||
            linear.constant + (ctool_u64)linear.positive->section->load_address >
                ASM_U64_MAX - linear.positive->value) {
            asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_EXPRESSION_OVERFLOW,
                     expression->line, expression->column, "fixed data label expression overflows");
            return CTOOL_ERR_OVERFLOW;
        }
        linear.constant +=
            (ctool_u64)linear.positive->section->load_address + linear.positive->value;
    }
    (void)statement;
    *value_out = linear.constant;
    return CTOOL_OK;
}

static ctool_status_t asm_fixed_patch_value(ctool_buffer_t *output, ctool_u32 offset,
                                            ctool_u8 width, ctool_u64 value) {
    if (width == 1u) {
        return ctool_buffer_patch_u8(output, offset, (ctool_u8)value);
    }
    if (width == 2u) {
        return ctool_buffer_patch_le16(output, offset, (ctool_u16)value);
    }
    if (width == 4u) {
        return ctool_buffer_patch_le32(output, offset, (ctool_u32)value);
    }
    if (width == 8u) {
        return ctool_buffer_patch_le64(output, offset, value);
    }
    return CTOOL_ERR_INTERNAL;
}

static ctool_status_t asm_fixed_emit_statements(asm_context_t *context, ctool_buffer_t *output) {
    asm_statement_t *statement = context->statements;
    while (statement != (asm_statement_t *)0) {
        ctool_status_t status = CTOOL_OK;
        context->active_path = statement->path;
        ctool_u32 output_offset = statement->section->output_offset + statement->offset;
        if (statement->kind == ASM_STATEMENT_INSTRUCTION) {
            ctool_x86_encoding_t encoding;
            ctool_u32 index;
            if (statement->section->type != CTOOL_ELF32_SHT_PROGBITS) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_SECTION, statement->line,
                         statement->column, "fixed image instruction is in a NOBITS section");
                return CTOOL_ERR_INPUT;
            }
            status = asm_encode_statement(context, statement, CTOOL_TRUE, &encoding);
            if (status == CTOOL_OK && (ctool_u32)encoding.size != statement->size) {
                asm_fail(context, CTOOL_ERR_INTERNAL, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                         statement->column, "fixed image instruction changed size after layout");
                status = CTOOL_ERR_INTERNAL;
            }
            for (index = 0u; status == CTOOL_OK && index < (ctool_u32)encoding.size; index++) {
                status =
                    ctool_buffer_patch_u8(output, output_offset + index, encoding.bytes[index]);
            }
        } else if (statement->kind == ASM_STATEMENT_DATA) {
            ctool_u32 repeat_index;
            ctool_u32 current = statement->offset;
            if (statement->section->type != CTOOL_ELF32_SHT_PROGBITS) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_SECTION, statement->line,
                         statement->column, "fixed initialized data is in a NOBITS section");
                return CTOOL_ERR_INPUT;
            }
            for (repeat_index = 0u;
                 status == CTOOL_OK && repeat_index < statement->as.data.repeat_count;
                 repeat_index++) {
                asm_data_value_t *data = statement->as.data.values;
                while (status == CTOOL_OK && data != (asm_data_value_t *)0) {
                    if (data->is_string == CTOOL_TRUE) {
                        ctool_u32 string_index = 0u;
                        while (status == CTOOL_OK && string_index < data->string.size) {
                            ctool_u8 byte;
                            status = asm_string_byte(data->string, &string_index, &byte);
                            if (status == CTOOL_OK) {
                                status = ctool_buffer_patch_u8(
                                    output, statement->section->output_offset + current, byte);
                                current++;
                            }
                        }
                    } else {
                        ctool_u64 value;
                        status = asm_fixed_data_value(context, data->expression, statement, current,
                                                      &value);
                        if (status == CTOOL_OK) {
                            status = asm_fixed_patch_value(
                                output, statement->section->output_offset + current,
                                statement->as.data.width, value);
                        }
                        current += (ctool_u32)statement->as.data.width;
                    }
                    data = data->next;
                }
            }
        } else if (statement->kind == ASM_STATEMENT_ALIGNMENT &&
                   statement->section->type == CTOOL_ELF32_SHT_PROGBITS) {
            ctool_u32 index;
            for (index = 0u; status == CTOOL_OK && index < statement->size; index++) {
                status = ctool_buffer_patch_u8(output, output_offset + index,
                                               statement->as.alignment.fill_value);
            }
        }
        if (status != CTOOL_OK) {
            if (context->failure_status == CTOOL_OK) {
                asm_fail(context, status, CTOOL_ASM_DIAG_OUTPUT, statement->line, statement->column,
                         "fixed image statement could not be emitted");
            }
            return status;
        }
        statement = statement->next;
    }
    return CTOOL_OK;
}

ctool_status_t asm_emit_fixed(asm_context_t *context, ctool_buffer_t *output,
                                     ctool_asm_result_t *result) {
    ctool_u32 code_file;
    ctool_u32 code_memory;
    ctool_u32 data_file;
    ctool_u32 data_memory;
    ctool_u32 total_file;
    ctool_u32 region_count = 0u;
    ctool_asm_region_t *regions;
    asm_section_t *section;
    ctool_status_t status =
        asm_fixed_layout_sections(context, &code_file, &code_memory, &data_file, &data_memory);
    if (status != CTOOL_OK) {
        return status;
    }
    if (code_file > ASM_U32_MAX - data_file) {
        asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, 0u, 0u,
                 "fixed image file size overflows");
        return CTOOL_ERR_OVERFLOW;
    }
    total_file = code_file + data_file;
    if (code_memory != 0u) {
        region_count++;
    }
    if (data_memory != 0u) {
        region_count++;
    }
    regions = (ctool_asm_region_t *)0;
    if (region_count != 0u) {
        status = ctool_arena_alloc_zero(ctool_job_arena(context->job), region_count,
                                        (ctool_u32)sizeof(*regions), (ctool_u32)sizeof(void *),
                                        (void **)&regions);
    }
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, 0u, 0u,
                 "fixed image region metadata exceeds the job limit");
        return status;
    }
    status = ctool_buffer_fill(output, 0u, total_file);
    if (status == CTOOL_OK) {
        status = asm_fixed_emit_statements(context, output);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    result->regions = regions;
    result->region_count = region_count;
    region_count = 0u;
    if (code_memory != 0u) {
        ctool_asm_region_t *region = &regions[region_count++];
        section = context->sections;
        while (section != (asm_section_t *)0 &&
               (section->size == 0u || asm_section_is_code(section) == CTOOL_FALSE)) {
            section = section->next;
        }
        region->name = section->name;
        region->address = context->request->as.fixed.code.base_address;
        region->output_offset = 0u;
        region->file_size = code_file;
        region->memory_size = code_memory;
        region->flags = section->flags;
    }
    if (data_memory != 0u) {
        ctool_asm_region_t *region = &regions[region_count];
        section = context->sections;
        while (section != (asm_section_t *)0 &&
               (section->size == 0u || asm_section_is_code(section) == CTOOL_TRUE)) {
            section = section->next;
        }
        region->name = section->name;
        region->address = context->request->as.fixed.data.base_address;
        region->output_offset = code_file;
        region->file_size = data_file;
        region->memory_size = data_memory;
        region->flags = section->flags;
    }
    return asm_select_entry(context, result);
}
