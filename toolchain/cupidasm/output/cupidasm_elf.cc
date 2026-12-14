/**
 * @file cupidasm_elf.cc
 * @brief Write relocatable i386 ELF output for CupidASM.
 *
 * Builds the sections, symbol table, and relocations for the assembled
 * statements.
 */

#include "cupidasm_internal.h"

static ctool_status_t asm_object_counts(asm_context_t *context, ctool_u32 *symbol_count_out,
                                        ctool_u32 *relocation_capacity_out) {
    asm_symbol_t *symbol = context->symbols;
    asm_statement_t *statement = context->statements;
    ctool_u32 symbol_count = 0u;
    ctool_u32 relocation_capacity = 0u;
    while (symbol != (asm_symbol_t *)0) {
        context->active_path = symbol->path;
        if (symbol->kind != ASM_SYMBOL_CONSTANT) {
            if (symbol_count == ASM_U32_MAX) {
                return CTOOL_ERR_OVERFLOW;
            }
            symbol_count++;
        }
        symbol = symbol->next;
    }
    while (statement != (asm_statement_t *)0) {
        ctool_u32 addition = 0u;
        if (statement->kind == ASM_STATEMENT_INSTRUCTION) {
            addition = CTOOL_X86_MAX_FIELDS;
        } else if (statement->kind == ASM_STATEMENT_DATA) {
            ctool_u64 count = (ctool_u64)statement->as.data.repeat_count *
                              (ctool_u64)statement->as.data.value_count;
            if (count > (ctool_u64)ASM_U32_MAX) {
                return CTOOL_ERR_OVERFLOW;
            }
            addition = (ctool_u32)count;
        }
        if (relocation_capacity > ASM_U32_MAX - addition) {
            return CTOOL_ERR_OVERFLOW;
        }
        relocation_capacity += addition;
        statement = statement->next;
    }
    *symbol_count_out = symbol_count;
    *relocation_capacity_out = relocation_capacity;
    return CTOOL_OK;
}

static ctool_status_t asm_object_prepare_sections(asm_context_t *context,
                                                  ctool_elf32_section_spec_t **specs_out) {
    ctool_elf32_section_spec_t *specs;
    asm_section_t *section = context->sections;
    ctool_status_t status = ctool_arena_alloc_zero(
        ctool_job_arena(context->job), context->section_count, (ctool_u32)sizeof(*specs),
        (ctool_u32)sizeof(void *), (void **)&specs);
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, 0u, 0u,
                 "CupidASM object section table exceeds the job limit");
        return status;
    }
    while (section != (asm_section_t *)0) {
        ctool_elf32_section_spec_t *spec = &specs[section->index];
        spec->name = section->name;
        spec->type = section->type;
        spec->flags = section->flags;
        spec->alignment = section->alignment;
        spec->entry_size = 0u;
        spec->size = section->size;
        if (section->type == CTOOL_ELF32_SHT_PROGBITS && section->size != 0u) {
            status = ctool_arena_alloc_zero(ctool_job_arena(context->job), section->size, 1u, 1u,
                                            (void **)&section->contents);
            if (status != CTOOL_OK) {
                asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, 0u, 0u,
                         "CupidASM object section contents exceed the job limit");
                return status;
            }
            spec->contents = ctool_bytes(section->contents, section->size);
        } else {
            section->contents = (ctool_u8 *)0;
            spec->contents = ctool_bytes((const void *)0, 0u);
        }
        section = section->next;
    }
    *specs_out = specs;
    return CTOOL_OK;
}

static ctool_status_t asm_object_prepare_symbols(asm_context_t *context, ctool_u32 symbol_count,
                                                 ctool_elf32_symbol_spec_t **specs_out) {
    ctool_elf32_symbol_spec_t *specs = (ctool_elf32_symbol_spec_t *)0;
    asm_symbol_t *symbol = context->symbols;
    ctool_u32 index = 0u;
    ctool_status_t status = CTOOL_OK;
    if (symbol_count != 0u) {
        status = ctool_arena_alloc_zero(ctool_job_arena(context->job), symbol_count,
                                        (ctool_u32)sizeof(*specs), (ctool_u32)sizeof(void *),
                                        (void **)&specs);
    }
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, 0u, 0u,
                 "CupidASM object symbol table exceeds the job limit");
        return status;
    }
    while (symbol != (asm_symbol_t *)0) {
        context->active_path = symbol->path;
        if (symbol->kind != ASM_SYMBOL_CONSTANT) {
            ctool_elf32_symbol_spec_t *spec = &specs[index];
            if (symbol->declared == CTOOL_FALSE && symbol->external == CTOOL_FALSE &&
                context->request->allow_implicit_externs == CTOOL_FALSE) {
                asm_fail(context, CTOOL_ERR_NOT_FOUND, CTOOL_ASM_DIAG_UNDEFINED_SYMBOL, 0u, 0u,
                         "undefined Cupid ASM object symbol");
                return CTOOL_ERR_NOT_FOUND;
            }
            if (symbol->declared == CTOOL_FALSE) {
                symbol->external = CTOOL_TRUE;
                symbol->global = CTOOL_TRUE;
            }
            symbol->object_index = index;
            spec->name = symbol->name;
            spec->binding =
                symbol->global == CTOOL_TRUE ? CTOOL_ELF32_BIND_GLOBAL : CTOOL_ELF32_BIND_LOCAL;
            spec->type = symbol->function == CTOOL_TRUE ? CTOOL_ELF32_SYMBOL_FUNCTION
                                                        : CTOOL_ELF32_SYMBOL_NOTYPE;
            spec->visibility = CTOOL_ELF32_VIS_DEFAULT;
            spec->section = CTOOL_ELF32_NO_SECTION;
            spec->size = 0u;
            spec->alignment = 0u;
            if (symbol->external == CTOOL_TRUE) {
                spec->placement = CTOOL_ELF32_SYMBOL_UNDEFINED;
                spec->value = 0u;
            } else if (symbol->kind == ASM_SYMBOL_LABEL) {
                spec->placement = CTOOL_ELF32_SYMBOL_DEFINED;
                spec->section = symbol->section->index;
                spec->value = (ctool_u32)symbol->value;
            } else {
                ctool_u64 value;
                asm_expr_t wrapper;
                wrapper.kind = ASM_EXPR_SYMBOL;
                wrapper.line = 0u;
                wrapper.column = 0u;
                wrapper.as.symbol = symbol;
                status = asm_evaluate_symbol(context, &wrapper, 0u, CTOOL_TRUE, &value);
                if (status != CTOOL_OK || value > (ctool_u64)ASM_U32_MAX) {
                    if (status == CTOOL_OK) {
                        asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_EXPRESSION_OVERFLOW,
                                 0u, 0u, "absolute object symbol exceeds 32-bit range");
                        status = CTOOL_ERR_OVERFLOW;
                    }
                    return status;
                }
                spec->placement = CTOOL_ELF32_SYMBOL_ABSOLUTE;
                spec->value = (ctool_u32)value;
            }
            index++;
        }
        symbol = symbol->next;
    }
    *specs_out = specs;
    return CTOOL_OK;
}

static ctool_status_t
asm_object_add_relocation(asm_context_t *context, ctool_elf32_relocation_spec_t *relocations,
                          ctool_u32 capacity, ctool_u32 *count, const asm_section_t *section,
                          ctool_u32 offset, ctool_u32 symbol, ctool_elf32_relocation_type_t type,
                          ctool_i32 addend, ctool_u32 line, ctool_u32 column) {
    ctool_elf32_relocation_spec_t *relocation;
    if (*count == capacity) {
        asm_fail(context, CTOOL_ERR_INTERNAL, CTOOL_ASM_DIAG_RELOCATION, line, column,
                 "CupidASM relocation capacity was exhausted");
        return CTOOL_ERR_INTERNAL;
    }
    relocation = &relocations[*count];
    relocation->target_section = section->index;
    relocation->offset = offset;
    relocation->symbol = symbol;
    relocation->type = type;
    relocation->addend = addend;
    (*count)++;
    return CTOOL_OK;
}

static void asm_put_section_value(ctool_u8 *destination, ctool_u8 width, ctool_u64 value) {
    ctool_u8 index;
    for (index = 0u; index < width; index++) {
        destination[index] = (ctool_u8)(value >> ((ctool_u32)index * 8u));
    }
}

static ctool_status_t asm_object_emit_statements(asm_context_t *context,
                                                 ctool_elf32_relocation_spec_t *relocations,
                                                 ctool_u32 relocation_capacity,
                                                 ctool_u32 *relocation_count_out) {
    asm_statement_t *statement = context->statements;
    ctool_u32 relocation_count = 0u;
    while (statement != (asm_statement_t *)0) {
        ctool_status_t status = CTOOL_OK;
        context->active_path = statement->path;
        if (statement->kind == ASM_STATEMENT_INSTRUCTION) {
            ctool_x86_encoding_t encoding;
            ctool_u32 index;
            status = asm_encode_statement(context, statement, CTOOL_TRUE, &encoding);
            if (status == CTOOL_OK && (ctool_u32)encoding.size != statement->size) {
                asm_fail(context, CTOOL_ERR_INTERNAL, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                         statement->column, "object instruction changed size after layout");
                status = CTOOL_ERR_INTERNAL;
            }
            if (status == CTOOL_OK && statement->section->type != CTOOL_ELF32_SHT_PROGBITS) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_SECTION, statement->line,
                         statement->column, "instructions cannot be emitted into a NOBITS section");
                status = CTOOL_ERR_INPUT;
            }
            if (status == CTOOL_OK &&
                (statement->section->size < (ctool_u32)encoding.size ||
                 statement->offset > statement->section->size - (ctool_u32)encoding.size)) {
                status = CTOOL_ERR_INTERNAL;
            }
            for (index = 0u; status == CTOOL_OK && index < (ctool_u32)encoding.size; index++) {
                statement->section->contents[statement->offset + index] = encoding.bytes[index];
            }
            for (index = 0u; status == CTOOL_OK && index < (ctool_u32)encoding.field_count;
                 index++) {
                const ctool_x86_field_t *field = &encoding.fields[index];
                ctool_elf32_relocation_type_t type;
                if (field->relocation == CTOOL_X86_RELOC_NONE) {
                    continue;
                }
                if (field->byte_width != 4u) {
                    asm_fail(context, CTOOL_ERR_UNSUPPORTED, CTOOL_ASM_DIAG_RELOCATION,
                             statement->line, statement->column,
                             "ELF32 object references require a four-byte field");
                    status = CTOOL_ERR_UNSUPPORTED;
                    break;
                }
                type = field->relocation == CTOOL_X86_RELOC_PC_RELATIVE ? CTOOL_ELF32_R_386_PC32
                                                                        : CTOOL_ELF32_R_386_32;
                status = asm_object_add_relocation(
                    context, relocations, relocation_capacity, &relocation_count,
                    statement->section, statement->offset + (ctool_u32)field->byte_offset,
                    field->reference, type, field->encoded_addend, statement->line,
                    statement->column);
            }
        } else if (statement->kind == ASM_STATEMENT_DATA) {
            ctool_u32 repeat_index;
            ctool_u32 offset = statement->offset;
            if (statement->section->type != CTOOL_ELF32_SHT_PROGBITS) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_SECTION, statement->line,
                         statement->column,
                         "initialized data cannot be emitted into a NOBITS section");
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
                                statement->section->contents[offset] = byte;
                                offset++;
                            }
                        }
                    } else {
                        asm_linear_expression_t linear;
                        status =
                            asm_linearize_expression(context, data->expression, offset, &linear);
                        if (status == CTOOL_OK && linear.negative != (asm_symbol_t *)0) {
                            asm_fail(context, CTOOL_ERR_INPUT,
                                     CTOOL_ASM_DIAG_NON_RELOCATABLE_EXPRESSION,
                                     data->expression->line, data->expression->column,
                                     "data expression has an unresolved negative symbol");
                            status = CTOOL_ERR_INPUT;
                        }
                        if (status == CTOOL_OK && linear.positive != (asm_symbol_t *)0 &&
                            statement->as.data.width != 4u) {
                            asm_fail(context, CTOOL_ERR_UNSUPPORTED, CTOOL_ASM_DIAG_RELOCATION,
                                     data->expression->line, data->expression->column,
                                     "ELF32 data references require DD width");
                            status = CTOOL_ERR_UNSUPPORTED;
                        }
                        if (status == CTOOL_OK) {
                            asm_put_section_value(statement->section->contents + offset,
                                                  statement->as.data.width, linear.constant);
                            if (linear.positive != (asm_symbol_t *)0) {
                                status = asm_object_add_relocation(
                                    context, relocations, relocation_capacity, &relocation_count,
                                    statement->section, offset, linear.positive->object_index,
                                    CTOOL_ELF32_R_386_32,
                                    asm_i32_from_bits((ctool_u32)linear.constant),
                                    data->expression->line, data->expression->column);
                            }
                        }
                        offset += (ctool_u32)statement->as.data.width;
                    }
                    data = data->next;
                }
            }
        } else if (statement->kind == ASM_STATEMENT_ALIGNMENT &&
                   statement->section->type == CTOOL_ELF32_SHT_PROGBITS) {
            ctool_u32 index;
            if (statement->offset > statement->section->size ||
                statement->size > statement->section->size - statement->offset) {
                status = CTOOL_ERR_INTERNAL;
            }
            for (index = 0u; status == CTOOL_OK && index < statement->size; index++) {
                statement->section->contents[statement->offset + index] =
                    statement->as.alignment.fill_value;
            }
        }
        if (status != CTOOL_OK) {
            if (context->failure_status == CTOOL_OK) {
                asm_fail(context, status, CTOOL_ASM_DIAG_ENCODING, statement->line,
                         statement->column, "object statement could not be encoded");
            }
            return status;
        }
        statement = statement->next;
    }
    *relocation_count_out = relocation_count;
    return CTOOL_OK;
}

ctool_status_t asm_emit_object(asm_context_t *context, ctool_buffer_t *output,
                                      ctool_asm_result_t *result) {
    ctool_elf32_section_spec_t *sections;
    ctool_elf32_symbol_spec_t *symbols;
    ctool_elf32_relocation_spec_t *relocations = (ctool_elf32_relocation_spec_t *)0;
    ctool_elf32_object_spec_t object;
    ctool_u32 symbol_count;
    ctool_u32 relocation_capacity;
    ctool_u32 relocation_count = 0u;
    ctool_status_t status = asm_select_entry(context, result);
    if (status == CTOOL_OK) {
        status = asm_object_counts(context, &symbol_count, &relocation_capacity);
    }
    if (status == CTOOL_OK) {
        status = asm_object_prepare_sections(context, &sections);
    }
    if (status == CTOOL_OK) {
        status = asm_object_prepare_symbols(context, symbol_count, &symbols);
    }
    if (status == CTOOL_OK && relocation_capacity != 0u) {
        status = ctool_arena_alloc_zero(ctool_job_arena(context->job), relocation_capacity,
                                        (ctool_u32)sizeof(*relocations), (ctool_u32)sizeof(void *),
                                        (void **)&relocations);
        if (status != CTOOL_OK) {
            asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, 0u, 0u,
                     "CupidASM relocation table exceeds the job limit");
        }
    }
    if (status == CTOOL_OK) {
        status = asm_object_emit_statements(context, relocations, relocation_capacity,
                                            &relocation_count);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    object.sections = sections;
    object.section_count = context->section_count;
    object.symbols = symbols;
    object.symbol_count = symbol_count;
    object.relocations = relocations;
    object.relocation_count = relocation_count;
    return ctool_elf32_write(context->job, &object, output);
}
