/**
 * @file cupidc_ir_stores.cc
 * @brief Lower assignment and update expressions to CupidC IR.
 *
 * Handles simple and compound stores and increment or decrement on scalar,
 * pointer, and bit-field lvalues.
 */

#include "cupidc_ir_internal.h"

static ctool_c_expression_operator_t
cir_compound_binary_operation(ctool_c_expression_operator_t operation) {
    switch (operation) {
        case CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY_ASSIGN:
            return CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY;
        case CTOOL_C_EXPRESSION_OPERATOR_DIVIDE_ASSIGN:
            return CTOOL_C_EXPRESSION_OPERATOR_DIVIDE;
        case CTOOL_C_EXPRESSION_OPERATOR_REMAINDER_ASSIGN:
            return CTOOL_C_EXPRESSION_OPERATOR_REMAINDER;
        case CTOOL_C_EXPRESSION_OPERATOR_ADD_ASSIGN:
            return CTOOL_C_EXPRESSION_OPERATOR_ADD;
        case CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT_ASSIGN:
            return CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT;
        case CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT_ASSIGN:
            return CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT;
        case CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT_ASSIGN:
            return CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT;
        case CTOOL_C_EXPRESSION_OPERATOR_BITWISE_AND_ASSIGN:
            return CTOOL_C_EXPRESSION_OPERATOR_BITWISE_AND;
        case CTOOL_C_EXPRESSION_OPERATOR_BITWISE_XOR_ASSIGN:
            return CTOOL_C_EXPRESSION_OPERATOR_BITWISE_XOR;
        case CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR_ASSIGN:
            return CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR;
        default:
            return CTOOL_C_EXPRESSION_OPERATOR_NONE;
    }
}

static ctool_status_t cir_lower_bit_field_mutation(cir_context_t *context,
                                                   const ctool_c_expression_t *expression,
                                                   ctool_u32 member_expression_index,
                                                   const ctool_c_expression_t *member_expression,
                                                   ctool_u32 right_child, ctool_u32 depth,
                                                   ctool_c_expression_operator_t operation,
                                                   ctool_bool postfix) {
    cir_stack_entry_t address;
    cir_member_info_t info;
    cir_stack_entry_t left;
    cir_stack_entry_t right;
    cir_stack_entry_t value;
    ctool_u32 base_depth = context->stack_depth;
    ctool_u32 promoted_type;
    ctool_bool update = right_child == CTOOL_C_AST_NONE ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_bool floating_computation =
        cir_type_is_floating_value(context, expression->computation_type);
    ctool_bool shift = operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT ||
                               operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT
                           ? CTOOL_TRUE
                           : CTOOL_FALSE;
    ctool_status_t status =
        cir_require_represented_bit_field(context, member_expression_index, member_expression,
                                          expression->type, &expression->location, &info);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_type_has_volatile_qualification(context, member_expression->type) == CTOOL_TRUE &&
        info.member_layout->bit_width != 32u) {
        return cir_unsupported_type(context, &expression->location);
    }
    if ((update == CTOOL_TRUE && operation != CTOOL_C_EXPRESSION_OPERATOR_ADD &&
         operation != CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT) ||
        cir_integer_value_types_match(context, member_expression->type, expression->type) ==
            CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (floating_computation == CTOOL_TRUE) {
        if (update == CTOOL_TRUE || shift == CTOOL_TRUE ||
            (operation != CTOOL_C_EXPRESSION_OPERATOR_ADD &&
             operation != CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT &&
             operation != CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY &&
             operation != CTOOL_C_EXPRESSION_OPERATOR_DIVIDE)) {
            return cir_invalid_unit(context, &expression->location);
        }
    } else {
        status = cir_require_integer_mutation_computation(
            context, expression->type, expression->computation_type, &expression->location);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (cir_represented_bit_field_promotion_type(context, expression->type, info.member->bit_width,
                                                 &promoted_type) == CTOOL_FALSE) {
        return cir_unsupported_type(context, &expression->location);
    }
    if ((update == CTOOL_TRUE || shift == CTOOL_TRUE) &&
        promoted_type != expression->computation_type) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_lower_member_record_address(context, &info, &expression->location, depth);
    if (status == CTOOL_OK && context->stack_depth != base_depth) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_ADDRESS, info.record_expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_duplicate_address(context, info.record_expression->type, &expression->location,
                                       &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || address.type != info.record_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_BIT_FIELD_LOAD, expression->type,
            info.record_expression->type, CTOOL_C_EXPRESSION_OPERATOR_NONE,
            CTOOL_C_CONVERSION_LVALUE_TO_VALUE, member_expression->reference, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_duplicate_value(context, expression->type, &expression->location,
                                     &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_convert_top_bit_field_promotion(
            context, expression->type, promoted_type, info.member->bit_width,
            member_expression->reference, &expression->location, &expression->physical_location);
    }
    if (status == CTOOL_OK && floating_computation == CTOOL_FALSE) {
        status = cir_convert_top_integer(context, promoted_type, expression->computation_type,
                                         CTOOL_C_CONVERSION_USUAL_ARITHMETIC, &expression->location,
                                         &expression->physical_location);
    }
    if (status == CTOOL_OK && floating_computation == CTOOL_TRUE) {
        status = cir_convert_top_floating(context, promoted_type, expression->computation_type,
                                          CTOOL_C_CONVERSION_USUAL_ARITHMETIC,
                                          &expression->location, &expression->physical_location);
    }
    if (status == CTOOL_OK && update == CTOOL_FALSE) {
        status = cir_lower_expression(context, right_child, depth + 1u);
    }
    if (status == CTOOL_OK && update == CTOOL_TRUE) {
        status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_INTEGER,
                                        expression->computation_type, CTOOL_C_TYPE_NONE,
                                        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                                        CTOOL_C_AST_NONE, 1u, &expression->location,
                                        &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK && update == CTOOL_TRUE) {
        status = cir_push(context, CIR_STACK_VALUE, expression->computation_type);
    }
    if (status == CTOOL_OK &&
        (cir_add_overflows(base_depth, postfix == CTOOL_TRUE ? 4u : 3u) == CTOOL_TRUE ||
         context->stack_depth != base_depth + (postfix == CTOOL_TRUE ? 4u : 3u))) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &left);
    }
    if (status == CTOOL_OK) {
        status = cir_require_mutation_right_operand(context, &right, expression->computation_type,
                                                    shift, &expression->location);
    }
    if (status == CTOOL_OK &&
        (left.kind != CIR_STACK_VALUE || left.type != expression->computation_type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_BINARY, expression->computation_type,
            expression->computation_type, operation, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->computation_type);
    }
    if (status == CTOOL_OK && floating_computation == CTOOL_FALSE) {
        status = cir_convert_top_integer(context, expression->computation_type, expression->type,
                                         CTOOL_C_CONVERSION_ASSIGNMENT, &expression->location,
                                         &expression->physical_location);
    }
    if (status == CTOOL_OK && floating_computation == CTOOL_TRUE) {
        status = cir_convert_top_floating(context, expression->computation_type, expression->type,
                                          CTOOL_C_CONVERSION_ASSIGNMENT, &expression->location,
                                          &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &value);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_pop(context, &left);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || address.type != info.record_expression->type ||
         value.kind != CIR_STACK_VALUE || value.type != expression->type ||
         (postfix == CTOOL_TRUE &&
          (left.kind != CIR_STACK_VALUE || left.type != expression->type)))) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context,
            postfix == CTOOL_TRUE ? CTOOL_C_IR_INSTRUCTION_BIT_FIELD_STORE_OLD_VALUE
                                  : CTOOL_C_IR_INSTRUCTION_BIT_FIELD_STORE_VALUE,
            expression->type, info.record_expression->type, CTOOL_C_EXPRESSION_OPERATOR_NONE,
            CTOOL_C_CONVERSION_NONE, member_expression->reference, 0u, &expression->location,
            &expression->physical_location, (ctool_u32 *)0);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

static ctool_status_t cir_lower_pointer_compound_assignment(
    cir_context_t *context, const ctool_c_expression_t *expression,
    const ctool_c_expression_t *left_expression, ctool_u32 left_child, ctool_u32 right_child,
    ctool_u32 depth, ctool_c_expression_operator_t operation) {
    cir_stack_entry_t address;
    cir_stack_entry_t left;
    cir_stack_entry_t result;
    cir_stack_entry_t right;
    ctool_u32 base_depth = context->stack_depth;
    ctool_status_t status;
    if (operation != CTOOL_C_EXPRESSION_OPERATOR_ADD &&
        operation != CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (cir_type_is_i32_pointer(context, left_expression->type) == CTOOL_FALSE ||
        cir_type_is_i32_pointer(context, expression->type) == CTOOL_FALSE ||
        cir_type_is_i32_pointer(context, expression->computation_type) == CTOOL_FALSE) {
        return cir_unsupported_type(context, &expression->location);
    }
    if (cir_pointer_value_types_match(context, left_expression->type, expression->type) ==
            CTOOL_FALSE ||
        cir_pointer_value_types_match(context, expression->type, expression->computation_type) ==
            CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_lower_expression(context, left_child, depth + 1u);
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 1u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 1u ||
                               context->stack[base_depth].kind != CIR_STACK_ADDRESS ||
                               context->stack[base_depth].type != left_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_duplicate_address(context, left_expression->type, &expression->location,
                                       &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || address.type != left_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_LOAD, expression->type, left_expression->type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_LVALUE_TO_VALUE, CTOOL_C_AST_NONE,
            0u, &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, right_child, depth + 1u);
    }
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 3u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 3u)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &left);
    }
    if (status == CTOOL_OK) {
        status = cir_append_pointer_binary(context, &left, &right, expression->computation_type,
                                           operation, &expression->location,
                                           &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &result);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || result.kind != CIR_STACK_VALUE ||
         address.type != left_expression->type || result.type != expression->computation_type ||
         cir_pointer_value_types_match(context, expression->type, result.type) == CTOOL_FALSE)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_STORE_VALUE, expression->type, result.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

static ctool_status_t cir_lower_floating_computation_compound_assignment(
    cir_context_t *context, const ctool_c_expression_t *expression,
    const ctool_c_expression_t *left_expression, ctool_u32 left_child, ctool_u32 right_child,
    ctool_u32 depth, ctool_c_expression_operator_t operation) {
    cir_stack_entry_t address;
    cir_stack_entry_t left;
    cir_stack_entry_t right;
    ctool_u32 base_depth = context->stack_depth;
    ctool_status_t status;
    if ((operation != CTOOL_C_EXPRESSION_OPERATOR_ADD &&
         operation != CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT &&
         operation != CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY &&
         operation != CTOOL_C_EXPRESSION_OPERATOR_DIVIDE) ||
        cir_type_is_floating_value(context, expression->computation_type) == CTOOL_FALSE ||
        (cir_type_is_floating_value(context, expression->type) == CTOOL_FALSE &&
         cir_type_is_value_integer(context, expression->type) == CTOOL_FALSE) ||
        (cir_type_is_floating_value(context, left_expression->type) == CTOOL_FALSE &&
         cir_type_is_value_integer(context, left_expression->type) == CTOOL_FALSE) ||
        cir_type_has_atomic_qualification(context, left_expression->type) == CTOOL_TRUE ||
        cir_scalar_value_types_match(context, left_expression->type, expression->type) ==
            CTOOL_FALSE ||
        cir_floating_conversion_is_valid(context, expression->type, expression->computation_type,
                                         CTOOL_C_CONVERSION_USUAL_ARITHMETIC) == CTOOL_FALSE ||
        cir_floating_conversion_is_valid(context, expression->computation_type, expression->type,
                                         CTOOL_C_CONVERSION_ASSIGNMENT) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_lower_expression(context, left_child, depth + 1u);
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 1u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 1u ||
                               context->stack[base_depth].kind != CIR_STACK_ADDRESS ||
                               context->stack[base_depth].type != left_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_duplicate_address(context, left_expression->type, &expression->location,
                                       &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || address.type != left_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_LOAD, expression->type, left_expression->type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_LVALUE_TO_VALUE, CTOOL_C_AST_NONE,
            0u, &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_convert_top_floating(context, expression->type, expression->computation_type,
                                          CTOOL_C_CONVERSION_USUAL_ARITHMETIC,
                                          &expression->location, &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, right_child, depth + 1u);
    }
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 3u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 3u)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &left);
    }
    if (status == CTOOL_OK &&
        (left.kind != CIR_STACK_VALUE || right.kind != CIR_STACK_VALUE ||
         left.type != expression->computation_type || right.type != expression->computation_type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_BINARY, expression->computation_type,
            expression->computation_type, operation, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->computation_type);
    }
    if (status == CTOOL_OK) {
        status = cir_convert_top_floating(context, expression->computation_type, expression->type,
                                          CTOOL_C_CONVERSION_ASSIGNMENT, &expression->location,
                                          &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || right.kind != CIR_STACK_VALUE ||
         address.type != left_expression->type || right.type != expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_STORE_VALUE, expression->type, right.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

static ctool_status_t cir_lower_compound_assignment(cir_context_t *context,
                                                    ctool_u32 expression_index,
                                                    const ctool_c_expression_t *expression,
                                                    ctool_u32 depth) {
    const ctool_c_expression_t *left_expression;
    cir_stack_entry_t address;
    cir_stack_entry_t left;
    cir_stack_entry_t right;
    ctool_c_expression_operator_t operation = cir_compound_binary_operation(expression->operation);
    ctool_u32 left_child;
    ctool_u32 promoted_type;
    ctool_u32 right_child;
    ctool_u32 base_depth = context->stack_depth;
    ctool_bool shift;
    ctool_status_t status;
    if (operation == CTOOL_C_EXPRESSION_OPERATOR_NONE) {
        return cir_invalid_unit(context, &expression->location);
    }
    shift = operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT ||
                    operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT
                ? CTOOL_TRUE
                : CTOOL_FALSE;
    status = cir_expression_child(context, expression_index, expression, 0u, &left_child);
    if (status == CTOOL_OK) {
        status = cir_expression_child(context, expression_index, expression, 1u, &right_child);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    left_expression = &context->unit->expressions[left_child];
    if (cir_type_has_atomic_qualification(context, left_expression->type) == CTOOL_TRUE) {
        return cir_unsupported_type(context, &expression->location);
    }
    if (left_expression->kind == CTOOL_C_EXPRESSION_MEMBER &&
        left_expression->reference < context->unit->graph.member_count &&
        context->unit->graph.members[left_expression->reference].is_bit_field == CTOOL_TRUE) {
        return cir_lower_bit_field_mutation(context, expression, left_child, left_expression,
                                            right_child, depth, operation, CTOOL_FALSE);
    }
    if (cir_type_is_i32_pointer(context, left_expression->type) == CTOOL_TRUE) {
        return cir_lower_pointer_compound_assignment(context, expression, left_expression,
                                                     left_child, right_child, depth, operation);
    }
    if (cir_type_is_floating_value(context, expression->computation_type) == CTOOL_TRUE) {
        return cir_lower_floating_computation_compound_assignment(
            context, expression, left_expression, left_child, right_child, depth, operation);
    }
    if (cir_type_is_value_integer(context, left_expression->type) == CTOOL_FALSE ||
        cir_type_is_value_integer(context, expression->type) == CTOOL_FALSE) {
        return cir_unsupported_type(context, &expression->location);
    }
    status = cir_require_integer_mutation_computation(
        context, expression->type, expression->computation_type, &expression->location);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_integer_value_types_match(context, left_expression->type, expression->type) ==
        CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (cir_integer_mutation_promotion_type(context, expression->type, &promoted_type) ==
        CTOOL_FALSE) {
        return cir_unsupported_type(context, &expression->location);
    }
    if (shift == CTOOL_TRUE && promoted_type != expression->computation_type) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_lower_expression(context, left_child, depth + 1u);
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 1u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 1u ||
                               context->stack[base_depth].kind != CIR_STACK_ADDRESS ||
                               context->stack[base_depth].type != left_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_duplicate_address(context, left_expression->type, &expression->location,
                                       &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || address.type != left_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_LOAD, expression->type, left_expression->type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_LVALUE_TO_VALUE, CTOOL_C_AST_NONE,
            0u, &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_convert_top_integer(context, expression->type, promoted_type,
                                         CTOOL_C_CONVERSION_INTEGER_PROMOTION,
                                         &expression->location, &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_convert_top_integer(context, promoted_type, expression->computation_type,
                                         CTOOL_C_CONVERSION_USUAL_ARITHMETIC, &expression->location,
                                         &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, right_child, depth + 1u);
    }
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 3u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 3u)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &left);
    }
    if (status == CTOOL_OK) {
        status = cir_require_mutation_right_operand(context, &right, expression->computation_type,
                                                    shift, &expression->location);
    }
    if (status == CTOOL_OK &&
        (left.kind != CIR_STACK_VALUE || left.type != expression->computation_type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_BINARY, expression->computation_type,
            expression->computation_type, operation, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->computation_type);
    }
    if (status == CTOOL_OK) {
        status = cir_convert_top_integer(context, expression->computation_type, expression->type,
                                         CTOOL_C_CONVERSION_ASSIGNMENT, &expression->location,
                                         &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || right.kind != CIR_STACK_VALUE ||
         address.type != left_expression->type || right.type != expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_STORE_VALUE, expression->type, right.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

ctool_status_t cir_lower_assignment(cir_context_t *context, ctool_u32 expression_index,
                                           const ctool_c_expression_t *expression,
                                           ctool_u32 depth) {
    cir_stack_entry_t address;
    cir_stack_entry_t value;
    ctool_u32 left_child;
    ctool_u32 right_child;
    ctool_u32 base_depth = context->stack_depth;
    ctool_status_t status;
    if (expression->reference != CTOOL_C_AST_NONE ||
        expression->conversion != CTOOL_C_CONVERSION_NONE ||
        expression->computation_type >= context->unit->graph.type_count) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (expression->operation != CTOOL_C_EXPRESSION_OPERATOR_ASSIGN) {
        if (expression->operation >= CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY_ASSIGN &&
            expression->operation <= CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR_ASSIGN) {
            return cir_lower_compound_assignment(context, expression_index, expression, depth);
        }
        return cir_invalid_unit(context, &expression->location);
    }
    if (expression->computation_type != expression->type) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (cir_type_is_value_scalar(context, expression->type) == CTOOL_FALSE) {
        status = cir_require_record_value(context, expression->type, &expression->location);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    status = cir_expression_child(context, expression_index, expression, 0u, &left_child);
    if (status == CTOOL_OK) {
        status = cir_expression_child(context, expression_index, expression, 1u, &right_child);
    }
    if (status == CTOOL_OK &&
        cir_type_has_atomic_qualification(context, context->unit->expressions[left_child].type) ==
            CTOOL_TRUE) {
        return cir_unsupported_type(context, &expression->location);
    }
    if (status == CTOOL_OK &&
        context->unit->expressions[left_child].kind == CTOOL_C_EXPRESSION_MEMBER &&
        context->unit->expressions[left_child].reference < context->unit->graph.member_count &&
        context->unit->graph.members[context->unit->expressions[left_child].reference]
                .is_bit_field == CTOOL_TRUE) {
        return cir_lower_bit_field_store_value(context, expression, left_child,
                                               &context->unit->expressions[left_child], right_child,
                                               depth);
    }
    if (status == CTOOL_OK && cir_type_is_value_scalar(context, expression->type) == CTOOL_FALSE) {
        status = cir_require_record_value(context, context->unit->expressions[left_child].type,
                                             &expression->location);
        if (status == CTOOL_OK) {
            status = cir_require_record_value(
                context, context->unit->expressions[right_child].type, &expression->location);
        }
        if (status == CTOOL_OK &&
            (cir_record_value_types_match(context, context->unit->expressions[left_child].type,
                                             expression->type) == CTOOL_FALSE ||
             cir_record_value_types_match(context, context->unit->expressions[right_child].type,
                                             expression->type) == CTOOL_FALSE)) {
            return cir_invalid_unit(context, &expression->location);
        }
    }
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, left_child, depth + 1u);
    }
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 1u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 1u ||
                               context->stack[base_depth].kind != CIR_STACK_ADDRESS)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, right_child, depth + 1u);
    }
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 2u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 2u)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &value);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (address.kind != CIR_STACK_ADDRESS || value.kind != CIR_STACK_VALUE ||
        ((cir_type_is_value_scalar(context, expression->type) == CTOOL_TRUE &&
          (cir_type_is_value_scalar(context, address.type) == CTOOL_FALSE ||
           cir_type_is_value_scalar(context, value.type) == CTOOL_FALSE ||
           cir_scalar_value_types_match(context, address.type, expression->type) == CTOOL_FALSE ||
           cir_scalar_value_types_match(context, value.type, expression->type) == CTOOL_FALSE)) ||
         (cir_type_is_record_value(context, expression->type) == CTOOL_TRUE &&
          (cir_record_value_types_match(context, address.type, expression->type) ==
               CTOOL_FALSE ||
           cir_record_value_types_match(context, value.type, expression->type) ==
               CTOOL_FALSE)))) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_STORE_VALUE, expression->type, value.type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &expression->location, &expression->physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

static ctool_status_t cir_lower_pointer_update(cir_context_t *context,
                                               const ctool_c_expression_t *expression,
                                               const ctool_c_expression_t *operand_expression,
                                               ctool_u32 child, ctool_u32 depth,
                                               ctool_c_expression_operator_t update_operation,
                                               ctool_bool postfix) {
    cir_stack_entry_t address;
    cir_stack_entry_t left;
    cir_stack_entry_t result;
    cir_stack_entry_t right;
    ctool_u32 base_depth = context->stack_depth;
    ctool_u32 integer_type = cir_plain_signed_int_type(context);
    ctool_status_t status;
    if (integer_type == CTOOL_C_TYPE_NONE ||
        cir_type_is_i32_pointer(context, operand_expression->type) == CTOOL_FALSE ||
        cir_type_is_i32_pointer(context, expression->type) == CTOOL_FALSE ||
        cir_type_is_i32_pointer(context, expression->computation_type) == CTOOL_FALSE ||
        (update_operation != CTOOL_C_EXPRESSION_OPERATOR_ADD &&
         update_operation != CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (cir_pointer_value_types_match(context, operand_expression->type, expression->type) ==
            CTOOL_FALSE ||
        cir_pointer_value_types_match(context, expression->type, expression->computation_type) ==
            CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_lower_expression(context, child, depth + 1u);
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 1u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 1u ||
                               context->stack[base_depth].kind != CIR_STACK_ADDRESS ||
                               context->stack[base_depth].type != operand_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_duplicate_address(context, operand_expression->type, &expression->location,
                                       &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || address.type != operand_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_LOAD, expression->type, operand_expression->type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_LVALUE_TO_VALUE, CTOOL_C_AST_NONE,
            0u, &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_INTEGER, integer_type, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 1u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, integer_type);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &left);
    }
    if (status == CTOOL_OK) {
        status = cir_append_pointer_binary(context, &left, &right, expression->computation_type,
                                           update_operation, &expression->location,
                                           &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &result);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || result.kind != CIR_STACK_VALUE ||
         address.type != operand_expression->type || result.type != expression->computation_type ||
         cir_pointer_value_types_match(context, expression->type, result.type) == CTOOL_FALSE)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_STORE_VALUE, expression->type, result.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_INTEGER, integer_type, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 1u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_push(context, CIR_STACK_VALUE, integer_type);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_pop(context, &left);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_append_pointer_binary(context, &left, &right, expression->type,
                                           update_operation == CTOOL_C_EXPRESSION_OPERATOR_ADD
                                               ? CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT
                                               : CTOOL_C_EXPRESSION_OPERATOR_ADD,
                                           &expression->location, &expression->physical_location);
    }
    return status;
}

static ctool_status_t cir_lower_floating_update(cir_context_t *context,
                                                const ctool_c_expression_t *expression,
                                                const ctool_c_expression_t *operand_expression,
                                                ctool_u32 child, ctool_u32 depth,
                                                ctool_c_expression_operator_t update_operation,
                                                ctool_bool postfix) {
    const ctool_c_type_node_t *computation_node =
        cir_unwrapped_type(context, expression->computation_type);
    const ctool_c_type_node_t *result_node = cir_unwrapped_type(context, expression->type);
    cir_stack_entry_t address;
    cir_stack_entry_t left;
    cir_stack_entry_t old;
    cir_stack_entry_t right;
    ctool_u32 base_depth = context->stack_depth;
    ctool_u64 one_bits;
    ctool_status_t status;
    if ((update_operation != CTOOL_C_EXPRESSION_OPERATOR_ADD &&
         update_operation != CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT) ||
        computation_node == (const ctool_c_type_node_t *)0 ||
        result_node == (const ctool_c_type_node_t *)0 ||
        (computation_node->kind != CTOOL_C_TYPE_FLOAT &&
         computation_node->kind != CTOOL_C_TYPE_DOUBLE) ||
        computation_node->kind != result_node->kind ||
        cir_type_is_floating_value(context, operand_expression->type) == CTOOL_FALSE ||
        cir_type_is_floating_value(context, expression->type) == CTOOL_FALSE ||
        cir_type_has_atomic_qualification(context, operand_expression->type) == CTOOL_TRUE ||
        cir_scalar_value_types_match(context, operand_expression->type, expression->type) ==
            CTOOL_FALSE ||
        cir_floating_conversion_is_valid(context, expression->type, expression->computation_type,
                                         CTOOL_C_CONVERSION_USUAL_ARITHMETIC) == CTOOL_FALSE ||
        cir_floating_conversion_is_valid(context, expression->computation_type, expression->type,
                                         CTOOL_C_CONVERSION_ASSIGNMENT) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    one_bits = computation_node->kind == CTOOL_C_TYPE_FLOAT ? 0x3f800000ull : 0x3ff0000000000000ull;
    status = cir_lower_expression(context, child, depth + 1u);
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 1u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 1u ||
                               context->stack[base_depth].kind != CIR_STACK_ADDRESS ||
                               context->stack[base_depth].type != operand_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_duplicate_address(context, operand_expression->type, &expression->location,
                                       &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || address.type != operand_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_LOAD, expression->type, operand_expression->type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_LVALUE_TO_VALUE, CTOOL_C_AST_NONE,
            0u, &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_duplicate_value(context, expression->type, &expression->location,
                                     &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_convert_top_floating(context, expression->type, expression->computation_type,
                                          CTOOL_C_CONVERSION_USUAL_ARITHMETIC,
                                          &expression->location, &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_FLOATING,
                                        expression->computation_type, CTOOL_C_TYPE_NONE,
                                        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                                        CTOOL_C_AST_NONE, one_bits, &expression->location,
                                        &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->computation_type);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &left);
    }
    if (status == CTOOL_OK &&
        (left.kind != CIR_STACK_VALUE || right.kind != CIR_STACK_VALUE ||
         left.type != expression->computation_type || right.type != expression->computation_type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_BINARY,
                                        expression->computation_type, expression->computation_type,
                                        update_operation, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE,
                                        0u, &expression->location, &expression->physical_location,
                                        (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->computation_type);
    }
    if (status == CTOOL_OK) {
        status = cir_convert_top_floating(context, expression->computation_type, expression->type,
                                          CTOOL_C_CONVERSION_ASSIGNMENT, &expression->location,
                                          &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_pop(context, &old);
        if (status == CTOOL_OK && (old.kind != CIR_STACK_VALUE || old.type != expression->type)) {
            return cir_invalid_unit(context, &expression->location);
        }
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || right.kind != CIR_STACK_VALUE ||
         address.type != operand_expression->type || right.type != expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context,
            postfix == CTOOL_TRUE ? CTOOL_C_IR_INSTRUCTION_STORE_OLD_VALUE
                                  : CTOOL_C_IR_INSTRUCTION_STORE_VALUE,
            expression->type, right.type, CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
            CTOOL_C_AST_NONE, 0u, &expression->location, &expression->physical_location,
            (ctool_u32 *)0);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

ctool_status_t cir_lower_update(cir_context_t *context, ctool_u32 expression_index,
                                       const ctool_c_expression_t *expression, ctool_u32 depth) {
    const ctool_c_expression_t *operand_expression;
    cir_stack_entry_t address;
    cir_stack_entry_t left;
    cir_stack_entry_t right;
    ctool_u32 child;
    ctool_u32 promoted_type;
    ctool_u32 base_depth = context->stack_depth;
    ctool_c_expression_operator_t update_operation;
    ctool_bool postfix;
    ctool_status_t status;
    if (expression->reference != CTOOL_C_AST_NONE ||
        expression->conversion != CTOOL_C_CONVERSION_NONE ||
        expression->computation_type >= context->unit->graph.type_count) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (expression->operation < CTOOL_C_EXPRESSION_OPERATOR_PREFIX_INCREMENT ||
        expression->operation > CTOOL_C_EXPRESSION_OPERATOR_POSTFIX_DECREMENT) {
        return cir_invalid_unit(context, &expression->location);
    }
    update_operation =
        expression->operation == CTOOL_C_EXPRESSION_OPERATOR_PREFIX_INCREMENT ||
                expression->operation == CTOOL_C_EXPRESSION_OPERATOR_POSTFIX_INCREMENT
            ? CTOOL_C_EXPRESSION_OPERATOR_ADD
            : CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT;
    postfix = expression->operation >= CTOOL_C_EXPRESSION_OPERATOR_POSTFIX_INCREMENT ? CTOOL_TRUE
                                                                                     : CTOOL_FALSE;
    status = cir_expression_child(context, expression_index, expression, 0u, &child);
    if (status != CTOOL_OK) {
        return status;
    }
    operand_expression = &context->unit->expressions[child];
    if (cir_type_has_atomic_qualification(context, operand_expression->type) == CTOOL_TRUE) {
        return cir_unsupported_type(context, &expression->location);
    }
    if (operand_expression->kind == CTOOL_C_EXPRESSION_MEMBER &&
        operand_expression->reference < context->unit->graph.member_count &&
        context->unit->graph.members[operand_expression->reference].is_bit_field == CTOOL_TRUE) {
        return cir_lower_bit_field_mutation(context, expression, child, operand_expression,
                                            CTOOL_C_AST_NONE, depth, update_operation, postfix);
    }
    if (cir_type_is_i32_pointer(context, operand_expression->type) == CTOOL_TRUE) {
        return cir_lower_pointer_update(context, expression, operand_expression, child, depth,
                                        update_operation, postfix);
    }
    if (cir_type_is_floating_value(context, operand_expression->type) == CTOOL_TRUE) {
        return cir_lower_floating_update(context, expression, operand_expression, child, depth,
                                         update_operation, postfix);
    }
    if (cir_type_is_value_integer(context, operand_expression->type) == CTOOL_FALSE ||
        cir_type_is_value_integer(context, expression->type) == CTOOL_FALSE) {
        return cir_unsupported_type(context, &expression->location);
    }
    status = cir_require_integer_mutation_computation(
        context, expression->type, expression->computation_type, &expression->location);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_integer_value_types_match(context, operand_expression->type, expression->type) ==
        CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_lower_expression(context, child, depth + 1u);
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 1u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 1u ||
                               context->stack[base_depth].kind != CIR_STACK_ADDRESS ||
                               context->stack[base_depth].type != operand_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK && cir_integer_mutation_promotion_type(context, expression->type,
                                                                  &promoted_type) == CTOOL_FALSE) {
        return cir_unsupported_type(context, &expression->location);
    }
    if (status == CTOOL_OK && promoted_type != expression->computation_type) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_duplicate_address(context, operand_expression->type, &expression->location,
                                       &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || address.type != operand_expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_LOAD, expression->type, operand_expression->type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_LVALUE_TO_VALUE, CTOOL_C_AST_NONE,
            0u, &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_convert_top_integer(context, expression->type, promoted_type,
                                         CTOOL_C_CONVERSION_INTEGER_PROMOTION,
                                         &expression->location, &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_INTEGER,
                                        expression->computation_type, CTOOL_C_TYPE_NONE,
                                        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                                        CTOOL_C_AST_NONE, 1u, &expression->location,
                                        &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->computation_type);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &left);
    }
    if (status == CTOOL_OK &&
        (left.kind != CIR_STACK_VALUE || right.kind != CIR_STACK_VALUE ||
         left.type != expression->computation_type || right.type != expression->computation_type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_BINARY,
                                        expression->computation_type, expression->computation_type,
                                        update_operation, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE,
                                        0u, &expression->location, &expression->physical_location,
                                        (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->computation_type);
    }
    if (status == CTOOL_OK) {
        status = cir_convert_top_integer(context, expression->computation_type, expression->type,
                                         CTOOL_C_CONVERSION_ASSIGNMENT, &expression->location,
                                         &expression->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status == CTOOL_OK &&
        (address.kind != CIR_STACK_ADDRESS || right.kind != CIR_STACK_VALUE ||
         address.type != operand_expression->type || right.type != expression->type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_STORE_VALUE, expression->type, right.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    status = cir_push(context, CIR_STACK_VALUE, expression->type);
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_convert_top_integer(context, expression->type, promoted_type,
                                         CTOOL_C_CONVERSION_INTEGER_PROMOTION,
                                         &expression->location, &expression->physical_location);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_INTEGER,
                                        expression->computation_type, CTOOL_C_TYPE_NONE,
                                        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                                        CTOOL_C_AST_NONE, 1u, &expression->location,
                                        &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_push(context, CIR_STACK_VALUE, expression->computation_type);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_pop(context, &left);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE &&
        (left.kind != CIR_STACK_VALUE || right.kind != CIR_STACK_VALUE ||
         left.type != expression->computation_type || right.type != expression->computation_type)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_BINARY,
                                        expression->computation_type, expression->computation_type,
                                        update_operation == CTOOL_C_EXPRESSION_OPERATOR_ADD
                                            ? CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT
                                            : CTOOL_C_EXPRESSION_OPERATOR_ADD,
                                        CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
                                        &expression->location, &expression->physical_location,
                                        (ctool_u32 *)0);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_push(context, CIR_STACK_VALUE, expression->computation_type);
    }
    if (status == CTOOL_OK && postfix == CTOOL_TRUE) {
        status = cir_convert_top_integer(context, expression->computation_type, expression->type,
                                         CTOOL_C_CONVERSION_ASSIGNMENT, &expression->location,
                                         &expression->physical_location);
    }
    return status;
}
