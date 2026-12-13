/**
 * @file cupidc_frontend_conversions.cc
 * @brief Apply scalar and pointer conversions in CupidC expressions.
 *
 * Applies promotions, arithmetic conversions, and lvalue checks for
 * expressions that consume values and addresses.
 */

#include "cupidc_frontend_internal.h"

ctool_status_t cfront_append_integer_conversion_if_needed(
    cfront_context_t *context, ctool_c_conversion_kind_t conversion, ctool_u32 target_type,
    cfront_expression_value_t *value) {
    ctool_bool same = CTOOL_FALSE;
    ctool_status_t status = cfront_types_same(context, value->type, target_type, &same);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    return same == CTOOL_TRUE ? CTOOL_OK
                              : cfront_append_conversion(context, conversion, target_type, value);
}

static ctool_status_t cfront_append_integer_conversion_with_reference_if_needed(
    cfront_context_t *context, ctool_c_conversion_kind_t conversion, ctool_u32 target_type,
    ctool_u32 reference, cfront_expression_value_t *value) {
    ctool_bool same = CTOOL_FALSE;
    ctool_status_t status = cfront_types_same(context, value->type, target_type, &same);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    return same == CTOOL_TRUE ? CTOOL_OK
                              : cfront_append_conversion_with_reference(
                                    context, conversion, target_type, reference, value);
}

ctool_status_t cfront_integer_promotion_type(cfront_context_t *context,
                                                    const ctool_c_pp_token_t *token,
                                                    ctool_u32 source_type, ctool_bool is_bit_field,
                                                    ctool_u32 bit_width, ctool_u32 *target_out,
                                                    ctool_bool *is_integer_out) {
    cfront_integer_type_t integer;
    ctool_status_t status = cfront_integer_type(context, source_type, &integer, is_integer_out);
    if (status != CTOOL_OK || *is_integer_out == CTOOL_FALSE) {
        return status;
    }
    if (is_bit_field == CTOOL_TRUE && integer.kind == CTOOL_C_TYPE_UNSIGNED_INT &&
        bit_width < integer.width) {
        return cfront_scalar_type(context, CTOOL_C_TYPE_SIGNED_INT, token, target_out);
    }
    if (integer.rank < 4u) {
        return cfront_scalar_type(context, CTOOL_C_TYPE_SIGNED_INT, token, target_out);
    }
    *target_out = integer.type;
    return CTOOL_OK;
}

ctool_status_t cfront_apply_integer_promotion(cfront_context_t *context,
                                                     const ctool_c_pp_token_t *token,
                                                     cfront_expression_value_t *value) {
    cfront_integer_type_t bit_field_integer;
    ctool_c_type_node_t node;
    ctool_c_expression_t bit_field_expression;
    ctool_c_expression_t bit_field_member_expression;
    ctool_bool bit_field_is_integer = CTOOL_FALSE;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_bool was_bit_field = value->is_bit_field;
    ctool_u32 base;
    ctool_u32 bit_width = value->bit_width;
    ctool_u32 bit_field_member = CTOOL_C_AST_NONE;
    ctool_u32 qualifiers;
    ctool_u32 target;
    ctool_status_t status;
    if (was_bit_field == CTOOL_TRUE) {
        status =
            cfront_integer_type(context, value->type, &bit_field_integer, &bit_field_is_integer);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (bit_field_is_integer == CTOOL_TRUE &&
            bit_field_integer.kind == CTOOL_C_TYPE_UNSIGNED_INT &&
            bit_width < bit_field_integer.width) {
            status =
                cfront_vector_get(&context->expressions, value->expression, &bit_field_expression);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           token, "bit-field promotion provenance is unavailable");
            }
            if (bit_field_expression.kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION &&
                bit_field_expression.conversion == CTOOL_C_CONVERSION_LVALUE_TO_VALUE &&
                bit_field_expression.child_count == 1u) {
                ctool_u32 member_expression_index;
                status =
                    cfront_vector_get(&context->expression_children,
                                      bit_field_expression.first_child, &member_expression_index);
                if (status == CTOOL_OK) {
                    status = cfront_vector_get(&context->expressions, member_expression_index,
                                               &bit_field_member_expression);
                }
            } else {
                bit_field_member_expression = bit_field_expression;
            }
            if (status != CTOOL_OK ||
                bit_field_member_expression.kind != CTOOL_C_EXPRESSION_MEMBER ||
                bit_field_member_expression.reference >= context->members.count) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           token, "bit-field promotion provenance is unavailable");
            }
            bit_field_member = bit_field_member_expression.reference;
        }
    }
    status = cfront_apply_default_conversion(context, value);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_integer_promotion_type(context, token, value->type, was_bit_field, bit_width,
                                           &target, &is_integer);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (is_integer == CTOOL_FALSE) {
        status = cfront_underlying_type(context, value->type, &base, &qualifiers, &node);
        (void)base;
        (void)qualifiers;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, token,
            node.kind == CTOOL_C_TYPE_POINTER && (cfront_token_is(token, "+") == CTOOL_TRUE ||
                                                  cfront_token_is(token, "-") == CTOOL_TRUE)
                ? "pointer arithmetic is outside this expression slice"
                : "non-integer operators are outside this body slice");
    }
    return cfront_append_integer_conversion_with_reference_if_needed(
        context, CTOOL_C_CONVERSION_INTEGER_PROMOTION, target, bit_field_member, value);
}

ctool_status_t cfront_apply_default_or_integer_promotion(cfront_context_t *context,
                                                                const ctool_c_pp_token_t *token,
                                                                cfront_expression_value_t *value,
                                                                ctool_bool *is_integer_out) {
    ctool_u32 target = CTOOL_C_TYPE_NONE;
    ctool_status_t status =
        cfront_integer_promotion_type(context, token, value->type, value->is_bit_field,
                                      value->bit_width, &target, is_integer_out);
    (void)target;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    return *is_integer_out == CTOOL_TRUE ? cfront_apply_integer_promotion(context, token, value)
                                         : cfront_apply_default_conversion(context, value);
}

ctool_status_t cfront_apply_default_argument_promotions(cfront_context_t *context,
                                                               const ctool_c_pp_token_t *token,
                                                               cfront_expression_value_t *value) {
    cfront_integer_type_t integer;
    ctool_c_type_node_t node;
    ctool_bool is_complete = CTOOL_FALSE;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_status_t status = cfront_integer_type(context, value->type, &integer, &is_integer);
    (void)integer;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (is_integer == CTOOL_TRUE) {
        return cfront_apply_integer_promotion(context, token, value);
    }
    status = cfront_underlying_type(context, value->type, &base, &qualifiers, &node);
    (void)base;
    (void)qualifiers;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (node.kind == CTOOL_C_TYPE_FLOAT) {
        ctool_u32 target;
        status = cfront_apply_default_conversion(context, value);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_scalar_type(context, CTOOL_C_TYPE_DOUBLE, token, &target);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        return cfront_append_conversion(context, CTOOL_C_CONVERSION_FLOAT_PROMOTION, target, value);
    }
    status = cfront_apply_default_conversion(context, value);
    if (status == CTOOL_OK) {
        status = cfront_type_is_complete_object_now(context, value->type, &is_complete);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    return is_complete == CTOOL_TRUE
               ? CTOOL_OK
               : cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, token,
                                     "arguments governed by default argument promotions must "
                                     "have complete object type");
}

ctool_status_t cfront_apply_usual_integer_conversions(
    cfront_context_t *context, const ctool_c_pp_token_t *operator_token,
    cfront_expression_value_t *left, cfront_expression_value_t *right, ctool_u32 *type_out) {
    cfront_integer_type_t left_integer;
    cfront_integer_type_t right_integer;
    ctool_bool left_is_integer = CTOOL_FALSE;
    ctool_bool right_is_integer = CTOOL_FALSE;
    ctool_status_t status = cfront_apply_integer_promotion(context, operator_token, left);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_apply_integer_promotion(context, operator_token, right);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_integer_type(context, left->type, &left_integer, &left_is_integer);
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, right->type, &right_integer, &right_is_integer);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (left_is_integer == CTOOL_FALSE || right_is_integer == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token,
                                   "non-integer operators are outside this body slice");
    }
    status = cfront_common_integer_type(context, &left_integer, &right_integer, operator_token,
                                        type_out);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    status = cfront_append_integer_conversion_if_needed(
        context, CTOOL_C_CONVERSION_USUAL_ARITHMETIC, *type_out, left);
    if (status != CTOOL_OK) {
        return status;
    }
    return cfront_append_integer_conversion_if_needed(context, CTOOL_C_CONVERSION_USUAL_ARITHMETIC,
                                                      *type_out, right);
}

ctool_status_t cfront_prepare_floating_unary(cfront_context_t *context,
                                                    const ctool_c_pp_token_t *operator_token,
                                                    ctool_c_expression_operator_t operation,
                                                    cfront_expression_value_t *value,
                                                    ctool_bool *handled_out) {
    ctool_c_type_node_t node;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_status_t status = cfront_underlying_type(context, value->type, &base, &qualifiers, &node);
    (void)base;
    *handled_out = CTOOL_FALSE;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (node.kind != CTOOL_C_TYPE_FLOAT && node.kind != CTOOL_C_TYPE_DOUBLE &&
        node.kind != CTOOL_C_TYPE_LONG_DOUBLE) {
        return CTOOL_OK;
    }
    *handled_out = CTOOL_TRUE;
    if (operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_NOT) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token,
                                   "bitwise complement requires an integer operand");
    }
    if (operation != CTOOL_C_EXPRESSION_OPERATOR_UNARY_PLUS &&
        operation != CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   operator_token, "floating unary operator metadata is invalid");
    }
    if (((qualifiers | node.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token,
                                   "atomic floating arithmetic is outside this expression slice");
    }
    return cfront_apply_default_conversion(context, value);
}

ctool_status_t cfront_prepare_floating_binary(cfront_context_t *context,
                                                     const ctool_c_pp_token_t *operator_token,
                                                     ctool_c_expression_operator_t operation,
                                                     ctool_bool comparison, ctool_bool conditional,
                                                     cfront_expression_value_t *left,
                                                     cfront_expression_value_t *right,
                                                     ctool_u32 *type_out, ctool_bool *handled_out) {
    ctool_c_type_node_t left_node;
    ctool_c_type_node_t right_node;
    ctool_u32 left_base;
    ctool_u32 right_base;
    ctool_u32 left_qualifiers;
    ctool_u32 right_qualifiers;
    ctool_bool left_floating;
    ctool_bool right_floating;
    cfront_integer_type_t left_integer;
    cfront_integer_type_t right_integer;
    ctool_bool left_is_integer = CTOOL_FALSE;
    ctool_bool right_is_integer = CTOOL_FALSE;
    ctool_u32 target_type;
    ctool_status_t status =
        cfront_underlying_type(context, left->type, &left_base, &left_qualifiers, &left_node);
    if (status == CTOOL_OK) {
        status = cfront_underlying_type(context, right->type, &right_base, &right_qualifiers,
                                        &right_node);
    }
    (void)left_base;
    (void)right_base;
    *handled_out = CTOOL_FALSE;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    left_floating = left_node.kind == CTOOL_C_TYPE_FLOAT || left_node.kind == CTOOL_C_TYPE_DOUBLE ||
                            left_node.kind == CTOOL_C_TYPE_LONG_DOUBLE
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
    right_floating = right_node.kind == CTOOL_C_TYPE_FLOAT ||
                             right_node.kind == CTOOL_C_TYPE_DOUBLE ||
                             right_node.kind == CTOOL_C_TYPE_LONG_DOUBLE
                         ? CTOOL_TRUE
                         : CTOOL_FALSE;
    if (left_floating == CTOOL_FALSE && right_floating == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    *handled_out = CTOOL_TRUE;
    if (comparison == CTOOL_FALSE) {
        if (operation == CTOOL_C_EXPRESSION_OPERATOR_REMAINDER) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                       operator_token, "remainder requires integer operands");
        }
        if (operation != CTOOL_C_EXPRESSION_OPERATOR_ADD &&
            operation != CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT &&
            operation != CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY &&
            operation != CTOOL_C_EXPRESSION_OPERATOR_DIVIDE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                       operator_token,
                                       "bitwise operators require integer operands");
        }
    }
    if ((left_floating == CTOOL_TRUE &&
         ((left_qualifiers | left_node.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u) ||
        (right_floating == CTOOL_TRUE &&
         ((right_qualifiers | right_node.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u)) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
            comparison == CTOOL_TRUE
                ? "atomic floating comparison is outside this expression slice"
                : "atomic floating arithmetic is outside this expression slice");
    }
    if (left_floating != right_floating) {
        status = cfront_integer_type(context, left->type, &left_integer, &left_is_integer);
        if (status == CTOOL_OK) {
            status = cfront_integer_type(context, right->type, &right_integer, &right_is_integer);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if ((left_floating == CTOOL_FALSE && left_is_integer == CTOOL_FALSE) ||
            (right_floating == CTOOL_FALSE && right_is_integer == CTOOL_FALSE)) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                conditional == CTOOL_TRUE  ? "floating conditional arms require arithmetic operands"
                : comparison == CTOOL_TRUE ? "floating comparison requires arithmetic operands"
                                           : "floating arithmetic requires arithmetic operands");
        }
        if (((left_qualifiers | left_node.qualifiers | right_qualifiers | right_node.qualifiers) &
             CTOOL_C_QUAL_ATOMIC) != 0u) {
            return cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                conditional == CTOOL_TRUE
                    ? "atomic floating conditional operands are outside this body "
                      "slice"
                : comparison == CTOOL_TRUE
                    ? "atomic floating comparison is outside this expression slice"
                    : "atomic mixed floating arithmetic is outside this expression slice");
        }
    }
    status = cfront_apply_default_conversion(context, left);
    if (status == CTOOL_OK) {
        status = cfront_apply_default_conversion(context, right);
    }
    if (status == CTOOL_OK) {
        status = cfront_scalar_type(context,
                                    left_node.kind == CTOOL_C_TYPE_LONG_DOUBLE ||
                                            right_node.kind == CTOOL_C_TYPE_LONG_DOUBLE
                                        ? CTOOL_C_TYPE_LONG_DOUBLE
                                    : left_node.kind == CTOOL_C_TYPE_DOUBLE ||
                                            right_node.kind == CTOOL_C_TYPE_DOUBLE
                                        ? CTOOL_C_TYPE_DOUBLE
                                    : left_floating == CTOOL_TRUE ? left_node.kind
                                                                  : right_node.kind,
                                    operator_token, &target_type);
    }
    if (status != CTOOL_OK) {
        return status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
                       status == CTOOL_ERR_NO_MEMORY
                   ? cfront_storage_failure(context, status)
                   : status;
    }
    status = cfront_append_integer_conversion_if_needed(
        context, CTOOL_C_CONVERSION_USUAL_ARITHMETIC, target_type, left);
    if (status == CTOOL_OK) {
        status = cfront_append_integer_conversion_if_needed(
            context, CTOOL_C_CONVERSION_USUAL_ARITHMETIC, target_type, right);
    }
    if (status == CTOOL_OK) {
        *type_out = target_type;
    }
    return status;
}

ctool_status_t cfront_classify_scalar_value(cfront_context_t *context,
                                                   cfront_expression_value_t *value,
                                                   cfront_scalar_value_kind_t *kind_out) {
    cfront_integer_type_t integer;
    ctool_c_type_node_t node = {0};
    ctool_c_type_node_t original_node = {0};
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_bool atomic_floating = CTOOL_FALSE;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 original_base;
    ctool_u32 original_qualifiers;
    ctool_status_t status = cfront_underlying_type(context, value->type, &original_base,
                                                   &original_qualifiers, &original_node);
    *kind_out = CFRONT_SCALAR_VALUE_OTHER;
    (void)original_base;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if ((original_node.kind == CTOOL_C_TYPE_FLOAT || original_node.kind == CTOOL_C_TYPE_DOUBLE ||
         original_node.kind == CTOOL_C_TYPE_LONG_DOUBLE) &&
        ((original_qualifiers | original_node.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u) {
        atomic_floating = CTOOL_TRUE;
    }
    status = cfront_apply_default_conversion(context, value);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_integer_type(context, value->type, &integer, &is_integer);
    if (status == CTOOL_OK && is_integer == CTOOL_FALSE) {
        status = cfront_underlying_type(context, value->type, &base, &qualifiers, &node);
    }
    (void)integer;
    (void)base;
    (void)qualifiers;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (is_integer == CTOOL_TRUE) {
        *kind_out = CFRONT_SCALAR_VALUE_INTEGER;
    } else if (node.kind == CTOOL_C_TYPE_POINTER) {
        *kind_out = CFRONT_SCALAR_VALUE_POINTER;
    } else if (atomic_floating == CTOOL_TRUE) {
        *kind_out = CFRONT_SCALAR_VALUE_ATOMIC_FLOATING;
    } else if (node.kind == CTOOL_C_TYPE_FLOAT || node.kind == CTOOL_C_TYPE_DOUBLE ||
               node.kind == CTOOL_C_TYPE_LONG_DOUBLE) {
        *kind_out = CFRONT_SCALAR_VALUE_FLOATING;
    } else {
        *kind_out = CFRONT_SCALAR_VALUE_OTHER;
    }
    return CTOOL_OK;
}

ctool_status_t cfront_require_scalar_value(cfront_context_t *context,
                                                  const ctool_c_pp_token_t *operator_token,
                                                  cfront_expression_value_t *value) {
    cfront_scalar_value_kind_t kind = CFRONT_SCALAR_VALUE_OTHER;
    ctool_status_t status = cfront_classify_scalar_value(context, value, &kind);
    if (status != CTOOL_OK || kind == CFRONT_SCALAR_VALUE_INTEGER ||
        kind == CFRONT_SCALAR_VALUE_POINTER || kind == CFRONT_SCALAR_VALUE_FLOATING) {
        return status;
    }
    return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                               operator_token,
                               kind == CFRONT_SCALAR_VALUE_ATOMIC_FLOATING
                                   ? "atomic floating logical operands are outside this body slice"
                                   : "non-scalar logical operands are outside this slice");
}

ctool_status_t cfront_apply_assignment_conversion(cfront_context_t *context,
                                                         ctool_u32 target_type,
                                                         const ctool_c_pp_token_t *source_token,
                                                         const char *failure_message,
                                                         cfront_expression_value_t *value) {
    cfront_integer_type_t target_integer;
    cfront_integer_type_t source_integer;
    ctool_bool target_is_integer = CTOOL_FALSE;
    ctool_bool source_is_integer = CTOOL_FALSE;
    ctool_bool target_is_floating = CTOOL_FALSE;
    ctool_bool source_is_floating = CTOOL_FALSE;
    ctool_bool target_is_complete = CTOOL_FALSE;
    ctool_bool source_is_complete = CTOOL_FALSE;
    ctool_bool same = CTOOL_FALSE;
    ctool_bool compatible = CTOOL_FALSE;
    ctool_bool integer_floating_conversion = CTOOL_FALSE;
    ctool_u32 original_source_type = value->type;
    ctool_status_t status = cfront_apply_default_conversion(context, value);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_floating_type(context, target_type, &target_is_floating);
    if (status == CTOOL_OK) {
        status = cfront_floating_type(context, value->type, &source_is_floating);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (target_is_floating == CTOOL_TRUE || source_is_floating == CTOOL_TRUE) {
        ctool_c_type_node_t target_node;
        ctool_c_type_node_t source_node;
        ctool_u32 target_base;
        ctool_u32 source_base;
        ctool_u32 target_qualifiers;
        ctool_u32 source_qualifiers;
        ctool_c_type_node_t original_source_node;
        ctool_u32 original_source_base;
        ctool_u32 original_source_qualifiers;
        status = cfront_underlying_type(context, target_type, &target_base, &target_qualifiers,
                                        &target_node);
        if (status == CTOOL_OK) {
            status = cfront_underlying_type(context, value->type, &source_base, &source_qualifiers,
                                            &source_node);
        }
        if (status == CTOOL_OK) {
            status = cfront_underlying_type(context, original_source_type, &original_source_base,
                                            &original_source_qualifiers, &original_source_node);
        }
        (void)target_base;
        (void)source_base;
        (void)original_source_base;
        (void)source_qualifiers;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (target_is_floating == CTOOL_TRUE && source_is_floating == CTOOL_TRUE &&
            ((target_qualifiers | target_node.qualifiers | original_source_qualifiers |
              original_source_node.qualifiers) &
             CTOOL_C_QUAL_ATOMIC) == 0u) {
            if (target_node.kind != source_node.kind) {
                return cfront_append_conversion(context, CTOOL_C_CONVERSION_ASSIGNMENT, target_type,
                                                value);
            }
            status = cfront_types_compatible(context, target_type, value->type, &compatible);
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            if (compatible == CTOOL_TRUE) {
                return CTOOL_OK;
            }
        }
        status = cfront_integer_type(context, target_type, &target_integer, &target_is_integer);
        if (status == CTOOL_OK) {
            status = cfront_integer_type(context, value->type, &source_integer, &source_is_integer);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        integer_floating_conversion =
            (target_is_floating == CTOOL_TRUE && source_is_integer == CTOOL_TRUE) ||
                    (source_is_floating == CTOOL_TRUE && target_is_integer == CTOOL_TRUE &&
                     (source_node.kind == CTOOL_C_TYPE_LONG_DOUBLE ||
                      target_integer.kind == CTOOL_C_TYPE_BOOL || target_integer.width <= 32u))
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if (integer_floating_conversion == CTOOL_TRUE &&
            ((target_qualifiers | target_node.qualifiers | original_source_qualifiers |
              original_source_node.qualifiers) &
             CTOOL_C_QUAL_ATOMIC) == 0u) {
            return cfront_append_conversion(context, CTOOL_C_CONVERSION_ASSIGNMENT, target_type,
                                            value);
        }
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, source_token,
            target_is_integer == CTOOL_TRUE && target_integer.is_unsigned == CTOOL_TRUE &&
                    target_integer.width == 32u
                ? "floating to unsigned 32-bit conversion is outside this body slice"
                : "floating assignment conversion is outside this body slice");
    }
    status = cfront_type_is_complete_object_now(context, target_type, &target_is_complete);
    if (status == CTOOL_OK) {
        status = cfront_type_is_complete_object_now(context, value->type, &source_is_complete);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (target_is_complete == CTOOL_FALSE || source_is_complete == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   source_token, failure_message);
    }
    status = cfront_types_same(context, target_type, value->type, &same);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (same == CTOOL_TRUE) {
        return CTOOL_OK;
    }
    {
        ctool_c_type_node_t target_node;
        ctool_u32 target_base;
        ctool_u32 target_qualifiers;
        status = cfront_underlying_type(context, target_type, &target_base, &target_qualifiers,
                                        &target_node);
        (void)target_base;
        (void)target_qualifiers;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (target_node.kind == CTOOL_C_TYPE_POINTER &&
            cfront_is_null_pointer_constant(value) == CTOOL_TRUE) {
            return cfront_append_conversion(context, CTOOL_C_CONVERSION_NULL_POINTER, target_type,
                                            value);
        }
    }
    status = cfront_integer_type(context, target_type, &target_integer, &target_is_integer);
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, value->type, &source_integer, &source_is_integer);
    }
    (void)target_integer;
    (void)source_integer;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (target_is_integer == CTOOL_TRUE && source_is_integer == CTOOL_TRUE) {
        return cfront_append_conversion(context, CTOOL_C_CONVERSION_ASSIGNMENT, target_type, value);
    }
    status = cfront_types_compatible(context, target_type, value->type, &compatible);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (compatible == CTOOL_TRUE) {
        return CTOOL_OK;
    }
    {
        ctool_c_type_node_t parameter_node;
        ctool_c_type_node_t argument_node;
        ctool_u32 parameter_base;
        ctool_u32 argument_base;
        ctool_u32 parameter_qualifiers;
        ctool_u32 argument_qualifiers;
        status = cfront_underlying_type(context, target_type, &parameter_base,
                                        &parameter_qualifiers, &parameter_node);
        if (status == CTOOL_OK) {
            status = cfront_underlying_type(context, value->type, &argument_base,
                                            &argument_qualifiers, &argument_node);
        }
        (void)parameter_base;
        (void)argument_base;
        (void)parameter_qualifiers;
        (void)argument_qualifiers;
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       source_token, "assignment conversion type is unavailable");
        }
        if (parameter_node.kind == CTOOL_C_TYPE_POINTER &&
            argument_node.kind == CTOOL_C_TYPE_POINTER) {
            cfront_pointer_pair_t pair;
            ctool_c_conversion_kind_t pointer_conversion = CTOOL_C_CONVERSION_NONE;
            status = cfront_classify_pointer_pair(context, parameter_node.referenced_type,
                                                  argument_node.referenced_type, &pair);
            if (status == CTOOL_OK && pair.compatible == CTOOL_TRUE &&
                pair.atomic_match == CTOOL_TRUE) {
                pointer_conversion = CTOOL_C_CONVERSION_QUALIFICATION;
            } else if (status == CTOOL_OK && pair.atomic_match == CTOOL_TRUE &&
                       pair.left.kind == CTOOL_C_TYPE_VOID) {
                if (pair.right_object == CTOOL_TRUE) {
                    pointer_conversion = CTOOL_C_CONVERSION_POINTER;
                }
            } else if (status == CTOOL_OK && pair.atomic_match == CTOOL_TRUE &&
                       pair.right.kind == CTOOL_C_TYPE_VOID) {
                if (pair.left_object == CTOOL_TRUE) {
                    pointer_conversion = CTOOL_C_CONVERSION_POINTER;
                }
            }
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            if (pointer_conversion != CTOOL_C_CONVERSION_NONE &&
                cfront_pointer_assignment_qualifiers_allowed(&pair) == CTOOL_TRUE) {
                return cfront_append_conversion(context, pointer_conversion, target_type, value);
            }
            if (context->request->compatibility_pointer_conversions == CTOOL_TRUE) {
                ctool_bool compatibility_pointer = CTOOL_FALSE;
                status = cfront_compatibility_pointer_conversion_is_valid(
                    context, target_type, value->type, &compatibility_pointer);
                if (status != CTOOL_OK) {
                    return cfront_storage_failure(context, status);
                }
                if (compatibility_pointer == CTOOL_TRUE) {
                    return cfront_append_conversion(
                        context, CTOOL_C_CONVERSION_COMPATIBILITY_POINTER, target_type, value);
                }
            }
        }
    }
    return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                               source_token, failure_message);
}

ctool_status_t cfront_static_pointer_cast_child(cfront_context_t *context,
                                                       const ctool_c_expression_t *cast,
                                                       ctool_u32 *child_out,
                                                       ctool_bool *preserves_out) {
    ctool_c_expression_t child;
    ctool_c_type_node_t target;
    ctool_c_type_node_t source;
    ctool_u32 target_base;
    ctool_u32 source_base;
    ctool_u32 target_qualifiers;
    ctool_u32 source_qualifiers;
    ctool_status_t status;
    *child_out = CTOOL_C_AST_NONE;
    *preserves_out = CTOOL_FALSE;
    if (cast->kind != CTOOL_C_EXPRESSION_CAST) {
        return CTOOL_OK;
    }
    if (cast->child_count != 1u || cast->first_child >= context->expression_children.count ||
        cfront_vector_get(&context->expression_children, cast->first_child, child_out) !=
            CTOOL_OK ||
        *child_out >= context->expressions.count ||
        cfront_vector_get(&context->expressions, *child_out, &child) != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context),
                                   "static address cast child is unavailable");
    }
    status = cfront_underlying_type(context, cast->type, &target_base, &target_qualifiers, &target);
    if (status == CTOOL_OK) {
        status =
            cfront_underlying_type(context, child.type, &source_base, &source_qualifiers, &source);
    }
    (void)target_base;
    (void)source_base;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (target.kind == CTOOL_C_TYPE_POINTER && source.kind == CTOOL_C_TYPE_POINTER &&
        ((target_qualifiers | target.qualifiers | source_qualifiers | source.qualifiers) &
         CTOOL_C_QUAL_ATOMIC) == 0u) {
        *preserves_out = CTOOL_TRUE;
    }
    return CTOOL_OK;
}

ctool_status_t cfront_extract_static_binding_address(
    cfront_context_t *context, const cfront_expression_value_t *value,
    ctool_c_initializer_address_kind_t *kind_out, ctool_u32 *binding_out, ctool_i32 *addend_out,
    ctool_bool *matched_out) {
    ctool_bool has_address_origin = CTOOL_FALSE;
    ctool_u32 expression_index = value->expression;
    ctool_u32 traversed = 0u;
    *kind_out = CTOOL_C_INITIALIZER_ADDRESS_NONE;
    *binding_out = CTOOL_C_AST_NONE;
    *addend_out = 0;
    *matched_out = CTOOL_FALSE;
    if (value->static_address_known == CTOOL_TRUE) {
        if ((value->static_address_kind == CTOOL_C_INITIALIZER_ADDRESS_BINDING &&
             value->static_address_binding >= context->bindings.count) ||
            (value->static_address_kind == CTOOL_C_INITIALIZER_ADDRESS_BLOCK_BINDING &&
             value->static_address_binding >= context->block_bindings.count) ||
            (value->static_address_kind != CTOOL_C_INITIALIZER_ADDRESS_BINDING &&
             value->static_address_kind != CTOOL_C_INITIALIZER_ADDRESS_BLOCK_BINDING)) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "static address binding is unavailable");
        }
        *kind_out = value->static_address_kind;
        *binding_out = value->static_address_binding;
        *addend_out = value->static_address_addend;
        *matched_out = CTOOL_TRUE;
        return CTOOL_OK;
    }
    for (;;) {
        ctool_c_expression_t expression;
        ctool_u32 child;
        ctool_status_t status =
            cfront_vector_get(&context->expressions, expression_index, &expression);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "static address expression metadata is unavailable");
        }
        traversed++;
        if (traversed > context->expressions.count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "static address expression graph is cyclic");
        }
        if (expression.kind == CTOOL_C_EXPRESSION_CAST) {
            ctool_bool preserves = CTOOL_FALSE;
            status = cfront_static_pointer_cast_child(context, &expression, &child, &preserves);
            if (status != CTOOL_OK || preserves == CTOOL_FALSE) {
                return status;
            }
            expression_index = child;
            continue;
        }
        if (expression.kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION) {
            if (expression.conversion == CTOOL_C_CONVERSION_ARRAY_TO_POINTER ||
                expression.conversion == CTOOL_C_CONVERSION_FUNCTION_TO_POINTER) {
                has_address_origin = CTOOL_TRUE;
            } else if (expression.conversion != CTOOL_C_CONVERSION_QUALIFICATION &&
                       expression.conversion != CTOOL_C_CONVERSION_POINTER) {
                return CTOOL_OK;
            }
            if (expression.child_count != 1u ||
                expression.first_child >= context->expression_children.count) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "static address conversion child is unavailable");
            }
            status =
                cfront_vector_get(&context->expression_children, expression.first_child, &child);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "static address conversion child is unavailable");
            }
            expression_index = child;
            continue;
        }
        if (expression.kind == CTOOL_C_EXPRESSION_UNARY &&
            expression.operation == CTOOL_C_EXPRESSION_OPERATOR_ADDRESS) {
            if (expression.child_count != 1u ||
                expression.first_child >= context->expression_children.count) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "static address operand is unavailable");
            }
            status =
                cfront_vector_get(&context->expression_children, expression.first_child, &child);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "static address operand is unavailable");
            }
            has_address_origin = CTOOL_TRUE;
            expression_index = child;
            continue;
        }
        if (expression.kind == CTOOL_C_EXPRESSION_IDENTIFIER && has_address_origin == CTOOL_TRUE &&
            expression.reference < context->bindings.count) {
            ctool_c_binding_t binding;
            status = cfront_vector_get(&context->bindings, expression.reference, &binding);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "static address binding is unavailable");
            }
            if ((binding.kind == CTOOL_C_BINDING_OBJECT ||
                 binding.kind == CTOOL_C_BINDING_FUNCTION) &&
                binding.linkage != CTOOL_C_LINKAGE_NONE) {
                *kind_out = CTOOL_C_INITIALIZER_ADDRESS_BINDING;
                *binding_out = expression.reference;
                *addend_out = 0;
                *matched_out = CTOOL_TRUE;
            }
        }
        if (expression.kind == CTOOL_C_EXPRESSION_BLOCK_BINDING &&
            has_address_origin == CTOOL_TRUE &&
            expression.reference < context->block_bindings.count) {
            ctool_c_block_binding_t binding;
            status = cfront_vector_get(&context->block_bindings, expression.reference, &binding);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "static address block binding is unavailable");
            }
            if (binding.kind == CTOOL_C_BINDING_OBJECT &&
                binding.storage == CTOOL_C_STORAGE_STATIC) {
                *kind_out = CTOOL_C_INITIALIZER_ADDRESS_BLOCK_BINDING;
                *binding_out = expression.reference;
                *addend_out = 0;
                *matched_out = CTOOL_TRUE;
            }
        }
        return CTOOL_OK;
    }
}

ctool_status_t cfront_append_unary_expression(cfront_context_t *context,
                                                     const ctool_c_pp_token_t *operator_token,
                                                     ctool_c_expression_operator_t operation,
                                                     ctool_u32 type,
                                                     cfront_expression_value_t *operand) {
    cfront_expression_value_t constant = *operand;
    ctool_status_t status = cfront_append_one_child_expression(
        context, CTOOL_C_EXPRESSION_UNARY, operation, operator_token, type, CTOOL_C_AST_NONE,
        CTOOL_FALSE, CTOOL_FALSE, 0u, CTOOL_FALSE, operand);
    if (status == CTOOL_OK) {
        cfront_constant_apply_unary(operation, &constant, operand);
    }
    return status;
}

ctool_status_t cfront_apply_address_operator(cfront_context_t *context,
                                                    const ctool_c_pp_token_t *operator_token,
                                                    cfront_expression_value_t *operand) {
    ctool_c_type_node_t node;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 result_type;
    ctool_status_t status =
        cfront_underlying_type(context, operand->type, &base, &qualifiers, &node);
    (void)base;
    (void)qualifiers;
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   operator_token, "address operand type is unavailable");
    }
    if (operand->is_bit_field == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token, "address operator cannot apply to a bit-field");
    }
    if (operand->address_forbidden == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token,
                                   "address operator cannot apply to a register object");
    }
    if (operand->is_lvalue == CTOOL_FALSE && node.kind != CTOOL_C_TYPE_FUNCTION) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
            "address operator requires an object lvalue or function designator");
    }
    status = cfront_pointer_type_at(context, operand->type, operator_token, &result_type);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    return cfront_append_one_child_expression(
        context, CTOOL_C_EXPRESSION_UNARY, CTOOL_C_EXPRESSION_OPERATOR_ADDRESS, operator_token,
        result_type, CTOOL_C_AST_NONE, CTOOL_FALSE, CTOOL_FALSE, 0u, CTOOL_FALSE, operand);
}

ctool_status_t cfront_apply_dereference_operator(cfront_context_t *context,
                                                        const ctool_c_pp_token_t *operator_token,
                                                        cfront_expression_value_t *operand) {
    ctool_c_type_node_t pointer;
    ctool_c_type_node_t referent;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 referent_base;
    ctool_u32 referent_qualifiers;
    ctool_status_t status = cfront_apply_default_conversion(context, operand);
    if (status == CTOOL_OK) {
        status = cfront_underlying_type(context, operand->type, &base, &qualifiers, &pointer);
    }
    (void)base;
    (void)qualifiers;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (pointer.kind != CTOOL_C_TYPE_POINTER) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token,
                                   "dereference operator requires a pointer operand");
    }
    status = cfront_underlying_type(context, pointer.referenced_type, &referent_base,
                                    &referent_qualifiers, &referent);
    (void)referent_base;
    (void)referent_qualifiers;
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   operator_token, "dereference referent type is unavailable");
    }
    if (referent.kind == CTOOL_C_TYPE_VOID) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
            "dereference operator requires a pointer to an object or function");
    }
    return cfront_append_one_child_expression(
        context, CTOOL_C_EXPRESSION_UNARY, CTOOL_C_EXPRESSION_OPERATOR_DEREFERENCE, operator_token,
        pointer.referenced_type, CTOOL_C_AST_NONE,
        referent.kind == CTOOL_C_TYPE_FUNCTION ? CTOOL_FALSE : CTOOL_TRUE, CTOOL_FALSE, 0u,
        CTOOL_FALSE, operand);
}

ctool_status_t cfront_apply_cast(cfront_context_t *context,
                                        const ctool_c_pp_token_t *cast_token, ctool_u32 target_type,
                                        cfront_expression_value_t *operand) {
    cfront_integer_type_t target_integer_info;
    cfront_integer_type_t source_integer_info;
    ctool_c_type_node_t target;
    ctool_c_type_node_t source;
    ctool_u32 target_base;
    ctool_u32 source_base;
    ctool_u32 target_qualifiers;
    ctool_u32 source_qualifiers;
    ctool_bool target_integer = CTOOL_FALSE;
    ctool_bool source_integer = CTOOL_FALSE;
    ctool_bool exact_void_pointer = CTOOL_FALSE;
    ctool_bool compatibility_pointer = CTOOL_FALSE;
    cfront_expression_value_t constant_operand;
    ctool_c_type_node_t original_source;
    ctool_u32 original_source_base;
    ctool_u32 original_source_qualifiers;
    ctool_status_t status =
        cfront_underlying_type(context, target_type, &target_base, &target_qualifiers, &target);
    (void)target_base;
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cast_token, "cast destination type is unavailable");
    }
    status = cfront_underlying_type(context, operand->type, &original_source_base,
                                    &original_source_qualifiers, &original_source);
    (void)original_source_base;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    status = cfront_apply_default_conversion(context, operand);
    if (status != CTOOL_OK) {
        return status;
    }
    status =
        cfront_underlying_type(context, operand->type, &source_base, &source_qualifiers, &source);
    (void)source_base;
    (void)source_qualifiers;
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, target_type, &target_integer_info, &target_integer);
    }
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, operand->type, &source_integer_info, &source_integer);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    constant_operand = *operand;
    if (target.kind == CTOOL_C_TYPE_POINTER) {
        ctool_c_type_node_t referent;
        ctool_u32 referent_base;
        ctool_u32 referent_qualifiers;
        status = cfront_underlying_type(context, target.referenced_type, &referent_base,
                                        &referent_qualifiers, &referent);
        (void)referent_base;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        exact_void_pointer =
            referent.kind == CTOOL_C_TYPE_VOID && referent_qualifiers == 0u &&
                    ((target_qualifiers | target.qualifiers) & CTOOL_C_QUAL_ATOMIC) == 0u
                ? CTOOL_TRUE
                : CTOOL_FALSE;
    }
    if (target.kind != CTOOL_C_TYPE_VOID &&
        (target.kind == CTOOL_C_TYPE_FLOAT || target.kind == CTOOL_C_TYPE_DOUBLE ||
         target.kind == CTOOL_C_TYPE_LONG_DOUBLE || source.kind == CTOOL_C_TYPE_FLOAT ||
         source.kind == CTOOL_C_TYPE_DOUBLE || source.kind == CTOOL_C_TYPE_LONG_DOUBLE)) {
        if ((target.kind == CTOOL_C_TYPE_FLOAT || target.kind == CTOOL_C_TYPE_DOUBLE ||
             target.kind == CTOOL_C_TYPE_LONG_DOUBLE) &&
            (source.kind == CTOOL_C_TYPE_FLOAT || source.kind == CTOOL_C_TYPE_DOUBLE ||
             source.kind == CTOOL_C_TYPE_LONG_DOUBLE) &&
            ((target_qualifiers | target.qualifiers | original_source_qualifiers |
              original_source.qualifiers) &
             CTOOL_C_QUAL_ATOMIC) == 0u) {
            return cfront_append_one_child_expression(
                context, CTOOL_C_EXPRESSION_CAST, CTOOL_C_EXPRESSION_OPERATOR_NONE, cast_token,
                target_type, CTOOL_C_AST_NONE, CTOOL_FALSE, CTOOL_FALSE, 0u, CTOOL_FALSE, operand);
        }
        {
            ctool_bool source_floating = source.kind == CTOOL_C_TYPE_FLOAT ||
                                                 source.kind == CTOOL_C_TYPE_DOUBLE ||
                                                 source.kind == CTOOL_C_TYPE_LONG_DOUBLE
                                             ? CTOOL_TRUE
                                             : CTOOL_FALSE;
            ctool_bool integer_to_floating =
                (target.kind == CTOOL_C_TYPE_FLOAT || target.kind == CTOOL_C_TYPE_DOUBLE ||
                 target.kind == CTOOL_C_TYPE_LONG_DOUBLE) &&
                        source_integer == CTOOL_TRUE
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
            ctool_bool floating_to_boolean = source_floating == CTOOL_TRUE &&
                                                     target_integer == CTOOL_TRUE &&
                                                     target_integer_info.kind == CTOOL_C_TYPE_BOOL
                                                 ? CTOOL_TRUE
                                                 : CTOOL_FALSE;
            ctool_bool floating_to_integer =
                target_integer == CTOOL_TRUE && target_integer_info.kind != CTOOL_C_TYPE_BOOL &&
                        ((source.kind == CTOOL_C_TYPE_LONG_DOUBLE) ||
                         ((source.kind == CTOOL_C_TYPE_FLOAT ||
                           source.kind == CTOOL_C_TYPE_DOUBLE) &&
                          (context->static_initializer_depth != 0u ||
                           target_integer_info.width <= 32u ||
                           (source.kind == CTOOL_C_TYPE_DOUBLE &&
                            target.kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG &&
                            target_integer_info.width == 64u &&
                            target_integer_info.is_unsigned == CTOOL_TRUE))))
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
            if ((integer_to_floating == CTOOL_TRUE || floating_to_boolean == CTOOL_TRUE ||
                 floating_to_integer == CTOOL_TRUE) &&
                ((target_qualifiers | target.qualifiers | original_source_qualifiers |
                  original_source.qualifiers) &
                 CTOOL_C_QUAL_ATOMIC) == 0u) {
                return cfront_append_one_child_expression(
                    context, CTOOL_C_EXPRESSION_CAST, CTOOL_C_EXPRESSION_OPERATOR_NONE, cast_token,
                    target_type, CTOOL_C_AST_NONE, CTOOL_FALSE, CTOOL_FALSE, 0u, CTOOL_FALSE,
                    operand);
            }
        }
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, cast_token,
            target_integer == CTOOL_TRUE && target_integer_info.is_unsigned == CTOOL_TRUE &&
                    target_integer_info.width == 32u
                ? "floating to unsigned 32-bit conversion is outside this expression slice"
                : "floating cast is outside this expression slice");
    }
    if (target.kind != CTOOL_C_TYPE_VOID && target_integer == CTOOL_FALSE &&
        target.kind != CTOOL_C_TYPE_POINTER) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   cast_token, "cast destination must have scalar or void type");
    }
    if (target.kind != CTOOL_C_TYPE_VOID && source_integer == CTOOL_FALSE &&
        source.kind != CTOOL_C_TYPE_POINTER) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   cast_token, "cast operand must have scalar type");
    }
    if (context->request->compatibility_pointer_conversions == CTOOL_TRUE) {
        status = cfront_compatibility_pointer_conversion_is_valid(
            context, target_type, operand->type, &compatibility_pointer);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    status = cfront_append_one_child_expression(
        context, CTOOL_C_EXPRESSION_CAST, CTOOL_C_EXPRESSION_OPERATOR_NONE, cast_token, target_type,
        CTOOL_C_AST_NONE, CTOOL_FALSE, CTOOL_FALSE, 0u, CTOOL_FALSE, operand);
    if (status == CTOOL_OK && compatibility_pointer == CTOOL_TRUE) {
        status = cfront_set_expression_conversion(
            context, operand->expression, CTOOL_C_CONVERSION_COMPATIBILITY_POINTER, cast_token);
    }
    if (status == CTOOL_OK && target_integer == CTOOL_TRUE && source_integer == CTOOL_TRUE &&
        ((target_qualifiers | target.qualifiers) & CTOOL_C_QUAL_ATOMIC) == 0u &&
        constant_operand.integer_constant_expression == CTOOL_TRUE) {
        operand->integer_constant_expression = CTOOL_TRUE;
        operand->integer_constant_value_valid = constant_operand.integer_constant_value_valid;
        operand->integer_constant_value = constant_operand.integer_constant_value;
        status = cfront_constant_integer_convert(context, target_type, operand);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    } else if (status == CTOOL_OK && exact_void_pointer == CTOOL_TRUE &&
               constant_operand.integer_constant_expression == CTOOL_TRUE &&
               constant_operand.integer_constant_value_valid == CTOOL_TRUE &&
               constant_operand.integer_constant_value.bits == 0ull) {
        operand->void_cast_null_pointer_constant = CTOOL_TRUE;
    } else if (status == CTOOL_OK && target.kind == CTOOL_C_TYPE_POINTER &&
               ((target_qualifiers | target.qualifiers) & CTOOL_C_QUAL_ATOMIC) == 0u &&
               constant_operand.integer_constant_expression == CTOOL_TRUE &&
               constant_operand.integer_constant_value_valid == CTOOL_TRUE &&
               constant_operand.integer_constant_value.bits == 0ull) {
        operand->pointer_cast_zero = CTOOL_TRUE;
    }
    return status;
}

ctool_status_t cfront_append_binary_expression(cfront_context_t *context,
                                                      const ctool_c_pp_token_t *operator_token,
                                                      ctool_c_expression_kind_t kind,
                                                      ctool_c_expression_operator_t operation,
                                                      ctool_u32 type, ctool_u32 computation_type,
                                                      cfront_expression_value_t *left,
                                                      const cfront_expression_value_t *right) {
    ctool_c_expression_t expression;
    cfront_expression_value_t left_constant = *left;
    cfront_expression_value_t right_constant = *right;
    ctool_bool preserve_static_address =
        kind == CTOOL_C_EXPRESSION_BINARY && (operation == CTOOL_C_EXPRESSION_OPERATOR_ADD ||
                                              operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT)
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    ctool_bool static_address_known = left->static_address_known;
    ctool_c_initializer_address_kind_t static_address_kind = left->static_address_kind;
    ctool_u32 static_address_binding = left->static_address_binding;
    ctool_i32 static_address_addend = left->static_address_addend;
    ctool_u32 first_child = context->expression_children.count;
    ctool_status_t status =
        cfront_vector_append(&context->expression_children, &left->expression, (ctool_u32 *)0);
    if (status == CTOOL_OK) {
        status =
            cfront_vector_append(&context->expression_children, &right->expression, (ctool_u32 *)0);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    cfront_expression_init(&expression, kind, &operator_token->location,
                           &operator_token->physical_location);
    expression.type = type;
    expression.first_child = first_child;
    expression.child_count = 2u;
    expression.operation = operation;
    expression.computation_type = computation_type;
    status = cfront_append_expression(context, &expression, &left->expression);
    if (status == CTOOL_OK) {
        left->type = type;
        left->is_lvalue = CTOOL_FALSE;
        left->is_bit_field = CTOOL_FALSE;
        left->bit_width = 0u;
        left->address_forbidden = CTOOL_FALSE;
        if (kind == CTOOL_C_EXPRESSION_BINARY) {
            cfront_constant_apply_binary(operation, &left_constant, &right_constant, left);
        } else {
            cfront_constant_value_clear(left);
        }
        if (preserve_static_address == CTOOL_TRUE && static_address_known == CTOOL_TRUE) {
            left->static_address_known = CTOOL_TRUE;
            left->static_address_kind = static_address_kind;
            left->static_address_binding = static_address_binding;
            left->static_address_addend = static_address_addend;
        }
    }
    return status;
}

ctool_status_t cfront_append_conditional_expression(
    cfront_context_t *context, const ctool_c_pp_token_t *operator_token, ctool_u32 type,
    const cfront_expression_value_t *condition, const cfront_expression_value_t *when_nonzero,
    const cfront_expression_value_t *when_zero, cfront_expression_value_t *value_out) {
    ctool_c_expression_t expression;
    ctool_u32 first_child = context->expression_children.count;
    ctool_status_t status =
        cfront_vector_append(&context->expression_children, &condition->expression, (ctool_u32 *)0);
    if (status == CTOOL_OK) {
        status = cfront_vector_append(&context->expression_children, &when_nonzero->expression,
                                      (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_append(&context->expression_children, &when_zero->expression,
                                      (ctool_u32 *)0);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    cfront_expression_init(&expression, CTOOL_C_EXPRESSION_CONDITIONAL, &operator_token->location,
                           &operator_token->physical_location);
    expression.type = type;
    expression.first_child = first_child;
    expression.child_count = 3u;
    status = cfront_append_expression(context, &expression, &value_out->expression);
    if (status == CTOOL_OK) {
        value_out->type = type;
        value_out->is_lvalue = CTOOL_FALSE;
        value_out->is_bit_field = CTOOL_FALSE;
        value_out->bit_width = 0u;
        value_out->address_forbidden = CTOOL_FALSE;
        cfront_constant_value_clear(value_out);
        if (condition->integer_constant_expression == CTOOL_TRUE &&
            when_nonzero->integer_constant_expression == CTOOL_TRUE &&
            when_zero->integer_constant_expression == CTOOL_TRUE) {
            const cfront_expression_value_t *selected = when_zero;
            value_out->integer_constant_expression = CTOOL_TRUE;
            if (condition->integer_constant_value_valid == CTOOL_TRUE) {
                if (condition->integer_constant_value.bits != 0ull) {
                    selected = when_nonzero;
                }
                if (selected->integer_constant_value_valid == CTOOL_TRUE) {
                    value_out->integer_constant_value_valid = CTOOL_TRUE;
                    value_out->integer_constant_value = selected->integer_constant_value;
                }
            }
        }
    }
    return status;
}

static ctool_status_t cfront_append_conditional_conversion_if_needed(
    cfront_context_t *context, ctool_c_conversion_kind_t conversion, ctool_u32 target_type,
    cfront_expression_value_t *value) {
    ctool_bool same = CTOOL_FALSE;
    ctool_status_t status = cfront_types_same(context, value->type, target_type, &same);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    return same == CTOOL_TRUE ? CTOOL_OK
                              : cfront_append_conversion(context, conversion, target_type, value);
}

ctool_status_t cfront_prepare_conditional_pointer_result(
    cfront_context_t *context, const ctool_c_pp_token_t *operator_token,
    cfront_expression_value_t *when_nonzero, cfront_expression_value_t *when_zero,
    ctool_u32 *type_out) {
    ctool_c_type_node_t nonzero_pointer;
    ctool_c_type_node_t zero_pointer;
    cfront_pointer_pair_t pair;
    ctool_u32 nonzero_base;
    ctool_u32 zero_base;
    ctool_u32 nonzero_qualifiers;
    ctool_u32 zero_qualifiers;
    ctool_u32 referent_base = CTOOL_C_TYPE_NONE;
    ctool_u32 referent = CTOOL_C_TYPE_NONE;
    ctool_u32 qualifiers;
    ctool_bool object_void_pair = CTOOL_FALSE;
    ctool_status_t status = cfront_underlying_type(context, when_nonzero->type, &nonzero_base,
                                                   &nonzero_qualifiers, &nonzero_pointer);
    if (status == CTOOL_OK) {
        status = cfront_underlying_type(context, when_zero->type, &zero_base, &zero_qualifiers,
                                        &zero_pointer);
    }
    (void)nonzero_base;
    (void)zero_base;
    (void)nonzero_qualifiers;
    (void)zero_qualifiers;
    if (status != CTOOL_OK || nonzero_pointer.kind != CTOOL_C_TYPE_POINTER ||
        zero_pointer.kind != CTOOL_C_TYPE_POINTER) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   operator_token,
                                   "conditional pointer operand type is unavailable");
    }
    if (when_nonzero->void_cast_null_pointer_constant !=
        when_zero->void_cast_null_pointer_constant) {
        ctool_bool same_pointer_types = CTOOL_FALSE;
        cfront_expression_value_t *null_value =
            when_nonzero->void_cast_null_pointer_constant == CTOOL_TRUE ? when_nonzero : when_zero;
        cfront_expression_value_t *pointer_value =
            null_value == when_nonzero ? when_zero : when_nonzero;
        *type_out = pointer_value->type;
        status =
            cfront_types_same(context, null_value->type, pointer_value->type, &same_pointer_types);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (same_pointer_types == CTOOL_TRUE) {
            return CTOOL_OK;
        }
        return cfront_append_conversion(context, CTOOL_C_CONVERSION_NULL_POINTER, *type_out,
                                        null_value);
    }
    status = cfront_classify_pointer_pair(context, nonzero_pointer.referenced_type,
                                          zero_pointer.referenced_type, &pair);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    qualifiers = pair.left_qualifiers | pair.right_qualifiers;
    if (pair.compatible == CTOOL_TRUE) {
        ctool_u32 left_referent_base;
        ctool_u32 right_referent_base;
        status = cfront_unqualified_type_preserving_alignments(
            context, nonzero_pointer.referenced_type, &left_referent_base);
        if (status == CTOOL_OK) {
            status = cfront_unqualified_type_preserving_alignments(
                context, zero_pointer.referenced_type, &right_referent_base);
        }
        if (status == CTOOL_OK) {
            status = cfront_composite_type(context, left_referent_base, right_referent_base,
                                           &referent_base);
        }
    } else if (pair.left.kind == CTOOL_C_TYPE_VOID && pair.right_object == CTOOL_TRUE) {
        referent_base = nonzero_pointer.referenced_type;
        object_void_pair = CTOOL_TRUE;
    } else if (pair.right.kind == CTOOL_C_TYPE_VOID && pair.left_object == CTOOL_TRUE) {
        referent_base = zero_pointer.referenced_type;
        object_void_pair = CTOOL_TRUE;
    } else {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token,
                                   "conditional pointer operands require compatible referents or "
                                   "an object and void pointer pair");
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (object_void_pair == CTOOL_TRUE && (qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
            "atomic-qualified void conditional result is outside the type layout slice");
    }
    if (object_void_pair == CTOOL_TRUE) {
        ctool_u32 base;
        ctool_u32 ignored_qualifiers;
        ctool_c_type_node_t node;
        status = cfront_underlying_type(context, referent_base, &base, &ignored_qualifiers, &node);
        if (status == CTOOL_OK) {
            referent_base = base;
        }
    }
    if (status == CTOOL_OK) {
        status =
            cfront_qualified_type(context, referent_base, qualifiers, operator_token, &referent);
    }
    if (status == CTOOL_OK) {
        status = cfront_pointer_type_at(context, referent, operator_token, type_out);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    status = cfront_append_conditional_conversion_if_needed(
        context,
        object_void_pair == CTOOL_TRUE && pair.left.kind != CTOOL_C_TYPE_VOID
            ? CTOOL_C_CONVERSION_POINTER
            : CTOOL_C_CONVERSION_QUALIFICATION,
        *type_out, when_nonzero);
    if (status == CTOOL_OK) {
        status = cfront_append_conditional_conversion_if_needed(
            context,
            object_void_pair == CTOOL_TRUE && pair.right.kind != CTOOL_C_TYPE_VOID
                ? CTOOL_C_CONVERSION_POINTER
                : CTOOL_C_CONVERSION_QUALIFICATION,
            *type_out, when_zero);
    }
    return status;
}
