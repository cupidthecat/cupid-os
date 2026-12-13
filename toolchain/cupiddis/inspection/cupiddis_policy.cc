/**
 * @file cupiddis_policy.cc
 * @brief Check decoded code and relocations in CupidDis.
 *
 * Checks instruction boundaries, relocation ownership, and local
 * control transfers in relocatable and linked ELF32 inputs.
 */

#include "cupiddis_internal.h"

static ctool_bool dis_field_accepts_relocation(const ctool_x86_field_t *field,
                                               const ctool_elf32_relocation_t *relocation) {
    if (field->byte_width != 4u) {
        return CTOOL_FALSE;
    }
    if (relocation->type == CTOOL_ELF32_R_386_PC32) {
        return field->kind == CTOOL_X86_FIELD_RELATIVE ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (relocation->type == CTOOL_ELF32_R_386_32) {
        return field->kind != CTOOL_X86_FIELD_RELATIVE ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return CTOOL_FALSE;
}

static ctool_u32 dis_relocation_site_lower_bound(const ctool_dis_report_t *report,
                                                 ctool_u32 section_file_index, ctool_u32 site) {
    const ctool_elf32_object_t *object = &report->elf32;
    ctool_u32 first = 0u;
    ctool_u32 last = report->relocation_site_order_count;
    while (first < last) {
        ctool_u32 middle = first + (last - first) / 2u;
        const ctool_elf32_relocation_t *relocation =
            &object->relocations[report->relocation_site_order[middle]];
        if ((object->file_type == CTOOL_ELF32_ET_EXEC && relocation->offset < site) ||
            (object->file_type == CTOOL_ELF32_ET_REL &&
             (relocation->target_section_file_index < section_file_index ||
              (relocation->target_section_file_index == section_file_index &&
               relocation->offset < site)))) {
            first = middle + 1u;
        } else {
            last = middle;
        }
    }
    return first;
}

ctool_u32 dis_find_field_relocation(const ctool_dis_report_t *report,
                                           ctool_u32 section_file_index, ctool_u32 logical_address,
                                           ctool_u32 instruction_offset,
                                           const ctool_x86_field_t *field,
                                           const ctool_u8 *relocation_claimed) {
    const ctool_elf32_object_t *object = &report->elf32;
    ctool_u32 first;
    ctool_u32 site;
    if (object->file_type == CTOOL_ELF32_ET_EXEC) {
        if (logical_address > DIS_U32_MAX - (ctool_u32)field->byte_offset) {
            return DIS_U32_MAX;
        }
        site = logical_address + (ctool_u32)field->byte_offset;
    } else {
        if (object->file_type != CTOOL_ELF32_ET_REL ||
            section_file_index >= object->section_count ||
            instruction_offset > DIS_U32_MAX - (ctool_u32)field->byte_offset) {
            return DIS_U32_MAX;
        }
        site = instruction_offset + (ctool_u32)field->byte_offset;
    }
    first = dis_relocation_site_lower_bound(report, section_file_index, site);
    while (first < report->relocation_site_order_count) {
        ctool_u32 relocation_index = report->relocation_site_order[first];
        const ctool_elf32_relocation_t *relocation = &object->relocations[relocation_index];
        if (relocation->offset != site ||
            (object->file_type == CTOOL_ELF32_ET_REL &&
             relocation->target_section_file_index != section_file_index)) {
            break;
        }
        if ((relocation_claimed == (const ctool_u8 *)0 ||
             relocation_claimed[relocation_index] == 0u) &&
            dis_field_accepts_relocation(field, relocation) == CTOOL_TRUE) {
            return relocation_index;
        }
        first++;
    }
    return DIS_U32_MAX;
}

static ctool_bool dis_field_has_relocation(const ctool_dis_report_t *report,
                                           ctool_u32 section_file_index,
                                           ctool_u32 instruction_offset,
                                           const ctool_x86_field_t *field) {
    const ctool_elf32_object_t *object = &report->elf32;
    ctool_u32 first;
    ctool_u32 site;
    if (object->file_type != CTOOL_ELF32_ET_REL ||
        instruction_offset > DIS_U32_MAX - (ctool_u32)field->byte_offset) {
        return CTOOL_FALSE;
    }
    site = instruction_offset + (ctool_u32)field->byte_offset;
    first = dis_relocation_site_lower_bound(report, section_file_index, site);
    if (first < report->relocation_site_order_count) {
        const ctool_elf32_relocation_t *relocation =
            &object->relocations[report->relocation_site_order[first]];
        if (relocation->target_section_file_index == section_file_index &&
            relocation->offset == site) {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

static ctool_u32 dis_find_owned_field_relocation(dis_relocation_ownership_t *ownership,
                                                 ctool_u32 instruction_offset,
                                                 const ctool_x86_field_t *field) {
    const ctool_dis_report_t *report = ownership->report;
    const ctool_elf32_object_t *object = &report->elf32;
    ctool_u32 first;
    ctool_u32 claimed;
    ctool_u32 site;
    if (instruction_offset > DIS_U32_MAX - (ctool_u32)field->byte_offset) {
        return DIS_U32_MAX;
    }
    site = instruction_offset + (ctool_u32)field->byte_offset;
    first = dis_relocation_site_lower_bound(report, ownership->section_file_index, site);
    while (first < report->relocation_site_order_count) {
        ctool_u32 relocation_index = report->relocation_site_order[first];
        const ctool_elf32_relocation_t *relocation = &object->relocations[relocation_index];
        ctool_bool already_claimed = CTOOL_FALSE;
        if (relocation->target_section_file_index != ownership->section_file_index ||
            relocation->offset != site) {
            break;
        }
        for (claimed = 0u; claimed < ownership->claimed_count; claimed++) {
            if (ownership->claimed_indices[claimed] == relocation_index) {
                already_claimed = CTOOL_TRUE;
            }
        }
        if (already_claimed == CTOOL_FALSE &&
            dis_field_accepts_relocation(field, relocation) == CTOOL_TRUE) {
            return relocation_index;
        }
        first++;
    }
    return DIS_U32_MAX;
}

static void dis_begin_relocation_ownership(ctool_dis_report_t *report,
                                           dis_relocation_ownership_t *ownership) {
    ctool_u32 index;
    ownership->report = report;
    ownership->section_file_index = 0u;
    ownership->claimed_count = 0u;
    ownership->matched_count = 0u;
    for (index = 0u; index < report->elf32.relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &report->elf32.relocations[index];
        const ctool_elf32_section_t *target =
            &report->elf32.sections[relocation->target_section_file_index];
        if (target->type == CTOOL_ELF32_SHT_PROGBITS &&
            (target->flags & CTOOL_ELF32_SHF_EXECINSTR) != 0u) {
            report->decode_summary.executable_relocation_count++;
        }
    }
}

static ctool_status_t dis_finish_relocation_ownership(ctool_dis_report_t *report,
                                                      const dis_relocation_ownership_t *ownership) {
    if (ownership->matched_count > report->decode_summary.executable_relocation_count) {
        return CTOOL_ERR_INTERNAL;
    }
    report->decode_summary.unmatched_executable_relocation_count =
        report->decode_summary.executable_relocation_count - ownership->matched_count;
    return CTOOL_OK;
}

ctool_i32 dis_signed_bits(ctool_u32 value) {
    if (value <= 0x7fffffffu) {
        return (ctool_i32)value;
    }
    if (value == 0x80000000u) {
        return (-2147483647 - 1);
    }
    return -(ctool_i32)((~value) + 1u);
}

ctool_u32 dis_relative_target(ctool_u32 logical_address, const ctool_x86_decoded_t *decoded,
                                     const ctool_x86_operand_t *operand) {
    ctool_u32 target = logical_address + (ctool_u32)decoded->encoding.size +
                       (ctool_u32)dis_signed_bits(operand->as.value.bits);
    if (decoded->instruction.operand_bits == 16u) {
        target &= 0xffffu;
    }
    return target;
}

void dis_instruction_start_set(ctool_u8 *starts, ctool_u32 offset) {
    starts[offset / 8u] |= (ctool_u8)(1u << (offset % 8u));
}

ctool_bool dis_instruction_start_get(const ctool_u8 *starts, ctool_u32 offset) {
    return (starts[offset / 8u] & (ctool_u8)(1u << (offset % 8u))) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_status_t dis_scan_elf_local_target_section(ctool_job_t *job,
                                                        const ctool_x86_decoder_t *decoder,
                                                        ctool_dis_report_t *report,
                                                        const ctool_elf32_section_t *section,
                                                        ctool_u8 *instruction_starts) {
    ctool_u32 offset = 0u;
    while (offset < section->contents.size) {
        ctool_x86_decoded_t decoded;
        ctool_status_t status =
            decoder == (const ctool_x86_decoder_t *)0
                ? ctool_x86_decode(job, CTOOL_X86_MODE_32, section->contents, offset, &decoded)
                : ctool_x86_decode_indexed(job, decoder, CTOOL_X86_MODE_32, section->contents,
                                           offset, &decoded);
        if (status != CTOOL_OK) {
            return status;
        }
        if (decoded.kind == CTOOL_X86_DECODE_KNOWN) {
            ctool_u32 operand_index;
            for (operand_index = 0u; operand_index < (ctool_u32)decoded.instruction.operand_count;
                 operand_index++) {
                const ctool_x86_operand_t *operand = &decoded.instruction.operands[operand_index];
                ctool_bool relocated = CTOOL_FALSE;
                ctool_u32 field_index;
                ctool_u32 target;
                if (operand->kind != CTOOL_X86_OPERAND_RELATIVE ||
                    operand->as.value.kind != CTOOL_X86_VALUE_CONSTANT) {
                    continue;
                }
                for (field_index = 0u; field_index < (ctool_u32)decoded.encoding.field_count;
                     field_index++) {
                    const ctool_x86_field_t *field = &decoded.encoding.fields[field_index];
                    if ((ctool_u32)field->operand_index == operand_index &&
                        field->kind == CTOOL_X86_FIELD_RELATIVE &&
                        dis_field_has_relocation(report, section->file_index, offset, field) ==
                            CTOOL_TRUE) {
                        relocated = CTOOL_TRUE;
                    }
                }
                if (relocated == CTOOL_TRUE) {
                    continue;
                }
                report->decode_summary.direct_relative_target_count++;
                target = dis_relative_target(offset, &decoded, operand);
                if (target >= section->contents.size) {
                    report->decode_summary.direct_relative_outside_section_count++;
                } else if (dis_instruction_start_get(instruction_starts, target) == CTOOL_FALSE) {
                    report->decode_summary.direct_relative_mid_instruction_count++;
                }
            }
        } else if (decoded.kind == CTOOL_X86_DECODE_TRUNCATED) {
            decoded.consumed = decoded.encoding.size;
        }
        if (decoded.consumed == 0u || decoded.consumed > section->contents.size - offset) {
            return CTOOL_ERR_INTERNAL;
        }
        offset += (ctool_u32)decoded.consumed;
    }
    return CTOOL_OK;
}

static ctool_bool dis_rel_symbol_has_executable_section(const ctool_dis_report_t *report,
                                                        const ctool_elf32_symbol_t *symbol,
                                                        const ctool_elf32_section_t **section_out) {
    const ctool_elf32_section_t *section;
    if (symbol->section_file_index >= report->elf32.section_count) {
        return CTOOL_FALSE;
    }
    section = &report->elf32.sections[symbol->section_file_index];
    if (section->type != CTOOL_ELF32_SHT_PROGBITS ||
        (section->flags & CTOOL_ELF32_SHF_EXECINSTR) == 0u ||
        symbol->value >= section->contents.size) {
        return CTOOL_FALSE;
    }
    *section_out = section;
    return CTOOL_TRUE;
}

ctool_status_t dis_prepare_rel_policy_summaries(ctool_job_t *job,
                                                       const ctool_x86_decoder_t *decoder,
                                                       ctool_dis_report_t *report) {
    ctool_arena_t *arena = ctool_job_arena(job);
    dis_relocation_ownership_t ownership;
    ctool_u32 index;
    dis_begin_relocation_ownership(report, &ownership);
    if ((report->policies & CTOOL_DIS_POLICY_CODE_ANCHORS) != 0u) {
        for (index = 0u; index < report->elf32.symbol_count; index++) {
            const ctool_elf32_symbol_t *symbol = &report->elf32.symbols[index];
            const ctool_elf32_section_t *section = (const ctool_elf32_section_t *)0;
            if (symbol->placement == CTOOL_ELF32_SYMBOL_UNDEFINED ||
                symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION) {
                continue;
            }
            report->decode_summary.code_anchor_count++;
            if (dis_rel_symbol_has_executable_section(report, symbol, &section) == CTOOL_FALSE) {
                report->decode_summary.code_anchor_outside_executable_count++;
            }
        }
    }
    for (index = 0u; index < report->elf32.section_count; index++) {
        const ctool_elf32_section_t *section = &report->elf32.sections[index];
        ctool_arena_mark_t mark;
        ctool_u8 *instruction_starts = (ctool_u8 *)0;
        ctool_u32 bitset_size;
        ctool_status_t status = CTOOL_OK;
        ctool_status_t rewind_status;
        if (section->type != CTOOL_ELF32_SHT_PROGBITS ||
            (section->flags & CTOOL_ELF32_SHF_EXECINSTR) == 0u || section->contents.size == 0u) {
            continue;
        }
        mark = ctool_arena_mark(arena);
        bitset_size = section->contents.size / 8u;
        if (section->contents.size % 8u != 0u) {
            bitset_size++;
        }
        status = ctool_arena_alloc_zero(arena, bitset_size, (ctool_u32)sizeof(ctool_u8),
                                        (ctool_u32)sizeof(ctool_u8), (void **)&instruction_starts);
        if (status == CTOOL_OK) {
            ownership.section_file_index = index;
            ownership.claimed_count = 0u;
            status = dis_summarize_region(job, decoder, section->contents, report->mode, &ownership,
                                          &report->decode_summary, instruction_starts, 0u);
        }
        if (status == CTOOL_OK &&
            (report->policies & CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS) != 0u) {
            status = dis_scan_elf_local_target_section(job, decoder, report, section,
                                                       instruction_starts);
        }
        if (status == CTOOL_OK && (report->policies & CTOOL_DIS_POLICY_CODE_ANCHORS) != 0u) {
            ctool_u32 symbol_index;
            for (symbol_index = 0u; symbol_index < report->elf32.symbol_count; symbol_index++) {
                const ctool_elf32_symbol_t *symbol = &report->elf32.symbols[symbol_index];
                const ctool_elf32_section_t *symbol_section = (const ctool_elf32_section_t *)0;
                if (symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
                    symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
                    dis_rel_symbol_has_executable_section(report, symbol, &symbol_section) ==
                        CTOOL_FALSE ||
                    symbol_section != section) {
                    continue;
                }
                if (dis_instruction_start_get(instruction_starts, symbol->value) == CTOOL_FALSE) {
                    report->decode_summary.code_anchor_mid_instruction_count++;
                }
            }
        }
        rewind_status = ctool_arena_rewind(arena, mark);
        if (status != CTOOL_OK) {
            return status;
        }
        if (rewind_status != CTOOL_OK) {
            return rewind_status;
        }
    }
    return dis_finish_relocation_ownership(report, &ownership);
}

static ctool_u32 dis_exec_region_count(const ctool_dis_report_t *report) {
    return report->input == CTOOL_DIS_INPUT_PE32 ? report->pe32.section_count
                                                 : report->elf32.program_header_count;
}

static ctool_bool dis_exec_code_region_at(const ctool_dis_report_t *report, ctool_u32 index,
                                          dis_exec_region_t *region_out) {
    if (report->input == CTOOL_DIS_INPUT_PE32) {
        const ctool_pe32_section_t *section;
        if (index >= report->pe32.section_count) {
            return CTOOL_FALSE;
        }
        section = &report->pe32.sections[index];
        if ((section->characteristics & CTOOL_PE32_SCN_EXECUTE) == 0u ||
            section->contents.size == 0u) {
            return CTOOL_FALSE;
        }
        region_out->address = report->pe32.image_base + section->virtual_address;
        region_out->memory_size = section->virtual_size;
        region_out->contents = section->contents;
        return CTOOL_TRUE;
    }
    if (index < report->elf32.program_header_count) {
        const ctool_elf32_program_header_t *program = &report->elf32.program_headers[index];
        if (program->type == CTOOL_ELF32_PT_LOAD && (program->flags & CTOOL_ELF32_PF_X) != 0u &&
            program->contents.size != 0u) {
            region_out->address = program->virtual_address;
            region_out->memory_size = program->memory_size;
            region_out->contents = program->contents;
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

static ctool_bool dis_exec_loaded_region_at(const ctool_dis_report_t *report, ctool_u32 index,
                                            ctool_u32 *address_out, ctool_u32 *size_out) {
    if (report->input == CTOOL_DIS_INPUT_PE32) {
        if (index >= report->pe32.section_count) {
            return CTOOL_FALSE;
        }
        *address_out = report->pe32.image_base + report->pe32.sections[index].virtual_address;
        *size_out = report->pe32.sections[index].virtual_size;
        return CTOOL_TRUE;
    }
    if (index < report->elf32.program_header_count &&
        report->elf32.program_headers[index].type == CTOOL_ELF32_PT_LOAD) {
        *address_out = report->elf32.program_headers[index].virtual_address;
        *size_out = report->elf32.program_headers[index].memory_size;
        return CTOOL_TRUE;
    }
    return CTOOL_FALSE;
}

ctool_bool dis_exec_programs_are_static(const ctool_elf32_object_t *object) {
    ctool_u32 index;
    for (index = 0u; index < object->program_header_count; index++) {
        ctool_u32 type = object->program_headers[index].type;
        if (type == CTOOL_ELF32_PT_DYNAMIC || type == CTOOL_ELF32_PT_INTERP) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_bool dis_exec_code_regions_overlap(const dis_exec_region_t *left,
                                                const dis_exec_region_t *right) {
    ctool_u64 left_start = (ctool_u64)left->address;
    ctool_u64 right_start = (ctool_u64)right->address;
    ctool_u64 left_end = left_start + (ctool_u64)left->contents.size;
    ctool_u64 right_end = right_start + (ctool_u64)right->contents.size;
    return left_start < right_end && right_start < left_end ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_status_t dis_exec_code_map_size(ctool_job_t *job, ctool_dis_report_t *report,
                                             ctool_u32 *code_size_out) {
    ctool_u32 code_size = 0u;
    ctool_u32 index;
    for (index = 0u; index < dis_exec_region_count(report); index++) {
        dis_exec_region_t region;
        ctool_u32 other;
        if (dis_exec_code_region_at(report, index, &region) == CTOOL_FALSE) {
            continue;
        }
        if (region.contents.size > DIS_U32_MAX - code_size) {
            return dis_bad_request(job, report->source,
                                   (report->policies & CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS) !=
                                           0u
                                       ? "executable local target code map exceeds supported size"
                                       : "executable code anchor map exceeds supported size");
        }
        for (other = 0u; other < index; other++) {
            dis_exec_region_t earlier;
            if (dis_exec_code_region_at(report, other, &earlier) == CTOOL_TRUE &&
                dis_exec_code_regions_overlap(&earlier, &region) == CTOOL_TRUE) {
                return dis_bad_request(
                    job, report->source,
                    report->input == CTOOL_DIS_INPUT_PE32
                        ? ((report->policies & CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS) != 0u
                               ? "PE32 local target checks require non-overlapping "
                                 "executable sections"
                               : "PE32 code anchor checks require non-overlapping "
                                 "executable sections")
                        : ((report->policies & CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS) != 0u
                               ? "executable local target checks require "
                                 "non-overlapping executable load regions"
                               : "executable code anchor checks require "
                                 "non-overlapping executable load regions"));
            }
        }
        code_size += region.contents.size;
    }
    *code_size_out = code_size;
    return CTOOL_OK;
}

static ctool_bool dis_exec_code_map_offset(const ctool_dis_report_t *report, ctool_u32 address,
                                           ctool_u32 *map_offset_out) {
    ctool_u32 map_base = 0u;
    ctool_u32 index;
    for (index = 0u; index < dis_exec_region_count(report); index++) {
        dis_exec_region_t region;
        if (dis_exec_code_region_at(report, index, &region) == CTOOL_FALSE) {
            continue;
        }
        if (address >= region.address && address - region.address < region.contents.size) {
            *map_offset_out = map_base + (address - region.address);
            return CTOOL_TRUE;
        }
        map_base += region.contents.size;
    }
    return CTOOL_FALSE;
}

static ctool_bool dis_exec_address_is_loaded(const ctool_dis_report_t *report, ctool_u32 address) {
    ctool_u32 index;
    for (index = 0u; index < dis_exec_region_count(report); index++) {
        ctool_u32 region_address;
        ctool_u32 region_size;
        if (dis_exec_loaded_region_at(report, index, &region_address, &region_size) == CTOOL_TRUE &&
            address >= region_address && address - region_address < region_size) {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

static ctool_status_t dis_scan_exec_local_target_region(ctool_job_t *job,
                                                        const ctool_x86_decoder_t *decoder,
                                                        ctool_dis_report_t *report,
                                                        const dis_exec_region_t *region,
                                                        ctool_u8 *instruction_starts) {
    ctool_u32 offset = 0u;
    while (offset < region->contents.size) {
        ctool_x86_decoded_t decoded;
        ctool_status_t status =
            decoder == (const ctool_x86_decoder_t *)0
                ? ctool_x86_decode(job, CTOOL_X86_MODE_32, region->contents, offset, &decoded)
                : ctool_x86_decode_indexed(job, decoder, CTOOL_X86_MODE_32, region->contents,
                                           offset, &decoded);
        if (status != CTOOL_OK) {
            return status;
        }
        if (decoded.kind == CTOOL_X86_DECODE_KNOWN) {
            ctool_u32 operand_index;
            for (operand_index = 0u; operand_index < (ctool_u32)decoded.instruction.operand_count;
                 operand_index++) {
                const ctool_x86_operand_t *operand = &decoded.instruction.operands[operand_index];
                ctool_u32 target;
                ctool_u32 target_map_offset;
                if (operand->kind != CTOOL_X86_OPERAND_RELATIVE ||
                    operand->as.value.kind != CTOOL_X86_VALUE_CONSTANT) {
                    continue;
                }
                report->decode_summary.direct_relative_target_count++;
                target = dis_relative_target(region->address + offset, &decoded, operand);
                if (dis_exec_code_map_offset(report, target, &target_map_offset) == CTOOL_FALSE) {
                    if (dis_exec_address_is_loaded(report, target) == CTOOL_TRUE) {
                        report->decode_summary.direct_relative_data_count++;
                    } else {
                        report->decode_summary.direct_relative_outside_image_count++;
                    }
                } else if (dis_instruction_start_get(instruction_starts, target_map_offset) ==
                           CTOOL_FALSE) {
                    report->decode_summary.direct_relative_mid_instruction_count++;
                }
            }
        } else if (decoded.kind == CTOOL_X86_DECODE_TRUNCATED) {
            decoded.consumed = decoded.encoding.size;
        }
        if (decoded.consumed == 0u || decoded.consumed > region->contents.size - offset) {
            return CTOOL_ERR_INTERNAL;
        }
        offset += (ctool_u32)decoded.consumed;
    }
    return CTOOL_OK;
}

static void dis_count_exec_code_anchor(const ctool_dis_report_t *report,
                                       const ctool_u8 *instruction_starts, ctool_u32 address,
                                       ctool_dis_decode_summary_t *summary) {
    ctool_u32 map_offset;
    summary->code_anchor_count++;
    if (dis_exec_code_map_offset(report, address, &map_offset) == CTOOL_FALSE) {
        summary->code_anchor_outside_executable_count++;
    } else if (dis_instruction_start_get(instruction_starts, map_offset) == CTOOL_FALSE) {
        summary->code_anchor_mid_instruction_count++;
    }
}

ctool_status_t dis_prepare_exec_policy_summaries(ctool_job_t *job,
                                                        const ctool_x86_decoder_t *decoder,
                                                        ctool_dis_report_t *report) {
    ctool_arena_t *arena = ctool_job_arena(job);
    ctool_arena_mark_t mark = ctool_arena_mark(arena);
    ctool_u32 code_size = 0u;
    ctool_u32 bitset_size;
    ctool_u8 *instruction_starts = (ctool_u8 *)0;
    ctool_status_t status = dis_exec_code_map_size(job, report, &code_size);
    ctool_status_t rewind_status;
    bitset_size = code_size / 8u;
    if (code_size % 8u != 0u) {
        bitset_size++;
    }
    if (status == CTOOL_OK && bitset_size != 0u) {
        status = ctool_arena_alloc_zero(arena, bitset_size, (ctool_u32)sizeof(ctool_u8),
                                        (ctool_u32)sizeof(ctool_u8), (void **)&instruction_starts);
    }
    if (status == CTOOL_OK) {
        ctool_u32 index;
        ctool_u32 map_base = 0u;
        for (index = 0u; status == CTOOL_OK && index < dis_exec_region_count(report); index++) {
            dis_exec_region_t region;
            if (dis_exec_code_region_at(report, index, &region) == CTOOL_FALSE) {
                continue;
            }
            status = dis_summarize_region(job, decoder, region.contents, report->mode,
                                          (dis_relocation_ownership_t *)0, &report->decode_summary,
                                          instruction_starts, map_base);
            map_base += region.contents.size;
        }
    }
    if (status == CTOOL_OK && (report->policies & CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS) != 0u) {
        ctool_u32 index;
        for (index = 0u; status == CTOOL_OK && index < dis_exec_region_count(report); index++) {
            dis_exec_region_t region;
            if (dis_exec_code_region_at(report, index, &region) == CTOOL_FALSE) {
                continue;
            }
            status = dis_scan_exec_local_target_region(job, decoder, report, &region,
                                                       instruction_starts);
        }
    }
    if (status == CTOOL_OK && (report->policies & CTOOL_DIS_POLICY_CODE_ANCHORS) != 0u) {
        ctool_u32 index;
        ctool_u32 entry_point = report->input == CTOOL_DIS_INPUT_PE32 ? report->pe32.entry_point
                                                                      : report->elf32.entry_point;
        dis_count_exec_code_anchor(report, instruction_starts, entry_point,
                                   &report->decode_summary);
        for (index = 0u;
             report->input == CTOOL_DIS_INPUT_ELF32 && index < report->elf32.symbol_count;
             index++) {
            const ctool_elf32_symbol_t *symbol = &report->elf32.symbols[index];
            if (symbol->placement == CTOOL_ELF32_SYMBOL_DEFINED &&
                symbol->type == CTOOL_ELF32_SYMBOL_FUNCTION) {
                dis_count_exec_code_anchor(report, instruction_starts, symbol->value,
                                           &report->decode_summary);
            }
        }
    }
    rewind_status = ctool_arena_rewind(arena, mark);
    return status == CTOOL_OK ? rewind_status : status;
}

ctool_status_t dis_summarize_region(ctool_job_t *job, const ctool_x86_decoder_t *decoder,
                                           ctool_bytes_t bytes, ctool_x86_mode_t mode,
                                           dis_relocation_ownership_t *ownership,
                                           ctool_dis_decode_summary_t *summary,
                                           ctool_u8 *instruction_starts, ctool_u32 map_base) {
    ctool_u32 offset = 0u;
    while (offset < bytes.size) {
        ctool_x86_decoded_t decoded;
        ctool_status_t status =
            decoder == (const ctool_x86_decoder_t *)0
                ? ctool_x86_decode(job, mode, bytes, offset, &decoded)
                : ctool_x86_decode_indexed(job, decoder, mode, bytes, offset, &decoded);
        if (status != CTOOL_OK) {
            return status;
        }
        switch (decoded.kind) {
            case CTOOL_X86_DECODE_KNOWN:
                if (instruction_starts != (ctool_u8 *)0) {
                    dis_instruction_start_set(instruction_starts, map_base + offset);
                }
                if (ownership != (dis_relocation_ownership_t *)0) {
                    ctool_u32 field_index;
                    ownership->claimed_count = 0u;
                    for (field_index = 0u; field_index < decoded.encoding.field_count;
                         field_index++) {
                        ctool_u32 relocation_index = dis_find_owned_field_relocation(
                            ownership, offset, &decoded.encoding.fields[field_index]);
                        if (relocation_index != DIS_U32_MAX) {
                            if (ownership->claimed_count >= CTOOL_X86_MAX_FIELDS) {
                                return CTOOL_ERR_INTERNAL;
                            }
                            ownership->claimed_indices[ownership->claimed_count] = relocation_index;
                            ownership->claimed_count++;
                            ownership->matched_count++;
                        }
                    }
                }
                summary->known_count++;
                break;
            case CTOOL_X86_DECODE_UNKNOWN:
                summary->unknown_count++;
                break;
            case CTOOL_X86_DECODE_INVALID:
                summary->invalid_count++;
                break;
            case CTOOL_X86_DECODE_TRUNCATED:
                summary->truncated_count++;
                decoded.consumed = decoded.encoding.size;
                break;
            default:
                return CTOOL_ERR_INTERNAL;
        }
        if (decoded.consumed == 0u || decoded.consumed > bytes.size - offset) {
            return CTOOL_ERR_INTERNAL;
        }
        offset += (ctool_u32)decoded.consumed;
    }
    return CTOOL_OK;
}

ctool_status_t dis_prepare_decode_summary(ctool_job_t *job,
                                                 const ctool_x86_decoder_t *decoder,
                                                 ctool_dis_report_t *report) {
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;
    if ((report->views & CTOOL_DIS_VIEW_DISASSEMBLY) == 0u) {
        return CTOOL_OK;
    }
    if (report->input == CTOOL_DIS_INPUT_RAW) {
        if (report->mode != CTOOL_DIS_RAW_RANGE_MAP) {
            return dis_summarize_region(job, decoder, report->source->contents, report->mode,
                                        (dis_relocation_ownership_t *)0, &report->decode_summary,
                                        (ctool_u8 *)0, 0u);
        }
        for (index = 0u; status == CTOOL_OK && index < report->raw_range_count; index++) {
            ctool_u32 first = report->raw_ranges[index].offset;
            ctool_u32 last = index + 1u < report->raw_range_count
                                 ? report->raw_ranges[index + 1u].offset
                                 : report->source->contents.size;
            if (report->raw_ranges[index].kind == CTOOL_DIS_RAW_RANGE_DATA) {
                continue;
            }
            status = dis_summarize_region(
                job, decoder, ctool_bytes(report->source->contents.data + first, last - first),
                dis_raw_range_mode(report->raw_ranges[index].kind), (dis_relocation_ownership_t *)0,
                &report->decode_summary, (ctool_u8 *)0, 0u);
        }
        return status;
    }
    if (report->input == CTOOL_DIS_INPUT_PE32) {
        for (index = 0u; status == CTOOL_OK && index < dis_exec_region_count(report); index++) {
            dis_exec_region_t region;
            if (dis_exec_code_region_at(report, index, &region) == CTOOL_FALSE) {
                continue;
            }
            status = dis_summarize_region(job, decoder, region.contents, report->mode,
                                          (dis_relocation_ownership_t *)0, &report->decode_summary,
                                          (ctool_u8 *)0, 0u);
        }
        return status;
    }
    if (report->elf32.file_type == CTOOL_ELF32_ET_EXEC) {
        for (index = 0u; status == CTOOL_OK && index < report->elf32.program_header_count;
             index++) {
            const ctool_elf32_program_header_t *program = &report->elf32.program_headers[index];
            if (program->type != CTOOL_ELF32_PT_LOAD || (program->flags & CTOOL_ELF32_PF_X) == 0u ||
                program->contents.size == 0u) {
                continue;
            }
            status = dis_summarize_region(job, decoder, program->contents, report->mode,
                                          (dis_relocation_ownership_t *)0, &report->decode_summary,
                                          (ctool_u8 *)0, 0u);
        }
        return status;
    }
    {
        dis_relocation_ownership_t ownership;
        dis_begin_relocation_ownership(report, &ownership);
        for (index = 0u; status == CTOOL_OK && index < report->elf32.section_count; index++) {
            const ctool_elf32_section_t *section = &report->elf32.sections[index];
            if (section->type != CTOOL_ELF32_SHT_PROGBITS ||
                (section->flags & CTOOL_ELF32_SHF_EXECINSTR) == 0u ||
                section->contents.size == 0u) {
                continue;
            }
            ownership.section_file_index = index;
            ownership.claimed_count = 0u;
            status = dis_summarize_region(job, decoder, section->contents, report->mode, &ownership,
                                          &report->decode_summary, (ctool_u8 *)0, 0u);
        }
        if (status == CTOOL_OK) {
            status = dis_finish_relocation_ownership(report, &ownership);
        }
    }
    return status;
}
