/**
 * @file cupidc_emit_calls.cc
 * @brief Emit CupidC calls using the i386 calling convention.
 *
 * Lays out the outgoing argument area and emits direct and indirect calls,
 * including aggregate values and hidden result storage.
 */

#include "cupidc_emit_internal.h"

ctool_status_t cemit_x86_discard_arguments(cemit_context_t *context, ctool_u32 byte_count) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_ADD, 32u);
    if (byte_count == 0u) {
        return CTOOL_OK;
    }
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 4u);
    instruction.operands[1] =
        cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 32u, 0u, byte_count);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

static ctool_status_t cemit_call_stack_padding(ctool_u32 stack_base_residue, ctool_u32 frame_size,
                                               ctool_u32 stack_depth, ctool_u32 reserved_bytes,
                                               ctool_u32 *padding_out) {
    ctool_u32 stack_bytes;
    ctool_u32 residue;
    if (padding_out == (ctool_u32 *)0 || stack_base_residue > 15u ||
        (stack_base_residue & 3u) != 0u || (frame_size & 3u) != 0u || (reserved_bytes & 3u) != 0u ||
        cemit_multiply_overflows(stack_depth, 4u) == CTOOL_TRUE) {
        return CTOOL_ERR_INTERNAL;
    }
    stack_bytes = stack_depth * 4u;
    residue = (stack_base_residue + 16u - (frame_size & 15u) - (stack_bytes & 15u)) & 15u;
    *padding_out = (residue + 16u - (reserved_bytes & 15u)) & 15u;
    return (*padding_out & 3u) == 0u ? CTOOL_OK : CTOOL_ERR_INTERNAL;
}

/* Arguments are evaluated in source order and pushed on the semantic
 * stack. Starting with the top word and pushing the saved words in that
 * order both reverses them and leaves the alignment gap above them. */
static ctool_status_t cemit_x86_prepare_word_arguments(cemit_context_t *context,
                                                       ctool_u32 count, ctool_u32 padding) {
    ctool_u32 index;
    ctool_u32 bytes;
    ctool_status_t status = CTOOL_OK;
    if ((padding & 3u) != 0u || padding > 12u ||
        cemit_multiply_overflows(count, 4u) == CTOOL_TRUE) {
        return CTOOL_ERR_INTERNAL;
    }
    if (count == 0u || (count == 1u && padding == 0u)) {
        return cemit_x86_reserve_locals(context, padding);
    }
    if (count <= 2u) {
        for (index = 0u; status == CTOOL_OK && index < count; index++) {
            status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32,
                                           (ctool_u8)(1u + index), 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_reserve_locals(context, padding);
        }
        for (index = 0u; status == CTOOL_OK && index < count; index++) {
            status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32,
                                           (ctool_u8)(1u + index), 32u);
        }
        return status;
    }
    for (index = 0u; status == CTOOL_OK && index < count / 2u; index++) {
        ctool_u32 low_offset = index * 4u;
        ctool_u32 high_offset = (count - 1u - index) * 4u;
        status = cemit_x86_load_stack(context, 1u, high_offset);
        if (status == CTOOL_OK) {
            status = cemit_x86_load_stack(context, 2u, low_offset);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_stack(context, high_offset, 2u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_stack(context, low_offset, 1u);
        }
    }
    if (status != CTOOL_OK || padding == 0u) {
        return status;
    }
    bytes = count * 4u;
    status = cemit_x86_reserve_locals(context, padding);
    for (index = 0u; status == CTOOL_OK && index < bytes; index += 4u) {
        if (cemit_add_overflows(padding, index) == CTOOL_TRUE) {
            return CTOOL_ERR_OVERFLOW;
        }
        status = cemit_x86_load_stack(context, 1u, padding + index);
        if (status == CTOOL_OK) {
            status = cemit_x86_store_stack(context, index, 1u);
        }
    }
    return status;
}

static ctool_status_t cemit_x86_zero_stack_area(cemit_context_t *context, ctool_u32 byte_count) {
    ctool_status_t status;
    if (byte_count == 0u) {
        return CTOOL_OK;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 7u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_stack(context, 7u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_constant(context, 1u, byte_count);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_CLD);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_repeat_string(context, CTOOL_X86_MN_STOSB, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 7u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_copy_edx_to_eax(cemit_context_t *context, ctool_u32 byte_count) {
    ctool_status_t status;
    if (byte_count == 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 6u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 7u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 6u,
                                         CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 7u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_constant(context, 1u, byte_count);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_CLD);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_repeat_string(context, CTOOL_X86_MN_MOVSB, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 7u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 6u, 32u);
    }
    return status;
}

/* EAX holds the current cursor and EDX holds the cursor object's address. */
ctool_status_t cemit_x86_push_variadic_snapshot(cemit_context_t *context,
                                                       ctool_u32 temporary_offset,
                                                       ctool_u32 cursor_type,
                                                       ctool_u32 value_type) {
    const ctool_c_type_layout_t *layout;
    ctool_u32 byte_count;
    ctool_u32 slot_size;
    ctool_status_t status;
    if (value_type >= context->unit->layout.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[value_type];
    byte_count = layout->size;
    if (byte_count == 0u || layout->alignment == 0u ||
        (layout->alignment & (layout->alignment - 1u)) != 0u || temporary_offset < byte_count ||
        temporary_offset > 0x7fffffffu || (temporary_offset & (layout->alignment - 1u)) != 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_align_value(byte_count, 4u, &slot_size);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 2u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_local(context, temporary_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_copy_edx_to_eax(context, byte_count);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_add_eax_constant(context, slot_size);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 1u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_ecx_at_eax(context, cursor_type);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_local(context, temporary_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_return_and_pop(cemit_context_t *context, ctool_u32 byte_count) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_RET, 32u);
    if (byte_count > 0xffffu) {
        return CTOOL_ERR_OVERFLOW;
    }
    instruction.operand_count = 1u;
    instruction.operands[0] =
        cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 16u, 16u, byte_count);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_call_symbol(cemit_context_t *context, ctool_u32 symbol) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_CALL, 32u);
    ctool_x86_encoding_t encoding;
    ctool_u32 offset;
    ctool_u32 relocation_offset;
    ctool_status_t status;
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_value_operand(CTOOL_X86_OPERAND_RELATIVE, 32u, 32u, 0u);
    instruction.operands[0].as.value.kind = CTOOL_X86_VALUE_REFERENCE;
    instruction.operands[0].as.value.reference = symbol;
    status = cemit_x86_encode(context, &instruction, &encoding, &offset);
    if (status != CTOOL_OK) {
        return status;
    }
    if (encoding.field_count != 1u || encoding.fields[0].kind != CTOOL_X86_FIELD_RELATIVE ||
        encoding.fields[0].relocation != CTOOL_X86_RELOC_PC_RELATIVE ||
        encoding.fields[0].byte_width != 4u || encoding.fields[0].pc_bias != 4u ||
        encoding.fields[0].reference != symbol || encoding.fields[0].encoded_addend != -4 ||
        encoding.size < 4u || encoding.fields[0].byte_offset > encoding.size - 4u ||
        cemit_add_overflows(offset, encoding.fields[0].byte_offset) == CTOOL_TRUE) {
        return CTOOL_ERR_INTERNAL;
    }
    relocation_offset = offset + encoding.fields[0].byte_offset;
    return cemit_add_relocation(context, context->active_text_section, relocation_offset, symbol,
                                CTOOL_ELF32_R_386_PC32, encoding.fields[0].encoded_addend);
}

static ctool_status_t cemit_x86_call_register(cemit_context_t *context, ctool_u8 register_index) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_CALL, 32u);
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_jump_register(cemit_context_t *context, ctool_u8 register_index) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_JMP, 32u);
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, register_index);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

ctool_status_t cemit_x86_push_symbol(cemit_context_t *context, ctool_u32 symbol) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_PUSH, 32u);
    ctool_x86_encoding_t encoding;
    ctool_u32 offset;
    ctool_u32 relocation_offset;
    ctool_status_t status;
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 32u, 32u, 0u);
    instruction.operands[0].as.value.kind = CTOOL_X86_VALUE_REFERENCE;
    instruction.operands[0].as.value.reference = symbol;
    status = cemit_x86_encode(context, &instruction, &encoding, &offset);
    if (status != CTOOL_OK) {
        return status;
    }
    if (encoding.size != 5u || encoding.field_count != 1u ||
        encoding.fields[0].kind != CTOOL_X86_FIELD_IMMEDIATE ||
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

ctool_bool cemit_call_argument_count_is_valid(const ctool_c_type_node_t *function_type,
                                                     const ctool_c_ir_instruction_t *instruction) {
    return function_type != (const ctool_c_type_node_t *)0 &&
                   instruction != (const ctool_c_ir_instruction_t *)0 &&
                   function_type->kind == CTOOL_C_TYPE_FUNCTION &&
                   ((function_type->has_prototype == CTOOL_TRUE &&
                     instruction->argument_count >= function_type->parameter_count &&
                     (function_type->variadic == CTOOL_TRUE ||
                      instruction->argument_count == function_type->parameter_count)) ||
                    (function_type->has_prototype == CTOOL_FALSE &&
                     function_type->parameter_count == 0u &&
                     function_type->variadic == CTOOL_FALSE)) &&
                   instruction->argument_count <= 0x1fffffffu
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_validate_argument_type_slices(cemit_context_t *context) {
    ctool_bool valid = CTOOL_FALSE;
    ctool_status_t status = ctool_c_ir_validate_call_slices(context->unit, &context->ir, &valid);
    if (status != CTOOL_OK) {
        return CTOOL_ERR_INTERNAL;
    }
    return valid == CTOOL_TRUE ? CTOOL_OK
                               : cemit_invalid_unit(context, (const ctool_c_pp_location_t *)0);
}

static ctool_status_t cemit_call_argument_transport_type(
    cemit_context_t *context, const ctool_c_type_node_t *function_type,
    const ctool_c_ir_instruction_t *instruction, ctool_u32 argument, ctool_u32 *type_out) {
    ctool_u32 actual_type;
    if (function_type == (const ctool_c_type_node_t *)0 ||
        instruction == (const ctool_c_ir_instruction_t *)0 || type_out == (ctool_u32 *)0 ||
        cemit_call_argument_count_is_valid(function_type, instruction) == CTOOL_FALSE ||
        argument >= instruction->argument_count ||
        instruction->first_argument_type > context->ir.argument_type_count ||
        instruction->argument_count >
            context->ir.argument_type_count - instruction->first_argument_type ||
        context->ir.argument_types == (const ctool_u32 *)0) {
        return CTOOL_ERR_INTERNAL;
    }
    actual_type = context->ir.argument_types[instruction->first_argument_type + argument];
    if (actual_type >= context->unit->graph.type_count ||
        actual_type >= context->unit->layout.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    if (argument < function_type->parameter_count) {
        ctool_u32 declared_type =
            context->unit->graph.parameter_types[function_type->first_parameter + argument];
        if ((cemit_ir_type_is_value_scalar(context, declared_type) == CTOOL_TRUE &&
             cemit_ir_type_is_value_scalar(context, actual_type) == CTOOL_TRUE &&
             cemit_ir_scalar_types_match(context, declared_type, actual_type) == CTOOL_TRUE) ||
            cemit_ir_record_types_match(context, declared_type, actual_type) == CTOOL_TRUE) {
            *type_out = declared_type;
            return CTOOL_OK;
        }
        return CTOOL_ERR_INTERNAL;
    }
    if (cemit_ir_type_is_variadic_argument(context, actual_type) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    *type_out = actual_type;
    return CTOOL_OK;
}

static ctool_status_t cemit_call_uses_outgoing_area(cemit_context_t *context,
                                                    const ctool_c_type_node_t *function_type,
                                                    const ctool_c_ir_instruction_t *instruction,
                                                    ctool_bool *uses_outgoing_area_out) {
    ctool_u32 argument;
    if (uses_outgoing_area_out == (ctool_bool *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    *uses_outgoing_area_out = cemit_ir_function_returns_record(context, function_type);
    for (argument = 0u; argument < instruction->argument_count; argument++) {
        ctool_u32 transport_type;
        ctool_status_t status = cemit_call_argument_transport_type(
            context, function_type, instruction, argument, &transport_type);
        if (status != CTOOL_OK) {
            return status;
        }
        if (cemit_ir_type_is_record_value(context, transport_type) == CTOOL_TRUE ||
            cemit_ir_type_is_wide_integer(context, transport_type) == CTOOL_TRUE ||
            (cemit_ir_type_is_floating_value(context, transport_type) == CTOOL_TRUE &&
             context->unit->layout.types[transport_type].size > 4u)) {
            *uses_outgoing_area_out = CTOOL_TRUE;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cemit_emit_outgoing_area_call(cemit_context_t *context,
                                                    const ctool_c_ir_instruction_t *instruction,
                                                    const ctool_c_type_node_t *function_type,
                                                    ctool_bool direct, ctool_u32 symbol,
                                                    ctool_u32 temporary_offset,
                                                    ctool_u32 stack_base_residue,
                                                    ctool_u32 frame_size, ctool_u32 stack_depth) {
    ctool_bool structure_result = cemit_ir_function_returns_record(context, function_type);
    ctool_bool wide_result = cemit_ir_type_is_wide_integer(context, instruction->type);
    ctool_bool floating_result = cemit_ir_type_is_floating_value(context, instruction->type);
    ctool_u32 hidden_bytes = structure_result == CTOOL_TRUE ? 4u : 0u;
    ctool_u32 outgoing_bytes = hidden_bytes;
    ctool_u32 reserved_bytes;
    ctool_u32 placeholder_bytes;
    ctool_u32 destination_offset = hidden_bytes;
    ctool_u32 padding;
    ctool_u32 argument;
    ctool_status_t status = CTOOL_OK;
    if (function_type == (const ctool_c_type_node_t *)0 ||
        function_type->kind != CTOOL_C_TYPE_FUNCTION ||
        function_type->parameter_count > 0x1fffffffu ||
        cemit_call_argument_count_is_valid(function_type, instruction) == CTOOL_FALSE ||
        (direct != CTOOL_FALSE && direct != CTOOL_TRUE)) {
        return CTOOL_ERR_INTERNAL;
    }
    for (argument = 0u; argument < instruction->argument_count; argument++) {
        ctool_u32 transport_type;
        ctool_u32 argument_size;
        status = cemit_call_argument_transport_type(context, function_type, instruction, argument,
                                                    &transport_type);
        if (status == CTOOL_OK) {
            status = cemit_ir_argument_size(context, transport_type, &argument_size);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (cemit_add_overflows(outgoing_bytes, argument_size) == CTOOL_TRUE ||
            outgoing_bytes + argument_size > 0x7fffffffu) {
            return CTOOL_ERR_OVERFLOW;
        }
        outgoing_bytes += argument_size;
    }
    if (cemit_multiply_overflows(instruction->argument_count, 4u) == CTOOL_TRUE) {
        return CTOOL_ERR_OVERFLOW;
    }
    placeholder_bytes = instruction->argument_count * 4u;
    if (direct == CTOOL_FALSE) {
        if (cemit_add_overflows(placeholder_bytes, 4u) == CTOOL_TRUE) {
            return CTOOL_ERR_OVERFLOW;
        }
        placeholder_bytes += 4u;
    }
    if (structure_result == CTOOL_TRUE) {
        const ctool_c_type_layout_t *layout = &context->unit->layout.types[instruction->type];
        if (temporary_offset == CTOOL_C_AST_NONE || temporary_offset == 0u ||
            temporary_offset < layout->size || temporary_offset > 0x7fffffffu ||
            (temporary_offset & (layout->alignment - 1u)) != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
    } else if (wide_result == CTOOL_TRUE ||
               (floating_result == CTOOL_TRUE &&
                context->unit->layout.types[instruction->type].size == 8u)) {
        const ctool_c_type_layout_t *layout = &context->unit->layout.types[instruction->type];
        if (temporary_offset == CTOOL_C_AST_NONE || temporary_offset == 0u ||
            temporary_offset < layout->size || temporary_offset > 0x7fffffffu ||
            (temporary_offset & (layout->alignment - 1u)) != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
    }
    status = cemit_call_stack_padding(stack_base_residue, frame_size, stack_depth, outgoing_bytes,
                                      &padding);
    if (status != CTOOL_OK || cemit_add_overflows(outgoing_bytes, padding) == CTOOL_TRUE) {
        return status == CTOOL_OK ? CTOOL_ERR_OVERFLOW : status;
    }
    reserved_bytes = outgoing_bytes + padding;
    status = cemit_x86_reserve_locals(context, reserved_bytes);
    if (status == CTOOL_OK) {
        status = cemit_x86_zero_stack_area(context, outgoing_bytes);
    }
    if (status == CTOOL_OK && structure_result == CTOOL_TRUE) {
        status = cemit_x86_lea_local(context, temporary_offset);
        if (status == CTOOL_OK) {
            status = cemit_x86_store_stack(context, 0u, 0u);
        }
    }
    for (argument = 0u; status == CTOOL_OK && argument < instruction->argument_count; argument++) {
        ctool_u32 transport_type;
        ctool_u32 argument_size;
        ctool_u32 handle_offset;
        status = cemit_call_argument_transport_type(context, function_type, instruction, argument,
                                                    &transport_type);
        if (status == CTOOL_OK) {
            status = cemit_ir_argument_size(context, transport_type, &argument_size);
        }
        if (status != CTOOL_OK ||
            cemit_multiply_overflows(instruction->argument_count - 1u - argument, 4u) ==
                CTOOL_TRUE) {
            return status == CTOOL_OK ? CTOOL_ERR_OVERFLOW : status;
        }
        handle_offset = (instruction->argument_count - 1u - argument) * 4u;
        if (cemit_add_overflows(reserved_bytes, handle_offset) == CTOOL_TRUE) {
            return CTOOL_ERR_OVERFLOW;
        }
        handle_offset += reserved_bytes;
        status = cemit_x86_load_stack(context, 2u, handle_offset);
        if (status == CTOOL_OK &&
            cemit_ir_type_is_represented_scalar(context, transport_type) == CTOOL_TRUE) {
            status = cemit_x86_store_stack(context, destination_offset, 2u);
        } else if (status == CTOOL_OK) {
            status = cemit_x86_lea_stack(context, 0u, destination_offset);
            if (status == CTOOL_OK) {
                status = cemit_x86_copy_edx_to_eax(
                    context, context->unit->layout.types[transport_type].size);
            }
        }
        if (status == CTOOL_OK) {
            if (cemit_add_overflows(destination_offset, argument_size) == CTOOL_TRUE) {
                return CTOOL_ERR_OVERFLOW;
            }
            destination_offset += argument_size;
        }
    }
    if (status != CTOOL_OK || destination_offset != outgoing_bytes) {
        return status == CTOOL_OK ? CTOOL_ERR_INTERNAL : status;
    }
    if (direct == CTOOL_FALSE) {
        ctool_u32 callee_offset;
        if (cemit_multiply_overflows(instruction->argument_count, 4u) == CTOOL_TRUE ||
            cemit_add_overflows(reserved_bytes, instruction->argument_count * 4u) == CTOOL_TRUE) {
            return CTOOL_ERR_OVERFLOW;
        }
        callee_offset = reserved_bytes + instruction->argument_count * 4u;
        status = cemit_x86_load_stack(context, 0u, callee_offset);
        if (status == CTOOL_OK) {
            status = cemit_x86_call_register(context, 0u);
        }
    } else {
        status = cemit_x86_call_symbol(context, symbol);
    }
    if (status == CTOOL_OK) {
        ctool_u32 cleanup = outgoing_bytes - hidden_bytes;
        if (cemit_add_overflows(cleanup, padding) == CTOOL_TRUE) {
            return CTOOL_ERR_OVERFLOW;
        }
        cleanup += padding;
        if (cemit_add_overflows(cleanup, placeholder_bytes) == CTOOL_TRUE) {
            return CTOOL_ERR_OVERFLOW;
        }
        cleanup += placeholder_bytes;
        status = cemit_x86_discard_arguments(context, cleanup);
    }
    if (status == CTOOL_OK && wide_result == CTOOL_TRUE) {
        status = cemit_x86_push_wide_result_snapshot(context, temporary_offset);
    } else if (status == CTOOL_OK && floating_result == CTOOL_TRUE) {
        status = cemit_x86_push_floating_result(context, instruction->type, temporary_offset);
    } else if (status == CTOOL_OK && structure_result == CTOOL_FALSE &&
               cemit_ir_type_is_void(context, instruction->type) == CTOOL_FALSE) {
        status = cemit_x86_canonicalize_scalar_eax(context, instruction->type);
    }
    if (status == CTOOL_OK && wide_result == CTOOL_FALSE && floating_result == CTOOL_FALSE &&
        cemit_ir_type_is_void(context, instruction->type) == CTOOL_FALSE) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t
cemit_emit_direct_call(cemit_context_t *context, const ctool_c_ir_instruction_t *instruction,
                       ctool_u32 temporary_offset, ctool_u32 returns_twice_spill_offset,
                       ctool_u32 stack_base_residue, ctool_u32 frame_size, ctool_u32 stack_depth) {
    const ctool_c_binding_t *binding;
    const ctool_c_type_node_t *function_type;
    ctool_bool uses_outgoing_area;
    ctool_bool rotate_folded = CTOOL_FALSE;
    ctool_bool returns_twice;
    ctool_u32 argument_bytes;
    ctool_u32 padding;
    ctool_u32 symbol;
    ctool_status_t status = CTOOL_OK;
    if (instruction->reference >= context->unit->binding_count ||
        instruction->input_type >= context->unit->graph.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    binding = &context->unit->bindings[instruction->reference];
    returns_twice =
        (binding->attributes & CTOOL_C_DECL_ATTR_RETURNS_TWICE) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
    function_type = cemit_unwrapped_type(context, instruction->input_type);
    if (binding->kind != CTOOL_C_BINDING_FUNCTION ||
        cemit_ir_function_types_match(context, binding->type, instruction->input_type) ==
            CTOOL_FALSE ||
        function_type == (const ctool_c_type_node_t *)0 ||
        function_type->kind != CTOOL_C_TYPE_FUNCTION ||
        function_type->referenced_type != instruction->type ||
        function_type->first_parameter > context->unit->graph.parameter_type_count ||
        function_type->parameter_count >
            context->unit->graph.parameter_type_count - function_type->first_parameter ||
        function_type->parameter_count > 0x1fffffffu ||
        cemit_call_argument_count_is_valid(function_type, instruction) == CTOOL_FALSE ||
        (cemit_ir_type_is_void(context, instruction->type) == CTOOL_FALSE &&
         cemit_ir_type_is_value_scalar(context, instruction->type) == CTOOL_FALSE &&
         cemit_ir_type_is_record_value(context, instruction->type) == CTOOL_FALSE) ||
        instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        instruction->conversion != CTOOL_C_CONVERSION_NONE || instruction->integer_bits != 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status =
        cemit_call_uses_outgoing_area(context, function_type, instruction, &uses_outgoing_area);
    if (status != CTOOL_OK) {
        return status;
    }
    if (returns_twice == CTOOL_TRUE && uses_outgoing_area == CTOOL_TRUE) {
        return cemit_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                                  &instruction->location,
                                  "returns_twice calls currently require four-byte cdecl arguments "
                                  "and a non-aggregate result");
    }
    symbol = context->binding_symbols[instruction->reference];
    if (symbol == CTOOL_C_AST_NONE || symbol >= context->symbol_count) {
        return CTOOL_ERR_INTERNAL;
    }
    if (uses_outgoing_area == CTOOL_TRUE) {
        return cemit_emit_outgoing_area_call(context, instruction, function_type, CTOOL_TRUE,
                                             symbol, temporary_offset, stack_base_residue,
                                             frame_size, stack_depth);
    }
    status = cemit_emit_unsigned_rotate_call(context, binding, function_type, instruction,
                                             stack_depth, &rotate_folded);
    if (status != CTOOL_OK || rotate_folded == CTOOL_TRUE)
        return status;
    if (returns_twice == CTOOL_TRUE) {
        ctool_u32 live_count;
        ctool_u32 live_index;
        ctool_u32 argument_bytes_for_spill;
        if (stack_depth < instruction->argument_count ||
            cemit_multiply_overflows(instruction->argument_count, 4u) == CTOOL_TRUE) {
            return CTOOL_ERR_INTERNAL;
        }
        live_count = stack_depth - instruction->argument_count;
        argument_bytes_for_spill = instruction->argument_count * 4u;
        if ((live_count == 0u && returns_twice_spill_offset != CTOOL_C_AST_NONE) ||
            (live_count != 0u && returns_twice_spill_offset == CTOOL_C_AST_NONE)) {
            return CTOOL_ERR_INTERNAL;
        }
        for (live_index = 0u; status == CTOOL_OK && live_index < live_count; live_index++) {
            ctool_u32 stack_offset;
            ctool_u32 local_byte_offset;
            if (cemit_multiply_overflows(live_index, 4u) == CTOOL_TRUE ||
                cemit_add_overflows(argument_bytes_for_spill, live_index * 4u) == CTOOL_TRUE) {
                return CTOOL_ERR_OVERFLOW;
            }
            local_byte_offset = live_index * 4u;
            stack_offset = argument_bytes_for_spill + local_byte_offset;
            status = cemit_x86_load_stack(context, 0u, stack_offset);
            if (status == CTOOL_OK) {
                status = cemit_x86_store_local_register(context, returns_twice_spill_offset,
                                                        local_byte_offset, 0u);
            }
        }
        if (status != CTOOL_OK) {
            return status;
        }
    }
    argument_bytes = instruction->argument_count * 4u;
    status = cemit_call_stack_padding(stack_base_residue, frame_size, stack_depth, 0u, &padding);
    if (status == CTOOL_OK) {
        status = cemit_x86_prepare_word_arguments(context, instruction->argument_count, padding);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_call_symbol(context, symbol);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (cemit_add_overflows(argument_bytes, padding) == CTOOL_TRUE) {
        return CTOOL_ERR_OVERFLOW;
    }
    argument_bytes += padding;
    status = cemit_x86_discard_arguments(context, argument_bytes);
    if (status == CTOOL_OK && returns_twice == CTOOL_TRUE) {
        ctool_u32 live_count = stack_depth - instruction->argument_count;
        ctool_u32 live_index;
        for (live_index = 0u; status == CTOOL_OK && live_index < live_count; live_index++) {
            ctool_u32 local_byte_offset;
            if (cemit_multiply_overflows(live_index, 4u) == CTOOL_TRUE) {
                return CTOOL_ERR_OVERFLOW;
            }
            local_byte_offset = live_index * 4u;
            status = cemit_x86_load_local_register(context, 1u, returns_twice_spill_offset,
                                                   local_byte_offset);
            if (status == CTOOL_OK) {
                status = cemit_x86_store_stack(context, local_byte_offset, 1u);
            }
        }
    }
    if (status == CTOOL_OK &&
        cemit_ir_type_is_wide_integer(context, instruction->type) == CTOOL_TRUE) {
        status = cemit_x86_push_wide_result_snapshot(context, temporary_offset);
    } else if (status == CTOOL_OK &&
               cemit_ir_type_is_floating_value(context, instruction->type) == CTOOL_TRUE) {
        status = cemit_x86_push_floating_result(context, instruction->type, temporary_offset);
    } else if (status == CTOOL_OK &&
               cemit_ir_type_is_void(context, instruction->type) == CTOOL_FALSE) {
        status = cemit_x86_canonicalize_scalar_eax(context, instruction->type);
    }
    if (status == CTOOL_OK &&
        cemit_ir_type_is_wide_integer(context, instruction->type) == CTOOL_FALSE &&
        cemit_ir_type_is_floating_value(context, instruction->type) == CTOOL_FALSE &&
        cemit_ir_type_is_void(context, instruction->type) == CTOOL_FALSE) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_emit_indirect_call(cemit_context_t *context,
                                               const ctool_c_ir_instruction_t *instruction,
                                               ctool_u32 temporary_offset,
                                               ctool_u32 stack_base_residue, ctool_u32 frame_size,
                                               ctool_u32 stack_depth) {
    const ctool_c_type_node_t *pointer_type;
    const ctool_c_type_node_t *function_type;
    ctool_bool uses_outgoing_area;
    ctool_u32 argument_bytes;
    ctool_u32 consumed_bytes;
    ctool_u32 padding;
    ctool_status_t status = CTOOL_OK;
    pointer_type = cemit_unwrapped_type(context, instruction->input_type);
    function_type =
        pointer_type != (const ctool_c_type_node_t *)0 && pointer_type->kind == CTOOL_C_TYPE_POINTER
            ? cemit_unwrapped_type(context, pointer_type->referenced_type)
            : (const ctool_c_type_node_t *)0;
    if (cemit_ir_type_is_i32_function_pointer(context, instruction->input_type) == CTOOL_FALSE ||
        function_type == (const ctool_c_type_node_t *)0 ||
        function_type->kind != CTOOL_C_TYPE_FUNCTION ||
        function_type->referenced_type != instruction->type ||
        function_type->first_parameter > context->unit->graph.parameter_type_count ||
        function_type->parameter_count >
            context->unit->graph.parameter_type_count - function_type->first_parameter ||
        function_type->parameter_count > 0x1fffffffu ||
        cemit_call_argument_count_is_valid(function_type, instruction) == CTOOL_FALSE ||
        (cemit_ir_type_is_void(context, instruction->type) == CTOOL_FALSE &&
         cemit_ir_type_is_value_scalar(context, instruction->type) == CTOOL_FALSE &&
         cemit_ir_type_is_record_value(context, instruction->type) == CTOOL_FALSE) ||
        instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        instruction->conversion != CTOOL_C_CONVERSION_NONE ||
        instruction->reference != CTOOL_C_AST_NONE || instruction->integer_bits != 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status =
        cemit_call_uses_outgoing_area(context, function_type, instruction, &uses_outgoing_area);
    if (status != CTOOL_OK) {
        return status;
    }
    if (uses_outgoing_area == CTOOL_TRUE) {
        return cemit_emit_outgoing_area_call(context, instruction, function_type, CTOOL_FALSE,
                                             CTOOL_C_AST_NONE, temporary_offset, stack_base_residue,
                                             frame_size, stack_depth);
    }
    argument_bytes = instruction->argument_count * 4u;
    if (status == CTOOL_OK) {
        status =
            cemit_call_stack_padding(stack_base_residue, frame_size, stack_depth, 0u, &padding);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_prepare_word_arguments(context, instruction->argument_count, padding);
    }
    if (status == CTOOL_OK && cemit_add_overflows(argument_bytes, padding) == CTOOL_TRUE) {
        return CTOOL_ERR_OVERFLOW;
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, argument_bytes + padding);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_call_register(context, 0u);
    }
    if (status != CTOOL_OK || cemit_add_overflows(argument_bytes, padding) == CTOOL_TRUE ||
        cemit_add_overflows(argument_bytes + padding, 4u) == CTOOL_TRUE) {
        return status == CTOOL_OK ? CTOOL_ERR_OVERFLOW : status;
    }
    consumed_bytes = argument_bytes + padding + 4u;
    if (status == CTOOL_OK) {
        status = cemit_x86_discard_arguments(context, consumed_bytes);
    }
    if (status == CTOOL_OK &&
        cemit_ir_type_is_wide_integer(context, instruction->type) == CTOOL_TRUE) {
        status = cemit_x86_push_wide_result_snapshot(context, temporary_offset);
    } else if (status == CTOOL_OK &&
               cemit_ir_type_is_floating_value(context, instruction->type) == CTOOL_TRUE) {
        status = cemit_x86_push_floating_result(context, instruction->type, temporary_offset);
    } else if (status == CTOOL_OK &&
               cemit_ir_type_is_void(context, instruction->type) == CTOOL_FALSE) {
        status = cemit_x86_canonicalize_scalar_eax(context, instruction->type);
    }
    if (status == CTOOL_OK &&
        cemit_ir_type_is_wide_integer(context, instruction->type) == CTOOL_FALSE &&
        cemit_ir_type_is_floating_value(context, instruction->type) == CTOOL_FALSE &&
        cemit_ir_type_is_void(context, instruction->type) == CTOOL_FALSE) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}
