/**
 * @file cupidc_emit_x86.cc
 * @brief Encode i386 instructions for the CupidC object emitter.
 *
 * Builds typed instruction operands and records fixups for addresses and
 * branches in the text section.
 */

#include "cupidc_emit_internal.h"

ctool_x86_instruction_t cemit_x86_instruction(ctool_x86_mnemonic_t mnemonic,
                                                     ctool_u16 operand_bits) {
    ctool_x86_instruction_t instruction;
    cemit_zero(&instruction, (ctool_u32)sizeof(instruction));
    instruction.mnemonic = mnemonic;
    instruction.operand_bits = operand_bits;
    instruction.address_bits = 32u;
    return instruction;
}

ctool_status_t cemit_x86_encode(cemit_context_t *context,
                                       const ctool_x86_instruction_t *instruction,
                                       ctool_x86_encoding_t *encoding_out, ctool_u32 *offset_out) {
    ctool_x86_encoding_t encoding;
    ctool_u32 offset = ctool_buffer_view(context->active_text).size;
    ctool_status_t status = ctool_x86_encode(context->job, CTOOL_X86_MODE_32, instruction,
                                             CTOOL_X86_FORM_AUTO, &encoding);
    if (status != CTOOL_OK) {
        return status;
    }
    status = ctool_buffer_append(context->active_text, ctool_bytes(encoding.bytes, encoding.size));
    if (status != CTOOL_OK) {
        return status;
    }
    context->last_push_eax = instruction->mnemonic == CTOOL_X86_MN_PUSH &&
                                     instruction->operand_bits == 32u && encoding.size == 1u &&
                                     encoding.bytes[0] == 0x50u
                                 ? CTOOL_TRUE
                                 : CTOOL_FALSE;
    context->last_push_text = context->active_text;
    context->last_push_offset = offset;
    if (encoding_out != (ctool_x86_encoding_t *)0) {
        *encoding_out = encoding;
    }
    if (offset_out != (ctool_u32 *)0) {
        *offset_out = offset;
    }
    return CTOOL_OK;
}

ctool_status_t cemit_x86_no_operand(cemit_context_t *context,
                                           ctool_x86_mnemonic_t mnemonic) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, 32u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_x87_memory(cemit_context_t *context, ctool_x86_mnemonic_t mnemonic,
                                           ctool_u8 base_register, ctool_i32 displacement,
                                           ctool_u16 width_bits) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, width_bits);
    if (!(((mnemonic == CTOOL_X86_MN_FLD || mnemonic == CTOOL_X86_MN_FSTP) &&
           (width_bits == 32u || width_bits == 64u || width_bits == 80u)) ||
          ((mnemonic == CTOOL_X86_MN_FILD || mnemonic == CTOOL_X86_MN_FISTP) &&
           (width_bits == 16u || width_bits == 32u || width_bits == 64u)))) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_memory_operand(
        cemit_x86_register(CTOOL_X86_REG_GPR32, base_register), displacement, 0u);
    instruction.operands[0].width_bits = width_bits;
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_x87_absolute_symbol(cemit_context_t *context, ctool_u32 symbol) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_FLD, 64u);
    ctool_x86_operand_t memory =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_NONE, 0u), 0, 32u);
    ctool_x86_encoding_t encoding;
    ctool_u32 offset;
    ctool_u32 relocation_offset;
    ctool_status_t status;
    if (symbol >= context->symbol_count) {
        return CTOOL_ERR_INTERNAL;
    }
    memory.width_bits = 64u;
    memory.as.memory.displacement.kind = CTOOL_X86_VALUE_REFERENCE;
    memory.as.memory.displacement.bits = 0u;
    memory.as.memory.displacement.addend = 0;
    memory.as.memory.displacement.reference = symbol;
    instruction.operand_count = 1u;
    instruction.operands[0] = memory;
    status = cemit_x86_encode(context, &instruction, &encoding, &offset);
    if (status != CTOOL_OK) {
        return status;
    }
    if (encoding.size != 6u || encoding.field_count != 1u ||
        encoding.fields[0].kind != CTOOL_X86_FIELD_DISPLACEMENT ||
        encoding.fields[0].relocation != CTOOL_X86_RELOC_ABSOLUTE ||
        encoding.fields[0].operand_index != 0u || encoding.fields[0].byte_offset != 2u ||
        encoding.fields[0].byte_width != 4u || encoding.fields[0].pc_bias != 0u ||
        encoding.fields[0].reference != symbol || encoding.fields[0].encoded_addend != 0 ||
        cemit_add_overflows(offset, encoding.fields[0].byte_offset) == CTOOL_TRUE) {
        return CTOOL_ERR_INTERNAL;
    }
    relocation_offset = offset + encoding.fields[0].byte_offset;
    return cemit_add_relocation(context, context->active_text_section, relocation_offset, symbol,
                                CTOOL_ELF32_R_386_32, 0);
}

ctool_status_t cemit_x86_sse_memory(cemit_context_t *context, ctool_x86_mnemonic_t mnemonic,
                                           ctool_bool load, ctool_u8 xmm_register,
                                           ctool_u8 base_register, ctool_i32 displacement,
                                           ctool_u16 width_bits) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, 32u);
    ctool_x86_operand_t xmm = cemit_x86_register_operand(CTOOL_X86_REG_XMM, xmm_register);
    ctool_x86_operand_t memory = cemit_x86_memory_operand(
        cemit_x86_register(CTOOL_X86_REG_GPR32, base_register), displacement, 0u);
    if ((mnemonic != CTOOL_X86_MN_MOVSS || width_bits != 32u) &&
        (mnemonic != CTOOL_X86_MN_MOVSD || width_bits != 64u)) {
        return CTOOL_ERR_INTERNAL;
    }
    memory.width_bits = width_bits;
    instruction.operand_count = 2u;
    instruction.operands[0] = load == CTOOL_TRUE ? xmm : memory;
    instruction.operands[1] = load == CTOOL_TRUE ? memory : xmm;
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_simd_memory(cemit_context_t *context, ctool_x86_mnemonic_t mnemonic,
                                            ctool_bool load, ctool_u8 xmm_register,
                                            ctool_u8 base_register, ctool_i32 displacement,
                                            ctool_u16 width_bits) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, width_bits);
    ctool_x86_operand_t xmm = cemit_x86_register_operand(CTOOL_X86_REG_XMM, xmm_register);
    ctool_x86_operand_t memory = cemit_x86_memory_operand(
        cemit_x86_register(CTOOL_X86_REG_GPR32, base_register), displacement, 0u);
    if (!((mnemonic == CTOOL_X86_MN_MOVDQU && width_bits == 128u) ||
          (mnemonic == CTOOL_X86_MN_MOVNTDQ && width_bits == 128u && load == CTOOL_FALSE) ||
          (mnemonic == CTOOL_X86_MN_MOVD && width_bits == 32u && load == CTOOL_TRUE)) ||
        xmm_register >= 8u || base_register >= 8u) {
        return CTOOL_ERR_INTERNAL;
    }
    memory.width_bits = width_bits;
    instruction.operand_count = 2u;
    instruction.operands[0] = load == CTOOL_TRUE ? xmm : memory;
    instruction.operands[1] = load == CTOOL_TRUE ? memory : xmm;
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_xmm_shuffle_immediate(cemit_context_t *context,
                                                      ctool_u8 destination, ctool_u8 source,
                                                      ctool_u8 immediate) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_PSHUFD, 128u);
    if (destination >= 8u || source >= 8u) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 3u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_XMM, destination);
    instruction.operands[1] = cemit_x86_register_operand(CTOOL_X86_REG_XMM, source);
    instruction.operands[2] =
        cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 8u, 8u, immediate);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_xmm_shift_immediate(cemit_context_t *context, ctool_u8 destination,
                                                    ctool_u8 immediate) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_PSRLW, 128u);
    if (destination >= 8u) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_XMM, destination);
    instruction.operands[1] =
        cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 8u, 8u, immediate);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_sse_absolute_mask(cemit_context_t *context,
                                                  ctool_x86_mnemonic_t mnemonic, ctool_u32 symbol) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, 128u);
    ctool_x86_operand_t memory =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_NONE, 0u), 0, 32u);
    ctool_x86_encoding_t encoding;
    ctool_u32 offset;
    ctool_u32 relocation_offset;
    ctool_u8 expected_size;
    ctool_u8 expected_field_offset;
    ctool_status_t status;
    if ((mnemonic != CTOOL_X86_MN_ANDPD && mnemonic != CTOOL_X86_MN_ANDPS) ||
        symbol >= context->symbol_count) {
        return CTOOL_ERR_INTERNAL;
    }
    expected_size = mnemonic == CTOOL_X86_MN_ANDPD ? 8u : 7u;
    expected_field_offset = mnemonic == CTOOL_X86_MN_ANDPD ? 4u : 3u;
    memory.width_bits = 128u;
    memory.as.memory.displacement.kind = CTOOL_X86_VALUE_REFERENCE;
    memory.as.memory.displacement.bits = 0u;
    memory.as.memory.displacement.addend = 0;
    memory.as.memory.displacement.reference = symbol;
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_XMM, 0u);
    instruction.operands[1] = memory;
    status = cemit_x86_encode(context, &instruction, &encoding, &offset);
    if (status != CTOOL_OK) {
        return status;
    }
    if (encoding.size != expected_size || encoding.field_count != 1u ||
        encoding.fields[0].kind != CTOOL_X86_FIELD_DISPLACEMENT ||
        encoding.fields[0].relocation != CTOOL_X86_RELOC_ABSOLUTE ||
        encoding.fields[0].operand_index != 1u ||
        encoding.fields[0].byte_offset != expected_field_offset ||
        encoding.fields[0].byte_width != 4u || encoding.fields[0].pc_bias != 0u ||
        encoding.fields[0].reference != symbol || encoding.fields[0].encoded_addend != 0 ||
        cemit_add_overflows(offset, encoding.fields[0].byte_offset) == CTOOL_TRUE) {
        return CTOOL_ERR_INTERNAL;
    }
    relocation_offset = offset + encoding.fields[0].byte_offset;
    return cemit_add_relocation(context, context->active_text_section, relocation_offset, symbol,
                                CTOOL_ELF32_R_386_32, 0);
}

ctool_status_t cemit_x86_fxsave_memory(cemit_context_t *context, ctool_u8 base_register) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_FXSAVE, 32u);
    instruction.operand_count = 1u;
    instruction.operands[0] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, base_register), 0, 0u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_ldmxcsr_memory(cemit_context_t *context, ctool_u8 base_register) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_LDMXCSR, 32u);
    instruction.operand_count = 1u;
    instruction.operands[0] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, base_register), 0, 0u);
    instruction.operands[0].width_bits = 32u;
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_lgdt_memory(cemit_context_t *context, ctool_u8 base_register) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_LGDT, 32u);
    instruction.operand_count = 1u;
    instruction.operands[0] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, base_register), 0, 0u);
    instruction.operands[0].width_bits = 48u;
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_move_ax_immediate(cemit_context_t *context, ctool_u16 immediate) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 16u);
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR16, 0u);
    instruction.operands[1] =
        cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 16u, 16u, immediate);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_move_segment_ax(cemit_context_t *context,
                                                ctool_u8 segment_register) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 16u);
    if (segment_register >= 6u) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_SEGMENT, segment_register);
    instruction.operands[1] = cemit_x86_register_operand(CTOOL_X86_REG_GPR16, 0u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_state_memory(cemit_context_t *context,
                                             ctool_x86_mnemonic_t mnemonic, ctool_u8 base_register,
                                             ctool_u16 width_bits) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, width_bits);
    if (!((mnemonic == CTOOL_X86_MN_FNSTSW || mnemonic == CTOOL_X86_MN_FNSTCW) &&
          width_bits == 16u) &&
        !(mnemonic == CTOOL_X86_MN_STMXCSR && width_bits == 32u)) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 1u;
    instruction.operands[0] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, base_register), 0, 0u);
    instruction.operands[0].width_bits = width_bits;
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_x87_control_memory(cemit_context_t *context,
                                                   ctool_x86_mnemonic_t mnemonic,
                                                   ctool_u8 base_register, ctool_i32 displacement) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, 16u);
    if (mnemonic != CTOOL_X86_MN_FNSTCW && mnemonic != CTOOL_X86_MN_FLDCW) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_memory_operand(
        cemit_x86_register(CTOOL_X86_REG_GPR32, base_register), displacement, 0u);
    instruction.operands[0].width_bits = 16u;
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_move_word_stack_ax(cemit_context_t *context, ctool_bool load,
                                                   ctool_i32 displacement) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 16u);
    ctool_x86_operand_t memory =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 4u), displacement, 0u);
    ctool_x86_operand_t ax = cemit_x86_register_operand(CTOOL_X86_REG_GPR16, 0u);
    memory.width_bits = 16u;
    instruction.operand_count = 2u;
    instruction.operands[0] = load == CTOOL_TRUE ? ax : memory;
    instruction.operands[1] = load == CTOOL_TRUE ? memory : ax;
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_word_stack_immediate(cemit_context_t *context,
                                                     ctool_x86_mnemonic_t mnemonic,
                                                     ctool_i32 displacement, ctool_u16 immediate) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, 16u);
    if (mnemonic != CTOOL_X86_MN_AND && mnemonic != CTOOL_X86_MN_OR) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 4u), displacement, 0u);
    instruction.operands[0].width_bits = 16u;
    instruction.operands[1] =
        cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 16u, 16u, immediate);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_word_ax_immediate(cemit_context_t *context,
                                                  ctool_x86_mnemonic_t mnemonic,
                                                  ctool_u16 immediate) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, 16u);
    if (mnemonic != CTOOL_X86_MN_AND && mnemonic != CTOOL_X86_MN_OR &&
        mnemonic != CTOOL_X86_MN_TEST) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR16, 0u);
    instruction.operands[1] =
        cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 16u, 16u, immediate);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_repeat_string(cemit_context_t *context,
                                              ctool_x86_mnemonic_t mnemonic,
                                              ctool_u16 operand_bits) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, operand_bits);
    instruction.prefixes = CTOOL_X86_PREFIX_REP;
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_one_register(cemit_context_t *context,
                                             ctool_x86_mnemonic_t mnemonic,
                                             ctool_x86_reg_class_t class_id, ctool_u8 index,
                                             ctool_u16 operand_bits) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, operand_bits);
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_register_operand(class_id, index);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_two_registers(cemit_context_t *context,
                                              ctool_x86_mnemonic_t mnemonic,
                                              ctool_x86_reg_class_t left_class, ctool_u8 left_index,
                                              ctool_x86_reg_class_t right_class,
                                              ctool_u8 right_index, ctool_u16 operand_bits) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, operand_bits);
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(left_class, left_index);
    instruction.operands[1] = cemit_x86_register_operand(right_class, right_index);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_load_segment_absolute_register(cemit_context_t *context,
                                                               ctool_u8 destination_register,
                                                               ctool_u8 segment_register,
                                                               ctool_u32 address) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    if (destination_register >= 8u || segment_register >= 6u) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, destination_register);
    instruction.operands[1] = cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_NONE, 0u),
                                                       (ctool_i32)address, 32u);
    instruction.operands[1].as.memory.segment =
        cemit_x86_register(CTOOL_X86_REG_SEGMENT, segment_register);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_push_integer(cemit_context_t *context, ctool_u32 bits) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_PUSH, 32u);
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 32u, 32u, bits);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_push_stack_dword(cemit_context_t *context, ctool_u32 displacement) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_PUSH, 32u);
    if (displacement == 0u || displacement > 0x7fu) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 4u),
                                                       (ctool_i32)displacement, 8u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_move_register_constant(cemit_context_t *context,
                                                       ctool_u8 register_index, ctool_u32 bits) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    instruction.operands[1] = cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 32u, 32u, bits);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_move_register_symbol(cemit_context_t *context,
                                                     ctool_u8 register_index, ctool_u32 symbol) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    ctool_x86_encoding_t encoding;
    ctool_u32 offset;
    ctool_u32 relocation_offset;
    ctool_status_t status;
    if (register_index >= 8u) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    instruction.operands[1] = cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 32u, 32u, 0u);
    instruction.operands[1].as.value.kind = CTOOL_X86_VALUE_REFERENCE;
    instruction.operands[1].as.value.reference = symbol;
    status = cemit_x86_encode(context, &instruction, &encoding, &offset);
    if (status != CTOOL_OK) {
        return status;
    }
    if (encoding.size != 5u || encoding.field_count != 1u ||
        encoding.fields[0].kind != CTOOL_X86_FIELD_IMMEDIATE ||
        encoding.fields[0].operand_index != 1u ||
        encoding.fields[0].relocation != CTOOL_X86_RELOC_ABSOLUTE ||
        encoding.fields[0].byte_offset != 1u || encoding.fields[0].byte_width != 4u ||
        encoding.fields[0].pc_bias != 0u || encoding.fields[0].reference != symbol ||
        encoding.fields[0].encoded_addend != 0 ||
        cemit_add_overflows(offset, encoding.fields[0].byte_offset) == CTOOL_TRUE) {
        return CTOOL_ERR_INTERNAL;
    }
    relocation_offset = offset + encoding.fields[0].byte_offset;
    return cemit_add_relocation(context, context->active_text_section, relocation_offset, symbol,
                                CTOOL_ELF32_R_386_32, 0);
}

ctool_status_t cemit_x86_scale_register(cemit_context_t *context, ctool_u8 register_index,
                                               ctool_u32 scale) {
    ctool_status_t status;
    if (scale == 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    if (scale == 1u) {
        return CTOOL_OK;
    }
    status = cemit_x86_move_register_constant(context, 2u, scale);
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_IMUL, CTOOL_X86_REG_GPR32,
                                         register_index, CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_lea_parameter(cemit_context_t *context, ctool_u32 offset) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_LEA, 32u);
    if (offset > 0x7fffffffu) {
        return CTOOL_ERR_OVERFLOW;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 0u);
    instruction.operands[1] = cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 5u),
                                                       (ctool_i32)offset, 32u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_reserve_locals(cemit_context_t *context, ctool_u32 byte_count) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_SUB, 32u);
    if (byte_count == 0u) {
        return CTOOL_OK;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 4u);
    instruction.operands[1] =
        cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 32u, 0u, byte_count);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

static ctool_status_t cemit_x86_probe_stack(cemit_context_t *context) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_TEST, 32u);
    instruction.operand_count = 2u;
    instruction.operands[0] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 4u), 0, 0u);
    instruction.operands[1] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 4u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_reserve_fixed_frame(cemit_context_t *context,
                                                    ctool_u32 byte_count) {
    ctool_status_t status;
    if (byte_count <= CEMIT_STACK_PROBE_BYTES) {
        return cemit_x86_reserve_locals(context, byte_count);
    }
    status = CTOOL_OK;
    while (status == CTOOL_OK && byte_count != 0u) {
        ctool_u32 step =
            byte_count > CEMIT_STACK_PROBE_BYTES ? CEMIT_STACK_PROBE_BYTES : byte_count;
        status = cemit_x86_reserve_locals(context, step);
        if (status == CTOOL_OK) {
            status = cemit_x86_probe_stack(context);
        }
        byte_count -= step;
    }
    return status;
}

ctool_status_t cemit_x86_lea_local(cemit_context_t *context, ctool_u32 offset) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_LEA, 32u);
    if (offset == 0u || offset > 0x7fffffffu) {
        return CTOOL_ERR_OVERFLOW;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 0u);
    instruction.operands[1] = cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 5u),
                                                       0 - (ctool_i32)offset, 0u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_lea_stack(cemit_context_t *context, ctool_u8 register_index,
                                          ctool_u32 offset) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_LEA, 32u);
    if (offset > 0x7fffffffu) {
        return CTOOL_ERR_OVERFLOW;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    instruction.operands[1] = cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 4u),
                                                       (ctool_i32)offset, 0u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_load_frame(cemit_context_t *context, ctool_u8 register_index,
                                           ctool_u32 offset) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    if (offset > 0x7fffffffu) {
        return CTOOL_ERR_OVERFLOW;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    instruction.operands[1] = cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 5u),
                                                       (ctool_i32)offset, 32u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_load_eax(cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_layout_t *layout;
    ctool_x86_mnemonic_t mnemonic;
    ctool_x86_instruction_t instruction;
    ctool_u16 width_bits;
    if (type >= context->unit->layout.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->is_object == CTOOL_FALSE || layout->is_complete_object == CTOOL_FALSE ||
        (layout->size != 1u && layout->size != 2u && layout->size != 4u) ||
        (layout->is_integer == CTOOL_FALSE && layout->size != 4u)) {
        return CTOOL_ERR_INTERNAL;
    }
    width_bits = (ctool_u16)(layout->size * 8u);
    mnemonic = layout->size == 4u                ? CTOOL_X86_MN_MOV
               : layout->is_signed == CTOOL_TRUE ? CTOOL_X86_MN_MOVSX
                                                 : CTOOL_X86_MN_MOVZX;
    instruction = cemit_x86_instruction(mnemonic, 32u);
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 0u);
    instruction.operands[1] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 0u), 0, 0u);
    instruction.operands[1].width_bits = width_bits;
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_store_ecx_at_eax(cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_layout_t *layout;
    ctool_x86_reg_class_t register_class;
    ctool_u16 width_bits;
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    if (type >= context->unit->layout.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->is_object == CTOOL_FALSE || layout->is_complete_object == CTOOL_FALSE ||
        (layout->size != 1u && layout->size != 2u && layout->size != 4u) ||
        (layout->is_integer == CTOOL_FALSE && layout->size != 4u)) {
        return CTOOL_ERR_INTERNAL;
    }
    width_bits = (ctool_u16)(layout->size * 8u);
    register_class = layout->size == 1u   ? CTOOL_X86_REG_GPR8
                     : layout->size == 2u ? CTOOL_X86_REG_GPR16
                                          : CTOOL_X86_REG_GPR32;
    instruction.operand_bits = width_bits;
    instruction.operand_count = 2u;
    instruction.operands[0] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 0u), 0, 0u);
    instruction.operands[0].width_bits = width_bits;
    instruction.operands[1] = cemit_x86_register_operand(register_class, 1u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_atomic_memory_ecx(cemit_context_t *context,
                                                  ctool_x86_mnemonic_t mnemonic, ctool_u32 type,
                                                  ctool_bool locked) {
    const ctool_c_type_layout_t *layout;
    ctool_x86_reg_class_t register_class;
    ctool_x86_instruction_t instruction;
    ctool_u16 width_bits;
    if (type >= context->unit->layout.type_count ||
        (mnemonic != CTOOL_X86_MN_XCHG && mnemonic != CTOOL_X86_MN_XADD) ||
        (locked == CTOOL_TRUE && mnemonic != CTOOL_X86_MN_XADD)) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->is_integer == CTOOL_FALSE || layout->is_object == CTOOL_FALSE ||
        layout->is_complete_object == CTOOL_FALSE ||
        (layout->size != 1u && layout->size != 2u && layout->size != 4u)) {
        return CTOOL_ERR_INTERNAL;
    }
    width_bits = (ctool_u16)(layout->size * 8u);
    register_class = layout->size == 1u   ? CTOOL_X86_REG_GPR8
                     : layout->size == 2u ? CTOOL_X86_REG_GPR16
                                          : CTOOL_X86_REG_GPR32;
    instruction = cemit_x86_instruction(mnemonic, width_bits);
    instruction.prefixes = locked == CTOOL_TRUE ? CTOOL_X86_PREFIX_LOCK : 0u;
    instruction.operand_count = 2u;
    instruction.operands[0] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 0u), 0, 0u);
    instruction.operands[0].width_bits = width_bits;
    instruction.operands[1] = cemit_x86_register_operand(register_class, 1u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

static ctool_status_t cemit_x86_load_atomic_eax_at_edx(cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_layout_t *layout;
    ctool_x86_mnemonic_t mnemonic;
    ctool_x86_instruction_t instruction;
    ctool_u16 width_bits;
    if (type >= context->unit->layout.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->is_integer == CTOOL_FALSE || layout->is_object == CTOOL_FALSE ||
        layout->is_complete_object == CTOOL_FALSE ||
        (layout->size != 1u && layout->size != 2u && layout->size != 4u)) {
        return CTOOL_ERR_INTERNAL;
    }
    width_bits = (ctool_u16)(layout->size * 8u);
    mnemonic = layout->size == 4u                ? CTOOL_X86_MN_MOV
               : layout->is_signed == CTOOL_TRUE ? CTOOL_X86_MN_MOVSX
                                                 : CTOOL_X86_MN_MOVZX;
    instruction = cemit_x86_instruction(mnemonic, 32u);
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 0u);
    instruction.operands[1] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 2u), 0, 0u);
    instruction.operands[1].width_bits = width_bits;
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

static ctool_status_t cemit_x86_atomic_cmpxchg_edx_ebx(cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_layout_t *layout;
    ctool_x86_reg_class_t register_class;
    ctool_x86_instruction_t instruction;
    ctool_u16 width_bits;
    if (type >= context->unit->layout.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->is_integer == CTOOL_FALSE || layout->is_object == CTOOL_FALSE ||
        layout->is_complete_object == CTOOL_FALSE ||
        (layout->size != 1u && layout->size != 2u && layout->size != 4u)) {
        return CTOOL_ERR_INTERNAL;
    }
    width_bits = (ctool_u16)(layout->size * 8u);
    register_class = layout->size == 1u   ? CTOOL_X86_REG_GPR8
                     : layout->size == 2u ? CTOOL_X86_REG_GPR16
                                          : CTOOL_X86_REG_GPR32;
    instruction = cemit_x86_instruction(CTOOL_X86_MN_CMPXCHG, width_bits);
    instruction.prefixes = CTOOL_X86_PREFIX_LOCK;
    instruction.operand_count = 2u;
    instruction.operands[0] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 2u), 0, 0u);
    instruction.operands[0].width_bits = width_bits;
    instruction.operands[1] = cemit_x86_register_operand(register_class, 3u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_emit_atomic_fetch_or(cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_layout_t *layout;
    ctool_x86_reg_class_t register_class;
    ctool_u32 repeat_target;
    ctool_u32 repeat_patch = CTOOL_C_AST_NONE;
    ctool_u32 repeat_after = CTOOL_C_AST_NONE;
    ctool_status_t status;
    if (type >= context->unit->layout.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->is_integer == CTOOL_FALSE || layout->is_object == CTOOL_FALSE ||
        layout->is_complete_object == CTOOL_FALSE ||
        (layout->size != 1u && layout->size != 2u && layout->size != 4u)) {
        return CTOOL_ERR_INTERNAL;
    }
    register_class = layout->size == 1u   ? CTOOL_X86_REG_GPR8
                     : layout->size == 2u ? CTOOL_X86_REG_GPR16
                                          : CTOOL_X86_REG_GPR32;
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 3u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_atomic_eax_at_edx(context, type);
    }
    repeat_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 3u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_OR, register_class, 3u,
                                         register_class, 1u, (ctool_u16)(layout->size * 8u));
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_atomic_cmpxchg_edx_ebx(context, type);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JNE, &repeat_patch, &repeat_after);
    }
    if (status == CTOOL_OK) {
        status =
            cemit_patch_branch(context->active_text, repeat_patch, repeat_after, repeat_target);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 3u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_canonicalize_eax_lane(context, type);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_canonicalize_eax_lane(cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_layout_t *layout;
    ctool_x86_reg_class_t source_class;
    ctool_x86_mnemonic_t mnemonic;
    if (type >= context->unit->layout.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->is_integer == CTOOL_FALSE || layout->is_object == CTOOL_FALSE ||
        layout->is_complete_object == CTOOL_FALSE ||
        (layout->size != 1u && layout->size != 2u && layout->size != 4u)) {
        return CTOOL_ERR_INTERNAL;
    }
    if (layout->size == 4u) {
        return CTOOL_OK;
    }
    source_class = layout->size == 1u ? CTOOL_X86_REG_GPR8 : CTOOL_X86_REG_GPR16;
    mnemonic = layout->is_signed == CTOOL_TRUE ? CTOOL_X86_MN_MOVSX : CTOOL_X86_MN_MOVZX;
    return cemit_x86_two_registers(context, mnemonic, CTOOL_X86_REG_GPR32, 0u, source_class, 0u,
                                   32u);
}

ctool_status_t cemit_x86_convert_eax_to_integer(cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
    ctool_status_t status;
    if (node == (const ctool_c_type_node_t *)0) {
        return CTOOL_ERR_INTERNAL;
    }
    if (node->kind != CTOOL_C_TYPE_BOOL) {
        return cemit_x86_canonicalize_eax_lane(context, type);
    }
    status = cemit_x86_two_registers(context, CTOOL_X86_MN_TEST, CTOOL_X86_REG_GPR32, 0u,
                                     CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_SETNE, CTOOL_X86_REG_GPR8, 0u, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOVZX, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR8, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_canonicalize_scalar_eax(cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_layout_t *layout;
    if (type >= context->unit->layout.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->is_integer == CTOOL_TRUE) {
        return cemit_x86_canonicalize_eax_lane(context, type);
    }
    return layout->is_object == CTOOL_TRUE && layout->is_complete_object == CTOOL_TRUE &&
                   layout->size == 4u
               ? CTOOL_OK
               : CTOOL_ERR_INTERNAL;
}

ctool_status_t cemit_x86_add_register_constant(cemit_context_t *context,
                                                      ctool_u8 register_index, ctool_u32 value) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_ADD, 32u);
    if (value == 0u) {
        return CTOOL_OK;
    }
    if (register_index >= 8u) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    instruction.operands[1] = cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 32u, 0u, value);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_enter_extended_precision(cemit_context_t *context) {
    ctool_status_t status = cemit_x86_reserve_locals(context, 4u);
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FNSTCW, 4u, 0);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FNSTCW, 4u, 2);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_word_stack_immediate(context, CTOOL_X86_MN_AND, 2, 0xfcffu);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_word_stack_immediate(context, CTOOL_X86_MN_OR, 2, 0x0300u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FLDCW, 4u, 2);
    }
    return status;
}

ctool_status_t cemit_x86_leave_extended_precision(cemit_context_t *context) {
    ctool_status_t status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FLDCW, 4u, 0);
    return status == CTOOL_OK ? cemit_x86_add_register_constant(context, 4u, 4u) : status;
}

ctool_status_t cemit_x86_add_eax_constant(cemit_context_t *context, ctool_u32 value) {
    return cemit_x86_add_register_constant(context, 0u, value);
}

ctool_status_t cemit_x86_shift_register(cemit_context_t *context,
                                               ctool_x86_mnemonic_t mnemonic,
                                               ctool_u8 register_index, ctool_u32 count) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, 32u);
    if (count >= 32u || (mnemonic != CTOOL_X86_MN_SHL && mnemonic != CTOOL_X86_MN_SHR &&
                         mnemonic != CTOOL_X86_MN_SAR && mnemonic != CTOOL_X86_MN_RCL &&
                         mnemonic != CTOOL_X86_MN_RCR)) {
        return CTOOL_ERR_INTERNAL;
    }
    if (count == 0u) {
        return CTOOL_OK;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    instruction.operands[1] = cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 8u, 8u, count);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_shift_eax(cemit_context_t *context, ctool_x86_mnemonic_t mnemonic,
                                          ctool_u32 count) {
    return cemit_x86_shift_register(context, mnemonic, 0u, count);
}

ctool_status_t cemit_x86_and_register_constant(cemit_context_t *context,
                                                      ctool_u8 register_index, ctool_u32 value) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_AND, 32u);
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    instruction.operands[1] = cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 32u, 0u, value);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_store_eax_at_edx(cemit_context_t *context) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    instruction.operand_count = 2u;
    instruction.operands[0] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 2u), 0, 32u);
    instruction.operands[1] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 0u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_load_stack(cemit_context_t *context, ctool_u8 register_index,
                                           ctool_u32 stack_offset) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    if (stack_offset > 0x7fffffffu) {
        return CTOOL_ERR_OVERFLOW;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    instruction.operands[1] = cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 4u),
                                                       (ctool_i32)stack_offset, 0u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_store_stack(cemit_context_t *context, ctool_u32 stack_offset,
                                            ctool_u8 register_index) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    if (stack_offset > 0x7fffffffu) {
        return CTOOL_ERR_OVERFLOW;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 4u),
                                                       (ctool_i32)stack_offset, 0u);
    instruction.operands[1] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_store_local_register(cemit_context_t *context,
                                                     ctool_u32 local_offset, ctool_u32 byte_offset,
                                                     ctool_u8 register_index) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    ctool_i32 displacement;
    if (local_offset == 0u || local_offset > 0x7fffffffu || byte_offset > local_offset) {
        return CTOOL_ERR_INTERNAL;
    }
    displacement = 0 - (ctool_i32)local_offset + (ctool_i32)byte_offset;
    instruction.operand_count = 2u;
    instruction.operands[0] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 5u), displacement, 32u);
    instruction.operands[1] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_load_local_register(cemit_context_t *context,
                                                    ctool_u8 register_index, ctool_u32 local_offset,
                                                    ctool_u32 byte_offset) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    ctool_i32 displacement;
    if (local_offset == 0u || local_offset > 0x7fffffffu || byte_offset > local_offset) {
        return CTOOL_ERR_INTERNAL;
    }
    displacement = 0 - (ctool_i32)local_offset + (ctool_i32)byte_offset;
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    instruction.operands[1] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 5u), displacement, 32u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

static ctool_status_t cemit_x86_load_register_at_register_encoding(cemit_context_t *context,
                                                                   ctool_u8 destination_register,
                                                                   ctool_u8 address_register,
                                                                   ctool_u32 byte_offset,
                                                                   ctool_u16 displacement_bits) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    if (byte_offset > 0x7fffffffu) {
        return CTOOL_ERR_OVERFLOW;
    }
    if (displacement_bits != 0u && displacement_bits != 32u) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, destination_register);
    instruction.operands[1] =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, address_register),
                                 (ctool_i32)byte_offset, displacement_bits);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_load_register_at_register(cemit_context_t *context,
                                                          ctool_u8 destination_register,
                                                          ctool_u8 address_register,
                                                          ctool_u32 byte_offset) {
    return cemit_x86_load_register_at_register_encoding(context, destination_register,
                                                        address_register, byte_offset, 32u);
}

ctool_status_t cemit_x86_load_register_at_register_compact(cemit_context_t *context,
                                                                  ctool_u8 destination_register,
                                                                  ctool_u8 address_register,
                                                                  ctool_u32 byte_offset) {
    return cemit_x86_load_register_at_register_encoding(context, destination_register,
                                                        address_register, byte_offset, 0u);
}

ctool_status_t cemit_x86_store_register_at_register_offset(cemit_context_t *context,
                                                                  ctool_u8 address_register,
                                                                  ctool_u32 byte_offset,
                                                                  ctool_u8 source_register) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    if (byte_offset > 0x7fffffffu) {
        return CTOOL_ERR_OVERFLOW;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_memory_operand(
        cemit_x86_register(CTOOL_X86_REG_GPR32, address_register), (ctool_i32)byte_offset, 0u);
    instruction.operands[1] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, source_register);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_store_register_at_register(cemit_context_t *context,
                                                           ctool_u8 address_register,
                                                           ctool_u8 source_register) {
    return cemit_x86_store_register_at_register_offset(context, address_register, 0u,
                                                       source_register);
}

ctool_status_t cemit_x86_binary_register_at_register(cemit_context_t *context,
                                                            ctool_x86_mnemonic_t mnemonic,
                                                            ctool_u8 destination_register,
                                                            ctool_u8 address_register,
                                                            ctool_u32 byte_offset) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, 32u);
    if (byte_offset > 0x7fffffffu ||
        (mnemonic != CTOOL_X86_MN_ADC && mnemonic != CTOOL_X86_MN_ADD &&
         mnemonic != CTOOL_X86_MN_AND && mnemonic != CTOOL_X86_MN_CMP &&
         mnemonic != CTOOL_X86_MN_IMUL && mnemonic != CTOOL_X86_MN_OR &&
         mnemonic != CTOOL_X86_MN_SBB && mnemonic != CTOOL_X86_MN_SUB &&
         mnemonic != CTOOL_X86_MN_XOR)) {
        return CTOOL_ERR_INTERNAL;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, destination_register);
    instruction.operands[1] = cemit_x86_memory_operand(
        cemit_x86_register(CTOOL_X86_REG_GPR32, address_register), (ctool_i32)byte_offset, 32u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_branch(cemit_context_t *context, ctool_x86_mnemonic_t mnemonic,
                                       ctool_u32 *patch_out, ctool_u32 *after_out) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, 32u);
    ctool_x86_encoding_t encoding;
    ctool_u32 offset;
    ctool_status_t status;
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_value_operand(CTOOL_X86_OPERAND_RELATIVE, 32u, 32u, 0u);
    status = cemit_x86_encode(context, &instruction, &encoding, &offset);
    if (status != CTOOL_OK) {
        return status;
    }
    if (encoding.field_count != 1u || encoding.fields[0].kind != CTOOL_X86_FIELD_RELATIVE ||
        encoding.fields[0].byte_width != 4u || encoding.size < 4u ||
        encoding.fields[0].byte_offset > encoding.size - 4u) {
        return CTOOL_ERR_INTERNAL;
    }
    *patch_out = offset + encoding.fields[0].byte_offset;
    *after_out = offset + encoding.size;
    return CTOOL_OK;
}

ctool_status_t cemit_x86_short_branch(cemit_context_t *context,
                                             ctool_x86_mnemonic_t mnemonic, ctool_u32 *patch_out,
                                             ctool_u32 *after_out) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, 32u);
    ctool_x86_encoding_t encoding;
    ctool_u32 offset;
    ctool_status_t status;
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_value_operand(CTOOL_X86_OPERAND_RELATIVE, 32u, 8u, 0u);
    status = cemit_x86_encode(context, &instruction, &encoding, &offset);
    if (status != CTOOL_OK) {
        return status;
    }
    if (encoding.field_count != 1u || encoding.fields[0].kind != CTOOL_X86_FIELD_RELATIVE ||
        encoding.fields[0].byte_width != 1u || encoding.fields[0].byte_offset >= encoding.size) {
        return CTOOL_ERR_INTERNAL;
    }
    *patch_out = offset + encoding.fields[0].byte_offset;
    *after_out = offset + encoding.size;
    return CTOOL_OK;
}

ctool_status_t cemit_patch_branch(ctool_buffer_t *text, ctool_u32 patch, ctool_u32 after,
                                         ctool_u32 target) {
    ctool_u32 displacement;
    if (target >= after) {
        if (target - after > 0x7fffffffu) {
            return CTOOL_ERR_OVERFLOW;
        }
        displacement = target - after;
    } else {
        ctool_u32 magnitude = after - target;
        if (magnitude > 0x80000000u) {
            return CTOOL_ERR_OVERFLOW;
        }
        displacement = 0u - magnitude;
    }
    return ctool_buffer_patch_le32(text, patch, displacement);
}

ctool_status_t cemit_patch_short_branch(ctool_buffer_t *text, ctool_u32 patch,
                                               ctool_u32 after, ctool_u32 target) {
    ctool_u32 displacement;
    if (target >= after) {
        if (target - after > 0x7fu) {
            return CTOOL_ERR_OVERFLOW;
        }
        displacement = target - after;
    } else {
        ctool_u32 magnitude = after - target;
        if (magnitude > 0x80u) {
            return CTOOL_ERR_OVERFLOW;
        }
        displacement = 0u - magnitude;
    }
    return ctool_buffer_patch_u8(text, patch, (ctool_u8)displacement);
}
