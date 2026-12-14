/**
 * @file cupidc_emit_instructions.cc
 * @brief Emit machine code for individual CupidC IR instructions.
 *
 * Dispatches each instruction to the i386 encoder and checks the operands
 * and stack behavior needed by the selected instruction.
 */

#define CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL
#include "cupidc_emit_internal.h"
#undef CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL

static ctool_bool cemit_atomic_order_valid(ctool_c_ir_instruction_kind_t kind, ctool_u32 order) {
    if (order > 5u) {
        return CTOOL_FALSE;
    }
    if (kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_LOAD) {
        return order == 0u || order == 1u || order == 2u || order == 5u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_STORE) {
        return order == 0u || order == 3u || order == 5u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

static ctool_status_t cemit_emit_atomic(cemit_context_t *context,
                                        const ctool_c_ir_instruction_t *instruction) {
    const ctool_c_type_node_t *pointer;
    const ctool_c_type_node_t *object;
    ctool_u32 pointer_qualifiers;
    ctool_u32 object_qualifiers;
    ctool_status_t status;
    if (cemit_ir_type_is_represented_integer(context, instruction->type) == CTOOL_FALSE ||
        cemit_ir_type_is_i32_pointer(context, instruction->input_type) == CTOOL_FALSE ||
        cemit_underlying_type(context, instruction->input_type, &pointer_qualifiers, &pointer) ==
            CTOOL_FALSE ||
        pointer->kind != CTOOL_C_TYPE_POINTER ||
        cemit_underlying_type(context, pointer->referenced_type, &object_qualifiers, &object) ==
            CTOOL_FALSE ||
        cemit_ir_scalar_types_match(context, pointer->referenced_type, instruction->type) ==
            CTOOL_FALSE ||
        ((instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_FETCH_ADD ||
          instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_FETCH_OR) &&
         object->kind == CTOOL_C_TYPE_BOOL) ||
        (instruction->kind != CTOOL_C_IR_INSTRUCTION_ATOMIC_LOAD &&
         (object_qualifiers & CTOOL_C_QUAL_CONST) != 0u) ||
        instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        instruction->conversion != CTOOL_C_CONVERSION_NONE || instruction->argument_count != 0u ||
        instruction->first_argument_type != CTOOL_C_AST_NONE ||
        instruction->reference != CTOOL_C_AST_NONE || instruction->integer_bits > 5u ||
        cemit_atomic_order_valid(instruction->kind, (ctool_u32)instruction->integer_bits) ==
            CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    (void)pointer_qualifiers;
    if (instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_LOAD) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_load_eax(context, instruction->type);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_FETCH_OR) {
        return cemit_emit_atomic_fetch_or(context, instruction->type);
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_STORE &&
        instruction->integer_bits != 5u) {
        return cemit_x86_store_ecx_at_eax(context, instruction->type);
    }
    if (instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_FETCH_ADD) {
        status =
            cemit_x86_atomic_memory_ecx(context, CTOOL_X86_MN_XADD, instruction->type, CTOOL_TRUE);
    } else {
        status =
            cemit_x86_atomic_memory_ecx(context, CTOOL_X86_MN_XCHG, instruction->type, CTOOL_FALSE);
    }
    if (status != CTOOL_OK || instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_STORE) {
        return status;
    }
    status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 0u,
                                     CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_canonicalize_eax_lane(context, instruction->type);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t
cemit_emit_ir_instruction(cemit_context_t *context, const ctool_c_ir_instruction_t *ir_instruction,
                          const ctool_c_type_node_t *function_type,
                          const ctool_u32 *block_binding_offsets, ctool_u32 ir_offset,
                          ctool_u32 value_temporary_offset, ctool_u32 returns_twice_spill_offset,
                          ctool_u32 stack_base_residue, ctool_u32 frame_size, ctool_u32 stack_depth,
                          ctool_u32 *branch_patches, ctool_u32 *branch_afters) {
    ctool_status_t status;
    if (ir_instruction->kind != CTOOL_C_IR_INSTRUCTION_CALL_DIRECT &&
        ir_instruction->kind != CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT &&
        ir_instruction->argument_count != 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    if (ir_instruction->kind != CTOOL_C_IR_INSTRUCTION_FLOATING &&
        ir_instruction->floating_high_bits != 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_ASSEMBLY) {
        return cemit_emit_assembly(context, ir_instruction, value_temporary_offset);
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_LOAD ||
        ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_STORE ||
        ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_EXCHANGE ||
        ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_FETCH_ADD ||
        ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_FETCH_OR) {
        return cemit_emit_atomic(context, ir_instruction);
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_PARAMETER_ADDRESS) {
        ctool_u32 relative_parameter;
        ctool_u32 parameter_offset;
        if (ir_instruction->reference < function_type->first_parameter ||
            ir_instruction->reference - function_type->first_parameter >=
                function_type->parameter_count ||
            ir_instruction->reference >= context->unit->parameter_count ||
            ir_instruction->reference >= context->unit->graph.parameter_type_count ||
            context->unit->parameters[ir_instruction->reference].type != ir_instruction->type ||
            context->unit->graph.parameter_types[ir_instruction->reference] >=
                context->unit->graph.type_count ||
            ((cemit_ir_type_is_value_scalar(context, ir_instruction->type) == CTOOL_TRUE &&
              cemit_ir_scalar_types_match(
                  context, context->unit->graph.parameter_types[ir_instruction->reference],
                  ir_instruction->type) == CTOOL_FALSE) ||
             (cemit_ir_type_is_record_value(context, ir_instruction->type) == CTOOL_TRUE &&
              cemit_ir_record_types_match(
                  context, context->unit->graph.parameter_types[ir_instruction->reference],
                  ir_instruction->type) == CTOOL_FALSE) ||
             (cemit_ir_type_is_value_scalar(context, ir_instruction->type) == CTOOL_FALSE &&
              cemit_ir_type_is_record_value(context, ir_instruction->type) == CTOOL_FALSE)) ||
            ir_instruction->input_type != CTOOL_C_TYPE_NONE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        relative_parameter = ir_instruction->reference - function_type->first_parameter;
        status = cemit_ir_parameter_offset(context, function_type, relative_parameter,
                                           &parameter_offset);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cemit_x86_lea_parameter(context, parameter_offset);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_LOCAL_ADDRESS) {
        const ctool_c_block_binding_t *binding;
        const ctool_c_type_layout_t *layout;
        ctool_u32 offset;
        if (block_binding_offsets == (const ctool_u32 *)0 ||
            ir_instruction->reference >= context->unit->block_binding_count ||
            ir_instruction->input_type != CTOOL_C_TYPE_NONE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        binding = &context->unit->block_bindings[ir_instruction->reference];
        layout = ir_instruction->type < context->unit->layout.type_count
                     ? &context->unit->layout.types[ir_instruction->type]
                     : (const ctool_c_type_layout_t *)0;
        if (binding->storage == CTOOL_C_STORAGE_STATIC) {
            ctool_u32 symbol;
            if (context->block_binding_symbols == (ctool_u32 *)0 ||
                binding->kind != CTOOL_C_BINDING_OBJECT || binding->type != ir_instruction->type ||
                layout == (const ctool_c_type_layout_t *)0 || layout->is_object == CTOOL_FALSE ||
                layout->is_complete_object == CTOOL_FALSE || layout->size == 0u ||
                layout->alignment == 0u || cemit_power_of_two(layout->alignment) == CTOOL_FALSE ||
                (cemit_ir_type_is_value_scalar(context, ir_instruction->type) == CTOOL_FALSE &&
                 cemit_ir_type_is_complete_aggregate_object(context, ir_instruction->type) ==
                     CTOOL_FALSE)) {
                return CTOOL_ERR_INTERNAL;
            }
            symbol = context->block_binding_symbols[ir_instruction->reference];
            if (symbol == CTOOL_C_AST_NONE || symbol >= context->symbol_count ||
                context->symbols[symbol].binding != CTOOL_ELF32_BIND_LOCAL ||
                context->symbols[symbol].type != CTOOL_ELF32_SYMBOL_OBJECT ||
                context->symbols[symbol].placement != CTOOL_ELF32_SYMBOL_DEFINED) {
                return CTOOL_ERR_INTERNAL;
            }
            return cemit_x86_push_symbol(context, symbol);
        }
        offset = block_binding_offsets[ir_instruction->reference];
        if (binding->kind != CTOOL_C_BINDING_OBJECT ||
            (binding->storage != CTOOL_C_STORAGE_NONE && binding->storage != CTOOL_C_STORAGE_AUTO &&
             binding->storage != CTOOL_C_STORAGE_REGISTER) ||
            binding->type != ir_instruction->type || offset == CTOOL_C_AST_NONE || offset == 0u ||
            layout == (const ctool_c_type_layout_t *)0 ||
            cemit_ir_type_is_automatic_object(context, ir_instruction->type) == CTOOL_FALSE ||
            offset < layout->size || offset > 0x7fffffffu ||
            (offset & (layout->alignment - 1u)) != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_lea_local(context, offset);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_VARIADIC_START) {
        ctool_u32 final_parameter;
        ctool_u32 parameter_offset;
        ctool_u32 parameter_size;
        if (function_type == (const ctool_c_type_node_t *)0 ||
            function_type->kind != CTOOL_C_TYPE_FUNCTION ||
            function_type->variadic == CTOOL_FALSE || function_type->parameter_count == 0u ||
            function_type->first_parameter > context->unit->graph.parameter_type_count ||
            function_type->parameter_count >
                context->unit->graph.parameter_type_count - function_type->first_parameter ||
            function_type->first_parameter > context->unit->parameter_count ||
            function_type->parameter_count >
                context->unit->parameter_count - function_type->first_parameter ||
            ir_instruction->type != CTOOL_C_TYPE_NONE ||
            cemit_ir_type_is_variadic_cursor(context, ir_instruction->input_type) == CTOOL_FALSE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        final_parameter = function_type->first_parameter + function_type->parameter_count - 1u;
        if (ir_instruction->reference != final_parameter) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_ir_parameter_offset(context, function_type,
                                           function_type->parameter_count - 1u, &parameter_offset);
        if (status == CTOOL_OK) {
            status = cemit_ir_argument_size(
                context, context->unit->graph.parameter_types[final_parameter], &parameter_size);
        }
        if (status != CTOOL_OK ||
            cemit_add_overflows(parameter_offset, parameter_size) == CTOOL_TRUE ||
            parameter_offset + parameter_size > 0x7fffffffu) {
            return status == CTOOL_OK ? CTOOL_ERR_OVERFLOW : status;
        }
        parameter_offset += parameter_size;
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 2u,
                                             CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_lea_parameter(context, parameter_offset);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 1u,
                                             CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 2u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_ecx_at_eax(context, ir_instruction->input_type);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_VARIADIC_ARGUMENT) {
        const ctool_c_type_layout_t *value_layout =
            ir_instruction->type < context->unit->layout.type_count
                ? &context->unit->layout.types[ir_instruction->type]
                : (const ctool_c_type_layout_t *)0;
        ctool_bool indirect =
            cemit_ir_type_is_wide_integer(context, ir_instruction->type) == CTOOL_TRUE ||
                    cemit_ir_type_is_record_value(context, ir_instruction->type) == CTOOL_TRUE ||
                    (cemit_ir_type_is_floating_value(context, ir_instruction->type) == CTOOL_TRUE &&
                     context->unit->layout.types[ir_instruction->type].size > 4u)
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if (cemit_ir_type_is_variadic_cursor(context, ir_instruction->input_type) == CTOOL_FALSE ||
            cemit_ir_type_is_variadic_argument(context, ir_instruction->type) == CTOOL_FALSE ||
            (indirect == CTOOL_TRUE &&
             (value_layout == (const ctool_c_type_layout_t *)0 || value_layout->alignment == 0u ||
              (value_layout->alignment & (value_layout->alignment - 1u)) != 0u ||
              value_temporary_offset == CTOOL_C_AST_NONE ||
              value_temporary_offset < value_layout->size || value_temporary_offset > 0x7fffffffu ||
              (value_temporary_offset & (value_layout->alignment - 1u)) != 0u)) ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 2u,
                                             CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_load_eax(context, ir_instruction->input_type);
        }
        if (status == CTOOL_OK && indirect == CTOOL_TRUE) {
            status = cemit_x86_push_variadic_snapshot(
                context, value_temporary_offset, ir_instruction->input_type, ir_instruction->type);
        }
        if (indirect == CTOOL_TRUE) {
            return status;
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_add_eax_constant(context, 4u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 1u,
                                             CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 2u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_ecx_at_eax(context, ir_instruction->input_type);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_load_eax(context, ir_instruction->type);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_VARIADIC_END) {
        if (ir_instruction->type != CTOOL_C_TYPE_NONE ||
            cemit_ir_type_is_variadic_cursor(context, ir_instruction->input_type) == CTOOL_FALSE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        return cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_ADDRESS ||
        ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_STAGING_ADDRESS) {
        const ctool_c_expression_t *expression;
        const ctool_c_type_layout_t *layout;
        const ctool_u32 *offsets =
            ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_ADDRESS
                ? context->compound_literal_offsets
                : context->compound_literal_staging_offsets;
        ctool_u32 offset;
        if (offsets == (const ctool_u32 *)0 ||
            ir_instruction->reference >= context->unit->expression_count ||
            ir_instruction->input_type != CTOOL_C_TYPE_NONE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        expression = &context->unit->expressions[ir_instruction->reference];
        layout = ir_instruction->type < context->unit->layout.type_count
                     ? &context->unit->layout.types[ir_instruction->type]
                     : (const ctool_c_type_layout_t *)0;
        offset = offsets[ir_instruction->reference];
        if (expression->kind != CTOOL_C_EXPRESSION_COMPOUND_LITERAL ||
            expression->type != ir_instruction->type ||
            expression->reference >= context->unit->initializer_count ||
            context->unit->initializers[expression->reference].type != ir_instruction->type ||
            layout == (const ctool_c_type_layout_t *)0 ||
            cemit_ir_type_is_automatic_object(context, ir_instruction->type) == CTOOL_FALSE ||
            (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_STAGING_ADDRESS &&
             (context->unit->initializers[expression->reference].kind != CTOOL_C_INITIALIZER_LIST ||
              cemit_ir_type_is_initializable_aggregate_object(context, ir_instruction->type) ==
                  CTOOL_FALSE)) ||
            offset == CTOOL_C_AST_NONE || offset == 0u || offset < layout->size ||
            offset > 0x7fffffffu || (offset & (layout->alignment - 1u)) != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_lea_local(context, offset);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_STRING_LITERAL_ADDRESS) {
        const ctool_c_expression_t *expression;
        ctool_u32 symbol;
        if (ir_instruction->reference >= context->unit->expression_count ||
            ir_instruction->input_type != CTOOL_C_TYPE_NONE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        expression = &context->unit->expressions[ir_instruction->reference];
        if (expression->kind != CTOOL_C_EXPRESSION_STRING ||
            expression->type != ir_instruction->type || expression->child_count != 0u ||
            expression->first_child != CTOOL_C_AST_NONE ||
            expression->reference != CTOOL_C_AST_NONE ||
            expression->string_bytes.data == (const ctool_u8 *)0 ||
            expression->string_bytes.size == 0u ||
            cemit_ir_type_is_character_array(context, ir_instruction->type) == CTOOL_FALSE ||
            ir_instruction->type >= context->unit->layout.type_count ||
            expression->string_bytes.size !=
                context->unit->layout.types[ir_instruction->type].size) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_add_literal_bytes(context, expression->string_bytes, &symbol);
        return status == CTOOL_OK ? cemit_x86_push_symbol(context, symbol) : status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_ZERO_OBJECT) {
        const ctool_c_type_layout_t *layout =
            ir_instruction->type < context->unit->layout.type_count
                ? &context->unit->layout.types[ir_instruction->type]
                : (const ctool_c_type_layout_t *)0;
        if (layout == (const ctool_c_type_layout_t *)0 ||
            cemit_ir_type_is_initializable_aggregate_object(context, ir_instruction->type) ==
                CTOOL_FALSE ||
            layout->size == 0u || ir_instruction->input_type != ir_instruction->type ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 7u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 7u,
                                             CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_move_register_constant(context, 1u, layout->size);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_CLD);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_repeat_string(context, CTOOL_X86_MN_STOSB, 8u);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 7u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_COPY_OBJECT) {
        const ctool_c_type_layout_t *layout =
            ir_instruction->type < context->unit->layout.type_count
                ? &context->unit->layout.types[ir_instruction->type]
                : (const ctool_c_type_layout_t *)0;
        if (layout == (const ctool_c_type_layout_t *)0 ||
            cemit_ir_type_is_initializable_aggregate_object(context, ir_instruction->type) ==
                CTOOL_FALSE ||
            layout->size == 0u || ir_instruction->input_type != ir_instruction->type ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_copy_edx_to_eax(context, layout->size);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_COPY_STRING) {
        const ctool_c_initializer_t *initializer;
        const ctool_c_type_layout_t *layout;
        ctool_u32 symbol;
        if (ir_instruction->reference >= context->unit->initializer_count ||
            ir_instruction->input_type != ir_instruction->type ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->integer_bits != 0u ||
            cemit_ir_type_is_character_array(context, ir_instruction->type) == CTOOL_FALSE ||
            ir_instruction->type >= context->unit->layout.type_count) {
            return CTOOL_ERR_INTERNAL;
        }
        initializer = &context->unit->initializers[ir_instruction->reference];
        layout = &context->unit->layout.types[ir_instruction->type];
        if (initializer->kind != CTOOL_C_INITIALIZER_STRING ||
            initializer->type != ir_instruction->type ||
            initializer->expression != CTOOL_C_AST_NONE || initializer->integer_bits != 0u ||
            initializer->string_bytes.data == (const ctool_u8 *)0 ||
            initializer->string_bytes.size == 0u || initializer->string_bytes.size > layout->size ||
            initializer->address_kind != CTOOL_C_INITIALIZER_ADDRESS_NONE ||
            initializer->address_reference != CTOOL_C_AST_NONE ||
            initializer->address_addend != 0 || initializer->first_element != CTOOL_C_AST_NONE ||
            initializer->element_count != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_add_literal_bytes(context, initializer->string_bytes, &symbol);
        if (status == CTOOL_OK) {
            status = cemit_x86_push_symbol(context, symbol);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_copy_edx_to_eax(context, initializer->string_bytes.size);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_FILE_ADDRESS) {
        const ctool_c_binding_t *binding;
        ctool_u32 symbol;
        if (ir_instruction->reference >= context->unit->binding_count ||
            ir_instruction->input_type != CTOOL_C_TYPE_NONE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        binding = &context->unit->bindings[ir_instruction->reference];
        symbol = context->binding_symbols[ir_instruction->reference];
        if (binding->kind != CTOOL_C_BINDING_OBJECT || binding->type != ir_instruction->type ||
            symbol == CTOOL_C_AST_NONE || symbol >= context->symbol_count ||
            (cemit_ir_type_is_value_scalar(context, ir_instruction->type) == CTOOL_FALSE &&
             cemit_ir_type_is_complete_aggregate_object(context, ir_instruction->type) ==
                 CTOOL_FALSE &&
             cemit_ir_type_is_addressable_unspecified_array(context, ir_instruction->type) ==
                 CTOOL_FALSE)) {
            return CTOOL_ERR_INTERNAL;
        }
        return cemit_x86_push_symbol(context, symbol);
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_FUNCTION_ADDRESS) {
        const ctool_c_binding_t *binding;
        const ctool_c_type_node_t *addressed_type;
        ctool_u32 symbol;
        if (ir_instruction->reference >= context->unit->binding_count ||
            ir_instruction->input_type != CTOOL_C_TYPE_NONE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        binding = &context->unit->bindings[ir_instruction->reference];
        addressed_type = cemit_unwrapped_type(context, ir_instruction->type);
        symbol = context->binding_symbols[ir_instruction->reference];
        if (binding->kind != CTOOL_C_BINDING_FUNCTION ||
            cemit_ir_function_types_match(context, binding->type, ir_instruction->type) ==
                CTOOL_FALSE ||
            addressed_type == (const ctool_c_type_node_t *)0 ||
            addressed_type->kind != CTOOL_C_TYPE_FUNCTION || symbol == CTOOL_C_AST_NONE ||
            symbol >= context->symbol_count) {
            return CTOOL_ERR_INTERNAL;
        }
        return cemit_x86_push_symbol(context, symbol);
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_ELEMENT_ADDRESS) {
        const ctool_c_type_node_t *array =
            cemit_unwrapped_type(context, ir_instruction->input_type);
        const ctool_c_type_layout_t *array_layout =
            ir_instruction->input_type < context->unit->layout.type_count
                ? &context->unit->layout.types[ir_instruction->input_type]
                : (const ctool_c_type_layout_t *)0;
        const ctool_c_type_layout_t *element_layout =
            ir_instruction->type < context->unit->layout.type_count
                ? &context->unit->layout.types[ir_instruction->type]
                : (const ctool_c_type_layout_t *)0;
        ctool_u32 offset;
        if (array == (const ctool_c_type_node_t *)0 ||
            array_layout == (const ctool_c_type_layout_t *)0 ||
            element_layout == (const ctool_c_type_layout_t *)0 ||
            array->kind != CTOOL_C_TYPE_ARRAY || array->array_bound_kind != CTOOL_C_ARRAY_FIXED ||
            array->referenced_type != ir_instruction->type ||
            ir_instruction->reference >= array->element_count ||
            array_layout->is_object == CTOOL_FALSE ||
            array_layout->is_complete_object == CTOOL_FALSE ||
            element_layout->is_object == CTOOL_FALSE ||
            element_layout->is_complete_object == CTOOL_FALSE || element_layout->size == 0u ||
            cemit_multiply_overflows(array->element_count, element_layout->size) == CTOOL_TRUE ||
            array->element_count * element_layout->size != array_layout->size ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->integer_bits != 0u ||
            cemit_multiply_overflows(ir_instruction->reference, element_layout->size) ==
                CTOOL_TRUE) {
            return CTOOL_ERR_INTERNAL;
        }
        offset = ir_instruction->reference * element_layout->size;
        if (offset > array_layout->size || element_layout->size > array_layout->size - offset) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_add_eax_constant(context, offset);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_MEMBER_ADDRESS) {
        cemit_member_info_t info;
        status = cemit_validate_member_instruction(context, ir_instruction, CTOOL_C_CONVERSION_NONE,
                                                   &info);
        if (status != CTOOL_OK) {
            return status;
        }
        if (info.member->is_bit_field == CTOOL_TRUE || info.member->bit_width != 0u ||
            info.member_layout->bit_width != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_add_eax_constant(context, info.member_layout->byte_offset);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_BIT_FIELD_LOAD) {
        cemit_member_info_t info;
        ctool_u32 left_shift;
        ctool_u32 right_shift;
        status = cemit_validate_i32_bit_field_instruction(
            context, ir_instruction, CTOOL_C_CONVERSION_LVALUE_TO_VALUE, &info);
        if (status != CTOOL_OK) {
            return status;
        }
        left_shift = 32u - info.member_layout->bit_offset - info.member_layout->bit_width;
        right_shift = 32u - info.member_layout->bit_width;
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_add_eax_constant(context, info.member_layout->byte_offset);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_load_eax(context, ir_instruction->type);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_shift_eax(context, CTOOL_X86_MN_SHL, left_shift);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_shift_eax(
                context,
                info.result_layout->is_signed == CTOOL_TRUE ? CTOOL_X86_MN_SAR : CTOOL_X86_MN_SHR,
                right_shift);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_BIT_FIELD_STORE_VALUE ||
        ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_BIT_FIELD_STORE_OLD_VALUE) {
        cemit_member_info_t info;
        ctool_bool preserve_old =
            ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_BIT_FIELD_STORE_OLD_VALUE ? CTOOL_TRUE
                                                                                     : CTOOL_FALSE;
        ctool_u32 value_mask;
        ctool_u32 field_mask;
        status = cemit_validate_i32_bit_field_instruction(context, ir_instruction,
                                                          CTOOL_C_CONVERSION_NONE, &info);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
        if (status == CTOOL_OK && preserve_old == CTOOL_TRUE) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK && preserve_old == CTOOL_TRUE) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 2u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_add_eax_constant(context, info.member_layout->byte_offset);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (info.member_layout->bit_width == 32u) {
            status = cemit_x86_store_ecx_at_eax(context, ir_instruction->type);
            if (status == CTOOL_OK && preserve_old == CTOOL_FALSE) {
                status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 1u,
                                                32u);
            }
            return status;
        }
        value_mask = (1u << info.member_layout->bit_width) - 1u;
        field_mask = value_mask << info.member_layout->bit_offset;
        status = cemit_x86_and_register_constant(context, 1u, value_mask);
        if (status == CTOOL_OK && preserve_old == CTOOL_FALSE) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 2u,
                                             CTOOL_X86_REG_GPR32, 1u, 32u);
        }
        if (status == CTOOL_OK && preserve_old == CTOOL_FALSE &&
            info.result_layout->is_signed == CTOOL_TRUE) {
            status = cemit_x86_shift_register(context, CTOOL_X86_MN_SHL, 2u,
                                              32u - info.member_layout->bit_width);
        }
        if (status == CTOOL_OK && preserve_old == CTOOL_FALSE &&
            info.result_layout->is_signed == CTOOL_TRUE) {
            status = cemit_x86_shift_register(context, CTOOL_X86_MN_SAR, 2u,
                                              32u - info.member_layout->bit_width);
        }
        if (status == CTOOL_OK && preserve_old == CTOOL_FALSE) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 2u, 32u);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_shift_register(context, CTOOL_X86_MN_SHL, 1u,
                                              info.member_layout->bit_offset);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_load_eax(context, ir_instruction->type);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_and_register_constant(context, 0u, ~field_mask);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_OR, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 1u, 32u);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_eax_at_edx(context);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_LOAD) {
        ctool_bool scalar =
            cemit_ir_scalar_types_match(context, ir_instruction->input_type, ir_instruction->type);
        ctool_bool record_value = cemit_ir_record_types_match(context, ir_instruction->input_type,
                                                              ir_instruction->type);
        ctool_bool indirect =
            cemit_ir_type_is_wide_integer(context, ir_instruction->type) == CTOOL_TRUE ||
                    (cemit_ir_type_is_floating_value(context, ir_instruction->type) == CTOOL_TRUE &&
                     context->unit->layout.types[ir_instruction->type].size > 4u)
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if ((scalar == CTOOL_FALSE && record_value == CTOOL_FALSE) ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_LVALUE_TO_VALUE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        if (record_value == CTOOL_TRUE || indirect == CTOOL_TRUE) {
            const ctool_c_type_layout_t *layout =
                &context->unit->layout.types[ir_instruction->type];
            if (value_temporary_offset == CTOOL_C_AST_NONE || value_temporary_offset == 0u ||
                value_temporary_offset < layout->size || value_temporary_offset > 0x7fffffffu ||
                (value_temporary_offset & (layout->alignment - 1u)) != 0u) {
                return CTOOL_ERR_INTERNAL;
            }
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
            if (status == CTOOL_OK) {
                status = cemit_x86_lea_local(context, value_temporary_offset);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_copy_edx_to_eax(context, layout->size);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u,
                                                32u);
            }
            return status;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_load_eax(context, ir_instruction->type);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_DEREFERENCE) {
        const ctool_c_type_node_t *pointer =
            cemit_unwrapped_type(context, ir_instruction->input_type);
        const ctool_c_type_node_t *referent = cemit_unwrapped_type(context, ir_instruction->type);
        if (pointer == (const ctool_c_type_node_t *)0 ||
            referent == (const ctool_c_type_node_t *)0 ||
            cemit_ir_type_is_i32_pointer_value(context, ir_instruction->input_type) ==
                CTOOL_FALSE ||
            pointer->referenced_type != ir_instruction->type ||
            (referent->kind != CTOOL_C_TYPE_FUNCTION &&
             cemit_ir_type_is_i32_pointer(context, ir_instruction->input_type) == CTOOL_FALSE) ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_DEREFERENCE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        return CTOOL_OK;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_ADDRESS_OF) {
        const ctool_c_type_node_t *pointer = cemit_unwrapped_type(context, ir_instruction->type);
        const ctool_c_type_node_t *addressed =
            cemit_unwrapped_type(context, ir_instruction->input_type);
        if (pointer == (const ctool_c_type_node_t *)0 ||
            addressed == (const ctool_c_type_node_t *)0 ||
            cemit_ir_type_is_i32_pointer_value(context, ir_instruction->type) == CTOOL_FALSE ||
            (addressed->kind != CTOOL_C_TYPE_FUNCTION &&
             (ir_instruction->input_type >= context->unit->layout.type_count ||
              context->unit->layout.types[ir_instruction->input_type].is_object == CTOOL_FALSE ||
              (context->unit->layout.types[ir_instruction->input_type].is_complete_object ==
                   CTOOL_FALSE &&
               cemit_ir_type_is_addressable_unspecified_array(
                   context, ir_instruction->input_type) == CTOOL_FALSE))) ||
            pointer->referenced_type != ir_instruction->input_type ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_ADDRESS ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        return CTOOL_OK;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_ARRAY_TO_POINTER) {
        if (cemit_ir_array_decay_types_match(context, ir_instruction->input_type,
                                             ir_instruction->type) == CTOOL_FALSE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_ARRAY_TO_POINTER ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        return CTOOL_OK;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_FUNCTION_TO_POINTER) {
        const ctool_c_type_node_t *pointer = cemit_unwrapped_type(context, ir_instruction->type);
        const ctool_c_type_node_t *function =
            cemit_unwrapped_type(context, ir_instruction->input_type);
        if (cemit_ir_type_is_i32_function_pointer(context, ir_instruction->type) == CTOOL_FALSE ||
            pointer == (const ctool_c_type_node_t *)0 ||
            function == (const ctool_c_type_node_t *)0 || pointer->kind != CTOOL_C_TYPE_POINTER ||
            function->kind != CTOOL_C_TYPE_FUNCTION ||
            pointer->referenced_type != ir_instruction->input_type ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_FUNCTION_TO_POINTER ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        return CTOOL_OK;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_STORE_OLD_VALUE) {
        const ctool_c_type_node_t *value_type = cemit_unwrapped_type(context, ir_instruction->type);
        ctool_u32 value_size = ir_instruction->type < context->unit->layout.type_count
                                   ? context->unit->layout.types[ir_instruction->type].size
                                   : 0u;
        if (cemit_ir_scalar_types_match(context, ir_instruction->type,
                                        ir_instruction->input_type) == CTOOL_FALSE ||
            cemit_ir_type_is_floating_value(context, ir_instruction->type) == CTOOL_FALSE ||
            cemit_type_has_atomic_qualification(context, ir_instruction->type) == CTOOL_TRUE ||
            cemit_type_has_atomic_qualification(context, ir_instruction->input_type) ==
                CTOOL_TRUE ||
            value_type == (const ctool_c_type_node_t *)0 ||
            (value_type->kind != CTOOL_C_TYPE_FLOAT && value_type->kind != CTOOL_C_TYPE_DOUBLE) ||
            (value_size != 4u && value_size != 8u) ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        if (value_size == 8u) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
            if (status == CTOOL_OK) {
                status =
                    cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
            }
            if (status == CTOOL_OK) {
                status =
                    cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 1u,
                                                32u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_copy_edx_to_eax(context, value_size);
            }
            return status;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_ecx_at_eax(context, ir_instruction->type);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 2u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_STORE ||
        ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_STORE_VALUE) {
        ctool_bool preserve_value =
            ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_STORE_VALUE ? CTOOL_TRUE : CTOOL_FALSE;
        ctool_bool scalar =
            cemit_ir_scalar_types_match(context, ir_instruction->type, ir_instruction->input_type);
        ctool_bool record_value = cemit_ir_record_types_match(context, ir_instruction->type,
                                                              ir_instruction->input_type);
        ctool_bool indirect =
            cemit_ir_type_is_wide_integer(context, ir_instruction->type) == CTOOL_TRUE ||
                    (cemit_ir_type_is_floating_value(context, ir_instruction->type) == CTOOL_TRUE &&
                     context->unit->layout.types[ir_instruction->type].size > 4u)
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if ((scalar == CTOOL_FALSE && record_value == CTOOL_FALSE) ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        if (record_value == CTOOL_TRUE || indirect == CTOOL_TRUE) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
            if (status == CTOOL_OK) {
                status =
                    cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_copy_edx_to_eax(
                    context, context->unit->layout.types[ir_instruction->type].size);
            }
            if (status == CTOOL_OK && preserve_value == CTOOL_TRUE) {
                status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 2u,
                                                32u);
            }
            return status;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_ecx_at_eax(context, ir_instruction->type);
        }
        if (status == CTOOL_OK && preserve_value == CTOOL_TRUE) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 1u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_DUPLICATE_VALUE ||
        ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_DUPLICATE_ADDRESS) {
        ctool_bool supported_type =
            ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_DUPLICATE_VALUE
                ? cemit_ir_type_is_value_scalar(context, ir_instruction->type)
            : (cemit_ir_type_is_value_scalar(context, ir_instruction->type) == CTOOL_TRUE ||
               cemit_ir_type_is_complete_record_object(context, ir_instruction->type) == CTOOL_TRUE)
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if (ir_instruction->type != ir_instruction->input_type || supported_type == CTOOL_FALSE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_DISCARD) {
        if (ir_instruction->type != CTOOL_C_TYPE_NONE ||
            (cemit_ir_type_is_value_scalar(context, ir_instruction->input_type) == CTOOL_FALSE &&
             cemit_ir_type_is_record_value(context, ir_instruction->input_type) ==
                 CTOOL_FALSE) ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        return cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_INTEGER) {
        if (ir_instruction->input_type != CTOOL_C_TYPE_NONE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE) {
            return CTOOL_ERR_INTERNAL;
        }
        if (cemit_ir_type_is_wide_integer(context, ir_instruction->type) == CTOOL_TRUE) {
            return cemit_x86_push_wide_constant_snapshot(context, value_temporary_offset,
                                                         ir_instruction->integer_bits);
        }
        if (cemit_ir_type_is_represented_integer(context, ir_instruction->type) == CTOOL_FALSE) {
            return CTOOL_ERR_INTERNAL;
        }
        return cemit_x86_push_integer(context, (ctool_u32)ir_instruction->integer_bits);
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_FLOATING) {
        const ctool_c_type_node_t *type = cemit_unwrapped_type(context, ir_instruction->type);
        const ctool_c_type_layout_t *layout =
            ir_instruction->type < context->unit->layout.type_count
                ? &context->unit->layout.types[ir_instruction->type]
                : (const ctool_c_type_layout_t *)0;
        if (type == (const ctool_c_type_node_t *)0 ||
            (type->kind != CTOOL_C_TYPE_FLOAT && type->kind != CTOOL_C_TYPE_DOUBLE &&
             type->kind != CTOOL_C_TYPE_LONG_DOUBLE) ||
            layout == (const ctool_c_type_layout_t *)0 ||
            cemit_ir_type_is_floating_value(context, ir_instruction->type) == CTOOL_FALSE ||
            ir_instruction->input_type != CTOOL_C_TYPE_NONE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE ||
            (layout->size == 4u && ir_instruction->integer_bits > 0xffffffffull) ||
            (layout->size != 4u && layout->size != 8u && layout->size != 12u) ||
            (layout->size != 12u && ir_instruction->floating_high_bits != 0u) ||
            (layout->size == 12u &&
             cfront_decode_static_long_double_payload(
                 ir_instruction->integer_bits, ir_instruction->floating_high_bits,
                 (cfront_static_long_double_decoded_t *)0) == CTOOL_FALSE)) {
            return CTOOL_ERR_INTERNAL;
        }
        if (layout->size == 4u) {
            return cemit_x86_push_integer(context, (ctool_u32)ir_instruction->integer_bits);
        }
        if (layout->size == 8u) {
            return cemit_x86_push_wide_constant_snapshot(context, value_temporary_offset,
                                                         ir_instruction->integer_bits);
        }
        return cemit_x86_push_long_double_constant_snapshot(context, value_temporary_offset,
                                                            ir_instruction->integer_bits,
                                                            ir_instruction->floating_high_bits);
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_CONVERT) {
        ctool_bool source_wide = cemit_ir_type_is_wide_integer(context, ir_instruction->input_type);
        ctool_bool target_wide = cemit_ir_type_is_wide_integer(context, ir_instruction->type);
        ctool_bool bit_field_promotion =
            cemit_bit_field_promotion_is_valid(context, ir_instruction);
        ctool_bool integer_conversion =
            cemit_ir_integer_conversion_is_valid(context, ir_instruction->input_type,
                                                 ir_instruction->type,
                                                 ir_instruction->conversion) == CTOOL_TRUE ||
                    bit_field_promotion == CTOOL_TRUE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool floating_conversion = cemit_ir_floating_conversion_is_valid(
            context, ir_instruction->input_type, ir_instruction->type, ir_instruction->conversion);
        ctool_bool pointer_conversion =
            cemit_ir_type_is_i32_pointer_value(context, ir_instruction->input_type) == CTOOL_TRUE &&
                    cemit_ir_type_is_i32_pointer_value(context, ir_instruction->type) ==
                        CTOOL_TRUE &&
                    cemit_ir_pointer_conversion_is_valid(context, ir_instruction->input_type,
                                                         ir_instruction->type,
                                                         ir_instruction->conversion) == CTOOL_TRUE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool null_conversion =
            (cemit_ir_type_is_i32_integer(context, ir_instruction->input_type) == CTOOL_TRUE ||
             cemit_ir_type_is_i32_void_pointer(context, ir_instruction->input_type) ==
                 CTOOL_TRUE) &&
                    cemit_ir_type_is_i32_pointer_value(context, ir_instruction->type) ==
                        CTOOL_TRUE &&
                    ir_instruction->conversion == CTOOL_C_CONVERSION_NULL_POINTER
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool explicit_scalar_conversion =
            ir_instruction->conversion == CTOOL_C_CONVERSION_NONE &&
                    ((cemit_ir_type_is_i32_scalar(context, ir_instruction->input_type) ==
                          CTOOL_TRUE &&
                      cemit_ir_type_is_i32_scalar(context, ir_instruction->type) == CTOOL_TRUE) ||
                     (cemit_ir_type_is_represented_integer(context, ir_instruction->input_type) ==
                          CTOOL_TRUE &&
                      cemit_ir_type_is_represented_integer(context, ir_instruction->type) ==
                          CTOOL_TRUE) ||
                     (cemit_ir_type_is_i32_pointer(context, ir_instruction->input_type) ==
                          CTOOL_TRUE &&
                      cemit_ir_type_is_wide_integer(context, ir_instruction->type) == CTOOL_TRUE) ||
                     (cemit_ir_type_is_wide_integer(context, ir_instruction->input_type) ==
                          CTOOL_TRUE &&
                      cemit_ir_type_is_i32_pointer(context, ir_instruction->type) == CTOOL_TRUE)) &&
                    cemit_ir_type_is_i32_function_pointer(context, ir_instruction->input_type) ==
                        CTOOL_FALSE &&
                    cemit_ir_type_is_i32_function_pointer(context, ir_instruction->type) ==
                        CTOOL_FALSE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool function_pointer_conversion =
            ir_instruction->conversion == CTOOL_C_CONVERSION_NONE &&
                    cemit_ir_function_pointer_cast_is_valid(context, ir_instruction->input_type,
                                                            ir_instruction->type) == CTOOL_TRUE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if ((integer_conversion == CTOOL_FALSE && floating_conversion == CTOOL_FALSE &&
             pointer_conversion == CTOOL_FALSE && null_conversion == CTOOL_FALSE &&
             explicit_scalar_conversion == CTOOL_FALSE &&
             function_pointer_conversion == CTOOL_FALSE) ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            (ir_instruction->conversion != CTOOL_C_CONVERSION_NONE &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_QUALIFICATION &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_INTEGER_PROMOTION &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_USUAL_ARITHMETIC &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_ASSIGNMENT &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_POINTER &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_NULL_POINTER &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_FLOAT_PROMOTION &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_COMPATIBILITY_POINTER) ||
            (pointer_conversion == CTOOL_TRUE && explicit_scalar_conversion == CTOOL_FALSE &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_QUALIFICATION &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_POINTER &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_COMPATIBILITY_POINTER) ||
            (null_conversion == CTOOL_TRUE &&
             ir_instruction->conversion != CTOOL_C_CONVERSION_NULL_POINTER) ||
            (bit_field_promotion == CTOOL_FALSE && ir_instruction->reference != CTOOL_C_AST_NONE) ||
            ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        if (floating_conversion == CTOOL_TRUE) {
            ctool_bool source_floating =
                cemit_ir_type_is_floating_value(context, ir_instruction->input_type);
            ctool_bool target_floating =
                cemit_ir_type_is_floating_value(context, ir_instruction->type);
            if (source_floating == CTOOL_FALSE && target_floating == CTOOL_TRUE) {
                return cemit_x86_convert_integer_to_floating(context, ir_instruction->input_type,
                                                             ir_instruction->type,
                                                             value_temporary_offset);
            }
            if (source_floating == CTOOL_TRUE && target_floating == CTOOL_FALSE) {
                const ctool_c_type_node_t *target =
                    cemit_unwrapped_type(context, ir_instruction->type);
                if (target != (const ctool_c_type_node_t *)0 && target->kind == CTOOL_C_TYPE_BOOL) {
                    status = cemit_x86_materialize_floating_truth(
                        context, ir_instruction->input_type, CTOOL_FALSE);
                    return status == CTOOL_OK ? cemit_x86_one_register(context, CTOOL_X86_MN_PUSH,
                                                                       CTOOL_X86_REG_GPR32, 0u, 32u)
                                              : status;
                }
                return cemit_x86_convert_floating_to_integer(context, ir_instruction->input_type,
                                                             ir_instruction->type,
                                                             value_temporary_offset);
            }
            if (ir_instruction->input_type == ir_instruction->type) {
                return CTOOL_OK;
            }
            status = cemit_x86_load_floating_stack_value(context, ir_instruction->input_type, 0u);
            if (status == CTOOL_OK) {
                status = cemit_x86_discard_arguments(context, 4u);
            }
            return status == CTOOL_OK ? cemit_x86_push_floating_result(
                                            context, ir_instruction->type, value_temporary_offset)
                                      : status;
        }
        if (source_wide == CTOOL_FALSE && target_wide == CTOOL_TRUE) {
            const ctool_c_type_layout_t *source_layout =
                &context->unit->layout.types[ir_instruction->input_type];
            return cemit_x86_push_widened_integer_snapshot(
                context, value_temporary_offset,
                cemit_ir_type_is_i32_pointer(context, ir_instruction->input_type) == CTOOL_TRUE
                    ? CTOOL_FALSE
                    : source_layout->is_signed);
        }
        if (source_wide == CTOOL_TRUE && target_wide == CTOOL_FALSE) {
            const ctool_c_type_node_t *target = cemit_unwrapped_type(context, ir_instruction->type);
            if (target == (const ctool_c_type_node_t *)0 ||
                (cemit_ir_type_is_represented_integer(context, ir_instruction->type) ==
                     CTOOL_FALSE &&
                 cemit_ir_type_is_i32_pointer(context, ir_instruction->type) == CTOOL_FALSE)) {
                return CTOOL_ERR_INTERNAL;
            }
            if (cemit_ir_type_is_i32_pointer(context, ir_instruction->type) == CTOOL_TRUE) {
                status =
                    cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
                if (status == CTOOL_OK) {
                    status = cemit_x86_load_register_at_register(context, 0u, 1u, 0u);
                }
                if (status == CTOOL_OK) {
                    status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32,
                                                    0u, 32u);
                }
                return status;
            }
            return cemit_x86_push_narrowed_wide_integer(
                context, ir_instruction->type,
                target->kind == CTOOL_C_TYPE_BOOL ? CTOOL_TRUE : CTOOL_FALSE);
        }
        if (integer_conversion == CTOOL_TRUE &&
            context->unit->layout.types[ir_instruction->type].size < 4u) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
            if (status == CTOOL_OK) {
                status = cemit_x86_convert_eax_to_integer(context, ir_instruction->type);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u,
                                                32u);
            }
            return status;
        }
        return CTOOL_OK;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_UNARY) {
        ctool_bool logical_not =
            ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_NOT ? CTOOL_TRUE
                                                                                 : CTOOL_FALSE;
        ctool_bool wide_integer = logical_not == CTOOL_FALSE &&
                                          cemit_ir_type_is_wide_integer(
                                              context, ir_instruction->input_type) == CTOOL_TRUE &&
                                          ir_instruction->input_type == ir_instruction->type
                                      ? CTOOL_TRUE
                                      : CTOOL_FALSE;
        ctool_bool floating_unary =
            logical_not == CTOOL_FALSE && ir_instruction->input_type == ir_instruction->type &&
                    cemit_ir_type_is_floating_value(context, ir_instruction->input_type) ==
                        CTOOL_TRUE &&
                    (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_UNARY_PLUS ||
                     ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE)
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if ((logical_not == CTOOL_FALSE && wide_integer == CTOOL_FALSE &&
             floating_unary == CTOOL_FALSE &&
             cemit_ir_type_is_i32_integer(context, ir_instruction->input_type) == CTOOL_FALSE) ||
            (logical_not == CTOOL_TRUE &&
             cemit_ir_type_is_truth_scalar(context, ir_instruction->input_type) == CTOOL_FALSE) ||
            (wide_integer == CTOOL_FALSE && floating_unary == CTOOL_FALSE &&
             cemit_ir_type_is_i32_integer(context, ir_instruction->type) == CTOOL_FALSE) ||
            (logical_not == CTOOL_FALSE && ir_instruction->input_type != ir_instruction->type) ||
            (logical_not == CTOOL_TRUE &&
             cemit_ir_type_is_plain_signed_int(context, ir_instruction->type) == CTOOL_FALSE) ||
            (ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_UNARY_PLUS &&
             ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE &&
             ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_BITWISE_NOT &&
             logical_not == CTOOL_FALSE) ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_UNARY_PLUS) {
            return CTOOL_OK;
        }
        if (floating_unary == CTOOL_TRUE) {
            status = cemit_x86_load_floating_stack_value(context, ir_instruction->input_type, 0u);
            if (status == CTOOL_OK) {
                status = cemit_x86_discard_arguments(context, 4u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_no_operand(context, CTOOL_X86_MN_FCHS);
            }
            return status == CTOOL_OK ? cemit_x86_push_floating_result(
                                            context, ir_instruction->type, value_temporary_offset)
                                      : status;
        }
        if (logical_not == CTOOL_TRUE &&
            cemit_ir_type_is_floating_value(context, ir_instruction->input_type) == CTOOL_TRUE) {
            status = cemit_x86_materialize_floating_truth(context, ir_instruction->input_type,
                                                          CTOOL_TRUE);
            return status == CTOOL_OK ? cemit_x86_one_register(context, CTOOL_X86_MN_PUSH,
                                                               CTOOL_X86_REG_GPR32, 0u, 32u)
                                      : status;
        }
        if (logical_not == CTOOL_TRUE &&
            cemit_ir_type_is_wide_integer(context, ir_instruction->input_type) == CTOOL_TRUE) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
            if (status == CTOOL_OK) {
                status = cemit_x86_load_register_at_register(context, 0u, 1u, 0u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_load_register_at_register(context, 2u, 1u, 4u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_two_registers(context, CTOOL_X86_MN_OR, CTOOL_X86_REG_GPR32, 0u,
                                                 CTOOL_X86_REG_GPR32, 2u, 32u);
            }
        } else if (wide_integer == CTOOL_TRUE) {
            return cemit_x86_push_wide_unary_snapshot(context, value_temporary_offset,
                                                      ir_instruction->operation);
        } else {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK &&
            ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_NEG, CTOOL_X86_REG_GPR32, 0u, 32u);
        } else if (status == CTOOL_OK &&
                   ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_NOT) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_NOT, CTOOL_X86_REG_GPR32, 0u, 32u);
        } else if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_TEST, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 0u, 32u);
            if (status == CTOOL_OK) {
                status =
                    cemit_x86_one_register(context, CTOOL_X86_MN_SETE, CTOOL_X86_REG_GPR8, 0u, 8u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOVZX, CTOOL_X86_REG_GPR32,
                                                 0u, CTOOL_X86_REG_GPR8, 0u, 32u);
            }
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_POINTER_BINARY) {
        ctool_u32 left_type = ir_instruction->input_type;
        ctool_u32 right_type = ir_instruction->reference;
        ctool_bool left_is_pointer = cemit_ir_type_is_i32_pointer(context, left_type);
        ctool_bool right_is_pointer = cemit_ir_type_is_i32_pointer(context, right_type);
        ctool_u32 referent_size = 0u;
        ctool_u8 scale_register = 1u;
        if (ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->integer_bits != 0u ||
            (ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_ADD &&
             ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT)) {
            return CTOOL_ERR_INTERNAL;
        }
        if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_ADD) {
            ctool_u32 pointer_type = left_is_pointer == CTOOL_TRUE ? left_type : right_type;
            ctool_u32 integer_type = left_is_pointer == CTOOL_TRUE ? right_type : left_type;
            scale_register = left_is_pointer == CTOOL_TRUE ? 1u : 0u;
            if (left_is_pointer == right_is_pointer ||
                (cemit_ir_type_is_i32_integer(context, integer_type) == CTOOL_FALSE &&
                 cemit_ir_type_is_wide_integer(context, integer_type) == CTOOL_FALSE) ||
                cemit_ir_pointer_types_match(context, pointer_type, ir_instruction->type) ==
                    CTOOL_FALSE ||
                cemit_ir_pointer_arithmetic_size(context, pointer_type, &referent_size) ==
                    CTOOL_FALSE) {
                return CTOOL_ERR_INTERNAL;
            }
        } else if (left_is_pointer == CTOOL_FALSE) {
            return CTOOL_ERR_INTERNAL;
        } else if (right_is_pointer == CTOOL_TRUE) {
            ctool_u32 right_size = 0u;
            if (cemit_ir_type_is_plain_signed_int(context, ir_instruction->type) == CTOOL_FALSE ||
                cemit_ir_pointer_arithmetic_types_match(context, left_type, right_type) ==
                    CTOOL_FALSE ||
                cemit_ir_pointer_arithmetic_size(context, left_type, &referent_size) ==
                    CTOOL_FALSE ||
                cemit_ir_pointer_arithmetic_size(context, right_type, &right_size) == CTOOL_FALSE ||
                referent_size != right_size) {
                return CTOOL_ERR_INTERNAL;
            }
        } else if ((cemit_ir_type_is_i32_integer(context, right_type) == CTOOL_FALSE &&
                    cemit_ir_type_is_wide_integer(context, right_type) == CTOOL_FALSE) ||
                   cemit_ir_pointer_types_match(context, left_type, ir_instruction->type) ==
                       CTOOL_FALSE ||
                   cemit_ir_pointer_arithmetic_size(context, left_type, &referent_size) ==
                       CTOOL_FALSE) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK && left_is_pointer != right_is_pointer &&
            cemit_ir_type_is_wide_integer(
                context, left_is_pointer == CTOOL_TRUE ? right_type : left_type) == CTOOL_TRUE) {
            /* One logical wide operand holds a private snapshot address. i386
             * address arithmetic uses its low word; defined pointer arithmetic
             * remains within one represented object and keeps the target stride. */
            status =
                cemit_x86_load_register_at_register(context, scale_register, scale_register, 0u);
        }
        if (status == CTOOL_OK && left_is_pointer != right_is_pointer) {
            status = cemit_x86_scale_register(context, scale_register, referent_size);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(
                context,
                ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_ADD ? CTOOL_X86_MN_ADD
                                                                             : CTOOL_X86_MN_SUB,
                CTOOL_X86_REG_GPR32, 0u, CTOOL_X86_REG_GPR32, 1u, 32u);
        }
        if (status == CTOOL_OK && left_is_pointer == CTOOL_TRUE && right_is_pointer == CTOOL_TRUE &&
            referent_size != 1u) {
            status = cemit_x86_move_register_constant(context, 1u, referent_size);
            if (status == CTOOL_OK) {
                status = cemit_x86_no_operand(context, CTOOL_X86_MN_CDQ);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_one_register(context, CTOOL_X86_MN_IDIV, CTOOL_X86_REG_GPR32, 1u,
                                                32u);
            }
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_BINARY) {
        ctool_bool wide_integer =
            cemit_ir_type_is_wide_integer(context, ir_instruction->input_type) == CTOOL_TRUE &&
                    cemit_ir_type_is_wide_integer(context, ir_instruction->type) == CTOOL_TRUE &&
                    ir_instruction->input_type == ir_instruction->type
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool relational_comparison =
            ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_LESS ||
                    ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL ||
                    ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER ||
                    ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool comparison =
            relational_comparison == CTOOL_TRUE ||
                    ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_EQUAL ||
                    ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool wide_comparison =
            cemit_ir_type_is_wide_integer(context, ir_instruction->input_type) == CTOOL_TRUE &&
                    cemit_ir_type_is_plain_signed_int(context, ir_instruction->type) ==
                        CTOOL_TRUE &&
                    comparison == CTOOL_TRUE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool pointer_comparison =
            cemit_ir_type_is_i32_pointer_value(context, ir_instruction->input_type) == CTOOL_TRUE &&
                    cemit_ir_type_is_plain_signed_int(context, ir_instruction->type) ==
                        CTOOL_TRUE &&
                    (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_LESS ||
                     ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL ||
                     ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER ||
                     ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL ||
                     ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_EQUAL ||
                     ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL) &&
                    cemit_ir_pointer_comparison_types_match(context, ir_instruction->input_type,
                                                            ir_instruction->input_type,
                                                            relational_comparison) == CTOOL_TRUE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool floating_binary =
            ir_instruction->input_type == ir_instruction->type &&
                    cemit_ir_type_is_floating_value(context, ir_instruction->input_type) ==
                        CTOOL_TRUE &&
                    (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_ADD ||
                     ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT ||
                     ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY ||
                     ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE)
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool floating_comparison =
            cemit_ir_type_is_floating_value(context, ir_instruction->input_type) == CTOOL_TRUE &&
                    cemit_ir_type_is_plain_signed_int(context, ir_instruction->type) ==
                        CTOOL_TRUE &&
                    comparison == CTOOL_TRUE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_u8 result_register = 0u;
        if (floating_comparison == CTOOL_TRUE) {
            if (ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
                ir_instruction->reference != CTOOL_C_AST_NONE ||
                ir_instruction->integer_bits != 0u) {
                return CTOOL_ERR_INTERNAL;
            }
            return cemit_x86_push_floating_comparison(context, ir_instruction->input_type,
                                                      ir_instruction->operation);
        }
        if (floating_binary == CTOOL_TRUE) {
            ctool_x86_mnemonic_t mnemonic = CTOOL_X86_MN_FADDP;
            if (ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
                ir_instruction->reference != CTOOL_C_AST_NONE ||
                ir_instruction->integer_bits != 0u) {
                return CTOOL_ERR_INTERNAL;
            }
            if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT) {
                mnemonic = CTOOL_X86_MN_FSUBP;
            } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY) {
                mnemonic = CTOOL_X86_MN_FMULP;
            } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE) {
                mnemonic = CTOOL_X86_MN_FDIVP;
            }
            status = cemit_x86_load_floating_stack_value(context, ir_instruction->input_type, 4u);
            if (status == CTOOL_OK) {
                status =
                    cemit_x86_load_floating_stack_value(context, ir_instruction->input_type, 0u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_discard_arguments(context, 8u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_one_register(context, mnemonic, CTOOL_X86_REG_X87, 1u, 32u);
            }
            return status == CTOOL_OK ? cemit_x86_push_floating_result(
                                            context, ir_instruction->type, value_temporary_offset)
                                      : status;
        }
        if (wide_comparison == CTOOL_TRUE) {
            if (ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
                ir_instruction->reference != CTOOL_C_AST_NONE ||
                ir_instruction->integer_bits != 0u) {
                return CTOOL_ERR_INTERNAL;
            }
            return cemit_x86_push_wide_comparison(
                context, ir_instruction->operation,
                context->unit->layout.types[ir_instruction->input_type].is_signed);
        }
        if (wide_integer == CTOOL_TRUE) {
            ctool_x86_mnemonic_t mnemonic = CTOOL_X86_MN_AND;
            ctool_bool bitwise = CTOOL_FALSE;
            if (ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
                ir_instruction->reference != CTOOL_C_AST_NONE ||
                ir_instruction->integer_bits != 0u) {
                return CTOOL_ERR_INTERNAL;
            }
            if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT ||
                ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT) {
                return cemit_x86_push_wide_shift_snapshot(
                    context, value_temporary_offset,
                    ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT
                        ? CTOOL_TRUE
                        : CTOOL_FALSE,
                    context->unit->layout.types[ir_instruction->input_type].is_signed);
            }
            if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_ADD ||
                ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT) {
                return cemit_x86_push_wide_add_subtract_snapshot(
                    context, value_temporary_offset,
                    ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT
                        ? CTOOL_TRUE
                        : CTOOL_FALSE);
            }
            if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY) {
                return cemit_x86_push_wide_multiply_snapshot(context, value_temporary_offset);
            }
            if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE ||
                ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_REMAINDER) {
                return cemit_x86_push_wide_divide_remainder_snapshot(
                    context, value_temporary_offset,
                    context->unit->layout.types[ir_instruction->input_type].is_signed,
                    ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_REMAINDER
                        ? CTOOL_TRUE
                        : CTOOL_FALSE);
            }
            if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_AND) {
                mnemonic = CTOOL_X86_MN_AND;
                bitwise = CTOOL_TRUE;
            } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR) {
                mnemonic = CTOOL_X86_MN_OR;
                bitwise = CTOOL_TRUE;
            } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_XOR) {
                mnemonic = CTOOL_X86_MN_XOR;
                bitwise = CTOOL_TRUE;
            }
            if (bitwise == CTOOL_FALSE) {
                return CTOOL_ERR_INTERNAL;
            }
            return cemit_x86_push_wide_bitwise_snapshot(context, value_temporary_offset, mnemonic);
        }
        if ((pointer_comparison == CTOOL_FALSE &&
             cemit_ir_type_is_i32_integer(context, ir_instruction->input_type) == CTOOL_FALSE) ||
            cemit_ir_type_is_i32_integer(context, ir_instruction->type) == CTOOL_FALSE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_IMUL, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 1u, 32u);
        } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE ||
                   ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_REMAINDER) {
            if (context->unit->layout.types[ir_instruction->input_type].is_signed == CTOOL_TRUE) {
                status = cemit_x86_no_operand(context, CTOOL_X86_MN_CDQ);
                if (status == CTOOL_OK) {
                    status = cemit_x86_one_register(context, CTOOL_X86_MN_IDIV, CTOOL_X86_REG_GPR32,
                                                    1u, 32u);
                }
            } else {
                status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 2u,
                                                 CTOOL_X86_REG_GPR32, 2u, 32u);
                if (status == CTOOL_OK) {
                    status = cemit_x86_one_register(context, CTOOL_X86_MN_DIV, CTOOL_X86_REG_GPR32,
                                                    1u, 32u);
                }
            }
            if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_REMAINDER) {
                result_register = 2u;
            }
        } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_ADD) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_ADD, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 1u, 32u);
        } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_SUB, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 1u, 32u);
        } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_AND) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_AND, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 1u, 32u);
        } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_OR, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 1u, 32u);
        } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_XOR) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 1u, 32u);
        } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT ||
                   ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT) {
            ctool_x86_mnemonic_t mnemonic = CTOOL_X86_MN_SHL;
            if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT) {
                mnemonic =
                    context->unit->layout.types[ir_instruction->input_type].is_signed == CTOOL_TRUE
                        ? CTOOL_X86_MN_SAR
                        : CTOOL_X86_MN_SHR;
            }
            status = cemit_x86_two_registers(context, mnemonic, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR8, 1u, 32u);
        } else if (ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_LESS ||
                   ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL ||
                   ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER ||
                   ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL ||
                   ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_EQUAL ||
                   ir_instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL) {
            ctool_x86_mnemonic_t predicate = cemit_comparison_predicate(
                ir_instruction->operation,
                pointer_comparison == CTOOL_TRUE
                    ? CTOOL_FALSE
                    : context->unit->layout.types[ir_instruction->input_type].is_signed);
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_CMP, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 1u, 32u);
            if (status == CTOOL_OK) {
                status = cemit_x86_one_register(context, predicate, CTOOL_X86_REG_GPR8, 0u, 8u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOVZX, CTOOL_X86_REG_GPR32,
                                                 0u, CTOOL_X86_REG_GPR8, 0u, 32u);
            }
        } else {
            return CTOOL_ERR_INTERNAL;
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32,
                                            result_register, 32u);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_DIRECT) {
        return cemit_emit_direct_call(context, ir_instruction, value_temporary_offset,
                                      returns_twice_spill_offset, stack_base_residue, frame_size,
                                      stack_depth);
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT) {
        return cemit_emit_indirect_call(context, ir_instruction, value_temporary_offset,
                                        stack_base_residue, frame_size, stack_depth);
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO) {
        if (ir_instruction->type != CTOOL_C_TYPE_NONE ||
            cemit_ir_type_is_truth_scalar(context, ir_instruction->input_type) == CTOOL_FALSE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        if (cemit_ir_type_is_floating_value(context, ir_instruction->input_type) == CTOOL_TRUE) {
            status = cemit_x86_materialize_floating_truth(context, ir_instruction->input_type,
                                                          CTOOL_TRUE);
            if (status == CTOOL_OK) {
                status = cemit_x86_two_registers(context, CTOOL_X86_MN_TEST, CTOOL_X86_REG_GPR32,
                                                 0u, CTOOL_X86_REG_GPR32, 0u, 32u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_branch(context, CTOOL_X86_MN_JNE, &branch_patches[ir_offset],
                                          &branch_afters[ir_offset]);
            }
            return status;
        }
        if (cemit_ir_type_is_wide_integer(context, ir_instruction->input_type) == CTOOL_TRUE) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
            if (status == CTOOL_OK) {
                status = cemit_x86_load_register_at_register(context, 0u, 1u, 0u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_load_register_at_register(context, 2u, 1u, 4u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_two_registers(context, CTOOL_X86_MN_OR, CTOOL_X86_REG_GPR32, 0u,
                                                 CTOOL_X86_REG_GPR32, 2u, 32u);
            }
        } else {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_TEST, CTOOL_X86_REG_GPR32, 0u,
                                             CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_branch(context, CTOOL_X86_MN_JE, &branch_patches[ir_offset],
                                      &branch_afters[ir_offset]);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_JUMP) {
        return cemit_x86_branch(context, CTOOL_X86_MN_JMP, &branch_patches[ir_offset],
                                &branch_afters[ir_offset]);
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_RETURN_VALUE) {
        ctool_bool scalar =
            cemit_ir_scalar_types_match(context, ir_instruction->type, ir_instruction->input_type);
        ctool_bool record_value = cemit_ir_record_types_match(context, ir_instruction->type,
                                                              ir_instruction->input_type);
        ctool_bool wide =
            cemit_ir_type_is_wide_integer(context, ir_instruction->type) == CTOOL_TRUE &&
                    cemit_ir_type_is_wide_integer(context, ir_instruction->input_type) == CTOOL_TRUE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if (function_type == (const ctool_c_type_node_t *)0 ||
            function_type->kind != CTOOL_C_TYPE_FUNCTION ||
            function_type->referenced_type != ir_instruction->type ||
            (scalar == CTOOL_FALSE && record_value == CTOOL_FALSE) ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        if (cemit_ir_type_is_floating_value(context, ir_instruction->type) == CTOOL_TRUE) {
            const ctool_c_type_layout_t *layout =
                &context->unit->layout.types[ir_instruction->type];
            if (layout->size == 4u) {
                status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 4u, 0, 32u);
                if (status == CTOOL_OK) {
                    status = cemit_x86_discard_arguments(context, 4u);
                }
            } else {
                ctool_u16 width_bits = layout->size == 8u ? 64u : layout->size == 12u ? 80u : 0u;
                if (width_bits == 0u) {
                    return CTOOL_ERR_INTERNAL;
                }
                status =
                    cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
                if (status == CTOOL_OK) {
                    status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0, width_bits);
                }
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_no_operand(context, CTOOL_X86_MN_LEAVE);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_no_operand(context, CTOOL_X86_MN_RET);
            }
            return status;
        }
        if (wide == CTOOL_TRUE) {
            status = cemit_x86_pop_wide_result(context);
            if (status == CTOOL_OK) {
                status = cemit_x86_no_operand(context, CTOOL_X86_MN_LEAVE);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_no_operand(context, CTOOL_X86_MN_RET);
            }
            return status;
        }
        if (record_value == CTOOL_TRUE) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
            if (status == CTOOL_OK) {
                status = cemit_x86_load_frame(context, 0u, 8u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_copy_edx_to_eax(
                    context, context->unit->layout.types[ir_instruction->type].size);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_no_operand(context, CTOOL_X86_MN_LEAVE);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_return_and_pop(context, 4u);
            }
            return status;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_canonicalize_scalar_eax(context, ir_instruction->type);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_LEAVE);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_RET);
        }
        return status;
    }
    if (ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_RETURN_VOID) {
        if (ir_instruction->type != CTOOL_C_TYPE_NONE ||
            ir_instruction->input_type != CTOOL_C_TYPE_NONE ||
            ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
            ir_instruction->reference != CTOOL_C_AST_NONE || ir_instruction->integer_bits != 0u) {
            return CTOOL_ERR_INTERNAL;
        }
        if (cemit_ir_function_returns_record(context, function_type) == CTOOL_TRUE) {
            status = cemit_x86_load_frame(context, 0u, 8u);
            if (status == CTOOL_OK) {
                status = cemit_x86_no_operand(context, CTOOL_X86_MN_LEAVE);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_return_and_pop(context, 4u);
            }
            return status;
        }
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_LEAVE);
        if (status == CTOOL_OK) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_RET);
        }
        return status;
    }
    return CTOOL_ERR_INTERNAL;
}
