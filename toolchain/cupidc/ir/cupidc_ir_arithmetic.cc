/**
 * @file cupidc_ir_arithmetic.cc
 * @brief Lower arithmetic and logical expressions to CupidC IR.
 *
 * Handles conversions, casts, arithmetic, comparisons, and short-circuit
 * operators while checking operand types and value representations.
 */

#include "cupidc_ir_internal.h"

ctool_status_t cir_lower_conversion(cir_context_t *context, ctool_u32 expression_index,
                                           const ctool_c_expression_t *expression,
                                           ctool_u32 depth) {
    cir_stack_entry_t source;
    ctool_bool bit_field_promotion = CTOOL_FALSE;
    ctool_u32 bit_field_width = 0u;
    ctool_u32 child;
    ctool_status_t status = cir_expression_child(context, expression_index, expression, 0u, &child);
    if (status != CTOOL_OK) {
        return status;
    }
    if (expression->reference != CTOOL_C_AST_NONE) {
        status = cir_require_bit_field_promotion_provenance(context, expression_index, expression,
                                                            child, &bit_field_width);
        if (status != CTOOL_OK) {
            return status;
        }
        bit_field_promotion = CTOOL_TRUE;
    }
    if (expression->conversion == CTOOL_C_CONVERSION_LVALUE_TO_VALUE &&
        context->unit->expressions[child].kind == CTOOL_C_EXPRESSION_MEMBER &&
        context->unit->expressions[child].reference < context->unit->graph.member_count &&
        context->unit->graph.members[context->unit->expressions[child].reference].is_bit_field ==
            CTOOL_TRUE) {
        return cir_lower_bit_field_load(context, expression, child,
                                        &context->unit->expressions[child], depth);
    }
    status = cir_lower_expression(context, child, depth + 1u);
    if (status != CTOOL_OK) {
        return status;
    }
    if (bit_field_promotion == CTOOL_TRUE) {
        return cir_convert_top_bit_field_promotion(
            context, context->unit->expressions[child].type, expression->type, bit_field_width,
            expression->reference, &expression->location, &expression->physical_location);
    }
    status = cir_pop(context, &source);
    if (status != CTOOL_OK) {
        return status;
    }
    if (expression->conversion == CTOOL_C_CONVERSION_LVALUE_TO_VALUE) {
        if (cir_type_has_atomic_qualification(context, source.type) == CTOOL_TRUE) {
            return cir_unsupported_type(context, &expression->location);
        }
        if (source.kind != CIR_STACK_ADDRESS ||
            source.type != context->unit->expressions[child].type) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (cir_scalar_value_types_match(context, source.type, expression->type) == CTOOL_FALSE) {
            status = cir_require_record_value(context, source.type, &expression->location);
            if (status == CTOOL_OK) {
                status =
                    cir_require_record_value(context, expression->type, &expression->location);
            }
            if (status != CTOOL_OK) {
                return status;
            }
            if (cir_record_value_types_match(context, source.type, expression->type) ==
                CTOOL_FALSE) {
                return cir_invalid_unit(context, &expression->location);
            }
        }
        if (cir_type_is_value_scalar(context, expression->type) == CTOOL_FALSE &&
            cir_type_is_record_value(context, expression->type) == CTOOL_FALSE) {
            return cir_unsupported_conversion(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_LOAD, expression->type, source.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, expression->conversion, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    } else if (expression->conversion == CTOOL_C_CONVERSION_FUNCTION_TO_POINTER) {
        const ctool_c_type_node_t *pointer = cir_unwrapped_type(context, expression->type);
        if (source.kind != CIR_STACK_FUNCTION_DESIGNATOR ||
            source.type != context->unit->expressions[child].type ||
            pointer == (const ctool_c_type_node_t *)0 || pointer->kind != CTOOL_C_TYPE_POINTER ||
            pointer->referenced_type != source.type ||
            cir_type_is_i32_function_pointer(context, expression->type) == CTOOL_FALSE) {
            return cir_unsupported_conversion(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_FUNCTION_TO_POINTER, expression->type, source.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, expression->conversion, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    } else if (expression->conversion == CTOOL_C_CONVERSION_ARRAY_TO_POINTER) {
        if (source.kind != CIR_STACK_ADDRESS ||
            source.type != context->unit->expressions[child].type ||
            cir_array_decay_types_match(context, source.type, expression->type) == CTOOL_FALSE) {
            return cir_unsupported_conversion(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_ARRAY_TO_POINTER, expression->type, source.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, expression->conversion, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    } else if (expression->conversion == CTOOL_C_CONVERSION_FLOAT_PROMOTION) {
        if (source.kind != CIR_STACK_VALUE ||
            source.type != context->unit->expressions[child].type ||
            cir_float_promotion_is_valid(context, source.type, expression->type) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_CONVERT, expression->type, source.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, expression->conversion, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    } else if (expression->conversion == CTOOL_C_CONVERSION_QUALIFICATION ||
               expression->conversion == CTOOL_C_CONVERSION_INTEGER_PROMOTION ||
               expression->conversion == CTOOL_C_CONVERSION_USUAL_ARITHMETIC ||
               expression->conversion == CTOOL_C_CONVERSION_ASSIGNMENT ||
               expression->conversion == CTOOL_C_CONVERSION_POINTER ||
               expression->conversion == CTOOL_C_CONVERSION_COMPATIBILITY_POINTER) {
        ctool_bool integer_types =
            cir_type_is_value_integer(context, source.type) == CTOOL_TRUE &&
                    cir_type_is_value_integer(context, expression->type) == CTOOL_TRUE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool integer_conversion = cir_integer_conversion_is_valid(
            context, source.type, expression->type, expression->conversion);
        ctool_bool pointer_conversion =
            cir_type_is_i32_pointer_value(context, source.type) == CTOOL_TRUE &&
                    cir_type_is_i32_pointer_value(context, expression->type) == CTOOL_TRUE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool floating_conversion = cir_floating_conversion_is_valid(
            context, source.type, expression->type, expression->conversion);
        if (integer_types == CTOOL_TRUE && integer_conversion == CTOOL_FALSE) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (source.kind != CIR_STACK_VALUE ||
            (integer_conversion == CTOOL_FALSE && pointer_conversion == CTOOL_FALSE &&
             floating_conversion == CTOOL_FALSE) ||
            (pointer_conversion == CTOOL_TRUE &&
             cir_pointer_conversion_is_valid(context, source.type, expression->type,
                                             expression->conversion) == CTOOL_FALSE)) {
            return cir_unsupported_conversion(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_CONVERT, expression->type, source.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, expression->conversion, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    } else if (expression->conversion == CTOOL_C_CONVERSION_NULL_POINTER) {
        if (source.kind != CIR_STACK_VALUE ||
            expression->semantic_flags != CTOOL_C_EXPRESSION_SEMANTIC_NULL_POINTER_CONSTANT ||
            cir_null_pointer_conversion_source_is_valid(context, child, source.type) ==
                CTOOL_FALSE ||
            cir_type_is_i32_pointer_value(context, expression->type) == CTOOL_FALSE) {
            return cir_unsupported_conversion(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_CONVERT, expression->type, source.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, expression->conversion, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    } else {
        return cir_unsupported_conversion(context, &expression->location);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

ctool_status_t cir_lower_cast(cir_context_t *context, ctool_u32 expression_index,
                                     const ctool_c_expression_t *expression, ctool_u32 depth) {
    cir_stack_entry_t source;
    ctool_u32 base_depth = context->stack_depth;
    ctool_u32 child;
    ctool_u32 source_type;
    ctool_status_t status;
    if (expression->reference != CTOOL_C_AST_NONE ||
        (expression->conversion != CTOOL_C_CONVERSION_NONE &&
         expression->conversion != CTOOL_C_CONVERSION_COMPATIBILITY_POINTER) ||
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        expression->computation_type != CTOOL_C_TYPE_NONE) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_expression_child(context, expression_index, expression, 0u, &child);
    if (status != CTOOL_OK) {
        return status;
    }
    if (context->unit->expressions[child].type >= context->unit->layout.type_count ||
        expression->type >= context->unit->layout.type_count) {
        return cir_invalid_unit(context, &expression->location);
    }
    source_type = context->unit->expressions[child].type;
    if (cir_type_is_void(context, expression->type) == CTOOL_TRUE) {
        if (cir_type_is_void(context, source_type) == CTOOL_FALSE &&
            cir_type_is_value_scalar(context, source_type) == CTOOL_FALSE) {
            status = cir_require_record_value(context, source_type, &expression->location);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        status = cir_lower_expression(context, child, depth + 1u);
        if (status != CTOOL_OK) {
            return status;
        }
        if (cir_type_is_void(context, source_type) == CTOOL_TRUE) {
            return context->stack_depth == base_depth
                       ? CTOOL_OK
                       : cir_invalid_unit(context, &expression->location);
        }
        if (context->stack_depth != base_depth + 1u) {
            return cir_invalid_unit(context, &expression->location);
        }
        status = cir_pop(context, &source);
        if (status != CTOOL_OK) {
            return status;
        }
        if (source.kind != CIR_STACK_VALUE || source.type != source_type ||
            context->stack_depth != base_depth) {
            return cir_invalid_unit(context, &expression->location);
        }
        return cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_DISCARD, CTOOL_C_TYPE_NONE, source.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (cir_type_is_i32_integer(context, source_type) == CTOOL_TRUE &&
        cir_type_is_i32_function_pointer(context, expression->type) == CTOOL_TRUE &&
        context->unit->expressions[child].kind == CTOOL_C_EXPRESSION_INTEGER_CONSTANT &&
        context->unit->expressions[child].integer_bits == 0u) {
        status = cir_lower_expression(context, child, depth + 1u);
        if (status == CTOOL_OK) {
            status = cir_pop(context, &source);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (source.kind != CIR_STACK_VALUE || source.type != source_type) {
            return cir_invalid_unit(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_CONVERT, expression->type, source.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NULL_POINTER, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (expression->conversion == CTOOL_C_CONVERSION_COMPATIBILITY_POINTER) {
        if (cir_pointer_conversion_is_valid(context, source_type, expression->type,
                                            expression->conversion) == CTOOL_FALSE) {
            return cir_unsupported_conversion(context, &expression->location);
        }
    } else if ((cir_type_is_i32_function_pointer(context, source_type) == CTOOL_TRUE ||
                cir_type_is_i32_function_pointer(context, expression->type) == CTOOL_TRUE) &&
               cir_function_pointer_cast_is_valid(context, source_type, expression->type) ==
                   CTOOL_FALSE) {
        return cir_unsupported_conversion(context, &expression->location);
    }
    if (!((cir_type_is_i32_scalar(context, context->unit->expressions[child].type) == CTOOL_TRUE &&
           cir_type_is_i32_scalar(context, expression->type) == CTOOL_TRUE) ||
          (cir_type_is_represented_integer(context, source_type) == CTOOL_TRUE &&
           cir_type_is_represented_integer(context, expression->type) == CTOOL_TRUE) ||
          (cir_type_is_value_integer(context, source_type) == CTOOL_TRUE &&
           cir_type_is_value_integer(context, expression->type) == CTOOL_TRUE) ||
          cir_floating_conversion_is_valid(context, source_type, expression->type,
                                           CTOOL_C_CONVERSION_NONE) == CTOOL_TRUE ||
          (cir_type_is_i32_pointer(context, source_type) == CTOOL_TRUE &&
           cir_type_is_wide_integer(context, expression->type) == CTOOL_TRUE) ||
          (cir_type_is_wide_integer(context, source_type) == CTOOL_TRUE &&
           cir_type_is_i32_pointer(context, expression->type) == CTOOL_TRUE))) {
        return cir_unsupported_type(context, &expression->location);
    }
    status = cir_lower_expression(context, child, depth + 1u);
    if (status == CTOOL_OK) {
        status = cir_pop(context, &source);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (source.kind != CIR_STACK_VALUE || source.type != context->unit->expressions[child].type) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_CONVERT, expression->type, source.type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, expression->conversion, CTOOL_C_AST_NONE, 0u,
        &expression->location, &expression->physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

ctool_status_t cir_append_pointer_binary(
    cir_context_t *context, const cir_stack_entry_t *left, const cir_stack_entry_t *right,
    ctool_u32 result_type, ctool_c_expression_operator_t operation,
    const ctool_c_pp_location_t *location, const ctool_c_pp_location_t *physical_location) {
    const ctool_c_type_node_t *pointer;
    ctool_bool left_is_pointer;
    ctool_bool right_is_pointer;
    ctool_u32 instruction_index = 0u;
    ctool_u32 pointer_type;
    ctool_status_t status;
    if (left->kind != CIR_STACK_VALUE || right->kind != CIR_STACK_VALUE ||
        (operation != CTOOL_C_EXPRESSION_OPERATOR_ADD &&
         operation != CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT)) {
        return cir_invalid_unit(context, location);
    }
    left_is_pointer = cir_type_is_i32_pointer(context, left->type);
    right_is_pointer = cir_type_is_i32_pointer(context, right->type);
    if (left_is_pointer == CTOOL_FALSE && right_is_pointer == CTOOL_FALSE) {
        return cir_invalid_unit(context, location);
    }
    pointer_type = left_is_pointer == CTOOL_TRUE ? left->type : right->type;
    pointer = cir_unwrapped_type(context, pointer_type);
    if (pointer == (const ctool_c_type_node_t *)0 ||
        pointer->referenced_type >= context->unit->layout.type_count ||
        context->unit->layout.types[pointer->referenced_type].is_object == CTOOL_FALSE ||
        context->unit->layout.types[pointer->referenced_type].is_complete_object == CTOOL_FALSE ||
        context->unit->layout.types[pointer->referenced_type].size == 0u) {
        return cir_invalid_unit(context, location);
    }
    if (operation == CTOOL_C_EXPRESSION_OPERATOR_ADD) {
        ctool_u32 integer_type = left_is_pointer == CTOOL_TRUE ? right->type : left->type;
        if (left_is_pointer == right_is_pointer ||
            integer_type >= context->unit->layout.type_count ||
            context->unit->layout.types[integer_type].is_integer == CTOOL_FALSE ||
            cir_pointer_value_types_match(context, pointer_type, result_type) == CTOOL_FALSE) {
            return cir_invalid_unit(context, location);
        }
        if (cir_type_is_i32_integer(context, integer_type) == CTOOL_FALSE &&
            cir_type_is_wide_integer(context, integer_type) == CTOOL_FALSE) {
            return cir_unsupported_type(context, location);
        }
    } else if (left_is_pointer == CTOOL_FALSE) {
        return cir_invalid_unit(context, location);
    } else if (right_is_pointer == CTOOL_TRUE) {
        const ctool_c_type_node_t *right_pointer = cir_unwrapped_type(context, right->type);
        if (right_pointer == (const ctool_c_type_node_t *)0 ||
            right_pointer->referenced_type >= context->unit->layout.type_count ||
            context->unit->layout.types[right_pointer->referenced_type].is_complete_object ==
                CTOOL_FALSE ||
            context->unit->layout.types[right_pointer->referenced_type].size == 0u ||
            cir_type_is_plain_signed_int(context, result_type) == CTOOL_FALSE ||
            cir_pointer_comparison_types_match(context, left->type, right->type, CTOOL_TRUE) ==
                CTOOL_FALSE) {
            return cir_invalid_unit(context, location);
        }
    } else {
        if (right->type >= context->unit->layout.type_count ||
            context->unit->layout.types[right->type].is_integer == CTOOL_FALSE ||
            cir_pointer_value_types_match(context, left->type, result_type) == CTOOL_FALSE) {
            return cir_invalid_unit(context, location);
        }
        if (cir_type_is_i32_integer(context, right->type) == CTOOL_FALSE &&
            cir_type_is_wide_integer(context, right->type) == CTOOL_FALSE) {
            return cir_unsupported_type(context, location);
        }
    }
    status =
        cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_POINTER_BINARY, result_type,
                               left->type, operation, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
                               location, physical_location, &instruction_index);
    if (status != CTOOL_OK) {
        return status;
    }
    if (context->instructions != (ctool_c_ir_instruction_t *)0) {
        context->instructions[instruction_index].reference = right->type;
    }
    return cir_push(context, CIR_STACK_VALUE, result_type);
}

ctool_status_t cir_lower_comma(cir_context_t *context, ctool_u32 expression_index,
                                      const ctool_c_expression_t *expression, ctool_u32 depth) {
    const ctool_c_expression_t *left_expression;
    const ctool_c_expression_t *right_expression;
    cir_stack_entry_t value;
    ctool_u32 left_child;
    ctool_u32 right_child;
    ctool_u32 base_depth = context->stack_depth;
    ctool_status_t status;

    if (expression->operation != CTOOL_C_EXPRESSION_OPERATOR_COMMA ||
        expression->reference != CTOOL_C_AST_NONE ||
        expression->conversion != CTOOL_C_CONVERSION_NONE ||
        expression->computation_type != CTOOL_C_TYPE_NONE ||
        expression->type >= context->unit->graph.type_count ||
        expression->type >= context->unit->layout.type_count) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_expression_child(context, expression_index, expression, 0u, &left_child);
    if (status == CTOOL_OK) {
        status = cir_expression_child(context, expression_index, expression, 1u, &right_child);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    left_expression = &context->unit->expressions[left_child];
    right_expression = &context->unit->expressions[right_child];
    if (left_expression->type >= context->unit->graph.type_count ||
        left_expression->type >= context->unit->layout.type_count ||
        right_expression->type >= context->unit->graph.type_count ||
        right_expression->type >= context->unit->layout.type_count ||
        expression->type != right_expression->type) {
        return cir_invalid_unit(context, &expression->location);
    }

    status = cir_lower_expression(context, left_child, depth + 1u);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_type_is_void(context, left_expression->type) == CTOOL_TRUE) {
        if (context->stack_depth != base_depth) {
            return cir_invalid_unit(context, &expression->location);
        }
    } else {
        status = cir_pop(context, &value);
        if (status != CTOOL_OK) {
            return status;
        }
        if (value.kind != CIR_STACK_VALUE || value.type != left_expression->type ||
            context->stack_depth != base_depth) {
            return cir_invalid_unit(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_DISCARD, CTOOL_C_TYPE_NONE, left_expression->type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return status;
        }
    }

    status = cir_lower_expression(context, right_child, depth + 1u);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_type_is_void(context, right_expression->type) == CTOOL_TRUE) {
        return context->stack_depth == base_depth
                   ? CTOOL_OK
                   : cir_invalid_unit(context, &expression->location);
    }
    status = cir_pop(context, &value);
    if (status != CTOOL_OK) {
        return status;
    }
    if (value.kind != CIR_STACK_VALUE || value.type != expression->type ||
        context->stack_depth != base_depth) {
        return cir_invalid_unit(context, &expression->location);
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

ctool_status_t cir_lower_binary(cir_context_t *context, ctool_u32 expression_index,
                                       const ctool_c_expression_t *expression, ctool_u32 depth) {
    cir_stack_entry_t left;
    cir_stack_entry_t right;
    ctool_bool is_comparison;
    ctool_bool is_pointer_comparison;
    ctool_bool is_pointer_arithmetic;
    ctool_bool is_relational_comparison;
    ctool_bool is_shift;
    ctool_bool is_bitwise_xor;
    ctool_bool is_wide_integer_binary;
    ctool_bool is_wide_integer_comparison;
    ctool_bool has_floating_operand;
    ctool_bool is_floating_binary;
    ctool_bool is_floating_comparison;
    ctool_u32 left_child;
    ctool_u32 right_child;
    ctool_status_t status;
    if (expression->reference != CTOOL_C_AST_NONE ||
        expression->conversion != CTOOL_C_CONVERSION_NONE ||
        expression->computation_type != CTOOL_C_TYPE_NONE) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_expression_child(context, expression_index, expression, 0u, &left_child);
    if (status == CTOOL_OK) {
        status = cir_expression_child(context, expression_index, expression, 1u, &right_child);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, left_child, depth + 1u);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, right_child, depth + 1u);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &right);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &left);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    is_shift = (expression->operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT ||
                expression->operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT)
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    is_comparison = expression->operation == CTOOL_C_EXPRESSION_OPERATOR_LESS ||
                            expression->operation == CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL ||
                            expression->operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER ||
                            expression->operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL ||
                            expression->operation == CTOOL_C_EXPRESSION_OPERATOR_EQUAL ||
                            expression->operation == CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
    is_relational_comparison =
        expression->operation == CTOOL_C_EXPRESSION_OPERATOR_LESS ||
                expression->operation == CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL ||
                expression->operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER ||
                expression->operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    is_pointer_comparison =
        is_comparison == CTOOL_TRUE &&
                cir_type_is_i32_pointer_value(context, left.type) == CTOOL_TRUE &&
                cir_type_is_i32_pointer_value(context, right.type) == CTOOL_TRUE
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    is_pointer_arithmetic = (expression->operation == CTOOL_C_EXPRESSION_OPERATOR_ADD ||
                             expression->operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT) &&
                                    (cir_type_is_i32_pointer(context, left.type) == CTOOL_TRUE ||
                                     cir_type_is_i32_pointer(context, right.type) == CTOOL_TRUE)
                                ? CTOOL_TRUE
                                : CTOOL_FALSE;
    is_bitwise_xor =
        expression->operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_XOR ? CTOOL_TRUE : CTOOL_FALSE;
    is_wide_integer_binary =
        cir_type_is_wide_integer(context, expression->type) == CTOOL_TRUE &&
                cir_type_is_wide_integer(context, left.type) == CTOOL_TRUE &&
                ((is_shift == CTOOL_TRUE && expression->type == left.type &&
                  cir_type_is_i32_integer(context, right.type) == CTOOL_TRUE) ||
                 ((expression->operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_AND ||
                   expression->operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR ||
                   is_bitwise_xor == CTOOL_TRUE ||
                   expression->operation == CTOOL_C_EXPRESSION_OPERATOR_ADD ||
                   expression->operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT ||
                   expression->operation == CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY ||
                   expression->operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE ||
                   expression->operation == CTOOL_C_EXPRESSION_OPERATOR_REMAINDER) &&
                  expression->type == left.type && left.type == right.type &&
                  cir_type_is_wide_integer(context, right.type) == CTOOL_TRUE))
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    is_wide_integer_comparison =
        is_comparison == CTOOL_TRUE && cir_type_is_wide_integer(context, left.type) == CTOOL_TRUE &&
                cir_type_is_wide_integer(context, right.type) == CTOOL_TRUE
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    has_floating_operand = cir_type_is_floating_value(context, left.type) == CTOOL_TRUE ||
                                   cir_type_is_floating_value(context, right.type) == CTOOL_TRUE
                               ? CTOOL_TRUE
                               : CTOOL_FALSE;
    is_floating_binary =
        cir_type_is_floating_value(context, expression->type) == CTOOL_TRUE &&
                cir_type_is_floating_value(context, left.type) == CTOOL_TRUE &&
                cir_type_is_floating_value(context, right.type) == CTOOL_TRUE &&
                cir_type_has_atomic_qualification(context, expression->type) == CTOOL_FALSE &&
                cir_type_has_atomic_qualification(context, left.type) == CTOOL_FALSE &&
                cir_type_has_atomic_qualification(context, right.type) == CTOOL_FALSE &&
                expression->type == left.type && left.type == right.type &&
                (expression->operation == CTOOL_C_EXPRESSION_OPERATOR_ADD ||
                 expression->operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT ||
                 expression->operation == CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY ||
                 expression->operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE)
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    is_floating_comparison =
        is_comparison == CTOOL_TRUE &&
                cir_type_is_plain_signed_int(context, expression->type) == CTOOL_TRUE &&
                cir_type_is_floating_value(context, left.type) == CTOOL_TRUE &&
                cir_type_is_floating_value(context, right.type) == CTOOL_TRUE &&
                cir_type_has_atomic_qualification(context, left.type) == CTOOL_FALSE &&
                cir_type_has_atomic_qualification(context, right.type) == CTOOL_FALSE &&
                left.type == right.type
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    if (is_pointer_arithmetic == CTOOL_TRUE) {
        return cir_append_pointer_binary(context, &left, &right, expression->type,
                                         expression->operation, &expression->location,
                                         &expression->physical_location);
    }
    if ((expression->operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE ||
         expression->operation == CTOOL_C_EXPRESSION_OPERATOR_REMAINDER) &&
        cir_type_is_wide_integer(context, left.type) == CTOOL_TRUE &&
        cir_type_is_wide_integer(context, right.type) == CTOOL_TRUE && left.type == right.type &&
        expression->type != left.type) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (has_floating_operand == CTOOL_TRUE && is_floating_binary == CTOOL_FALSE &&
        is_floating_comparison == CTOOL_FALSE) {
        if (is_comparison == CTOOL_TRUE &&
            cir_type_is_floating_value(context, left.type) == CTOOL_TRUE &&
            cir_type_is_floating_value(context, right.type) == CTOOL_TRUE &&
            cir_type_has_atomic_qualification(context, left.type) == CTOOL_FALSE &&
            cir_type_has_atomic_qualification(context, right.type) == CTOOL_FALSE &&
            left.type == right.type) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (cir_type_is_floating_value(context, expression->type) == CTOOL_TRUE &&
            cir_type_is_floating_value(context, left.type) == CTOOL_TRUE &&
            cir_type_is_floating_value(context, right.type) == CTOOL_TRUE &&
            expression->type == left.type && left.type == right.type) {
            return cir_unsupported_expression(context, &expression->location);
        }
        if (cir_type_is_plain_signed_int(context, expression->type) == CTOOL_TRUE &&
            cir_type_is_floating_value(context, left.type) == CTOOL_TRUE &&
            cir_type_is_floating_value(context, right.type) == CTOOL_TRUE &&
            left.type == right.type) {
            return cir_unsupported_expression(context, &expression->location);
        }
        return cir_unsupported_type(context, &expression->location);
    }
    if (left.kind != CIR_STACK_VALUE || right.kind != CIR_STACK_VALUE ||
        (is_pointer_comparison == CTOOL_FALSE && is_wide_integer_binary == CTOOL_FALSE &&
         is_wide_integer_comparison == CTOOL_FALSE && is_floating_binary == CTOOL_FALSE &&
         is_floating_comparison == CTOOL_FALSE &&
         cir_type_is_i32_integer(context, expression->type) == CTOOL_FALSE) ||
        (is_pointer_comparison == CTOOL_FALSE && is_wide_integer_binary == CTOOL_FALSE &&
         is_wide_integer_comparison == CTOOL_FALSE && is_floating_binary == CTOOL_FALSE &&
         is_floating_comparison == CTOOL_FALSE &&
         (cir_type_is_i32_integer(context, left.type) == CTOOL_FALSE ||
          cir_type_is_i32_integer(context, right.type) == CTOOL_FALSE))) {
        return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
                                &expression->location,
                                "CupidC IR lowering does not yet support this value type");
    }
    if (is_pointer_comparison == CTOOL_TRUE) {
        if (cir_type_is_plain_signed_int(context, expression->type) == CTOOL_FALSE ||
            cir_pointer_comparison_types_match(context, left.type, right.type,
                                               is_relational_comparison) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &expression->location);
        }
    } else if (is_wide_integer_comparison == CTOOL_TRUE) {
        if (cir_type_is_plain_signed_int(context, expression->type) == CTOOL_FALSE ||
            left.type != right.type) {
            return cir_invalid_unit(context, &expression->location);
        }
    } else if (is_floating_binary == CTOOL_TRUE) {
        if (expression->type != left.type || left.type != right.type) {
            return cir_invalid_unit(context, &expression->location);
        }
    } else if (is_floating_comparison == CTOOL_TRUE) {
        if (cir_type_is_plain_signed_int(context, expression->type) == CTOOL_FALSE ||
            left.type != right.type) {
            return cir_invalid_unit(context, &expression->location);
        }
    } else if (is_shift == CTOOL_TRUE) {
        if (expression->type != left.type) {
            return cir_invalid_unit(context, &expression->location);
        }
    } else if (left.type != right.type) {
        return cir_unsupported_type(context, &expression->location);
    } else if (is_bitwise_xor == CTOOL_TRUE && expression->type != left.type) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (expression->operation != CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_DIVIDE &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_REMAINDER &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_ADD &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_LESS &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_GREATER &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_EQUAL &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_BITWISE_AND &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR &&
        is_bitwise_xor == CTOOL_FALSE && is_shift == CTOOL_FALSE) {
        return cir_unsupported_expression(context, &expression->location);
    }
    status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_BINARY, expression->type,
                                    left.type, expression->operation, CTOOL_C_CONVERSION_NONE,
                                    CTOOL_C_AST_NONE, 0u, &expression->location,
                                    &expression->physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

ctool_status_t cir_lower_unary(cir_context_t *context, ctool_u32 expression_index,
                                      const ctool_c_expression_t *expression, ctool_u32 depth) {
    cir_stack_entry_t operand;
    ctool_bool logical_not;
    ctool_bool floating_operand;
    ctool_bool floating_unary;
    ctool_u32 child;
    ctool_status_t status;
    if (expression->reference != CTOOL_C_AST_NONE ||
        expression->conversion != CTOOL_C_CONVERSION_NONE ||
        expression->computation_type != CTOOL_C_TYPE_NONE) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_expression_child(context, expression_index, expression, 0u, &child);
    if (status == CTOOL_OK && expression->operation == CTOOL_C_EXPRESSION_OPERATOR_ADDRESS) {
        const ctool_c_type_node_t *pointer;
        const ctool_c_type_node_t *addressed;
        ctool_bool function_address;
        ctool_u32 child_type = context->unit->expressions[child].type;
        status = cir_lower_expression(context, child, depth + 1u);
        if (status == CTOOL_OK) {
            status = cir_pop(context, &operand);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        pointer = cir_unwrapped_type(context, expression->type);
        addressed = cir_unwrapped_type(context, child_type);
        function_address =
            addressed != (const ctool_c_type_node_t *)0 && addressed->kind == CTOOL_C_TYPE_FUNCTION
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if (operand.type != child_type ||
            ((function_address == CTOOL_TRUE && operand.kind != CIR_STACK_FUNCTION_DESIGNATOR) ||
             (function_address == CTOOL_FALSE && operand.kind != CIR_STACK_ADDRESS)) ||
            (function_address == CTOOL_FALSE &&
             (child_type >= context->unit->layout.type_count ||
              context->unit->layout.types[child_type].is_object == CTOOL_FALSE ||
              (context->unit->layout.types[child_type].is_complete_object == CTOOL_FALSE &&
               cir_type_is_addressable_unspecified_array(context, child_type) == CTOOL_FALSE))) ||
            cir_type_is_i32_pointer_value(context, expression->type) == CTOOL_FALSE ||
            pointer == (const ctool_c_type_node_t *)0 || pointer->referenced_type != child_type) {
            return cir_invalid_unit(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_ADDRESS_OF, expression->type, child_type,
            expression->operation, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK && expression->operation == CTOOL_C_EXPRESSION_OPERATOR_DEREFERENCE) {
        const ctool_c_type_node_t *pointer;
        const ctool_c_type_node_t *referent;
        ctool_bool function_designator;
        status = cir_lower_expression(context, child, depth + 1u);
        if (status == CTOOL_OK) {
            status = cir_pop(context, &operand);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        pointer = cir_unwrapped_type(context, operand.type);
        referent = cir_unwrapped_type(context, expression->type);
        function_designator =
            referent != (const ctool_c_type_node_t *)0 && referent->kind == CTOOL_C_TYPE_FUNCTION
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if (operand.kind != CIR_STACK_VALUE ||
            cir_type_is_i32_pointer_value(context, operand.type) == CTOOL_FALSE ||
            pointer == (const ctool_c_type_node_t *)0 ||
            pointer->referenced_type != expression->type ||
            (function_designator == CTOOL_FALSE &&
             cir_type_is_i32_pointer(context, operand.type) == CTOOL_FALSE)) {
            return cir_invalid_unit(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_DEREFERENCE, expression->type, operand.type,
            expression->operation, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_push(context,
                        function_designator == CTOOL_TRUE ? CIR_STACK_FUNCTION_DESIGNATOR
                                                          : CIR_STACK_ADDRESS,
                        expression->type);
    }
    logical_not =
        expression->operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_NOT ? CTOOL_TRUE : CTOOL_FALSE;
    if (status == CTOOL_OK && expression->operation != CTOOL_C_EXPRESSION_OPERATOR_UNARY_PLUS &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE &&
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_BITWISE_NOT &&
        logical_not == CTOOL_FALSE) {
        return cir_unsupported_expression(context, &expression->location);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, child, depth + 1u);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &operand);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (operand.kind != CIR_STACK_VALUE) {
        return cir_invalid_unit(context, &expression->location);
    }
    floating_operand = cir_type_is_floating_value(context, operand.type);
    floating_unary =
        floating_operand == CTOOL_TRUE &&
                cir_type_is_floating_value(context, expression->type) == CTOOL_TRUE &&
                cir_type_has_atomic_qualification(context, operand.type) == CTOOL_FALSE &&
                cir_type_has_atomic_qualification(context, expression->type) == CTOOL_FALSE &&
                expression->type == operand.type &&
                (expression->operation == CTOOL_C_EXPRESSION_OPERATOR_UNARY_PLUS ||
                 expression->operation == CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE)
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    if (floating_operand == CTOOL_TRUE && logical_not == CTOOL_FALSE &&
        floating_unary == CTOOL_FALSE) {
        if (cir_type_is_floating_value(context, expression->type) == CTOOL_TRUE &&
            expression->type == operand.type) {
            return cir_unsupported_expression(context, &expression->location);
        }
        return cir_unsupported_type(context, &expression->location);
    }
    if ((logical_not == CTOOL_FALSE &&
         cir_type_is_value_integer(context, operand.type) == CTOOL_FALSE &&
         floating_unary == CTOOL_FALSE) ||
        (logical_not == CTOOL_TRUE &&
         cir_type_is_truth_scalar(context, operand.type) == CTOOL_FALSE) ||
        (logical_not == CTOOL_FALSE &&
         cir_type_is_value_integer(context, expression->type) == CTOOL_FALSE &&
         floating_unary == CTOOL_FALSE)) {
        return cir_unsupported_type(context, &expression->location);
    }
    if (operand.type != context->unit->expressions[child].type ||
        (logical_not == CTOOL_FALSE && expression->type != operand.type) ||
        (logical_not == CTOOL_TRUE &&
         cir_type_is_plain_signed_int(context, expression->type) == CTOOL_FALSE)) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_UNARY, expression->type,
                                    operand.type, expression->operation, CTOOL_C_CONVERSION_NONE,
                                    CTOOL_C_AST_NONE, 0u, &expression->location,
                                    &expression->physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

static ctool_status_t cir_lower_logical_operand(cir_context_t *context, ctool_u32 child,
                                                ctool_u32 child_depth, ctool_u32 base_depth,
                                                const ctool_c_expression_t *expression,
                                                cir_stack_entry_t *operand_out) {
    ctool_status_t status = cir_lower_expression(context, child, child_depth);
    if (status == CTOOL_OK) {
        status = cir_pop(context, operand_out);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (context->stack_depth != base_depth || operand_out->kind != CIR_STACK_VALUE) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (cir_type_is_truth_scalar(context, operand_out->type) == CTOOL_FALSE) {
        return cir_unsupported_type(context, &expression->location);
    }
    return CTOOL_OK;
}

ctool_status_t cir_lower_logical_and(cir_context_t *context, ctool_u32 expression_index,
                                            const ctool_c_expression_t *expression,
                                            ctool_u32 depth) {
    cir_stack_entry_t left;
    cir_stack_entry_t right;
    ctool_u32 left_child;
    ctool_u32 right_child;
    ctool_u32 left_zero_branch;
    ctool_u32 right_zero_branch;
    ctool_u32 result_jump;
    ctool_u32 base_depth = context->stack_depth;
    ctool_status_t status;
    if (expression->operation != CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_AND ||
        expression->reference != CTOOL_C_AST_NONE ||
        expression->conversion != CTOOL_C_CONVERSION_NONE ||
        expression->computation_type != CTOOL_C_TYPE_NONE ||
        cir_type_is_i32_integer(context, expression->type) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_expression_child(context, expression_index, expression, 0u, &left_child);
    if (status == CTOOL_OK) {
        status = cir_expression_child(context, expression_index, expression, 1u, &right_child);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_logical_operand(context, left_child, depth + 1u, base_depth, expression,
                                           &left);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO, CTOOL_C_TYPE_NONE, left.type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &expression->location, &expression->physical_location, &left_zero_branch);
    if (status == CTOOL_OK) {
        status = cir_lower_logical_operand(context, right_child, depth + 1u, base_depth, expression,
                                           &right);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO, CTOOL_C_TYPE_NONE, right.type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &expression->location, &expression->physical_location, &right_zero_branch);
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_INTEGER, expression->type, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 1u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, &result_jump);
    }
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, left_zero_branch, cir_function_offset(context));
    }
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, right_zero_branch, cir_function_offset(context));
    }
    if (status != CTOOL_OK) {
        return status;
    }
    context->stack_depth = base_depth;
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_INTEGER, expression->type, CTOOL_C_TYPE_NONE,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &expression->location, &expression->physical_location, (ctool_u32 *)0);
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, result_jump, cir_function_offset(context));
    }
    return status;
}

ctool_status_t cir_lower_logical_or(cir_context_t *context, ctool_u32 expression_index,
                                           const ctool_c_expression_t *expression,
                                           ctool_u32 depth) {
    cir_stack_entry_t left;
    cir_stack_entry_t right;
    ctool_u32 left_child;
    ctool_u32 right_child;
    ctool_u32 right_branch;
    ctool_u32 left_result_jump;
    ctool_u32 false_branch;
    ctool_u32 right_result_jump;
    ctool_u32 base_depth = context->stack_depth;
    ctool_status_t status;
    if (expression->operation != CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_OR ||
        expression->reference != CTOOL_C_AST_NONE ||
        expression->conversion != CTOOL_C_CONVERSION_NONE ||
        expression->computation_type != CTOOL_C_TYPE_NONE ||
        cir_type_is_i32_integer(context, expression->type) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_expression_child(context, expression_index, expression, 0u, &left_child);
    if (status == CTOOL_OK) {
        status = cir_expression_child(context, expression_index, expression, 1u, &right_child);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_logical_operand(context, left_child, depth + 1u, base_depth, expression,
                                           &left);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO, CTOOL_C_TYPE_NONE, left.type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &expression->location, &expression->physical_location, &right_branch);
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_INTEGER, expression->type, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 1u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, &left_result_jump);
    }
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, right_branch, cir_function_offset(context));
    }
    if (status != CTOOL_OK) {
        return status;
    }
    context->stack_depth = base_depth;
    status =
        cir_lower_logical_operand(context, right_child, depth + 1u, base_depth, expression, &right);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO, CTOOL_C_TYPE_NONE, right.type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &expression->location, &expression->physical_location, &false_branch);
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_INTEGER, expression->type, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 1u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, &right_result_jump);
    }
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, false_branch, cir_function_offset(context));
    }
    if (status != CTOOL_OK) {
        return status;
    }
    context->stack_depth = base_depth;
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_INTEGER, expression->type, CTOOL_C_TYPE_NONE,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &expression->location, &expression->physical_location, (ctool_u32 *)0);
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, left_result_jump, cir_function_offset(context));
    }
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, right_result_jump, cir_function_offset(context));
    }
    return status;
}
