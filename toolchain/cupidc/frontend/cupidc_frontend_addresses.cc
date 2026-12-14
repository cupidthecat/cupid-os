/**
 * @file cupidc_frontend_addresses.cc
 * @brief Resolve static addresses in CupidC expressions.
 *
 * Finds the originating object or string and tracks the displacement
 * for pointer constants in initializers.
 */

#include "cupidc_frontend_internal.h"

ctool_status_t cfront_extract_static_string_address(cfront_context_t *context,
                                                           const cfront_expression_value_t *value,
                                                           ctool_bytes_t *bytes_out,
                                                           ctool_bool *matched_out) {
    ctool_bool has_array_decay = CTOOL_FALSE;
    ctool_u32 expression_index = value->expression;
    ctool_u32 traversed = 0u;
    *bytes_out = ctool_bytes((const void *)0, 0u);
    *matched_out = CTOOL_FALSE;
    for (;;) {
        ctool_c_expression_t expression;
        ctool_u32 child;
        ctool_status_t status =
            cfront_vector_get(&context->expressions, expression_index, &expression);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "static string address expression metadata is unavailable");
        }
        traversed++;
        if (traversed > context->expressions.count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "static string address expression graph is cyclic");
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
            if (expression.conversion == CTOOL_C_CONVERSION_ARRAY_TO_POINTER) {
                has_array_decay = CTOOL_TRUE;
            } else if (expression.conversion != CTOOL_C_CONVERSION_QUALIFICATION &&
                       expression.conversion != CTOOL_C_CONVERSION_POINTER) {
                return CTOOL_OK;
            }
            if (expression.child_count != 1u ||
                expression.first_child >= context->expression_children.count) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "static string address conversion child is unavailable");
            }
            status =
                cfront_vector_get(&context->expression_children, expression.first_child, &child);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "static string address conversion child is unavailable");
            }
            expression_index = child;
            continue;
        }
        if (expression.kind == CTOOL_C_EXPRESSION_STRING && has_array_decay == CTOOL_TRUE) {
            if (expression.string_bytes.data == (const ctool_u8 *)0 ||
                expression.string_bytes.size == 0u ||
                expression.string_bytes.data[expression.string_bytes.size - 1u] != 0u) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "static string address payload is unavailable");
            }
            *bytes_out = expression.string_bytes;
            *matched_out = CTOOL_TRUE;
        }
        return CTOOL_OK;
    }
}

ctool_bool cfront_static_address_add_elements(ctool_i32 base_addend,
                                                     cfront_integer_t elements,
                                                     ctool_u32 element_size, ctool_bool subtract,
                                                     ctool_i32 *addend_out) {
    ctool_bool element_negative = cfront_integer_negative(&elements);
    ctool_u64 element_magnitude = cfront_integer_magnitude(&elements);
    ctool_bool base_negative = base_addend < 0 ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_u64 base_magnitude = base_negative == CTOOL_TRUE
                                   ? (ctool_u64)(0u - (ctool_u32)base_addend)
                                   : (ctool_u64)(ctool_u32)base_addend;
    ctool_bool result_negative;
    ctool_u64 result_magnitude;
    ctool_u64 limit;

    if (subtract == CTOOL_TRUE && element_magnitude != 0ull) {
        element_negative = element_negative == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
    }
    if (element_size != 0u && element_magnitude > (ctool_u64)CFRONT_U32_MAX / element_size) {
        return CTOOL_FALSE;
    }
    element_magnitude *= element_size;
    if (base_magnitude == 0ull) {
        result_negative = element_negative;
        result_magnitude = element_magnitude;
    } else if (element_magnitude == 0ull) {
        result_negative = base_negative;
        result_magnitude = base_magnitude;
    } else if (base_negative == element_negative) {
        result_negative = base_negative;
        result_magnitude = base_magnitude + element_magnitude;
    } else if (base_magnitude >= element_magnitude) {
        result_negative = base_negative;
        result_magnitude = base_magnitude - element_magnitude;
    } else {
        result_negative = element_negative;
        result_magnitude = element_magnitude - base_magnitude;
    }
    limit = result_negative == CTOOL_TRUE ? 0x80000000ull : 0x7fffffffull;
    if (result_magnitude > limit) {
        return CTOOL_FALSE;
    }
    if (result_negative == CTOOL_FALSE) {
        *addend_out = (ctool_i32)result_magnitude;
    } else if (result_magnitude == 0x80000000ull) {
        *addend_out = -2147483647 - 1;
    } else {
        *addend_out = -(ctool_i32)result_magnitude;
    }
    return CTOOL_TRUE;
}

static ctool_status_t cfront_append_member_path(cfront_context_t *context,
                                                const ctool_c_pp_token_t *member_token,
                                                const cfront_vector_t *path,
                                                cfront_expression_value_t *value) {
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;
    for (index = 0u; status == CTOOL_OK && index < path->count; index++) {
        ctool_c_record_member_t member;
        ctool_c_type_node_t record;
        ctool_u32 member_index;
        ctool_u32 record_base;
        ctool_u32 record_qualifiers;
        ctool_u32 result_type;
        status = cfront_vector_get(path, index, &member_index);
        if (status == CTOOL_OK) {
            status = cfront_vector_get(&context->members, member_index, &member);
        }
        if (status == CTOOL_OK) {
            status = cfront_underlying_type(context, value->type, &record_base, &record_qualifiers,
                                            &record);
        }
        (void)record_base;
        if (status != CTOOL_OK || record.kind != CTOOL_C_TYPE_RECORD ||
            record.record_complete == CTOOL_FALSE || member_index < record.first_member ||
            member_index - record.first_member >= record.member_count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       member_token,
                                       "resolved member is not owned by its record operand");
        }
        record_qualifiers |= record.qualifiers;
        status = cfront_qualified_type(context, member.type, record_qualifiers, member_token,
                                       &result_type);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        status = cfront_append_one_child_expression(
            context, CTOOL_C_EXPRESSION_MEMBER, CTOOL_C_EXPRESSION_OPERATOR_NONE, member_token,
            result_type, member_index, value->is_lvalue, member.is_bit_field, member.bit_width,
            value->address_forbidden, value);
    }
    return status;
}

ctool_status_t cfront_parse_body_postfix(cfront_context_t *context,
                                                cfront_expression_value_t *value) {
    for (;;) {
        if (cfront_peek_is(context, "++") == CTOOL_TRUE ||
            cfront_peek_is(context, "--") == CTOOL_TRUE) {
            const ctool_c_pp_token_t *operator_token = cfront_advance(context);
            ctool_c_expression_operator_t operation =
                cfront_token_is(operator_token, "++") == CTOOL_TRUE
                    ? CTOOL_C_EXPRESSION_OPERATOR_POSTFIX_INCREMENT
                    : CTOOL_C_EXPRESSION_OPERATOR_POSTFIX_DECREMENT;
            ctool_status_t status = cfront_apply_update(context, operator_token, operation, value);
            if (status != CTOOL_OK) {
                return status;
            }
            continue;
        }
        if (cfront_peek_is(context, "[") == CTOOL_TRUE) {
            const ctool_c_pp_token_t *open = cfront_advance(context);
            cfront_expression_value_t index;
            ctool_bool handled = CTOOL_FALSE;
            ctool_u32 result_type = CTOOL_C_TYPE_NONE;
            ctool_status_t status = cfront_enter_syntax(context, open);
            cfront_zero(&index, (ctool_u32)sizeof(index));
            if (status == CTOOL_OK) {
                status = cfront_parse_body_expression(context, &index);
            }
            if (status == CTOOL_OK) {
                status = cfront_expected(context, "]");
            }
            if (status == CTOOL_OK) {
                status =
                    cfront_prepare_pointer_additive(context, open, CTOOL_C_EXPRESSION_OPERATOR_ADD,
                                                    value, &index, &handled, &result_type);
            }
            if (status == CTOOL_OK && handled == CTOOL_FALSE) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, open,
                    "subscript requires one pointer and one integer operand");
            }
            if (status == CTOOL_OK) {
                status = cfront_append_binary_expression(
                    context, open, CTOOL_C_EXPRESSION_BINARY, CTOOL_C_EXPRESSION_OPERATOR_ADD,
                    result_type, CTOOL_C_TYPE_NONE, value, &index);
            }
            if (status == CTOOL_OK) {
                status = cfront_apply_dereference_operator(context, open, value);
            }
            cfront_leave_syntax(context);
            if (status != CTOOL_OK) {
                return status;
            }
            continue;
        }
        if (cfront_peek_is(context, ".") == CTOOL_TRUE ||
            cfront_peek_is(context, "->") == CTOOL_TRUE) {
            const ctool_c_pp_token_t *operator_token = cfront_advance(context);
            const ctool_c_pp_token_t *member_token = cfront_peek(context);
            cfront_vector_t path;
            ctool_u32 member_diagnostic_count = ctool_job_diagnostic_count(context->job);
            ctool_status_t member_status;
            cfront_zero(&path, (ctool_u32)sizeof(path));
            if (member_token == (const ctool_c_pp_token_t *)0 ||
                member_token->kind != CTOOL_C_PP_TOKEN_IDENTIFIER) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                           member_token,
                                           "member access requires a member identifier");
            }
            if (cfront_token_is(operator_token, "->") == CTOOL_TRUE) {
                ctool_c_type_node_t pointer;
                ctool_u32 pointer_base;
                ctool_u32 pointer_qualifiers;
                member_status = cfront_apply_default_conversion(context, value);
                if (member_status == CTOOL_OK) {
                    member_status = cfront_underlying_type(context, value->type, &pointer_base,
                                                           &pointer_qualifiers, &pointer);
                }
                (void)pointer_base;
                (void)pointer_qualifiers;
                if (member_status != CTOOL_OK) {
                    return cfront_storage_failure(context, member_status);
                }
                if (pointer.kind != CTOOL_C_TYPE_POINTER) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, operator_token,
                        "arrow member access requires a pointer to a record or union");
                }
                member_status = cfront_append_one_child_expression(
                    context, CTOOL_C_EXPRESSION_UNARY, CTOOL_C_EXPRESSION_OPERATOR_DEREFERENCE,
                    operator_token, pointer.referenced_type, CTOOL_C_AST_NONE, CTOOL_TRUE,
                    CTOOL_FALSE, 0u, CTOOL_FALSE, value);
                if (member_status != CTOOL_OK) {
                    return member_status;
                }
            }
            member_status = cfront_vector_open(context, &path, (ctool_u32)sizeof(ctool_u32));
            if (member_status == CTOOL_OK) {
                member_status = cfront_resolve_member_path(
                    context, value->type, member_token->spelling, member_token, &path);
            }
            if (member_status == CTOOL_OK) {
                member_status = cfront_append_member_path(context, member_token, &path, value);
            }
            cfront_vector_close(&path);
            if (member_status != CTOOL_OK) {
                if ((member_status == CTOOL_ERR_LIMIT || member_status == CTOOL_ERR_OVERFLOW ||
                     member_status == CTOOL_ERR_NO_MEMORY) &&
                    ctool_job_diagnostic_count(context->job) == member_diagnostic_count) {
                    return cfront_storage_failure(context, member_status);
                }
                return member_status;
            }
            (void)cfront_advance(context);
            continue;
        }
        if (cfront_peek_is(context, "(") == CTOOL_FALSE) {
            break;
        }
        ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
        const ctool_c_pp_token_t *open = cfront_advance(context);
        cfront_vector_t children;
        ctool_c_type_node_t pointer;
        ctool_c_type_node_t function;
        ctool_u32 pointer_base;
        ctool_u32 pointer_qualifiers;
        ctool_u32 function_base;
        ctool_u32 function_qualifiers;
        ctool_u32 argument_count = 0u;
        ctool_u32 first_child;
        ctool_u32 child_index;
        ctool_status_t status;
        cfront_zero(&children, (ctool_u32)sizeof(children));
        status = cfront_apply_default_conversion(context, value);
        if (status == CTOOL_OK) {
            status = cfront_underlying_type(context, value->type, &pointer_base,
                                            &pointer_qualifiers, &pointer);
        }
        (void)pointer_base;
        (void)pointer_qualifiers;
        if (status != CTOOL_OK) {
            return status;
        }
        if (pointer.kind != CTOOL_C_TYPE_POINTER ||
            cfront_underlying_type(context, pointer.referenced_type, &function_base,
                                   &function_qualifiers, &function) != CTOOL_OK ||
            function.kind != CTOOL_C_TYPE_FUNCTION) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, open,
                "called expression does not have function or function-pointer type");
        }
        (void)function_base;
        (void)function_qualifiers;
        status = cfront_enter_syntax(context, open);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_vector_open(context, &children, (ctool_u32)sizeof(ctool_u32));
        if (status == CTOOL_OK) {
            status = cfront_vector_append(&children, &value->expression, (ctool_u32 *)0);
        }
        while (status == CTOOL_OK && cfront_peek_is(context, ")") == CTOOL_FALSE) {
            const ctool_c_pp_token_t *argument_token = cfront_peek(context);
            cfront_expression_value_t argument;
            ctool_u32 parameter_type;
            cfront_zero(&argument, (ctool_u32)sizeof(argument));
            status = cfront_parse_body_assignment(context, &argument);
            if (status == CTOOL_OK && function.has_prototype == CTOOL_TRUE &&
                argument_count < function.parameter_count) {
                status =
                    cfront_vector_get(&context->parameter_types,
                                      function.first_parameter + argument_count, &parameter_type);
                if (status == CTOOL_OK) {
                    status = cfront_apply_assignment_conversion(
                        context, parameter_type, argument_token,
                        "function call argument is not convertible to parameter type", &argument);
                }
            } else if (status == CTOOL_OK &&
                       (function.has_prototype == CTOOL_FALSE || function.variadic == CTOOL_TRUE)) {
                status =
                    cfront_apply_default_argument_promotions(context, argument_token, &argument);
            } else if (status == CTOOL_OK) {
                status =
                    cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                        argument_token, "function call has too many arguments");
            }
            if (status == CTOOL_OK) {
                status = cfront_vector_append(&children, &argument.expression, (ctool_u32 *)0);
            }
            if (status == CTOOL_OK) {
                argument_count++;
                if (cfront_peek_is(context, ",") == CTOOL_TRUE) {
                    (void)cfront_advance(context);
                    if (cfront_peek_is(context, ")") == CTOOL_TRUE) {
                        status = cfront_emit_failure(
                            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                            cfront_peek(context), "function call requires an argument after comma");
                    }
                } else {
                    break;
                }
            }
        }
        if (status == CTOOL_OK && function.has_prototype == CTOOL_TRUE &&
            argument_count < function.parameter_count) {
            status =
                cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                    cfront_peek(context), "function call has too few arguments");
        }
        if (status == CTOOL_OK) {
            status = cfront_expected(context, ")");
        }
        first_child = context->expression_children.count;
        for (child_index = 0u; status == CTOOL_OK && child_index < children.count; child_index++) {
            ctool_u32 child;
            status = cfront_vector_get(&children, child_index, &child);
            if (status == CTOOL_OK) {
                status =
                    cfront_vector_append(&context->expression_children, &child, (ctool_u32 *)0);
            }
        }
        if (status == CTOOL_OK) {
            ctool_c_expression_t expression;
            cfront_expression_init(&expression, CTOOL_C_EXPRESSION_CALL, &open->location,
                                   &open->physical_location);
            expression.type = function.referenced_type;
            expression.first_child = first_child;
            expression.child_count = children.count;
            status = cfront_append_expression(context, &expression, &value->expression);
            if (status == CTOOL_OK) {
                value->type = function.referenced_type;
                value->is_lvalue = CTOOL_FALSE;
                value->is_bit_field = CTOOL_FALSE;
                value->bit_width = 0u;
                value->address_forbidden = CTOOL_FALSE;
                cfront_constant_value_clear(value);
            }
        }
        cfront_vector_close(&children);
        cfront_leave_syntax(context);
        if (status != CTOOL_OK) {
            if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
                status == CTOOL_ERR_NO_MEMORY) {
                if (ctool_job_diagnostic_count(context->job) != diagnostic_count) {
                    return status;
                }
                return cfront_storage_failure(context, status);
            }
            return status;
        }
    }
    return CTOOL_OK;
}
