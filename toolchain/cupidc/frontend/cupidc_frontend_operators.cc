/**
 * @file cupidc_frontend_operators.cc
 * @brief Parse CupidC unary, binary, and assignment operators.
 *
 * Checks operator operands and produces typed expression nodes for
 * conditional selection, assignment, and updates.
 */

#include "cupidc_frontend_internal.h"

static ctool_status_t cfront_prepare_conditional_result(cfront_context_t *context,
                                                        const ctool_c_pp_token_t *operator_token,
                                                        cfront_expression_value_t *when_nonzero,
                                                        cfront_expression_value_t *when_zero,
                                                        ctool_u32 *type_out) {
    cfront_scalar_value_kind_t nonzero_kind = CFRONT_SCALAR_VALUE_OTHER;
    cfront_scalar_value_kind_t zero_kind = CFRONT_SCALAR_VALUE_OTHER;
    ctool_c_type_node_t nonzero_node;
    ctool_c_type_node_t zero_node;
    ctool_u32 nonzero_base;
    ctool_u32 zero_base;
    ctool_u32 nonzero_qualifiers;
    ctool_u32 zero_qualifiers;
    ctool_bool same = CTOOL_FALSE;
    ctool_bool nonzero_complete = CTOOL_FALSE;
    ctool_bool zero_complete = CTOOL_FALSE;
    ctool_status_t status = cfront_underlying_type(context, when_nonzero->type, &nonzero_base,
                                                   &nonzero_qualifiers, &nonzero_node);
    if (status == CTOOL_OK) {
        status = cfront_underlying_type(context, when_zero->type, &zero_base, &zero_qualifiers,
                                        &zero_node);
    }
    (void)nonzero_base;
    (void)zero_base;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if ((nonzero_node.kind == CTOOL_C_TYPE_FLOAT || nonzero_node.kind == CTOOL_C_TYPE_DOUBLE ||
         nonzero_node.kind == CTOOL_C_TYPE_LONG_DOUBLE || zero_node.kind == CTOOL_C_TYPE_FLOAT ||
         zero_node.kind == CTOOL_C_TYPE_DOUBLE || zero_node.kind == CTOOL_C_TYPE_LONG_DOUBLE) &&
        ((nonzero_qualifiers | nonzero_node.qualifiers | zero_qualifiers | zero_node.qualifiers) &
         CTOOL_C_QUAL_ATOMIC) != 0u) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
            "atomic floating conditional operands are outside this body slice");
    }
    status = cfront_classify_scalar_value(context, when_nonzero, &nonzero_kind);
    if (status == CTOOL_OK) {
        status = cfront_classify_scalar_value(context, when_zero, &zero_kind);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (nonzero_kind == CFRONT_SCALAR_VALUE_INTEGER && zero_kind == CFRONT_SCALAR_VALUE_INTEGER) {
        return cfront_apply_usual_integer_conversions(context, operator_token, when_nonzero,
                                                      when_zero, type_out);
    }
    if (nonzero_kind == CFRONT_SCALAR_VALUE_FLOATING && zero_kind == CFRONT_SCALAR_VALUE_FLOATING) {
        ctool_bool handled = CTOOL_FALSE;
        status = cfront_prepare_floating_binary(
            context, operator_token, CTOOL_C_EXPRESSION_OPERATOR_ADD, CTOOL_FALSE, CTOOL_TRUE,
            when_nonzero, when_zero, type_out, &handled);
        return status == CTOOL_OK && handled == CTOOL_FALSE
                   ? cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                         operator_token,
                                         "floating conditional type selection failed")
                   : status;
    }
    if ((nonzero_kind == CFRONT_SCALAR_VALUE_INTEGER ||
         nonzero_kind == CFRONT_SCALAR_VALUE_FLOATING) &&
        (zero_kind == CFRONT_SCALAR_VALUE_INTEGER || zero_kind == CFRONT_SCALAR_VALUE_FLOATING)) {
        ctool_bool handled = CTOOL_FALSE;
        status = cfront_prepare_floating_binary(
            context, operator_token, CTOOL_C_EXPRESSION_OPERATOR_ADD, CTOOL_FALSE, CTOOL_TRUE,
            when_nonzero, when_zero, type_out, &handled);
        return status == CTOOL_OK && handled == CTOOL_FALSE
                   ? cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                         operator_token,
                                         "floating conditional type selection failed")
                   : status;
    }
    if (nonzero_kind == CFRONT_SCALAR_VALUE_POINTER && zero_kind == CFRONT_SCALAR_VALUE_POINTER) {
        return cfront_prepare_conditional_pointer_result(context, operator_token, when_nonzero,
                                                         when_zero, type_out);
    }
    if ((nonzero_kind == CFRONT_SCALAR_VALUE_POINTER && zero_kind == CFRONT_SCALAR_VALUE_INTEGER) ||
        (zero_kind == CFRONT_SCALAR_VALUE_POINTER && nonzero_kind == CFRONT_SCALAR_VALUE_INTEGER)) {
        cfront_expression_value_t *integer_value =
            nonzero_kind == CFRONT_SCALAR_VALUE_INTEGER ? when_nonzero : when_zero;
        cfront_expression_value_t *pointer_value =
            integer_value == when_nonzero ? when_zero : when_nonzero;
        if (cfront_is_null_pointer_constant(integer_value) == CTOOL_TRUE) {
            *type_out = pointer_value->type;
            return cfront_append_conversion(context, CTOOL_C_CONVERSION_NULL_POINTER, *type_out,
                                            integer_value);
        }
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
            "conditional pointer and integer operands require a null pointer constant");
    }
    (void)nonzero_qualifiers;
    (void)zero_qualifiers;
    if (nonzero_node.kind == CTOOL_C_TYPE_VOID && zero_node.kind == CTOOL_C_TYPE_VOID) {
        status = cfront_scalar_type(context, CTOOL_C_TYPE_VOID, operator_token, type_out);
        return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
    }
    if (nonzero_node.kind == CTOOL_C_TYPE_RECORD && zero_node.kind == CTOOL_C_TYPE_RECORD) {
        status = cfront_type_is_complete_object_now(context, when_nonzero->type, &nonzero_complete);
        if (status == CTOOL_OK) {
            status = cfront_type_is_complete_object_now(context, when_zero->type, &zero_complete);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (nonzero_complete == CTOOL_FALSE || zero_complete == CTOOL_FALSE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                "conditional aggregate operands require complete record types");
        }
        status = cfront_types_same(context, when_nonzero->type, when_zero->type, &same);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (same == CTOOL_TRUE) {
            *type_out = when_nonzero->type;
            return CTOOL_OK;
        }
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token,
                                   "conditional aggregate operands must have the same record type");
    }
    return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                               operator_token,
                               "conditional operands do not satisfy a common C11 result category");
}

ctool_status_t
cfront_prepare_pointer_additive(cfront_context_t *context, const ctool_c_pp_token_t *operator_token,
                                ctool_c_expression_operator_t operation,
                                cfront_expression_value_t *left, cfront_expression_value_t *right,
                                ctool_bool *handled_out, ctool_u32 *result_type_out) {
    cfront_integer_type_t left_integer;
    cfront_integer_type_t right_integer;
    ctool_c_type_node_t left_node;
    ctool_c_type_node_t right_node;
    ctool_bool left_is_integer = CTOOL_FALSE;
    ctool_bool right_is_integer = CTOOL_FALSE;
    ctool_bool left_is_pointer = CTOOL_FALSE;
    ctool_bool right_is_pointer = CTOOL_FALSE;
    ctool_bool left_was_bit_field = left->is_bit_field;
    ctool_bool right_was_bit_field = right->is_bit_field;
    ctool_u32 left_bit_width = left->bit_width;
    ctool_u32 right_bit_width = right->bit_width;
    ctool_bool complete = CTOOL_FALSE;
    ctool_u32 left_base = CTOOL_C_TYPE_NONE;
    ctool_u32 right_base = CTOOL_C_TYPE_NONE;
    ctool_u32 left_qualifiers = 0u;
    ctool_u32 right_qualifiers = 0u;
    ctool_u32 pointer_type;
    ctool_u32 referent_type;
    cfront_pointer_pair_t pair;
    cfront_expression_value_t *integer_value;
    cfront_expression_value_t *pointer_value;
    ctool_status_t status;

    *handled_out = CTOOL_FALSE;
    status = cfront_apply_default_conversion(context, left);
    if (status == CTOOL_OK) {
        status = cfront_apply_default_conversion(context, right);
    }
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, left->type, &left_integer, &left_is_integer);
    }
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, right->type, &right_integer, &right_is_integer);
    }
    (void)left_integer;
    (void)right_integer;
    if (status == CTOOL_OK && left_is_integer == CTOOL_FALSE) {
        status =
            cfront_underlying_type(context, left->type, &left_base, &left_qualifiers, &left_node);
        if (status == CTOOL_OK && left_node.kind == CTOOL_C_TYPE_POINTER) {
            left_is_pointer = CTOOL_TRUE;
        }
    }
    if (status == CTOOL_OK && right_is_integer == CTOOL_FALSE) {
        status = cfront_underlying_type(context, right->type, &right_base, &right_qualifiers,
                                        &right_node);
        if (status == CTOOL_OK && right_node.kind == CTOOL_C_TYPE_POINTER) {
            right_is_pointer = CTOOL_TRUE;
        }
    }
    (void)left_base;
    (void)right_base;
    (void)left_qualifiers;
    (void)right_qualifiers;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (left_is_pointer == CTOOL_FALSE && right_is_pointer == CTOOL_FALSE) {
        left->is_bit_field = left_was_bit_field;
        left->bit_width = left_bit_width;
        right->is_bit_field = right_was_bit_field;
        right->bit_width = right_bit_width;
        return CTOOL_OK;
    }
    *handled_out = CTOOL_TRUE;
    if (operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT && left_is_pointer == CTOOL_TRUE &&
        right_is_pointer == CTOOL_TRUE) {
        cfront_static_address_clear(left);
        status = cfront_type_is_complete_object_now(context, left_node.referenced_type, &complete);
        if (status == CTOOL_OK && complete == CTOOL_TRUE) {
            status =
                cfront_type_is_complete_object_now(context, right_node.referenced_type, &complete);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (complete == CTOOL_FALSE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                "pointer arithmetic requires pointers to complete object types");
        }
        status = cfront_classify_pointer_pair(context, left_node.referenced_type,
                                              right_node.referenced_type, &pair);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (pair.compatible == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                       operator_token,
                                       "pointer subtraction requires compatible pointed-to types");
        }
        return cfront_scalar_type(context, CTOOL_C_TYPE_SIGNED_INT, operator_token,
                                  result_type_out);
    }
    if (!((left_is_pointer == CTOOL_TRUE && right_is_integer == CTOOL_TRUE) ||
          (operation == CTOOL_C_EXPRESSION_OPERATOR_ADD && right_is_pointer == CTOOL_TRUE &&
           left_is_integer == CTOOL_TRUE))) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
            operation == CTOOL_C_EXPRESSION_OPERATOR_ADD
                ? "pointer addition requires one pointer and one integer operand"
                : "pointer subtraction requires a pointer left operand and an integer right "
                  "operand");
    }
    if (left_is_pointer == CTOOL_TRUE) {
        pointer_type = left->type;
        referent_type = left_node.referenced_type;
        pointer_value = left;
        integer_value = right;
    } else {
        pointer_type = right->type;
        referent_type = right_node.referenced_type;
        pointer_value = right;
        integer_value = left;
    }
    if (integer_value == left) {
        integer_value->is_bit_field = left_was_bit_field;
        integer_value->bit_width = left_bit_width;
    } else {
        integer_value->is_bit_field = right_was_bit_field;
        integer_value->bit_width = right_bit_width;
    }
    status = cfront_type_is_complete_object_now(context, referent_type, &complete);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (complete == CTOOL_FALSE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
            "pointer arithmetic requires a pointer to a complete object type");
    }
    status = cfront_apply_integer_promotion(context, operator_token, integer_value);
    if (status == CTOOL_OK) {
        *result_type_out = pointer_type;
    }
    if (status == CTOOL_OK && context->static_initializer_depth != 0u &&
        context->constant_evaluation_suppression_depth == 0u) {
        ctool_c_type_layout_t referent_layout = {0};
        ctool_c_initializer_address_kind_t address_kind = CTOOL_C_INITIALIZER_ADDRESS_NONE;
        ctool_u32 address_binding = CTOOL_C_AST_NONE;
        ctool_i32 address_addend = 0;
        ctool_bool has_static_address = CTOOL_FALSE;
        status = cfront_extract_static_binding_address(context, pointer_value, &address_kind,
                                                       &address_binding, &address_addend,
                                                       &has_static_address);
        cfront_static_address_clear(left);
        if (status == CTOOL_OK && has_static_address == CTOOL_TRUE &&
            integer_value->integer_constant_expression == CTOOL_TRUE &&
            integer_value->integer_constant_value_valid == CTOOL_TRUE) {
            status = cfront_layout_query_now(
                context, referent_type, (const cfront_vector_t *)0, operator_token,
                CTOOL_C_PARSE_DIAG_EXPRESSION,
                "pointer arithmetic requires a pointer to a complete object type", &referent_layout,
                (ctool_u32 *)0, (ctool_u32 *)0);
            if (status == CTOOL_OK &&
                cfront_static_address_add_elements(
                    address_addend, integer_value->integer_constant_value, referent_layout.size,
                    operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT ? CTOOL_TRUE : CTOOL_FALSE,
                    &address_addend) == CTOOL_FALSE) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW, operator_token,
                    "static address addend exceeds the i386 relocation range");
            }
            if (status == CTOOL_OK) {
                left->static_address_known = CTOOL_TRUE;
                left->static_address_kind = address_kind;
                left->static_address_binding = address_binding;
                left->static_address_addend = address_addend;
            }
        }
    } else if (status == CTOOL_OK) {
        cfront_static_address_clear(left);
    }
    return status;
}

static ctool_status_t cfront_prepare_pointer_comparison(cfront_context_t *context,
                                                        const ctool_c_pp_token_t *operator_token,
                                                        ctool_c_expression_operator_t operation,
                                                        cfront_expression_value_t *left,
                                                        cfront_expression_value_t *right,
                                                        ctool_bool *handled_out) {
    cfront_integer_type_t left_integer;
    cfront_integer_type_t right_integer;
    ctool_c_type_node_t left_node;
    ctool_c_type_node_t right_node;
    cfront_pointer_pair_t pair;
    ctool_bool left_is_integer = CTOOL_FALSE;
    ctool_bool right_is_integer = CTOOL_FALSE;
    ctool_bool left_is_pointer = CTOOL_FALSE;
    ctool_bool right_is_pointer = CTOOL_FALSE;
    ctool_bool left_was_bit_field = left->is_bit_field;
    ctool_bool right_was_bit_field = right->is_bit_field;
    ctool_u32 left_bit_width = left->bit_width;
    ctool_u32 right_bit_width = right->bit_width;
    ctool_u32 left_base = CTOOL_C_TYPE_NONE;
    ctool_u32 right_base = CTOOL_C_TYPE_NONE;
    ctool_u32 left_qualifiers = 0u;
    ctool_u32 right_qualifiers = 0u;
    ctool_bool equality = operation == CTOOL_C_EXPRESSION_OPERATOR_EQUAL ||
                                  operation == CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL
                              ? CTOOL_TRUE
                              : CTOOL_FALSE;
    ctool_status_t status;

    *handled_out = CTOOL_FALSE;
    status = cfront_apply_default_conversion(context, left);
    if (status == CTOOL_OK) {
        status = cfront_apply_default_conversion(context, right);
    }
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, left->type, &left_integer, &left_is_integer);
    }
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, right->type, &right_integer, &right_is_integer);
    }
    (void)left_integer;
    (void)right_integer;
    if (status == CTOOL_OK && left_is_integer == CTOOL_FALSE) {
        status =
            cfront_underlying_type(context, left->type, &left_base, &left_qualifiers, &left_node);
        if (status == CTOOL_OK && left_node.kind == CTOOL_C_TYPE_POINTER) {
            left_is_pointer = CTOOL_TRUE;
        }
    }
    if (status == CTOOL_OK && right_is_integer == CTOOL_FALSE) {
        status = cfront_underlying_type(context, right->type, &right_base, &right_qualifiers,
                                        &right_node);
        if (status == CTOOL_OK && right_node.kind == CTOOL_C_TYPE_POINTER) {
            right_is_pointer = CTOOL_TRUE;
        }
    }
    (void)left_base;
    (void)right_base;
    (void)left_qualifiers;
    (void)right_qualifiers;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (left_is_pointer == CTOOL_FALSE && right_is_pointer == CTOOL_FALSE) {
        left->is_bit_field = left_was_bit_field;
        left->bit_width = left_bit_width;
        right->is_bit_field = right_was_bit_field;
        right->bit_width = right_bit_width;
        return CTOOL_OK;
    }
    *handled_out = CTOOL_TRUE;
    if (left_is_pointer == CTOOL_FALSE || right_is_pointer == CTOOL_FALSE) {
        if ((left_is_pointer == CTOOL_TRUE && right_is_integer == CTOOL_TRUE) ||
            (right_is_pointer == CTOOL_TRUE && left_is_integer == CTOOL_TRUE)) {
            cfront_expression_value_t *integer_value = left_is_pointer == CTOOL_TRUE ? right : left;
            cfront_expression_value_t *pointer_value = left_is_pointer == CTOOL_TRUE ? left : right;
            if (equality == CTOOL_FALSE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                    "pointer relational comparison requires two pointer operands");
            }
            if (cfront_is_null_pointer_constant(integer_value) == CTOOL_TRUE) {
                return cfront_append_conversion(context, CTOOL_C_CONVERSION_NULL_POINTER,
                                                pointer_value->type, integer_value);
            }
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                "pointer equality requires a pointer and a null pointer constant");
        }
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token,
                                   "pointer comparison requires two pointer operands");
    }
    if (equality == CTOOL_TRUE &&
        left->void_cast_null_pointer_constant != right->void_cast_null_pointer_constant) {
        ctool_bool same_pointer_types = CTOOL_FALSE;
        cfront_expression_value_t *null_value =
            left->void_cast_null_pointer_constant == CTOOL_TRUE ? left : right;
        cfront_expression_value_t *pointer_value = null_value == left ? right : left;
        status =
            cfront_types_same(context, null_value->type, pointer_value->type, &same_pointer_types);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (same_pointer_types == CTOOL_TRUE) {
            return CTOOL_OK;
        }
        return cfront_append_conversion(context, CTOOL_C_CONVERSION_NULL_POINTER,
                                        pointer_value->type, null_value);
    }
    status = cfront_classify_pointer_pair(context, left_node.referenced_type,
                                          right_node.referenced_type, &pair);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (equality == CTOOL_TRUE) {
        if (pair.compatible == CTOOL_TRUE) {
            return CTOOL_OK;
        }
        if (pair.left.kind == CTOOL_C_TYPE_VOID &&
            (pair.left_qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u && pair.right_object == CTOOL_TRUE) {
            return cfront_append_conversion(context, CTOOL_C_CONVERSION_POINTER, left->type, right);
        }
        if (pair.right.kind == CTOOL_C_TYPE_VOID &&
            (pair.right_qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u && pair.left_object == CTOOL_TRUE) {
            return cfront_append_conversion(context, CTOOL_C_CONVERSION_POINTER, right->type, left);
        }
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token,
                                   "pointer equality requires compatible pointers, an object and "
                                   "void pointer pair, or a null pointer constant");
    }
    if (pair.compatible == CTOOL_FALSE || pair.left_object == CTOOL_FALSE ||
        pair.right_object == CTOOL_FALSE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
            "pointer relational comparison requires compatible object pointer types");
    }
    return CTOOL_OK;
}

ctool_status_t cfront_parse_body_unary(cfront_context_t *context,
                                              cfront_expression_value_t *value_out) {
    const ctool_c_pp_token_t *token = cfront_peek(context);
    ctool_c_expression_operator_t operation = CTOOL_C_EXPRESSION_OPERATOR_NONE;
    ctool_status_t status;
    if (cfront_token_is(token, "++") == CTOOL_TRUE || cfront_token_is(token, "--") == CTOOL_TRUE) {
        ctool_c_expression_operator_t update = cfront_token_is(token, "++") == CTOOL_TRUE
                                                   ? CTOOL_C_EXPRESSION_OPERATOR_PREFIX_INCREMENT
                                                   : CTOOL_C_EXPRESSION_OPERATOR_PREFIX_DECREMENT;
        status = cfront_enter_syntax(context, token);
        if (status != CTOOL_OK) {
            return status;
        }
        (void)cfront_advance(context);
        status = cfront_parse_body_unary(context, value_out);
        if (status == CTOOL_OK) {
            status = cfront_apply_update(context, token, update, value_out);
        }
        cfront_leave_syntax(context);
        return status;
    }
    if (cfront_token_is(token, "sizeof") == CTOOL_TRUE) {
        ctool_u32 first_binding = context->block_bindings.count;
        ctool_u32 size = 0u;
        (void)cfront_advance(context);
        status = cfront_parse_sizeof_query(context, token, CTOOL_C_PARSE_DIAG_EXPRESSION, &size);
        if (status == CTOOL_OK) {
            status = cfront_append_folded_u32_constant(context, token, size, value_out);
        }
        if (status == CTOOL_OK) {
            status = cfront_attach_expression_block_bindings(
                context, value_out->expression, first_binding,
                context->block_bindings.count - first_binding, 0u, token);
        }
        return status;
    }
    if (cfront_token_is(token, "_Alignof") == CTOOL_TRUE ||
        cfront_token_is(token, "__alignof") == CTOOL_TRUE ||
        cfront_token_is(token, "__alignof__") == CTOOL_TRUE) {
        ctool_u32 first_binding = context->block_bindings.count;
        ctool_u32 alignment = 0u;
        (void)cfront_advance(context);
        status =
            cfront_parse_alignof_query(context, token, CTOOL_C_PARSE_DIAG_EXPRESSION, &alignment);
        if (status == CTOOL_OK) {
            status = cfront_append_folded_u32_constant(context, token, alignment, value_out);
        }
        if (status == CTOOL_OK) {
            status = cfront_attach_expression_block_bindings(
                context, value_out->expression, first_binding,
                context->block_bindings.count - first_binding, 0u, token);
        }
        return status;
    }
    if (cfront_token_is(token, "(") == CTOOL_TRUE &&
        cfront_parenthesized_type_name_starts(context) == CTOOL_TRUE) {
        ctool_u32 first_binding = context->block_bindings.count;
        ctool_u32 binding_end = first_binding;
        ctool_u32 target_type = CTOOL_C_TYPE_NONE;
        status = cfront_enter_syntax(context, token);
        if (status != CTOOL_OK) {
            return status;
        }
        (void)cfront_advance(context);
        status = cfront_parse_type_name(context, &target_type);
        if (status == CTOOL_OK) {
            binding_end = context->block_bindings.count;
            status = cfront_expected(context, ")");
        }
        if (status == CTOOL_OK && cfront_peek_is(context, "{") == CTOOL_TRUE) {
            status = cfront_parse_compound_literal(context, token, target_type, value_out);
            if (status == CTOOL_OK) {
                status = cfront_attach_expression_block_bindings(
                    context, value_out->expression, first_binding, binding_end - first_binding, 0u,
                    token);
            }
            cfront_leave_syntax(context);
            return status;
        }
        if (status == CTOOL_OK) {
            status = cfront_parse_body_unary(context, value_out);
        }
        if (status == CTOOL_OK) {
            status = cfront_apply_cast(context, token, target_type, value_out);
        }
        if (status == CTOOL_OK) {
            status = cfront_attach_expression_block_bindings(
                context, value_out->expression, first_binding, binding_end - first_binding, 0u,
                token);
        }
        cfront_leave_syntax(context);
        return status;
    }
    if (cfront_token_is(token, "+") == CTOOL_TRUE) {
        operation = CTOOL_C_EXPRESSION_OPERATOR_UNARY_PLUS;
    } else if (cfront_token_is(token, "-") == CTOOL_TRUE) {
        operation = CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE;
    } else if (cfront_token_is(token, "~") == CTOOL_TRUE) {
        operation = CTOOL_C_EXPRESSION_OPERATOR_BITWISE_NOT;
    } else if (cfront_token_is(token, "!") == CTOOL_TRUE) {
        operation = CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_NOT;
    } else if (cfront_token_is(token, "&") == CTOOL_TRUE) {
        operation = CTOOL_C_EXPRESSION_OPERATOR_ADDRESS;
    } else if (cfront_token_is(token, "*") == CTOOL_TRUE) {
        operation = CTOOL_C_EXPRESSION_OPERATOR_DEREFERENCE;
    }
    if (operation == CTOOL_C_EXPRESSION_OPERATOR_NONE) {
        status = cfront_parse_body_primary(context, value_out);
        return status == CTOOL_OK ? cfront_parse_body_postfix(context, value_out) : status;
    }
    status = cfront_enter_syntax(context, token);
    if (status != CTOOL_OK) {
        return status;
    }
    (void)cfront_advance(context);
    status = cfront_parse_body_unary(context, value_out);
    if (status == CTOOL_OK && operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_NOT) {
        status = cfront_require_scalar_value(context, token, value_out);
        if (status == CTOOL_OK) {
            status = cfront_scalar_type(context, CTOOL_C_TYPE_SIGNED_INT, token, &value_out->type);
        }
    } else if (status == CTOOL_OK && operation == CTOOL_C_EXPRESSION_OPERATOR_ADDRESS) {
        status = cfront_apply_address_operator(context, token, value_out);
    } else if (status == CTOOL_OK && operation == CTOOL_C_EXPRESSION_OPERATOR_DEREFERENCE) {
        status = cfront_apply_dereference_operator(context, token, value_out);
    } else if (status == CTOOL_OK) {
        ctool_bool floating = CTOOL_FALSE;
        status = cfront_prepare_floating_unary(context, token, operation, value_out, &floating);
        if (status == CTOOL_OK && floating == CTOOL_FALSE) {
            status = cfront_apply_integer_promotion(context, token, value_out);
        }
    }
    if (status == CTOOL_OK && operation != CTOOL_C_EXPRESSION_OPERATOR_ADDRESS &&
        operation != CTOOL_C_EXPRESSION_OPERATOR_DEREFERENCE) {
        status =
            cfront_append_unary_expression(context, token, operation, value_out->type, value_out);
    }
    cfront_leave_syntax(context);
    return status;
}

static ctool_bool cfront_body_binary_operator(const ctool_c_pp_token_t *token,
                                              cfront_body_operator_t *operator_out) {
    static const cfront_body_operator_t operators[] = {
        {"||", CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_OR, CFRONT_BODY_BINARY_LOGICAL, 1u},
        {"&&", CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_AND, CFRONT_BODY_BINARY_LOGICAL, 2u},
        {"|", CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR, CFRONT_BODY_BINARY_ARITHMETIC, 3u},
        {"^", CTOOL_C_EXPRESSION_OPERATOR_BITWISE_XOR, CFRONT_BODY_BINARY_ARITHMETIC, 4u},
        {"&", CTOOL_C_EXPRESSION_OPERATOR_BITWISE_AND, CFRONT_BODY_BINARY_ARITHMETIC, 5u},
        {"==", CTOOL_C_EXPRESSION_OPERATOR_EQUAL, CFRONT_BODY_BINARY_COMPARISON, 6u},
        {"!=", CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL, CFRONT_BODY_BINARY_COMPARISON, 6u},
        {"<", CTOOL_C_EXPRESSION_OPERATOR_LESS, CFRONT_BODY_BINARY_COMPARISON, 7u},
        {"<=", CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL, CFRONT_BODY_BINARY_COMPARISON, 7u},
        {">", CTOOL_C_EXPRESSION_OPERATOR_GREATER, CFRONT_BODY_BINARY_COMPARISON, 7u},
        {">=", CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL, CFRONT_BODY_BINARY_COMPARISON, 7u},
        {"<<", CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT, CFRONT_BODY_BINARY_SHIFT, 8u},
        {">>", CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT, CFRONT_BODY_BINARY_SHIFT, 8u},
        {"+", CTOOL_C_EXPRESSION_OPERATOR_ADD, CFRONT_BODY_BINARY_ARITHMETIC, 9u},
        {"-", CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT, CFRONT_BODY_BINARY_ARITHMETIC, 9u},
        {"*", CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY, CFRONT_BODY_BINARY_ARITHMETIC, 10u},
        {"/", CTOOL_C_EXPRESSION_OPERATOR_DIVIDE, CFRONT_BODY_BINARY_ARITHMETIC, 10u},
        {"%", CTOOL_C_EXPRESSION_OPERATOR_REMAINDER, CFRONT_BODY_BINARY_ARITHMETIC, 10u}};
    ctool_u32 index;
    for (index = 0u; index < (ctool_u32)(sizeof(operators) / sizeof(operators[0])); index++) {
        if (cfront_token_is(token, operators[index].spelling) == CTOOL_TRUE) {
            *operator_out = operators[index];
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

static ctool_status_t cfront_reduce_body_binary(cfront_context_t *context, cfront_vector_t *values,
                                                cfront_vector_t *operators) {
    cfront_pending_body_operator_t pending;
    cfront_expression_value_t left;
    cfront_expression_value_t right;
    ctool_u32 result_type = CTOOL_C_TYPE_NONE;
    ctool_bool pointer_operation = CTOOL_FALSE;
    ctool_bool floating_operation = CTOOL_FALSE;
    ctool_status_t status;
    cfront_zero(&pending, (ctool_u32)sizeof(pending));
    if (values->count < 2u || operators->count == 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context),
                                   "body expression reduction stack is invalid");
    }
    status = cfront_vector_get(operators, operators->count - 1u, &pending);
    if (status == CTOOL_OK) {
        status = cfront_vector_get(values, values->count - 2u, &left);
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_get(values, values->count - 1u, &right);
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_rewind(operators, operators->count - 1u);
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_rewind(values, values->count - 2u);
    }
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   pending.token, "body expression reduction stack is unavailable");
    }
    if (pending.descriptor.semantics == CFRONT_BODY_BINARY_ARITHMETIC ||
        pending.descriptor.semantics == CFRONT_BODY_BINARY_COMPARISON) {
        status = cfront_prepare_floating_binary(
            context, pending.token, pending.descriptor.operation,
            pending.descriptor.semantics == CFRONT_BODY_BINARY_COMPARISON ? CTOOL_TRUE
                                                                          : CTOOL_FALSE,
            CTOOL_FALSE, &left, &right, &result_type, &floating_operation);
        if (status == CTOOL_OK && floating_operation == CTOOL_FALSE &&
            pending.descriptor.semantics == CFRONT_BODY_BINARY_COMPARISON) {
            status = cfront_prepare_pointer_comparison(context, pending.token,
                                                       pending.descriptor.operation, &left, &right,
                                                       &pointer_operation);
        } else if (status == CTOOL_OK && floating_operation == CTOOL_FALSE &&
                   (pending.descriptor.operation == CTOOL_C_EXPRESSION_OPERATOR_ADD ||
                    pending.descriptor.operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT)) {
            status = cfront_prepare_pointer_additive(context, pending.token,
                                                     pending.descriptor.operation, &left, &right,
                                                     &pointer_operation, &result_type);
        }
        if (status == CTOOL_OK && pointer_operation == CTOOL_FALSE &&
            floating_operation == CTOOL_FALSE) {
            status = cfront_apply_usual_integer_conversions(context, pending.token, &left, &right,
                                                            &result_type);
        }
        if (status == CTOOL_OK && pending.descriptor.semantics == CFRONT_BODY_BINARY_COMPARISON) {
            status =
                cfront_scalar_type(context, CTOOL_C_TYPE_SIGNED_INT, pending.token, &result_type);
            if (status != CTOOL_OK) {
                status = cfront_storage_failure(context, status);
            }
        }
    } else if (pending.descriptor.semantics == CFRONT_BODY_BINARY_SHIFT) {
        status = cfront_apply_integer_promotion(context, pending.token, &left);
        if (status == CTOOL_OK) {
            status = cfront_apply_integer_promotion(context, pending.token, &right);
        }
        result_type = left.type;
    } else {
        status = cfront_require_scalar_value(context, pending.token, &left);
        if (status == CTOOL_OK) {
            status = cfront_require_scalar_value(context, pending.token, &right);
        }
        if (status == CTOOL_OK) {
            status =
                cfront_scalar_type(context, CTOOL_C_TYPE_SIGNED_INT, pending.token, &result_type);
            if (status != CTOOL_OK) {
                status = cfront_storage_failure(context, status);
            }
        }
    }
    if (status == CTOOL_OK) {
        status = cfront_append_binary_expression(context, pending.token, CTOOL_C_EXPRESSION_BINARY,
                                                 pending.descriptor.operation, result_type,
                                                 CTOOL_C_TYPE_NONE, &left, &right);
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_append(values, &left, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            status = cfront_storage_failure(context, status);
        }
    }
    return status;
}

static ctool_status_t cfront_parse_body_logical_or(cfront_context_t *context,
                                                   cfront_expression_value_t *value_out) {
    cfront_vector_t values;
    cfront_vector_t operators;
    cfront_expression_value_t value;
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    ctool_status_t status;
    cfront_zero(&values, (ctool_u32)sizeof(values));
    cfront_zero(&operators, (ctool_u32)sizeof(operators));
    status = cfront_vector_open(context, &values, (ctool_u32)sizeof(cfront_expression_value_t));
    if (status == CTOOL_OK) {
        status = cfront_vector_open(context, &operators,
                                    (ctool_u32)sizeof(cfront_pending_body_operator_t));
    }
    cfront_zero(&value, (ctool_u32)sizeof(value));
    if (status == CTOOL_OK) {
        status = cfront_parse_body_unary(context, &value);
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_append(&values, &value, (ctool_u32 *)0);
    }
    while (status == CTOOL_OK) {
        cfront_pending_body_operator_t pending;
        cfront_pending_body_operator_t previous;
        if (cfront_body_binary_operator(cfront_peek(context), &pending.descriptor) == CTOOL_FALSE) {
            break;
        }
        pending.token = cfront_peek(context);
        while (status == CTOOL_OK && operators.count != 0u) {
            status = cfront_vector_get(&operators, operators.count - 1u, &previous);
            if (status != CTOOL_OK ||
                previous.descriptor.precedence < pending.descriptor.precedence) {
                break;
            }
            status = cfront_reduce_body_binary(context, &values, &operators);
        }
        if (status == CTOOL_OK) {
            status = cfront_vector_append(&operators, &pending, (ctool_u32 *)0);
        }
        if (status == CTOOL_OK) {
            (void)cfront_advance(context);
            cfront_zero(&value, (ctool_u32)sizeof(value));
            status = cfront_parse_body_unary(context, &value);
        }
        if (status == CTOOL_OK) {
            status = cfront_vector_append(&values, &value, (ctool_u32 *)0);
        }
    }
    while (status == CTOOL_OK && operators.count != 0u) {
        status = cfront_reduce_body_binary(context, &values, &operators);
    }
    if (status == CTOOL_OK && values.count == 1u) {
        status = cfront_vector_get(&values, 0u, value_out);
    } else if (status == CTOOL_OK) {
        status =
            cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                cfront_peek(context), "body expression value stack is invalid");
    }
    cfront_vector_close(&operators);
    cfront_vector_close(&values);
    if (status != CTOOL_OK && ctool_job_diagnostic_count(context->job) == diagnostic_count) {
        return cfront_storage_failure(context, status);
    }
    return status;
}

static ctool_status_t cfront_validate_assignment_target(cfront_context_t *context,
                                                        const ctool_c_pp_token_t *operator_token,
                                                        const cfront_expression_value_t *left,
                                                        cfront_assignment_form_t form,
                                                        ctool_u32 *result_type_out) {
    cfront_integer_type_t integer;
    ctool_c_type_node_t node;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_bool modifiable = CTOOL_TRUE;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_status_t status;
    if (left->is_lvalue == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token, "assignment requires a modifiable lvalue");
    }
    status = cfront_underlying_type(context, left->type, &base, &qualifiers, &node);
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, left->type, &integer, &is_integer);
    }
    (void)base;
    (void)integer;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    qualifiers |= node.qualifiers;
    if ((qualifiers & CTOOL_C_QUAL_CONST) != 0u || node.kind == CTOOL_C_TYPE_ARRAY ||
        node.kind == CTOOL_C_TYPE_FUNCTION) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token, "assignment requires a modifiable lvalue");
    }
    if ((node.kind == CTOOL_C_TYPE_FLOAT || node.kind == CTOOL_C_TYPE_DOUBLE ||
         node.kind == CTOOL_C_TYPE_LONG_DOUBLE) &&
        (qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u && form != CFRONT_ASSIGNMENT_UPDATE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
            form == CFRONT_ASSIGNMENT_COMPOUND
                ? "atomic floating compound assignments are not supported"
                : "floating assignment conversions are outside this body slice");
    }
    if ((node.kind == CTOOL_C_TYPE_FLOAT || node.kind == CTOOL_C_TYPE_DOUBLE ||
         node.kind == CTOOL_C_TYPE_LONG_DOUBLE) &&
        form == CFRONT_ASSIGNMENT_UPDATE) {
        if ((qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u) {
            return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                       CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                                       "atomic floating-point updates are not supported");
        }
        if (node.kind == CTOOL_C_TYPE_LONG_DOUBLE) {
            return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                       CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                                       "long double updates are not supported");
        }
    }
    if (is_integer == CTOOL_FALSE && node.kind != CTOOL_C_TYPE_POINTER &&
        node.kind != CTOOL_C_TYPE_FLOAT && node.kind != CTOOL_C_TYPE_DOUBLE &&
        node.kind != CTOOL_C_TYPE_LONG_DOUBLE) {
        if (form == CFRONT_ASSIGNMENT_UPDATE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                       operator_token, "update requires a real or pointer operand");
        }
        if (form == CFRONT_ASSIGNMENT_COMPOUND) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                "compound assignment requires an arithmetic or pointer left operand");
        }
        if (node.kind != CTOOL_C_TYPE_RECORD) {
            return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                       CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                                       "non-scalar assignment is outside this function-body slice");
        }
        status = cfront_type_is_modifiable_object(context, left->type, &modifiable);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (modifiable == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                       operator_token, "assignment requires a modifiable lvalue");
        }
    }
    status = cfront_unqualified_type_preserving_alignments(context, left->type, result_type_out);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t cfront_apply_update(cfront_context_t *context,
                                          const ctool_c_pp_token_t *operator_token,
                                          ctool_c_expression_operator_t operation,
                                          cfront_expression_value_t *operand) {
    ctool_c_type_node_t node;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_bool complete = CTOOL_FALSE;
    ctool_u32 result_type = CTOOL_C_TYPE_NONE;
    ctool_u32 computation_type = CTOOL_C_TYPE_NONE;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 first_child;
    ctool_c_expression_t expression;
    ctool_status_t status = cfront_validate_assignment_target(
        context, operator_token, operand, CFRONT_ASSIGNMENT_UPDATE, &result_type);
    if (status == CTOOL_OK) {
        status = cfront_integer_promotion_type(context, operator_token, result_type,
                                               operand->is_bit_field, operand->bit_width,
                                               &computation_type, &is_integer);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    if (status == CTOOL_OK && is_integer == CTOOL_FALSE) {
        status = cfront_underlying_type(context, result_type, &base, &qualifiers, &node);
        (void)base;
        (void)qualifiers;
        if (status == CTOOL_OK &&
            (node.kind == CTOOL_C_TYPE_FLOAT || node.kind == CTOOL_C_TYPE_DOUBLE)) {
            status = cfront_scalar_type(context, node.kind, operator_token, &computation_type);
        } else if (status == CTOOL_OK && node.kind == CTOOL_C_TYPE_POINTER) {
            status = cfront_type_is_complete_object_now(context, node.referenced_type, &complete);
            computation_type = result_type;
        }
        if (status == CTOOL_OK && node.kind == CTOOL_C_TYPE_POINTER && complete == CTOOL_FALSE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                "pointer update requires a pointer to a complete object type");
        }
        if (status == CTOOL_OK && node.kind != CTOOL_C_TYPE_POINTER &&
            node.kind != CTOOL_C_TYPE_FLOAT && node.kind != CTOOL_C_TYPE_DOUBLE) {
            return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                       CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                                       "this update type is not supported");
        }
    }
    if (status != CTOOL_OK) {
        return status;
    }
    first_child = context->expression_children.count;
    status =
        cfront_vector_append(&context->expression_children, &operand->expression, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    cfront_expression_init(&expression, CTOOL_C_EXPRESSION_UPDATE, &operator_token->location,
                           &operator_token->physical_location);
    expression.type = result_type;
    expression.first_child = first_child;
    expression.child_count = 1u;
    expression.operation = operation;
    expression.computation_type = computation_type;
    status = cfront_append_expression(context, &expression, &operand->expression);
    if (status == CTOOL_OK) {
        operand->type = result_type;
        operand->is_lvalue = CTOOL_FALSE;
        operand->is_bit_field = CTOOL_FALSE;
        operand->bit_width = 0u;
        operand->address_forbidden = CTOOL_FALSE;
        cfront_constant_value_clear(operand);
    }
    return status;
}

static ctool_bool cfront_compound_allows_floating(ctool_c_expression_operator_t operation) {
    return operation == CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY_ASSIGN ||
                   operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE_ASSIGN ||
                   operation == CTOOL_C_EXPRESSION_OPERATOR_ADD_ASSIGN ||
                   operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT_ASSIGN
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cfront_prepare_compound_assignment(
    cfront_context_t *context, const ctool_c_pp_token_t *operator_token,
    const cfront_expression_value_t *left, ctool_u32 result_type,
    ctool_c_expression_operator_t operation, ctool_bool shift, cfront_expression_value_t *right,
    ctool_u32 *computation_type_out) {
    cfront_integer_type_t left_integer;
    cfront_integer_type_t right_integer;
    ctool_c_type_node_t left_node;
    ctool_c_type_node_t right_node;
    ctool_bool left_is_integer = CTOOL_FALSE;
    ctool_bool right_is_integer = CTOOL_FALSE;
    ctool_bool right_is_floating = CTOOL_FALSE;
    ctool_bool complete = CTOOL_FALSE;
    ctool_u32 left_promoted = CTOOL_C_TYPE_NONE;
    ctool_u32 right_promoted = CTOOL_C_TYPE_NONE;
    ctool_u32 left_base;
    ctool_u32 left_qualifiers;
    ctool_u32 right_base;
    ctool_u32 right_qualifiers;
    ctool_u32 right_original_type = right->type;
    ctool_status_t status =
        cfront_integer_promotion_type(context, operator_token, result_type, left->is_bit_field,
                                      left->bit_width, &left_promoted, &left_is_integer);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (left_is_integer == CTOOL_FALSE) {
        status =
            cfront_underlying_type(context, left->type, &left_base, &left_qualifiers, &left_node);
        (void)left_base;
        (void)left_qualifiers;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (left_node.kind == CTOOL_C_TYPE_FLOAT || left_node.kind == CTOOL_C_TYPE_DOUBLE ||
            left_node.kind == CTOOL_C_TYPE_LONG_DOUBLE) {
            ctool_c_type_node_t right_original_node;
            ctool_u32 right_original_base;
            ctool_u32 right_original_qualifiers;
            status = cfront_apply_default_or_integer_promotion(context, operator_token, right,
                                                               &right_is_integer);
            right_promoted = right->type;
            if (status == CTOOL_OK && right_is_integer == CTOOL_FALSE) {
                status = cfront_floating_type(context, right->type, &right_is_floating);
            }
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            if (cfront_compound_allows_floating(operation) == CTOOL_FALSE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                    "compound assignment operator requires integer operands");
            }
            if (right_is_integer == CTOOL_FALSE && right_is_floating == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                           operator_token,
                                           "compound assignment requires arithmetic operands");
            }
            status = cfront_underlying_type(context, right_original_type, &right_original_base,
                                            &right_original_qualifiers, &right_original_node);
            (void)right_original_base;
            if (status == CTOOL_OK) {
                status = cfront_underlying_type(context, right->type, &right_base,
                                                &right_qualifiers, &right_node);
            }
            (void)right_base;
            (void)right_qualifiers;
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            if (((left_qualifiers | left_node.qualifiers | right_original_qualifiers |
                  right_original_node.qualifiers) &
                 CTOOL_C_QUAL_ATOMIC) != 0u) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                    "atomic mixed floating compound assignments are not supported");
            }
            status = cfront_scalar_type(
                context,
                left_node.kind == CTOOL_C_TYPE_LONG_DOUBLE ||
                        (right_is_floating == CTOOL_TRUE &&
                         right_node.kind == CTOOL_C_TYPE_LONG_DOUBLE)
                    ? CTOOL_C_TYPE_LONG_DOUBLE
                : left_node.kind == CTOOL_C_TYPE_DOUBLE ||
                        (right_is_floating == CTOOL_TRUE && right_node.kind == CTOOL_C_TYPE_DOUBLE)
                    ? CTOOL_C_TYPE_DOUBLE
                    : CTOOL_C_TYPE_FLOAT,
                operator_token, computation_type_out);
            if (status == CTOOL_OK) {
                status = cfront_append_integer_conversion_if_needed(
                    context, CTOOL_C_CONVERSION_USUAL_ARITHMETIC, *computation_type_out, right);
            }
            return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
        }
        if (left_node.kind != CTOOL_C_TYPE_POINTER) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                "compound assignment requires an arithmetic or pointer left operand");
        }
        if (operation != CTOOL_C_EXPRESSION_OPERATOR_ADD_ASSIGN &&
            operation != CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT_ASSIGN) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                       operator_token,
                                       "pointer compound assignment supports only += and -=");
        }
        status = cfront_type_is_complete_object_now(context, left_node.referenced_type, &complete);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (complete == CTOOL_FALSE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                "pointer compound assignment requires a pointer to a complete object type");
        }
        status = cfront_apply_default_or_integer_promotion(context, operator_token, right,
                                                           &right_is_integer);
        right_promoted = right->type;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (right_is_integer == CTOOL_FALSE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                "pointer compound assignment requires an integer right operand");
        }
        *computation_type_out = result_type;
        return CTOOL_OK;
    }
    status = cfront_apply_default_or_integer_promotion(context, operator_token, right,
                                                       &right_is_integer);
    right_promoted = right->type;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (right_is_integer == CTOOL_FALSE) {
        status = cfront_underlying_type(context, right->type, &right_base, &right_qualifiers,
                                        &right_node);
        (void)right_base;
        (void)right_qualifiers;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (right_node.kind == CTOOL_C_TYPE_FLOAT || right_node.kind == CTOOL_C_TYPE_DOUBLE ||
            right_node.kind == CTOOL_C_TYPE_LONG_DOUBLE) {
            ctool_c_type_node_t left_original_node;
            ctool_c_type_node_t right_original_node;
            ctool_u32 left_original_base;
            ctool_u32 left_original_qualifiers;
            ctool_u32 right_original_base;
            ctool_u32 right_original_qualifiers;
            if (cfront_compound_allows_floating(operation) == CTOOL_FALSE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                    "compound assignment operator requires integer operands");
            }
            status = cfront_underlying_type(context, left->type, &left_original_base,
                                            &left_original_qualifiers, &left_original_node);
            if (status == CTOOL_OK) {
                status = cfront_underlying_type(context, right_original_type, &right_original_base,
                                                &right_original_qualifiers, &right_original_node);
            }
            (void)left_original_base;
            (void)right_original_base;
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            if (((left_original_qualifiers | left_original_node.qualifiers |
                  right_original_qualifiers | right_original_node.qualifiers) &
                 CTOOL_C_QUAL_ATOMIC) != 0u) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                    "atomic mixed floating compound assignments are not supported");
            }
            status =
                cfront_scalar_type(context, right_node.kind, operator_token, computation_type_out);
            return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
        }
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token,
                                   cfront_compound_allows_floating(operation) == CTOOL_TRUE
                                       ? "compound assignment requires arithmetic operands"
                                       : "compound assignment operator requires integer operands");
    }
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, left_promoted, &left_integer, &left_is_integer);
    }
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, right_promoted, &right_integer, &right_is_integer);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (left_is_integer == CTOOL_FALSE || right_is_integer == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   operator_token, "compound assignment requires integer operands");
    }
    if (shift == CTOOL_TRUE) {
        *computation_type_out = left_promoted;
        return CTOOL_OK;
    }
    status = cfront_common_integer_type(context, &left_integer, &right_integer, operator_token,
                                        computation_type_out);
    if (status == CTOOL_OK) {
        status = cfront_append_integer_conversion_if_needed(
            context, CTOOL_C_CONVERSION_USUAL_ARITHMETIC, *computation_type_out, right);
    }
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

static ctool_bool cfront_body_compound_operator(const ctool_c_pp_token_t *token,
                                                cfront_compound_operator_t *operator_out) {
    static const cfront_compound_operator_t operators[] = {
        {"*=", CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY_ASSIGN, CTOOL_FALSE},
        {"/=", CTOOL_C_EXPRESSION_OPERATOR_DIVIDE_ASSIGN, CTOOL_FALSE},
        {"%=", CTOOL_C_EXPRESSION_OPERATOR_REMAINDER_ASSIGN, CTOOL_FALSE},
        {"+=", CTOOL_C_EXPRESSION_OPERATOR_ADD_ASSIGN, CTOOL_FALSE},
        {"-=", CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT_ASSIGN, CTOOL_FALSE},
        {"<<=", CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT_ASSIGN, CTOOL_TRUE},
        {">>=", CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT_ASSIGN, CTOOL_TRUE},
        {"&=", CTOOL_C_EXPRESSION_OPERATOR_BITWISE_AND_ASSIGN, CTOOL_FALSE},
        {"^=", CTOOL_C_EXPRESSION_OPERATOR_BITWISE_XOR_ASSIGN, CTOOL_FALSE},
        {"|=", CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR_ASSIGN, CTOOL_FALSE}};
    ctool_u32 index;
    for (index = 0u; index < (ctool_u32)(sizeof(operators) / sizeof(operators[0])); index++) {
        if (cfront_token_is(token, operators[index].spelling) == CTOOL_TRUE) {
            *operator_out = operators[index];
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

ctool_status_t cfront_parse_body_conditional(cfront_context_t *context,
                                                    cfront_expression_value_t *value_out) {
    ctool_status_t status = cfront_parse_body_logical_or(context, value_out);
    if (status == CTOOL_OK && cfront_peek_is(context, "?") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *operator_token = cfront_advance(context);
        cfront_expression_value_t when_nonzero;
        cfront_expression_value_t when_zero;
        ctool_u32 result_type = CTOOL_C_TYPE_NONE;
        status = cfront_enter_syntax(context, operator_token);
        cfront_zero(&when_nonzero, (ctool_u32)sizeof(when_nonzero));
        cfront_zero(&when_zero, (ctool_u32)sizeof(when_zero));
        if (status == CTOOL_OK) {
            status = cfront_require_controlling_value(context, operator_token, value_out);
        }
        if (status == CTOOL_OK) {
            status = cfront_parse_body_expression(context, &when_nonzero);
        }
        if (status == CTOOL_OK) {
            status = cfront_expected(context, ":");
        }
        if (status == CTOOL_OK) {
            status = cfront_parse_body_conditional(context, &when_zero);
        }
        if (status == CTOOL_OK) {
            status = cfront_prepare_conditional_result(context, operator_token, &when_nonzero,
                                                       &when_zero, &result_type);
        }
        if (status == CTOOL_OK) {
            cfront_expression_value_t condition = *value_out;
            status = cfront_append_conditional_expression(context, operator_token, result_type,
                                                          &condition, &when_nonzero, &when_zero,
                                                          value_out);
        }
        cfront_leave_syntax(context);
    }
    return status;
}

ctool_status_t cfront_parse_body_assignment(cfront_context_t *context,
                                                   cfront_expression_value_t *value_out) {
    ctool_status_t status = cfront_parse_body_conditional(context, value_out);
    cfront_compound_operator_t compound;
    if (status == CTOOL_OK && cfront_peek_is(context, "=") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *operator_token = cfront_advance(context);
        const ctool_c_pp_token_t *right_token = cfront_peek(context);
        cfront_expression_value_t right;
        ctool_u32 result_type = CTOOL_C_TYPE_NONE;
        status = cfront_enter_syntax(context, operator_token);
        cfront_zero(&right, (ctool_u32)sizeof(right));
        if (status == CTOOL_OK) {
            status = cfront_validate_assignment_target(context, operator_token, value_out,
                                                       CFRONT_ASSIGNMENT_PLAIN, &result_type);
        }
        if (status == CTOOL_OK) {
            status = cfront_parse_body_assignment(context, &right);
        }
        if (status == CTOOL_OK) {
            status = cfront_apply_assignment_conversion(
                context, result_type, right_token,
                "assignment right operand is not convertible to left operand type", &right);
        }
        if (status == CTOOL_OK) {
            status = cfront_append_binary_expression(
                context, operator_token, CTOOL_C_EXPRESSION_ASSIGNMENT,
                CTOOL_C_EXPRESSION_OPERATOR_ASSIGN, result_type, result_type, value_out, &right);
        }
        cfront_leave_syntax(context);
    } else if (status == CTOOL_OK &&
               cfront_body_compound_operator(cfront_peek(context), &compound) == CTOOL_TRUE) {
        const ctool_c_pp_token_t *operator_token = cfront_advance(context);
        cfront_expression_value_t right;
        ctool_u32 result_type = CTOOL_C_TYPE_NONE;
        ctool_u32 computation_type = CTOOL_C_TYPE_NONE;
        status = cfront_enter_syntax(context, operator_token);
        cfront_zero(&right, (ctool_u32)sizeof(right));
        if (status == CTOOL_OK) {
            status = cfront_validate_assignment_target(context, operator_token, value_out,
                                                       CFRONT_ASSIGNMENT_COMPOUND, &result_type);
        }
        if (status == CTOOL_OK) {
            status = cfront_parse_body_assignment(context, &right);
        }
        if (status == CTOOL_OK) {
            status = cfront_prepare_compound_assignment(context, operator_token, value_out,
                                                        result_type, compound.operation,
                                                        compound.shift, &right, &computation_type);
        }
        if (status == CTOOL_OK) {
            status = cfront_append_binary_expression(
                context, operator_token, CTOOL_C_EXPRESSION_ASSIGNMENT, compound.operation,
                result_type, computation_type, value_out, &right);
        }
        cfront_leave_syntax(context);
    }
    return status;
}

ctool_status_t cfront_parse_body_expression(cfront_context_t *context,
                                                   cfront_expression_value_t *value_out) {
    ctool_status_t status = cfront_parse_body_assignment(context, value_out);
    while (status == CTOOL_OK && cfront_peek_is(context, ",") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *operator_token = cfront_advance(context);
        cfront_expression_value_t right;
        cfront_zero(&right, (ctool_u32)sizeof(right));
        status = cfront_enter_syntax(context, operator_token);
        if (status == CTOOL_OK) {
            status = cfront_apply_default_conversion(context, value_out);
        }
        if (status == CTOOL_OK) {
            status = cfront_parse_body_assignment(context, &right);
        }
        if (status == CTOOL_OK) {
            status = cfront_apply_default_conversion(context, &right);
        }
        if (status == CTOOL_OK) {
            status =
                cfront_append_binary_expression(context, operator_token, CTOOL_C_EXPRESSION_BINARY,
                                                CTOOL_C_EXPRESSION_OPERATOR_COMMA, right.type,
                                                CTOOL_C_TYPE_NONE, value_out, &right);
        }
        cfront_leave_syntax(context);
    }
    return status;
}

ctool_bool cfront_body_statement_keyword(const cfront_context_t *context) {
    static const char *const keywords[] = {"break", "case", "continue", "default", "do",   "for",
                                           "goto",  "if",   "return",   "switch",  "while"};
    ctool_u32 index;
    for (index = 0u; index < (ctool_u32)(sizeof(keywords) / sizeof(keywords[0])); index++) {
        if (cfront_peek_is(context, keywords[index]) == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}
