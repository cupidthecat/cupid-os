/**
 * @file cupidc_ir_stack.cc
 * @brief Track temporary values and instruction references in CupidC IR.
 *
 * Maintains the typed value stack, appends instructions and argument
 * types, and patches control transfers as their targets become known.
 */

#include "cupidc_ir_internal.h"

ctool_status_t cir_push(cir_context_t *context, cir_stack_kind_t kind, ctool_u32 type) {
    if (context->stack_depth >= CIR_STACK_LIMIT) {
        return cir_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_IR_DIAG_LIMIT,
                                (const ctool_c_pp_location_t *)0,
                                "CupidC IR lowering exceeded a configured resource limit");
    }
    context->stack[context->stack_depth].kind = kind;
    context->stack[context->stack_depth].type = type;
    context->stack_depth++;
    if (context->maximum_stack_depth < context->stack_depth) {
        context->maximum_stack_depth = context->stack_depth;
    }
    return CTOOL_OK;
}

ctool_status_t cir_pop(cir_context_t *context, cir_stack_entry_t *entry_out) {
    if (context->stack_depth == 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    context->stack_depth--;
    *entry_out = context->stack[context->stack_depth];
    return CTOOL_OK;
}

ctool_u32 cir_function_offset(const cir_context_t *context) {
    return context->instruction_count - context->function_first_instruction;
}

ctool_status_t
cir_append_instruction(cir_context_t *context, ctool_c_ir_instruction_kind_t kind, ctool_u32 type,
                       ctool_u32 input_type, ctool_c_expression_operator_t operation,
                       ctool_c_conversion_kind_t conversion, ctool_u32 reference,
                       ctool_u64 integer_bits, const ctool_c_pp_location_t *location,
                       const ctool_c_pp_location_t *physical_location, ctool_u32 *index_out) {
    ctool_c_ir_instruction_t *instruction;
    ctool_u32 index = context->instruction_count;
    if (context->instruction_count == 0xffffffffu ||
        (context->instructions != (ctool_c_ir_instruction_t *)0 &&
         context->instruction_count >= context->instruction_capacity)) {
        return CTOOL_ERR_OVERFLOW;
    }
    context->instruction_count++;
    if (index_out != (ctool_u32 *)0) {
        *index_out = index;
    }
    if (context->instructions == (ctool_c_ir_instruction_t *)0) {
        return CTOOL_OK;
    }
    instruction = &context->instructions[index];
    cir_zero(instruction, (ctool_u32)sizeof(*instruction));
    instruction->kind = kind;
    instruction->type = type;
    instruction->input_type = input_type;
    instruction->operation = operation;
    instruction->conversion = conversion;
    instruction->first_argument_type = CTOOL_C_AST_NONE;
    instruction->reference = reference;
    instruction->integer_bits = integer_bits;
    if (location != (const ctool_c_pp_location_t *)0) {
        instruction->location = *location;
    }
    if (physical_location != (const ctool_c_pp_location_t *)0) {
        instruction->physical_location = *physical_location;
    }
    return CTOOL_OK;
}

ctool_status_t cir_append_argument_type(cir_context_t *context, ctool_u32 type) {
    ctool_u32 index = context->argument_type_count;
    if (type >= context->unit->graph.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    if (index >= CTOOL_C_AST_NONE - 1u ||
        (context->argument_types != (ctool_u32 *)0 && index >= context->argument_type_capacity)) {
        return CTOOL_ERR_OVERFLOW;
    }
    context->argument_type_count++;
    if (context->argument_types != (ctool_u32 *)0) {
        context->argument_types[index] = type;
    }
    return CTOOL_OK;
}

ctool_status_t cir_duplicate_address(cir_context_t *context, ctool_u32 type,
                                            const ctool_c_pp_location_t *location,
                                            const ctool_c_pp_location_t *physical_location) {
    ctool_status_t status;
    if (context->stack_depth == 0u ||
        context->stack[context->stack_depth - 1u].kind != CIR_STACK_ADDRESS ||
        context->stack[context->stack_depth - 1u].type != type ||
        (cir_type_is_value_scalar(context, type) == CTOOL_FALSE &&
         cir_type_is_complete_record_object(context, type) == CTOOL_FALSE)) {
        return cir_invalid_unit(context, location);
    }
    status =
        cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_DUPLICATE_ADDRESS, type, type,
                               CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                               CTOOL_C_AST_NONE, 0u, location, physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_ADDRESS, type);
}

ctool_bool cir_integer_mutation_promotion_type(const cir_context_t *context, ctool_u32 type,
                                                      ctool_u32 *promoted_type_out) {
    const ctool_c_type_node_t *node;
    ctool_u32 base;
    ctool_u32 qualifiers;
    if (cir_underlying_type(context, type, &base, &qualifiers, &node) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)qualifiers;
    if (node->kind == CTOOL_C_TYPE_ENUM) {
        if (cir_underlying_type(context, node->referenced_type, &base, &qualifiers, &node) ==
            CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    if (cir_narrow_integer_kind(node->kind) == CTOOL_TRUE) {
        ctool_u32 signed_int_type;
        if (node->kind == CTOOL_C_TYPE_BOOL) {
            return CTOOL_FALSE;
        }
        signed_int_type = cir_plain_signed_int_type(context);
        if (signed_int_type == CTOOL_C_TYPE_NONE ||
            cir_integer_promotion_is_valid(context, type, signed_int_type) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
        *promoted_type_out = signed_int_type;
        return CTOOL_TRUE;
    }
    if (node->kind != CTOOL_C_TYPE_SIGNED_INT && node->kind != CTOOL_C_TYPE_UNSIGNED_INT &&
        node->kind != CTOOL_C_TYPE_SIGNED_LONG && node->kind != CTOOL_C_TYPE_UNSIGNED_LONG &&
        node->kind != CTOOL_C_TYPE_SIGNED_LONG_LONG &&
        node->kind != CTOOL_C_TYPE_UNSIGNED_LONG_LONG) {
        return CTOOL_FALSE;
    }
    if (cir_type_is_i32_integer(context, base) == CTOOL_FALSE &&
        cir_type_is_wide_integer(context, base) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    *promoted_type_out = base;
    return CTOOL_TRUE;
}

ctool_bool cir_represented_bit_field_promotion_type(const cir_context_t *context,
                                                           ctool_u32 type, ctool_u32 bit_width,
                                                           ctool_u32 *promoted_type_out) {
    const ctool_c_type_node_t *node;
    ctool_u32 base;
    ctool_u32 qualifiers;
    if (cir_underlying_type(context, type, &base, &qualifiers, &node) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)base;
    (void)qualifiers;
    if (node->kind == CTOOL_C_TYPE_ENUM) {
        if (cir_underlying_type(context, node->referenced_type, &base, &qualifiers, &node) ==
            CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    if (node->kind == CTOOL_C_TYPE_UNSIGNED_INT && bit_width < 32u) {
        *promoted_type_out = cir_plain_signed_int_type(context);
        return *promoted_type_out != CTOOL_C_TYPE_NONE ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return cir_integer_mutation_promotion_type(context, type, promoted_type_out);
}

ctool_status_t cir_convert_top_integer(cir_context_t *context, ctool_u32 input_type,
                                              ctool_u32 output_type,
                                              ctool_c_conversion_kind_t conversion,
                                              const ctool_c_pp_location_t *location,
                                              const ctool_c_pp_location_t *physical_location) {
    ctool_status_t status;
    if (input_type == output_type) {
        return CTOOL_OK;
    }
    if (context->stack_depth == 0u ||
        context->stack[context->stack_depth - 1u].kind != CIR_STACK_VALUE ||
        context->stack[context->stack_depth - 1u].type != input_type ||
        cir_integer_conversion_is_valid(context, input_type, output_type, conversion) ==
            CTOOL_FALSE) {
        return cir_invalid_unit(context, location);
    }
    status =
        cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_CONVERT, output_type, input_type,
                               CTOOL_C_EXPRESSION_OPERATOR_NONE, conversion, CTOOL_C_AST_NONE, 0u,
                               location, physical_location, (ctool_u32 *)0);
    if (status == CTOOL_OK) {
        context->stack[context->stack_depth - 1u].type = output_type;
    }
    return status;
}

ctool_status_t cir_convert_top_floating(cir_context_t *context, ctool_u32 input_type,
                                               ctool_u32 output_type,
                                               ctool_c_conversion_kind_t conversion,
                                               const ctool_c_pp_location_t *location,
                                               const ctool_c_pp_location_t *physical_location) {
    ctool_status_t status;
    if (input_type == output_type) {
        return CTOOL_OK;
    }
    if (context->stack_depth == 0u ||
        context->stack[context->stack_depth - 1u].kind != CIR_STACK_VALUE ||
        context->stack[context->stack_depth - 1u].type != input_type ||
        cir_floating_conversion_is_valid(context, input_type, output_type, conversion) ==
            CTOOL_FALSE) {
        return cir_invalid_unit(context, location);
    }
    status =
        cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_CONVERT, output_type, input_type,
                               CTOOL_C_EXPRESSION_OPERATOR_NONE, conversion, CTOOL_C_AST_NONE, 0u,
                               location, physical_location, (ctool_u32 *)0);
    if (status == CTOOL_OK) {
        context->stack[context->stack_depth - 1u].type = output_type;
    }
    return status;
}

ctool_status_t
cir_convert_top_bit_field_promotion(cir_context_t *context, ctool_u32 input_type,
                                    ctool_u32 output_type, ctool_u32 bit_width, ctool_u32 member,
                                    const ctool_c_pp_location_t *location,
                                    const ctool_c_pp_location_t *physical_location) {
    ctool_u32 expected_type;
    ctool_status_t status;
    if (cir_represented_bit_field_promotion_type(context, input_type, bit_width, &expected_type) ==
            CTOOL_FALSE ||
        expected_type != output_type) {
        return cir_invalid_unit(context, location);
    }
    if (input_type == output_type) {
        return CTOOL_OK;
    }
    if (context->stack_depth == 0u ||
        context->stack[context->stack_depth - 1u].kind != CIR_STACK_VALUE ||
        context->stack[context->stack_depth - 1u].type != input_type) {
        return cir_invalid_unit(context, location);
    }
    status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_CONVERT, output_type,
                                    input_type, CTOOL_C_EXPRESSION_OPERATOR_NONE,
                                    CTOOL_C_CONVERSION_INTEGER_PROMOTION, member, 0u, location,
                                    physical_location, (ctool_u32 *)0);
    if (status == CTOOL_OK) {
        context->stack[context->stack_depth - 1u].type = output_type;
    }
    return status;
}

ctool_status_t
cir_require_integer_mutation_computation(cir_context_t *context, ctool_u32 value_type,
                                         ctool_u32 computation_type,
                                         const ctool_c_pp_location_t *location) {
    if (cir_type_is_wide_integer(context, value_type) == CTOOL_TRUE) {
        if (cir_type_is_wide_integer(context, computation_type) == CTOOL_TRUE) {
            return CTOOL_OK;
        }
        if (cir_type_is_represented_integer(context, computation_type) == CTOOL_TRUE) {
            return cir_invalid_unit(context, location);
        }
        return cir_unsupported_type(context, location);
    }
    if (cir_type_is_i32_integer(context, computation_type) == CTOOL_TRUE ||
        cir_type_is_wide_integer(context, computation_type) == CTOOL_TRUE) {
        return CTOOL_OK;
    }
    if (cir_type_is_represented_integer(context, computation_type) == CTOOL_TRUE) {
        return cir_invalid_unit(context, location);
    }
    return cir_unsupported_type(context, location);
}

ctool_status_t cir_require_mutation_right_operand(cir_context_t *context,
                                                         const cir_stack_entry_t *right,
                                                         ctool_u32 computation_type,
                                                         ctool_bool shift,
                                                         const ctool_c_pp_location_t *location) {
    if (right->kind != CIR_STACK_VALUE) {
        return cir_invalid_unit(context, location);
    }
    if (shift == CTOOL_FALSE) {
        return right->type == computation_type ? CTOOL_OK : cir_invalid_unit(context, location);
    }
    if (cir_type_is_i32_integer(context, right->type) == CTOOL_TRUE) {
        return CTOOL_OK;
    }
    return cir_type_is_value_integer(context, right->type) == CTOOL_TRUE
               ? cir_unsupported_type(context, location)
               : cir_invalid_unit(context, location);
}

void cir_record_patched_target(cir_context_t *context, ctool_u32 target) {
    if (target == CTOOL_C_AST_NONE) {
        return;
    }
    if (context->function_has_patched_target == CTOOL_FALSE ||
        context->function_maximum_patched_target < target) {
        context->function_has_patched_target = CTOOL_TRUE;
        context->function_maximum_patched_target = target;
    }
}

ctool_status_t cir_patch_reference(cir_context_t *context, ctool_u32 instruction,
                                          ctool_u32 reference) {
    cir_record_patched_target(context, reference);
    if (context->instructions == (ctool_c_ir_instruction_t *)0) {
        return CTOOL_OK;
    }
    if (instruction >= context->instruction_count ||
        instruction < context->function_first_instruction) {
        return CTOOL_ERR_INTERNAL;
    }
    context->instructions[instruction].reference = reference;
    return CTOOL_OK;
}

ctool_status_t cir_expression_child(cir_context_t *context, ctool_u32 expression_index,
                                           const ctool_c_expression_t *expression,
                                           ctool_u32 child_offset, ctool_u32 *child_out) {
    ctool_u32 child;
    *child_out = CTOOL_C_AST_NONE;
    if (expression->first_child > context->unit->expression_child_count ||
        expression->child_count > context->unit->expression_child_count - expression->first_child ||
        child_offset >= expression->child_count) {
        return cir_invalid_unit(context, &expression->location);
    }
    child = context->unit->expression_children[expression->first_child + child_offset];
    if (child >= expression_index || child >= context->unit->expression_count) {
        return cir_invalid_unit(context, &expression->location);
    }
    *child_out = child;
    return CTOOL_OK;
}

ctool_status_t cir_duplicate_value(cir_context_t *context, ctool_u32 type,
                                          const ctool_c_pp_location_t *location,
                                          const ctool_c_pp_location_t *physical_location) {
    ctool_status_t status;
    if (context->stack_depth == 0u ||
        context->stack[context->stack_depth - 1u].kind != CIR_STACK_VALUE ||
        context->stack[context->stack_depth - 1u].type != type ||
        (cir_type_is_i32_integer(context, type) == CTOOL_FALSE &&
         cir_type_is_wide_integer(context, type) == CTOOL_FALSE &&
         cir_type_is_floating_value(context, type) == CTOOL_FALSE)) {
        return cir_invalid_unit(context, location);
    }
    status =
        cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_DUPLICATE_VALUE, type, type,
                               CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                               CTOOL_C_AST_NONE, 0u, location, physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, type);
}
