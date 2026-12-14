/**
 * @file cupiddis_render_code.cc
 * @brief Render decoded code and labels for CupidDis.
 *
 * Prints operands, data spans, and symbols alongside disassembled
 * instructions.
 */

#include "cupiddis_internal.h"

static ctool_status_t dis_render_register(ctool_text_sink_t output, ctool_x86_reg_t reg_value) {
    ctool_string_t name = ctool_x86_register_name(reg_value);
    return name.size == 0u ? dis_literal(output, "<reg>") : dis_string(output, name);
}

static const char *dis_memory_width(ctool_u16 width_bits) {
    switch (width_bits) {
        case 8u:
            return "byte ";
        case 16u:
            return "word ";
        case 32u:
            return "dword ";
        case 64u:
            return "qword ";
        case 80u:
            return "tword ";
        case 128u:
            return "oword ";
        default:
            return "";
    }
}

static ctool_status_t dis_render_memory(ctool_text_sink_t output,
                                        const ctool_x86_operand_t *operand,
                                        const ctool_elf32_object_t *object,
                                        const ctool_elf32_relocation_t *relocation) {
    const ctool_x86_memory_t *memory = &operand->as.memory;
    ctool_bool have_term = CTOOL_FALSE;
    ctool_status_t status = dis_literal(output, dis_memory_width(operand->width_bits));
    if (status == CTOOL_OK) {
        status = dis_literal(output, "[");
    }
    if (status == CTOOL_OK && memory->segment.class_id != CTOOL_X86_REG_NONE) {
        status = dis_render_register(output, memory->segment);
        if (status == CTOOL_OK) {
            status = dis_literal(output, ":");
        }
    }
    if (status == CTOOL_OK && memory->base.class_id != CTOOL_X86_REG_NONE) {
        status = dis_render_register(output, memory->base);
        have_term = CTOOL_TRUE;
    }
    if (status == CTOOL_OK && memory->index.class_id != CTOOL_X86_REG_NONE) {
        if (have_term == CTOOL_TRUE) {
            status = dis_literal(output, "+");
        }
        if (status == CTOOL_OK) {
            status = dis_render_register(output, memory->index);
        }
        if (status == CTOOL_OK && memory->scale > 1u) {
            status = dis_literal(output, "*");
            if (status == CTOOL_OK) {
                status = dis_decimal(output, (ctool_u32)memory->scale);
            }
        }
        have_term = CTOOL_TRUE;
    }
    if (status == CTOOL_OK && relocation != (const ctool_elf32_relocation_t *)0) {
        if (have_term == CTOOL_TRUE) {
            status = dis_literal(output, "+");
        }
        if (status == CTOOL_OK) {
            status = dis_render_symbol_addend(output, object,
                                              dis_symbol(object, relocation->symbol_file_index),
                                              relocation->addend_known, relocation->addend);
        }
        have_term = CTOOL_TRUE;
    } else if (status == CTOOL_OK && memory->displacement.kind == CTOOL_X86_VALUE_REFERENCE) {
        if (have_term == CTOOL_TRUE) {
            status = dis_literal(output, "+");
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "<reference>");
        }
        have_term = CTOOL_TRUE;
    } else if (status == CTOOL_OK &&
               (memory->displacement_bits != 0u || have_term == CTOOL_FALSE)) {
        if (have_term == CTOOL_FALSE) {
            status = dis_hex_value(output, memory->displacement.bits);
        } else {
            ctool_i32 displacement = dis_signed_bits(memory->displacement.bits);
            status = dis_literal(output, displacement < 0 ? "-" : "+");
            if (status == CTOOL_OK) {
                ctool_u32 magnitude = displacement < 0 ? (ctool_u32)(-(displacement + 1)) + 1u
                                                       : (ctool_u32)displacement;
                status = dis_hex_value(output, magnitude);
            }
        }
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, "]");
    }
    return status;
}

static const ctool_elf32_relocation_t *
dis_operand_relocation(const ctool_dis_report_t *report, const ctool_elf32_object_t *object,
                       ctool_u32 section_file_index, ctool_u32 logical_address,
                       ctool_u32 instruction_offset, const ctool_x86_decoded_t *decoded,
                       ctool_u32 operand_index) {
    ctool_u32 field_index;
    if (object->file_type == CTOOL_ELF32_ET_REL &&
        dis_section(object, section_file_index) == (const ctool_elf32_section_t *)0) {
        return (const ctool_elf32_relocation_t *)0;
    }
    for (field_index = 0u; field_index < decoded->encoding.field_count; field_index++) {
        const ctool_x86_field_t *field = &decoded->encoding.fields[field_index];
        ctool_u32 relocation_index;
        if ((ctool_u32)field->operand_index != operand_index) {
            continue;
        }
        relocation_index =
            dis_find_field_relocation(report, section_file_index, logical_address,
                                      instruction_offset, field, (const ctool_u8 *)0);
        if (relocation_index != DIS_U32_MAX) {
            return &object->relocations[relocation_index];
        }
    }
    return (const ctool_elf32_relocation_t *)0;
}

static ctool_status_t
dis_render_operand(ctool_text_sink_t output, const ctool_x86_operand_t *operand,
                   ctool_u32 logical_address, const ctool_dis_report_t *report,
                   const ctool_elf32_object_t *object, ctool_u32 section_file_index,
                   ctool_u32 instruction_offset, const ctool_x86_decoded_t *decoded,
                   ctool_u32 operand_index) {
    const ctool_elf32_relocation_t *relocation =
        object == (const ctool_elf32_object_t *)0
            ? (const ctool_elf32_relocation_t *)0
            : dis_operand_relocation(report, object, section_file_index, logical_address,
                                     instruction_offset, decoded, operand_index);
    if (relocation != (const ctool_elf32_relocation_t *)0 &&
        operand->kind != CTOOL_X86_OPERAND_MEMORY) {
        return dis_render_symbol_addend(output, object,
                                        dis_symbol(object, relocation->symbol_file_index),
                                        relocation->addend_known, relocation->addend);
    }
    switch (operand->kind) {
        case CTOOL_X86_OPERAND_REGISTER:
            return dis_render_register(output, operand->as.reg);
        case CTOOL_X86_OPERAND_IMMEDIATE:
            if (operand->as.value.kind == CTOOL_X86_VALUE_REFERENCE) {
                return dis_literal(output, "<reference>");
            }
            return dis_hex_value(output, operand->as.value.bits);
        case CTOOL_X86_OPERAND_RELATIVE:
            if (operand->as.value.kind == CTOOL_X86_VALUE_REFERENCE) {
                return dis_literal(output, "<reference>");
            }
            {
                return dis_hex_u32(output, dis_relative_target(logical_address, decoded, operand));
            }
        case CTOOL_X86_OPERAND_MEMORY:
            return dis_render_memory(output, operand, object, relocation);
        case CTOOL_X86_OPERAND_FAR_POINTER: {
            ctool_status_t status = dis_hex_value(output, operand->as.far_pointer.segment.bits);
            if (status == CTOOL_OK) {
                status = dis_literal(output, ":");
            }
            if (status == CTOOL_OK) {
                status = dis_hex_value(output, operand->as.far_pointer.offset.bits);
            }
            return status;
        }
        case CTOOL_X86_OPERAND_NONE:
        default:
            return dis_literal(output, "<operand>");
    }
}

static ctool_status_t dis_render_data_bytes(ctool_text_sink_t output,
                                            const ctool_x86_decoded_t *decoded) {
    ctool_u32 index;
    ctool_status_t status = dis_literal(output, "db ");
    for (index = 0u; status == CTOOL_OK && index < decoded->encoding.size; index++) {
        if (index != 0u) {
            status = dis_literal(output, ", ");
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "0x");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_fixed(output, (ctool_u32)decoded->encoding.bytes[index], 2u);
        }
    }
    return status;
}

static ctool_status_t dis_render_instruction(ctool_text_sink_t output, ctool_u32 logical_address,
                                             ctool_u32 instruction_offset,
                                             const ctool_x86_decoded_t *decoded,
                                             const ctool_dis_report_t *report,
                                             const ctool_elf32_object_t *object,
                                             ctool_u32 section_file_index) {
    ctool_u32 index;
    ctool_status_t status = dis_hex_fixed(output, logical_address, 8u);
    if (status == CTOOL_OK) {
        status = dis_literal(output, ":  ");
    }
    for (index = 0u; status == CTOOL_OK && index < decoded->encoding.size; index++) {
        status = dis_hex_fixed(output, (ctool_u32)decoded->encoding.bytes[index], 2u);
        if (status == CTOOL_OK) {
            status = dis_space(output);
        }
    }
    if (status == CTOOL_OK) {
        status = dis_space(output);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (decoded->kind != CTOOL_X86_DECODE_KNOWN) {
        status = dis_render_data_bytes(output, decoded);
    } else {
        ctool_string_t mnemonic = ctool_x86_mnemonic_name(decoded->instruction.mnemonic);
        if ((decoded->instruction.prefixes & CTOOL_X86_PREFIX_LOCK) != 0u) {
            status = dis_literal(output, "lock ");
        }
        if (status == CTOOL_OK && (decoded->instruction.prefixes & CTOOL_X86_PREFIX_REP) != 0u) {
            status = dis_literal(output, "rep ");
        }
        if (status == CTOOL_OK && (decoded->instruction.prefixes & CTOOL_X86_PREFIX_REPNE) != 0u) {
            status = dis_literal(output, "repne ");
        }
        if (status == CTOOL_OK) {
            status = mnemonic.size == 0u ? dis_literal(output, "<unknown>")
                                         : dis_string(output, mnemonic);
        }
        if (status == CTOOL_OK && decoded->instruction.operand_count != 0u) {
            status = dis_space(output);
        }
        for (index = 0u; status == CTOOL_OK && index < decoded->instruction.operand_count;
             index++) {
            if (index != 0u) {
                status = dis_literal(output, ", ");
            }
            if (status == CTOOL_OK) {
                status = dis_render_operand(output, &decoded->instruction.operands[index],
                                            logical_address, report, object, section_file_index,
                                            instruction_offset, decoded, index);
            }
        }
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, "\n");
    }
    return status;
}

static ctool_status_t dis_render_raw_labels(const ctool_dis_report_t *report, ctool_u32 address,
                                            ctool_u32 *cursor, ctool_text_sink_t output) {
    ctool_status_t status = CTOOL_OK;
    while (*cursor < report->raw_label_order_count &&
           report->labels[report->raw_label_order[*cursor]].address < address) {
        (*cursor)++;
    }
    while (status == CTOOL_OK && *cursor < report->raw_label_order_count &&
           report->labels[report->raw_label_order[*cursor]].address == address) {
        const ctool_dis_label_t *label = &report->labels[report->raw_label_order[*cursor]];
        status = dis_hex_fixed(output, address, 8u);
        if (status == CTOOL_OK) {
            status = dis_literal(output, " <");
        }
        if (status == CTOOL_OK) {
            status = dis_string(output, label->name);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, ">:\n");
        }
        (*cursor)++;
    }
    return status;
}

ctool_u32 dis_symbol_address(const ctool_elf32_object_t *object,
                                    const ctool_elf32_symbol_t *symbol) {
    if (symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED) {
        return symbol->value;
    }
    if (object->file_type == CTOOL_ELF32_ET_REL) {
        const ctool_elf32_section_t *section = dis_section(object, symbol->section_file_index);
        return section == (const ctool_elf32_section_t *)0 ? symbol->value
                                                           : section->address + symbol->value;
    }
    return symbol->value;
}

static ctool_status_t dis_render_elf_labels(const ctool_dis_report_t *report,
                                            ctool_u32 section_file_index, ctool_u32 address,
                                            ctool_bool section_specific, ctool_u32 *cursor,
                                            ctool_text_sink_t output) {
    const ctool_elf32_object_t *object = &report->elf32;
    ctool_status_t status = CTOOL_OK;
    while (*cursor < report->function_order_count) {
        const ctool_elf32_symbol_t *symbol = &object->symbols[report->function_order[*cursor]];
        if (section_specific == CTOOL_TRUE && symbol->section_file_index < section_file_index) {
            (*cursor)++;
        } else if (section_specific == CTOOL_TRUE &&
                   symbol->section_file_index > section_file_index) {
            return status;
        } else if (dis_symbol_address(object, symbol) < address) {
            (*cursor)++;
        } else {
            break;
        }
    }
    while (status == CTOOL_OK && *cursor < report->function_order_count) {
        const ctool_elf32_symbol_t *symbol = &object->symbols[report->function_order[*cursor]];
        if ((section_specific == CTOOL_TRUE && symbol->section_file_index != section_file_index) ||
            dis_symbol_address(object, symbol) != address) {
            break;
        }
        status = dis_hex_fixed(output, address, 8u);
        if (status == CTOOL_OK) {
            status = dis_literal(output, " <");
        }
        if (status == CTOOL_OK) {
            status = dis_string(output, symbol->name);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, ">:\n");
        }
        (*cursor)++;
    }
    return status;
}

static ctool_status_t dis_render_region(ctool_job_t *job, const ctool_dis_report_t *report,
                                        ctool_bytes_t bytes, ctool_u32 base_address,
                                        ctool_x86_mode_t mode, const ctool_elf32_object_t *object,
                                        ctool_u32 section_file_index, ctool_bool section_specific,
                                        ctool_u32 *label_cursor, ctool_text_sink_t output) {
    ctool_u32 offset = 0u;
    ctool_status_t status = CTOOL_OK;
    if (bytes.size == 0u) {
        return CTOOL_OK;
    }
    while (status == CTOOL_OK && offset < bytes.size) {
        ctool_x86_decoded_t decoded;
        ctool_u32 address = base_address + offset;
        if (object == (const ctool_elf32_object_t *)0) {
            status = dis_render_raw_labels(report, address, label_cursor, output);
        } else {
            status = dis_render_elf_labels(report, section_file_index, address, section_specific,
                                           label_cursor, output);
        }
        if (status == CTOOL_OK) {
            status = ctool_x86_decode(job, mode, bytes, offset, &decoded);
        }
        if (status != CTOOL_OK) {
            break;
        }
        if (decoded.kind == CTOOL_X86_DECODE_TRUNCATED) {
            decoded.consumed = decoded.encoding.size;
        }
        if (decoded.consumed == 0u || decoded.consumed > bytes.size - offset) {
            return CTOOL_ERR_INTERNAL;
        }
        status = dis_render_instruction(output, address, offset, &decoded, report, object,
                                        section_file_index);
        offset += (ctool_u32)decoded.consumed;
    }
    return status;
}

static ctool_status_t dis_render_raw_data_region(const ctool_dis_report_t *report,
                                                 ctool_bytes_t bytes, ctool_u32 base_address,
                                                 ctool_u32 *label_cursor,
                                                 ctool_text_sink_t output) {
    ctool_u32 offset = 0u;
    ctool_status_t status = CTOOL_OK;
    while (status == CTOOL_OK && offset < bytes.size) {
        ctool_x86_decoded_t decoded;
        ctool_u32 address = base_address + offset;
        ctool_u32 remaining = bytes.size - offset;
        ctool_u32 row_size = remaining < CTOOL_X86_MAX_INSTRUCTION_BYTES
                                 ? remaining
                                 : CTOOL_X86_MAX_INSTRUCTION_BYTES;
        ctool_u32 index;
        status = dis_render_raw_labels(report, address, label_cursor, output);
        if (status != CTOOL_OK) {
            break;
        }
        if (*label_cursor < report->raw_label_order_count) {
            ctool_u32 next_address = report->labels[report->raw_label_order[*label_cursor]].address;
            if (next_address > address && next_address - address < row_size) {
                row_size = next_address - address;
            }
        }
        for (index = 0u; index < (ctool_u32)sizeof(decoded); index++) {
            ((ctool_u8 *)(void *)&decoded)[index] = 0u;
        }
        decoded.kind = CTOOL_X86_DECODE_UNKNOWN;
        decoded.encoding.size = (ctool_u8)row_size;
        for (index = 0u; index < row_size; index++) {
            decoded.encoding.bytes[index] = bytes.data[offset + index];
        }
        status = dis_render_instruction(output, address, offset, &decoded, report,
                                        (const ctool_elf32_object_t *)0, 0u);
        offset += row_size;
    }
    return status;
}

static ctool_u32 dis_function_lower_bound(const ctool_dis_report_t *report, ctool_u32 address) {
    ctool_u32 first = 0u;
    ctool_u32 last = report->function_order_count;
    while (first < last) {
        ctool_u32 middle = first + (last - first) / 2u;
        const ctool_elf32_symbol_t *symbol = &report->elf32.symbols[report->function_order[middle]];
        if (dis_symbol_address(&report->elf32, symbol) < address) {
            first = middle + 1u;
        } else {
            last = middle;
        }
    }
    return first;
}

ctool_status_t dis_render_disassembly(ctool_job_t *job, const ctool_dis_report_t *report,
                                             ctool_text_sink_t output) {
    ctool_status_t status;
    ctool_u32 index;
    ctool_u32 label_cursor = 0u;
    if (report->input == CTOOL_DIS_INPUT_RAW) {
        status = dis_literal(output, "[disassembly raw]\n");
        if (status == CTOOL_OK && report->mode != CTOOL_DIS_RAW_RANGE_MAP) {
            status = dis_render_region(job, report, report->source->contents, report->base_address,
                                       report->mode, (const ctool_elf32_object_t *)0, 0u,
                                       CTOOL_FALSE, &label_cursor, output);
        }
        for (index = 0u; status == CTOOL_OK && report->mode == CTOOL_DIS_RAW_RANGE_MAP &&
                         index < report->raw_range_count;
             index++) {
            ctool_u32 first = report->raw_ranges[index].offset;
            ctool_u32 last = index + 1u < report->raw_range_count
                                 ? report->raw_ranges[index + 1u].offset
                                 : report->source->contents.size;
            ctool_bytes_t bytes = ctool_bytes(report->source->contents.data + first, last - first);
            if (report->raw_ranges[index].kind == CTOOL_DIS_RAW_RANGE_DATA) {
                status = dis_render_raw_data_region(report, bytes, report->base_address + first,
                                                    &label_cursor, output);
            } else {
                status = dis_render_region(job, report, bytes, report->base_address + first,
                                           dis_raw_range_mode(report->raw_ranges[index].kind),
                                           (const ctool_elf32_object_t *)0, 0u, CTOOL_FALSE,
                                           &label_cursor, output);
            }
        }
        return status;
    }
    if (report->input == CTOOL_DIS_INPUT_PE32) {
        status = CTOOL_OK;
        for (index = 0u; status == CTOOL_OK && index < report->pe32.section_count; index++) {
            const ctool_pe32_section_t *section = &report->pe32.sections[index];
            if ((section->characteristics & CTOOL_PE32_SCN_EXECUTE) == 0u ||
                section->contents.size == 0u) {
                continue;
            }
            status = dis_literal(output, "[disassembly ");
            if (status == CTOOL_OK) {
                status = dis_string(output, section->name);
            }
            if (status == CTOOL_OK) {
                status = dis_literal(output, "]\n");
            }
            if (status == CTOOL_OK) {
                label_cursor = 0u;
                status = dis_render_region(job, report, section->contents,
                                           report->pe32.image_base + section->virtual_address,
                                           report->mode, (const ctool_elf32_object_t *)0, 0u,
                                           CTOOL_FALSE, &label_cursor, output);
            }
        }
        return status;
    }
    if (report->elf32.file_type == CTOOL_ELF32_ET_EXEC) {
        status = CTOOL_OK;
        for (index = 0u; status == CTOOL_OK && index < report->elf32.program_header_count;
             index++) {
            const ctool_elf32_program_header_t *program = &report->elf32.program_headers[index];
            if (program->type != CTOOL_ELF32_PT_LOAD || (program->flags & CTOOL_ELF32_PF_X) == 0u ||
                program->contents.size == 0u) {
                continue;
            }
            status = dis_literal(output, "[disassembly LOAD#");
            if (status == CTOOL_OK) {
                status = dis_decimal(output, program->file_index);
            }
            if (status == CTOOL_OK) {
                status = dis_literal(output, "]\n");
            }
            if (status == CTOOL_OK) {
                label_cursor = dis_function_lower_bound(report, program->virtual_address);
                status = dis_render_region(job, report, program->contents, program->virtual_address,
                                           report->mode, &report->elf32, 0u, CTOOL_FALSE,
                                           &label_cursor, output);
            }
        }
        return status;
    }
    status = CTOOL_OK;
    for (index = 0u; status == CTOOL_OK && index < report->elf32.section_count; index++) {
        const ctool_elf32_section_t *section = &report->elf32.sections[index];
        if (section->type != CTOOL_ELF32_SHT_PROGBITS ||
            (section->flags & CTOOL_ELF32_SHF_EXECINSTR) == 0u || section->contents.size == 0u) {
            continue;
        }
        status = dis_literal(output, "[disassembly ");
        if (status == CTOOL_OK) {
            status = section->name.size == 0u ? dis_literal(output, "<section>")
                                              : dis_string(output, section->name);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "]\n");
        }
        if (status == CTOOL_OK) {
            status = dis_render_region(job, report, section->contents, section->address,
                                       report->mode, &report->elf32, section->file_index,
                                       CTOOL_TRUE, &label_cursor, output);
        }
    }
    return status;
}
