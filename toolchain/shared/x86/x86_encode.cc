/**
 * @file x86_encode.cc
 * @brief Encode supported x86 forms in 16- and 32-bit modes.
 *
 * Matches typed operands to the shared catalogue and emits instruction
 * bytes and address, displacement, and immediate fields.
 */

#include "x86_internal.h"

static ctool_bool x86_reg_valid(ctool_x86_reg_t reg_value) {
    switch (reg_value.class_id) {
        case CTOOL_X86_REG_NONE:
            return reg_value.index == 0u ? CTOOL_TRUE : CTOOL_FALSE;
        case CTOOL_X86_REG_GPR8:
        case CTOOL_X86_REG_GPR16:
        case CTOOL_X86_REG_GPR32:
        case CTOOL_X86_REG_CONTROL:
        case CTOOL_X86_REG_DEBUG:
        case CTOOL_X86_REG_X87:
        case CTOOL_X86_REG_MMX:
        case CTOOL_X86_REG_XMM:
            return reg_value.index < 8u ? CTOOL_TRUE : CTOOL_FALSE;
        case CTOOL_X86_REG_SEGMENT:
            return reg_value.index < 6u ? CTOOL_TRUE : CTOOL_FALSE;
        case CTOOL_X86_REG_FLAGS:
        case CTOOL_X86_REG_INSTRUCTION_POINTER:
            return reg_value.index == 0u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return CTOOL_FALSE;
}

ctool_bool x86_form_reg_allowed(const x86_form_row_t *row, ctool_u32 operand_index,
                                       ctool_x86_reg_t reg_value) {
    if (x86_reg_valid(reg_value) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (reg_value.class_id == CTOOL_X86_REG_CONTROL && reg_value.index != 0u &&
        reg_value.index != 2u && reg_value.index != 3u && reg_value.index != 4u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_SEGMENT_DEST) != 0u && operand_index == 0u &&
        reg_value.class_id == CTOOL_X86_REG_SEGMENT && reg_value.index == 1u) {
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

static ctool_bool x86_memory_class_matches(const ctool_x86_operand_t *operand,
                                           x86_operand_class_t class_id) {
    ctool_u16 expected = x86_class_width(class_id);
    if (operand->kind != CTOOL_X86_OPERAND_MEMORY) {
        return CTOOL_FALSE;
    }
    if (class_id == X86_OC_MEM || expected == 0u) {
        return CTOOL_TRUE;
    }
    return operand->width_bits == expected ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_bool x86_operand_matches(const ctool_x86_operand_t *operand,
                                      x86_operand_class_t class_id) {
    if (operand == (const ctool_x86_operand_t *)0) {
        return CTOOL_FALSE;
    }
    switch (class_id) {
        case X86_OC_NONE:
            return operand->kind == CTOOL_X86_OPERAND_NONE ? CTOOL_TRUE : CTOOL_FALSE;
        case X86_OC_GPR8:
            return operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                           operand->as.reg.class_id == CTOOL_X86_REG_GPR8 &&
                           x86_reg_valid(operand->as.reg) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_GPR16:
            return operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                           operand->as.reg.class_id == CTOOL_X86_REG_GPR16 &&
                           x86_reg_valid(operand->as.reg) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_GPR32:
            return operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                           operand->as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                           x86_reg_valid(operand->as.reg) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_RM8:
            return x86_operand_matches(operand, X86_OC_GPR8) == CTOOL_TRUE ||
                           x86_memory_class_matches(operand, X86_OC_MEM8) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_RM16:
            return x86_operand_matches(operand, X86_OC_GPR16) == CTOOL_TRUE ||
                           x86_memory_class_matches(operand, X86_OC_MEM16) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_RM32:
            return x86_operand_matches(operand, X86_OC_GPR32) == CTOOL_TRUE ||
                           x86_memory_class_matches(operand, X86_OC_MEM32) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_MEM:
        case X86_OC_MEM8:
        case X86_OC_MEM16:
        case X86_OC_MEM32:
        case X86_OC_MEM48:
        case X86_OC_MEM64:
        case X86_OC_MEM80:
        case X86_OC_MEM128:
            return x86_memory_class_matches(operand, class_id);
        case X86_OC_SEGMENT:
            return operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                           operand->as.reg.class_id == CTOOL_X86_REG_SEGMENT &&
                           x86_reg_valid(operand->as.reg) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_CONTROL:
            return operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                           operand->as.reg.class_id == CTOOL_X86_REG_CONTROL &&
                           x86_reg_valid(operand->as.reg) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_X87:
            return operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                           operand->as.reg.class_id == CTOOL_X86_REG_X87 &&
                           x86_reg_valid(operand->as.reg) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_MMX:
            return operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                           operand->as.reg.class_id == CTOOL_X86_REG_MMX &&
                           x86_reg_valid(operand->as.reg) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_MMX_RM32:
        case X86_OC_MMX_RM64:
            return x86_operand_matches(operand, X86_OC_MMX) == CTOOL_TRUE ||
                           x86_memory_class_matches(operand, class_id == X86_OC_MMX_RM32
                                                                 ? X86_OC_MEM32
                                                                 : X86_OC_MEM64) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_XMM:
            return operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                           operand->as.reg.class_id == CTOOL_X86_REG_XMM &&
                           x86_reg_valid(operand->as.reg) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_XMM_RM32:
        case X86_OC_XMM_RM64:
        case X86_OC_XMM_RM128: {
            x86_operand_class_t memory_class = X86_OC_MEM128;
            if (class_id == X86_OC_XMM_RM32) {
                memory_class = X86_OC_MEM32;
            } else if (class_id == X86_OC_XMM_RM64) {
                memory_class = X86_OC_MEM64;
            }
            return x86_operand_matches(operand, X86_OC_XMM) == CTOOL_TRUE ||
                           x86_memory_class_matches(operand, memory_class) == CTOOL_TRUE
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        }
        case X86_OC_IMM8:
        case X86_OC_IMM16:
        case X86_OC_IMM32:
            return operand->kind == CTOOL_X86_OPERAND_IMMEDIATE &&
                           !(operand->as.value.kind == CTOOL_X86_VALUE_REFERENCE &&
                             operand->encoding_bits == 0u && x86_class_width(class_id) != 32u) &&
                           (operand->encoding_bits == 0u ||
                            operand->encoding_bits == x86_class_width(class_id))
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_REL8:
        case X86_OC_REL16:
        case X86_OC_REL32:
            return operand->kind == CTOOL_X86_OPERAND_RELATIVE &&
                           !(operand->as.value.kind == CTOOL_X86_VALUE_REFERENCE &&
                             operand->encoding_bits == 0u && x86_class_width(class_id) != 32u) &&
                           (operand->encoding_bits == 0u ||
                            operand->encoding_bits == x86_class_width(class_id))
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
        case X86_OC_FAR16_16:
        case X86_OC_FAR16_32:
            return operand->kind == CTOOL_X86_OPERAND_FAR_POINTER &&
                           (operand->encoding_bits == 0u ||
                            operand->encoding_bits == x86_class_width(class_id))
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
    }
    return CTOOL_FALSE;
}

static ctool_bool x86_form_matches(ctool_x86_mode_t mode,
                                   const ctool_x86_instruction_t *instruction,
                                   const x86_form_row_t *row) {
    ctool_u32 index;
    if ((row->modes & x86_mode_mask(mode)) == 0u ||
        row->operand_count != instruction->operand_count) {
        return CTOOL_FALSE;
    }
    if (row->operand_bits != 0u && instruction->operand_bits != 0u &&
        row->operand_bits != instruction->operand_bits) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_DEFAULT_OPERAND_ONLY) != 0u && instruction->operand_bits != 0u &&
        instruction->operand_bits != (ctool_u16)mode) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < (ctool_u32)row->operand_count; index++) {
        if (x86_operand_matches(&instruction->operands[index],
                                (x86_operand_class_t)row->operand_classes[index]) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
        if (instruction->operands[index].kind == CTOOL_X86_OPERAND_REGISTER &&
            x86_form_reg_allowed(row, index, instruction->operands[index].as.reg) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    for (; index < CTOOL_X86_MAX_OPERANDS; index++) {
        if (instruction->operands[index].kind != CTOOL_X86_OPERAND_NONE) {
            return CTOOL_FALSE;
        }
    }
    if ((row->flags & X86_FORM_FIXED_REG0) != 0u && instruction->operands[0].as.reg.index != 0u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_FIXED_REG1) != 0u && instruction->operands[1].as.reg.index != 0u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_FIXED_DX0) != 0u && instruction->operands[0].as.reg.index != 2u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_FIXED_DX1) != 0u && instruction->operands[1].as.reg.index != 2u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_FIXED_CL1) != 0u && instruction->operands[1].as.reg.index != 1u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_FIXED_CL2) != 0u && instruction->operands[2].as.reg.index != 1u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_SEGMENT_DEST) != 0u && instruction->operands[0].as.reg.index == 1u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_REGISTER_ONLY) != 0u && row->modrm_rm_operand >= 0 &&
        instruction->operands[(ctool_u32)row->modrm_rm_operand].kind !=
            CTOOL_X86_OPERAND_REGISTER) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_FIXED_SEG_ES) != 0u && instruction->operands[0].as.reg.index != 0u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_FIXED_SEG_CS) != 0u && instruction->operands[0].as.reg.index != 1u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_FIXED_SEG_SS) != 0u && instruction->operands[0].as.reg.index != 2u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_FIXED_SEG_DS) != 0u && instruction->operands[0].as.reg.index != 3u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_FIXED_SEG_FS) != 0u && instruction->operands[0].as.reg.index != 4u) {
        return CTOOL_FALSE;
    }
    if ((row->flags & X86_FORM_FIXED_SEG_GS) != 0u && instruction->operands[0].as.reg.index != 5u) {
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

static ctool_status_t x86_put_u8(ctool_x86_encoding_t *encoding, ctool_u8 value) {
    if (encoding->size >= CTOOL_X86_MAX_INSTRUCTION_BYTES) {
        return CTOOL_ERR_LIMIT;
    }
    encoding->bytes[encoding->size] = value;
    encoding->size++;
    return CTOOL_OK;
}

static ctool_status_t x86_put_value(ctool_x86_encoding_t *encoding, ctool_u32 value,
                                    ctool_u8 byte_width) {
    ctool_u8 index;
    for (index = 0u; index < byte_width; index++) {
        ctool_status_t status = x86_put_u8(encoding, (ctool_u8)((value >> (8u * index)) & 0xffu));
        if (status != CTOOL_OK) {
            return status;
        }
    }
    return CTOOL_OK;
}

ctool_status_t x86_add_field(ctool_x86_encoding_t *encoding, ctool_x86_field_kind_t kind,
                                    ctool_x86_relocation_t relocation, ctool_u8 operand_index,
                                    ctool_u8 byte_offset, ctool_u8 byte_width, ctool_u8 pc_bias,
                                    ctool_u32 reference, ctool_i32 encoded_addend) {
    ctool_x86_field_t *field;
    if (encoding->field_count >= CTOOL_X86_MAX_FIELDS) {
        return CTOOL_ERR_LIMIT;
    }
    field = &encoding->fields[encoding->field_count];
    field->kind = kind;
    field->relocation = relocation;
    field->operand_index = operand_index;
    field->byte_offset = byte_offset;
    field->byte_width = byte_width;
    field->pc_bias = pc_bias;
    field->reference = reference;
    field->encoded_addend = encoded_addend;
    encoding->field_count++;
    return CTOOL_OK;
}

static ctool_u8 x86_segment_prefix(ctool_x86_reg_t segment) {
    static const ctool_u8 prefixes[6] = {0x26u, 0x2eu, 0x36u, 0x3eu, 0x64u, 0x65u};
    if (segment.class_id != CTOOL_X86_REG_SEGMENT || segment.index >= 6u) {
        return 0u;
    }
    return prefixes[segment.index];
}

static ctool_bool x86_fits_signed8(ctool_u32 bits) {
    ctool_i32 value = (ctool_i32)bits;
    return value >= -128 && value <= 127 ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_bool x86_fits_signed16(ctool_u32 bits) {
    ctool_i32 value = (ctool_i32)bits;
    return value >= -32768 && value <= 32767 ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_status_t x86_validate_memory(const ctool_x86_memory_t *memory,
                                          ctool_u16 address_bits) {
    if (memory == (const ctool_x86_memory_t *)0 || (address_bits != 16u && address_bits != 32u) ||
        (memory->address_bits != 0u && memory->address_bits != address_bits) ||
        x86_reg_valid(memory->segment) == CTOOL_FALSE ||
        x86_reg_valid(memory->base) == CTOOL_FALSE || x86_reg_valid(memory->index) == CTOOL_FALSE ||
        (memory->displacement.kind != CTOOL_X86_VALUE_CONSTANT &&
         memory->displacement.kind != CTOOL_X86_VALUE_REFERENCE) ||
        (memory->displacement_bits != 0u && memory->displacement_bits != 8u &&
         memory->displacement_bits != 16u && memory->displacement_bits != 32u)) {
        return CTOOL_ERR_INPUT;
    }
    if (memory->segment.class_id != CTOOL_X86_REG_NONE &&
        memory->segment.class_id != CTOOL_X86_REG_SEGMENT) {
        return CTOOL_ERR_INPUT;
    }
    if (address_bits == 32u) {
        if ((memory->base.class_id != CTOOL_X86_REG_NONE &&
             memory->base.class_id != CTOOL_X86_REG_GPR32) ||
            (memory->index.class_id != CTOOL_X86_REG_NONE &&
             memory->index.class_id != CTOOL_X86_REG_GPR32) ||
            memory->index.index == 4u ||
            (memory->index.class_id == CTOOL_X86_REG_NONE && memory->scale != 1u) ||
            (memory->scale != 1u && memory->scale != 2u && memory->scale != 4u &&
             memory->scale != 8u)) {
            return CTOOL_ERR_INPUT;
        }
    } else {
        if ((memory->base.class_id != CTOOL_X86_REG_NONE &&
             memory->base.class_id != CTOOL_X86_REG_GPR16) ||
            (memory->index.class_id != CTOOL_X86_REG_NONE &&
             memory->index.class_id != CTOOL_X86_REG_GPR16) ||
            memory->scale != 1u || memory->displacement_bits == 32u) {
            return CTOOL_ERR_INPUT;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t x86_emit_displacement(ctool_x86_encoding_t *encoding,
                                            const ctool_x86_memory_t *memory,
                                            ctool_u8 operand_index, ctool_u8 byte_width) {
    ctool_u8 offset = encoding->size;
    ctool_u32 serialized = memory->displacement.bits;
    ctool_x86_relocation_t relocation = CTOOL_X86_RELOC_NONE;
    ctool_u32 reference = 0u;
    ctool_i32 addend = (ctool_i32)memory->displacement.bits;
    ctool_status_t status;
    if (memory->displacement.kind == CTOOL_X86_VALUE_REFERENCE) {
        relocation = CTOOL_X86_RELOC_ABSOLUTE;
        reference = memory->displacement.reference;
        addend = memory->displacement.addend;
        serialized = (ctool_u32)addend;
    } else if ((byte_width == 1u && x86_fits_signed8(serialized) == CTOOL_FALSE) ||
               (byte_width == 2u && memory->base.class_id == CTOOL_X86_REG_NONE &&
                memory->index.class_id == CTOOL_X86_REG_NONE && serialized > 0xffffu) ||
               (byte_width == 2u &&
                (memory->base.class_id != CTOOL_X86_REG_NONE ||
                 memory->index.class_id != CTOOL_X86_REG_NONE) &&
                x86_fits_signed16(serialized) == CTOOL_FALSE)) {
        return CTOOL_ERR_INPUT;
    }
    status = x86_put_value(encoding, serialized, byte_width);
    if (status != CTOOL_OK) {
        return status;
    }
    return x86_add_field(encoding, CTOOL_X86_FIELD_DISPLACEMENT, relocation, operand_index, offset,
                         byte_width, 0u, reference, addend);
}

static ctool_status_t x86_encode_moffs(ctool_x86_encoding_t *encoding,
                                       const ctool_x86_operand_t *operand, ctool_u8 operand_index,
                                       ctool_u16 address_bits) {
    const ctool_x86_memory_t *memory;
    if (operand == (const ctool_x86_operand_t *)0 || operand->kind != CTOOL_X86_OPERAND_MEMORY) {
        return CTOOL_ERR_INPUT;
    }
    memory = &operand->as.memory;
    if (x86_validate_memory(memory, address_bits) != CTOOL_OK ||
        memory->base.class_id != CTOOL_X86_REG_NONE ||
        memory->index.class_id != CTOOL_X86_REG_NONE || memory->scale != 1u ||
        (memory->displacement_bits != 0u && memory->displacement_bits != address_bits)) {
        return CTOOL_ERR_INPUT;
    }
    return x86_emit_displacement(encoding, memory, operand_index, (ctool_u8)(address_bits / 8u));
}

static ctool_status_t x86_encode_rm32(ctool_x86_encoding_t *encoding,
                                      const ctool_x86_memory_t *memory, ctool_u8 operand_index,
                                      ctool_u8 reg_field) {
    ctool_bool has_base = memory->base.class_id != CTOOL_X86_REG_NONE;
    ctool_bool has_index = memory->index.class_id != CTOOL_X86_REG_NONE;
    ctool_bool use_sib =
        has_index == CTOOL_TRUE || (has_base == CTOOL_TRUE && memory->base.index == 4u);
    ctool_u8 displacement_bytes = 0u;
    ctool_u8 mod = 0u;
    ctool_u8 rm;
    ctool_u32 displacement = memory->displacement.bits;
    ctool_status_t status;
    if (memory->displacement.kind == CTOOL_X86_VALUE_REFERENCE) {
        displacement_bytes = 4u;
    } else if (memory->displacement_bits != 0u) {
        displacement_bytes = (ctool_u8)(memory->displacement_bits / 8u);
    } else if (has_base == CTOOL_FALSE) {
        displacement_bytes = 4u;
    } else if (displacement == 0u && memory->base.index != 5u) {
        displacement_bytes = 0u;
    } else if (x86_fits_signed8(displacement) == CTOOL_TRUE) {
        displacement_bytes = 1u;
    } else {
        displacement_bytes = 4u;
    }
    if (has_base == CTOOL_FALSE) {
        if (displacement_bytes != 4u) {
            return CTOOL_ERR_INPUT;
        }
        mod = 0u;
    } else if (displacement_bytes == 0u) {
        mod = 0u;
    } else if (displacement_bytes == 1u) {
        mod = 1u;
    } else if (displacement_bytes == 4u) {
        mod = 2u;
    } else {
        return CTOOL_ERR_INPUT;
    }
    rm = use_sib == CTOOL_TRUE ? 4u : (has_base == CTOOL_TRUE ? memory->base.index : 5u);
    status =
        x86_put_u8(encoding, (ctool_u8)((ctool_u8)(mod << 6u) | (ctool_u8)(reg_field << 3u) | rm));
    if (status != CTOOL_OK) {
        return status;
    }
    if (use_sib == CTOOL_TRUE) {
        ctool_u8 scale_bits = 0u;
        ctool_u8 index_bits = has_index == CTOOL_TRUE ? memory->index.index : 4u;
        ctool_u8 base_bits = has_base == CTOOL_TRUE ? memory->base.index : 5u;
        if (memory->scale == 2u) {
            scale_bits = 1u;
        } else if (memory->scale == 4u) {
            scale_bits = 2u;
        } else if (memory->scale == 8u) {
            scale_bits = 3u;
        }
        status = x86_put_u8(encoding, (ctool_u8)((ctool_u8)(scale_bits << 6u) |
                                                 (ctool_u8)(index_bits << 3u) | base_bits));
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (displacement_bytes != 0u) {
        return x86_emit_displacement(encoding, memory, operand_index, displacement_bytes);
    }
    return CTOOL_OK;
}

static int x86_rm16_code(ctool_x86_reg_t base, ctool_x86_reg_t index) {
    if (base.class_id == CTOOL_X86_REG_NONE && index.class_id == CTOOL_X86_REG_NONE) {
        return 6;
    }
    if (((base.class_id == CTOOL_X86_REG_GPR16 && base.index == 3u &&
          index.class_id == CTOOL_X86_REG_GPR16 && index.index == 6u) ||
         (base.class_id == CTOOL_X86_REG_GPR16 && base.index == 6u &&
          index.class_id == CTOOL_X86_REG_GPR16 && index.index == 3u))) {
        return 0;
    }
    if (((base.class_id == CTOOL_X86_REG_GPR16 && base.index == 3u &&
          index.class_id == CTOOL_X86_REG_GPR16 && index.index == 7u) ||
         (base.class_id == CTOOL_X86_REG_GPR16 && base.index == 7u &&
          index.class_id == CTOOL_X86_REG_GPR16 && index.index == 3u))) {
        return 1;
    }
    if (((base.class_id == CTOOL_X86_REG_GPR16 && base.index == 5u &&
          index.class_id == CTOOL_X86_REG_GPR16 && index.index == 6u) ||
         (base.class_id == CTOOL_X86_REG_GPR16 && base.index == 6u &&
          index.class_id == CTOOL_X86_REG_GPR16 && index.index == 5u))) {
        return 2;
    }
    if (((base.class_id == CTOOL_X86_REG_GPR16 && base.index == 5u &&
          index.class_id == CTOOL_X86_REG_GPR16 && index.index == 7u) ||
         (base.class_id == CTOOL_X86_REG_GPR16 && base.index == 7u &&
          index.class_id == CTOOL_X86_REG_GPR16 && index.index == 5u))) {
        return 3;
    }
    if (index.class_id == CTOOL_X86_REG_NONE && base.class_id == CTOOL_X86_REG_GPR16) {
        if (base.index == 6u) {
            return 4;
        }
        if (base.index == 7u) {
            return 5;
        }
        if (base.index == 5u) {
            return 6;
        }
        if (base.index == 3u) {
            return 7;
        }
    }
    return -1;
}

static ctool_status_t x86_encode_rm16(ctool_x86_encoding_t *encoding,
                                      const ctool_x86_memory_t *memory, ctool_u8 operand_index,
                                      ctool_u8 reg_field) {
    int rm_code = x86_rm16_code(memory->base, memory->index);
    ctool_bool direct =
        memory->base.class_id == CTOOL_X86_REG_NONE && memory->index.class_id == CTOOL_X86_REG_NONE;
    ctool_u8 displacement_bytes = 0u;
    ctool_u8 mod;
    ctool_status_t status;
    if (rm_code < 0) {
        return CTOOL_ERR_INPUT;
    }
    if (memory->displacement.kind == CTOOL_X86_VALUE_REFERENCE) {
        displacement_bytes = 2u;
    } else if (memory->displacement_bits != 0u) {
        displacement_bytes = (ctool_u8)(memory->displacement_bits / 8u);
    } else if (direct == CTOOL_TRUE) {
        displacement_bytes = 2u;
    } else if (memory->displacement.bits == 0u && rm_code != 6) {
        displacement_bytes = 0u;
    } else if (x86_fits_signed8(memory->displacement.bits) == CTOOL_TRUE) {
        displacement_bytes = 1u;
    } else {
        displacement_bytes = 2u;
    }
    if (direct == CTOOL_TRUE) {
        if (displacement_bytes != 2u) {
            return CTOOL_ERR_INPUT;
        }
        mod = 0u;
    } else if (displacement_bytes == 0u) {
        mod = 0u;
    } else if (displacement_bytes == 1u) {
        mod = 1u;
    } else if (displacement_bytes == 2u) {
        mod = 2u;
    } else {
        return CTOOL_ERR_INPUT;
    }
    status = x86_put_u8(encoding, (ctool_u8)((ctool_u8)(mod << 6u) | (ctool_u8)(reg_field << 3u) |
                                             (ctool_u8)rm_code));
    if (status != CTOOL_OK) {
        return status;
    }
    if (displacement_bytes != 0u) {
        return x86_emit_displacement(encoding, memory, operand_index, displacement_bytes);
    }
    return CTOOL_OK;
}

static ctool_status_t x86_encode_rm(ctool_x86_encoding_t *encoding,
                                    const ctool_x86_operand_t *operand, ctool_u8 operand_index,
                                    ctool_u8 reg_field, ctool_u16 address_bits) {
    if (operand->kind == CTOOL_X86_OPERAND_REGISTER) {
        return x86_put_u8(encoding,
                          (ctool_u8)(0xc0u | (ctool_u8)(reg_field << 3u) | operand->as.reg.index));
    }
    if (operand->kind != CTOOL_X86_OPERAND_MEMORY) {
        return CTOOL_ERR_INPUT;
    }
    if (x86_validate_memory(&operand->as.memory, address_bits) != CTOOL_OK) {
        return CTOOL_ERR_INPUT;
    }
    return address_bits == 16u
               ? x86_encode_rm16(encoding, &operand->as.memory, operand_index, reg_field)
               : x86_encode_rm32(encoding, &operand->as.memory, operand_index, reg_field);
}

static ctool_status_t x86_encode_value_operand(ctool_x86_encoding_t *encoding,
                                               const x86_form_row_t *row,
                                               const ctool_x86_operand_t *operand,
                                               ctool_u8 operand_index) {
    ctool_u8 byte_width = (ctool_u8)(row->value_bits / 8u);
    ctool_u8 byte_offset = encoding->size;
    ctool_u32 serialized;
    ctool_i32 encoded_addend;
    ctool_u32 reference = 0u;
    ctool_x86_relocation_t relocation = CTOOL_X86_RELOC_NONE;
    ctool_status_t status;
    if (byte_width == 0u || operand->as.value.kind < CTOOL_X86_VALUE_CONSTANT ||
        operand->as.value.kind > CTOOL_X86_VALUE_REFERENCE) {
        return CTOOL_ERR_INPUT;
    }
    if (operand->as.value.kind == CTOOL_X86_VALUE_REFERENCE) {
        if (byte_width != 4u) {
            return CTOOL_ERR_INPUT;
        }
        reference = operand->as.value.reference;
        encoded_addend = operand->as.value.addend;
        if (row->value_kind == CTOOL_X86_FIELD_RELATIVE) {
            if (encoded_addend < (-2147483647 - 1) + (ctool_i32)byte_width) {
                return CTOOL_ERR_INPUT;
            }
            relocation = CTOOL_X86_RELOC_PC_RELATIVE;
            encoded_addend -= (ctool_i32)byte_width;
        } else {
            relocation = CTOOL_X86_RELOC_ABSOLUTE;
        }
        serialized = (ctool_u32)encoded_addend;
    } else {
        serialized = operand->as.value.bits;
        encoded_addend = (ctool_i32)serialized;
        if (row->value_kind == CTOOL_X86_FIELD_RELATIVE && row->value_bits == 8u &&
            x86_fits_signed8(serialized) == CTOOL_FALSE) {
            return CTOOL_ERR_INPUT;
        }
        if (row->value_kind == CTOOL_X86_FIELD_RELATIVE && row->value_bits == 16u &&
            x86_fits_signed16(serialized) == CTOOL_FALSE) {
            return CTOOL_ERR_INPUT;
        }
        if (row->value_bits == 8u && (row->flags & X86_FORM_SIGN_EXTENDED) != 0u &&
            x86_fits_signed8(serialized) == CTOOL_FALSE) {
            return CTOOL_ERR_INPUT;
        }
        if (row->value_bits == 8u && row->value_kind != CTOOL_X86_FIELD_RELATIVE &&
            (row->flags & X86_FORM_SIGN_EXTENDED) == 0u && serialized > 0xffu &&
            x86_fits_signed8(serialized) == CTOOL_FALSE) {
            return CTOOL_ERR_INPUT;
        }
        if (row->value_bits == 16u && row->value_kind != CTOOL_X86_FIELD_RELATIVE &&
            serialized > 0xffffu && x86_fits_signed16(serialized) == CTOOL_FALSE) {
            return CTOOL_ERR_INPUT;
        }
    }
    status = x86_put_value(encoding, serialized, byte_width);
    if (status != CTOOL_OK) {
        return status;
    }
    return x86_add_field(encoding, row->value_kind, relocation, operand_index, byte_offset,
                         byte_width, row->value_kind == CTOOL_X86_FIELD_RELATIVE ? byte_width : 0u,
                         reference, encoded_addend);
}

static ctool_status_t x86_encode_far_field(ctool_x86_encoding_t *encoding,
                                           const ctool_x86_value_t *value,
                                           ctool_x86_field_kind_t kind, ctool_u8 operand_index,
                                           ctool_u8 byte_width) {
    ctool_u8 byte_offset = encoding->size;
    ctool_u32 serialized;
    ctool_u32 reference = 0u;
    ctool_i32 addend;
    ctool_x86_relocation_t relocation = CTOOL_X86_RELOC_NONE;
    ctool_status_t status;
    if (value->kind == CTOOL_X86_VALUE_REFERENCE) {
        serialized = (ctool_u32)value->addend;
        addend = value->addend;
        reference = value->reference;
        relocation = CTOOL_X86_RELOC_ABSOLUTE;
    } else if (value->kind == CTOOL_X86_VALUE_CONSTANT) {
        serialized = value->bits;
        addend = (ctool_i32)value->bits;
    } else {
        return CTOOL_ERR_INPUT;
    }
    if (byte_width == 2u && serialized > 0xffffu && x86_fits_signed16(serialized) == CTOOL_FALSE) {
        return CTOOL_ERR_INPUT;
    }
    status = x86_put_value(encoding, serialized, byte_width);
    if (status != CTOOL_OK) {
        return status;
    }
    return x86_add_field(encoding, kind, relocation, operand_index, byte_offset, byte_width, 0u,
                         reference, addend);
}

static ctool_status_t x86_encode_far_pointer(ctool_x86_encoding_t *encoding,
                                             const ctool_x86_operand_t *operand,
                                             ctool_u8 offset_width) {
    ctool_status_t status = x86_encode_far_field(encoding, &operand->as.far_pointer.offset,
                                                 CTOOL_X86_FIELD_FAR_OFFSET, 0u, offset_width);
    if (status != CTOOL_OK) {
        return status;
    }
    return x86_encode_far_field(encoding, &operand->as.far_pointer.segment,
                                CTOOL_X86_FIELD_FAR_SEGMENT, 0u, 2u);
}

static ctool_status_t x86_instruction_address_bits(ctool_x86_mode_t mode,
                                                   const ctool_x86_instruction_t *instruction,
                                                   ctool_u16 *address_bits_out,
                                                   ctool_i32 *memory_operand_out) {
    ctool_u16 address_bits = instruction->address_bits;
    ctool_i32 memory_operand = X86_NO_OPERAND;
    ctool_u32 index;
    if (address_bits == 0u) {
        address_bits = (ctool_u16)mode;
    }
    if (address_bits != 16u && address_bits != 32u) {
        return CTOOL_ERR_INPUT;
    }
    for (index = 0u; index < (ctool_u32)instruction->operand_count; index++) {
        const ctool_x86_operand_t *operand = &instruction->operands[index];
        if (operand->kind == CTOOL_X86_OPERAND_MEMORY) {
            ctool_u16 memory_bits = operand->as.memory.address_bits;
            if (memory_operand != X86_NO_OPERAND) {
                return CTOOL_ERR_INPUT;
            }
            memory_operand = (ctool_i32)index;
            if (memory_bits != 0u && instruction->address_bits != 0u &&
                memory_bits != instruction->address_bits) {
                return CTOOL_ERR_INPUT;
            }
            if (memory_bits != 0u) {
                address_bits = memory_bits;
            }
        }
    }
    *address_bits_out = address_bits;
    *memory_operand_out = memory_operand;
    return CTOOL_OK;
}

static ctool_status_t x86_encode_form(ctool_x86_mode_t mode,
                                      const ctool_x86_instruction_t *instruction,
                                      const x86_form_row_t *row, ctool_x86_form_t form,
                                      ctool_x86_encoding_t *encoding) {
    ctool_u16 address_bits;
    ctool_i32 memory_operand;
    ctool_u8 reg_field = 0u;
    ctool_u32 opcode_index;
    ctool_status_t status;
    if (x86_instruction_address_bits(mode, instruction, &address_bits, &memory_operand) !=
        CTOOL_OK) {
        return CTOOL_ERR_INPUT;
    }
    if ((instruction->prefixes & (ctool_u8) ~(CTOOL_X86_PREFIX_LOCK | CTOOL_X86_PREFIX_REP |
                                              CTOOL_X86_PREFIX_REPNE)) != 0u ||
        ((instruction->prefixes & CTOOL_X86_PREFIX_REP) != 0u &&
         (instruction->prefixes & CTOOL_X86_PREFIX_REPNE) != 0u)) {
        return CTOOL_ERR_INPUT;
    }
    if ((instruction->prefixes & CTOOL_X86_PREFIX_LOCK) != 0u) {
        if ((row->flags & X86_FORM_LOCKABLE) == 0u || row->modrm_rm_operand < 0 ||
            instruction->operands[(ctool_u32)row->modrm_rm_operand].kind !=
                CTOOL_X86_OPERAND_MEMORY) {
            return CTOOL_ERR_INPUT;
        }
        status = x86_put_u8(encoding, 0xf0u);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if ((instruction->prefixes & (CTOOL_X86_PREFIX_REP | CTOOL_X86_PREFIX_REPNE)) != 0u) {
        if ((row->flags & X86_FORM_REP_ALLOWED) == 0u || row->mandatory_prefix != 0u) {
            return CTOOL_ERR_INPUT;
        }
        status = x86_put_u8(encoding,
                            (instruction->prefixes & CTOOL_X86_PREFIX_REP) != 0u ? 0xf3u : 0xf2u);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (memory_operand >= 0) {
        ctool_u8 segment =
            x86_segment_prefix(instruction->operands[(ctool_u32)memory_operand].as.memory.segment);
        if (instruction->operands[(ctool_u32)memory_operand].as.memory.segment.class_id !=
                CTOOL_X86_REG_NONE &&
            segment == 0u) {
            return CTOOL_ERR_INPUT;
        }
        if (segment != 0u) {
            status = x86_put_u8(encoding, segment);
            if (status != CTOOL_OK) {
                return status;
            }
        }
    }
    if ((row->operand_bits == 16u || row->operand_bits == 32u) &&
        row->operand_bits != (ctool_u16)mode) {
        status = x86_put_u8(encoding, 0x66u);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (memory_operand >= 0 && address_bits != (ctool_u16)mode) {
        status = x86_put_u8(encoding, 0x67u);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (row->mandatory_prefix != 0u) {
        status = x86_put_u8(encoding, row->mandatory_prefix);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    for (opcode_index = 0u; opcode_index < (ctool_u32)row->opcode_length; opcode_index++) {
        ctool_u8 opcode = row->opcode[opcode_index];
        if (opcode_index + 1u == (ctool_u32)row->opcode_length && row->opcode_reg_operand >= 0) {
            opcode =
                (ctool_u8)(opcode +
                           instruction->operands[(ctool_u32)row->opcode_reg_operand].as.reg.index);
        }
        status = x86_put_u8(encoding, opcode);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if ((row->flags & X86_FORM_MOFFS) != 0u) {
        if (memory_operand < 0) {
            return CTOOL_ERR_INPUT;
        }
        status = x86_encode_moffs(encoding, &instruction->operands[(ctool_u32)memory_operand],
                                  (ctool_u8)memory_operand, address_bits);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (row->modrm_reg_operand >= 0) {
        reg_field = instruction->operands[(ctool_u32)row->modrm_reg_operand].as.reg.index;
    } else if (row->modrm_digit != X86_NO_DIGIT) {
        reg_field = row->modrm_digit;
    }
    if (row->modrm_rm_operand >= 0) {
        status = x86_encode_rm(encoding, &instruction->operands[(ctool_u32)row->modrm_rm_operand],
                               (ctool_u8)row->modrm_rm_operand, reg_field, address_bits);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (row->value_operand >= 0) {
        status = x86_encode_value_operand(encoding, row,
                                          &instruction->operands[(ctool_u32)row->value_operand],
                                          (ctool_u8)row->value_operand);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (row->operand_count == 1u && (row->operand_classes[0] == X86_OC_FAR16_16 ||
                                     row->operand_classes[0] == X86_OC_FAR16_32)) {
        status = x86_encode_far_pointer(encoding, &instruction->operands[0],
                                        row->operand_classes[0] == X86_OC_FAR16_16 ? 2u : 4u);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    encoding->form = form;
    return CTOOL_OK;
}

ctool_status_t ctool_x86_encode(ctool_job_t *job, ctool_x86_mode_t mode,
                                const ctool_x86_instruction_t *instruction,
                                ctool_x86_form_t requested_form,
                                ctool_x86_encoding_t *encoding_out) {
    ctool_u32 first;
    ctool_u32 end;
    ctool_u32 index;
    ctool_status_t failure = CTOOL_ERR_INPUT;
    ctool_x86_encoding_t best;
    ctool_bool has_best = CTOOL_FALSE;
    if (encoding_out == (ctool_x86_encoding_t *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    {
        ctool_u8 *bytes = (ctool_u8 *)encoding_out;
        for (index = 0u; index < (ctool_u32)sizeof(*encoding_out); index++) {
            bytes[index] = 0u;
        }
    }
    if (job == (ctool_job_t *)0 || instruction == (const ctool_x86_instruction_t *)0 ||
        x86_mode_mask(mode) == 0u) {
        return job == (ctool_job_t *)0
                   ? CTOOL_ERR_INVALID_ARGUMENT
                   : x86_emit_error(job, CTOOL_X86_DIAG_INVALID_INSTRUCTION,
                                    "x86 encode arguments are invalid", CTOOL_ERR_INVALID_ARGUMENT);
    }
    if (instruction->mnemonic <= CTOOL_X86_MN_INVALID ||
        instruction->mnemonic >= CTOOL_X86_MN_COUNT ||
        instruction->operand_count > CTOOL_X86_MAX_OPERANDS) {
        return x86_emit_error(job, CTOOL_X86_DIAG_INVALID_INSTRUCTION, "x86 instruction is invalid",
                              CTOOL_ERR_INPUT);
    }
    if (requested_form == CTOOL_X86_FORM_AUTO) {
        first = 0u;
        end = x86_array_count_forms();
    } else if (requested_form <= x86_array_count_forms()) {
        first = requested_form - 1u;
        end = first + 1u;
    } else {
        return x86_emit_error(job, CTOOL_X86_DIAG_NO_ENCODING,
                              "x86 form identity is outside this model", CTOOL_ERR_INPUT);
    }
    for (index = first; index < end; index++) {
        ctool_x86_encoding_t candidate;
        ctool_u32 clear_index;
        const x86_form_row_t *row = &x86_forms[index];
        if (row->mnemonic != instruction->mnemonic ||
            x86_form_matches(mode, instruction, row) == CTOOL_FALSE) {
            continue;
        }
        for (clear_index = 0u; clear_index < (ctool_u32)sizeof(candidate); clear_index++) {
            ((ctool_u8 *)&candidate)[clear_index] = 0u;
        }
        failure = x86_encode_form(mode, instruction, row, index + 1u, &candidate);
        if (failure == CTOOL_OK) {
            if (requested_form != CTOOL_X86_FORM_AUTO) {
                *encoding_out = candidate;
                return CTOOL_OK;
            }
            if (has_best == CTOOL_FALSE || candidate.size < best.size) {
                best = candidate;
                has_best = CTOOL_TRUE;
            }
        }
    }
    if (has_best == CTOOL_TRUE) {
        *encoding_out = best;
        return CTOOL_OK;
    }
    return x86_emit_error(job, CTOOL_X86_DIAG_NO_ENCODING, "no x86 form matches the instruction",
                          failure);
}
