/**
 * @file cupidc_frontend_constant_expression.cc
 * @brief Evaluate CupidC integer constant expressions.
 *
 * Reads integer constant operators and size or alignment queries
 * and carries signedness and width through arithmetic.
 */

#include "cupidc_frontend_internal.h"

ctool_bool cfront_integer_unsigned(cfront_integer_kind_t kind) {
    return kind == CFRONT_INTEGER_UNSIGNED_32 || kind == CFRONT_INTEGER_UNSIGNED_64 ? CTOOL_TRUE
                                                                                    : CTOOL_FALSE;
}

ctool_u32 cfront_integer_width(cfront_integer_kind_t kind) {
    return kind == CFRONT_INTEGER_SIGNED_32 || kind == CFRONT_INTEGER_UNSIGNED_32 ? 32u : 64u;
}

ctool_u64 cfront_integer_mask(cfront_integer_kind_t kind) {
    return cfront_integer_width(kind) == 32u ? 0xffffffffull : 0xffffffffffffffffull;
}

ctool_u64 cfront_integer_normalize_bits(ctool_u64 bits, cfront_integer_kind_t kind) {
    if (kind == CFRONT_INTEGER_UNSIGNED_32) {
        return bits & 0xffffffffull;
    }
    if (kind == CFRONT_INTEGER_SIGNED_32) {
        bits &= 0xffffffffull;
        return (bits & 0x80000000ull) != 0ull ? bits | 0xffffffff00000000ull : bits;
    }
    return bits;
}

ctool_bool cfront_integer_negative(const cfront_integer_t *value) {
    if (cfront_integer_unsigned(value->kind) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    return (value->bits &
            (cfront_integer_width(value->kind) == 32u ? 0x80000000ull : 0x8000000000000000ull)) !=
                   0ull
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_u64 cfront_integer_magnitude(const cfront_integer_t *value) {
    return cfront_integer_negative(value) == CTOOL_TRUE
               ? (0ull - value->bits) & cfront_integer_mask(value->kind)
               : value->bits & cfront_integer_mask(value->kind);
}

static cfront_integer_kind_t cfront_integer_usual_kind(cfront_integer_kind_t left,
                                                       cfront_integer_kind_t right) {
    if (left == CFRONT_INTEGER_UNSIGNED_64 || right == CFRONT_INTEGER_UNSIGNED_64) {
        return CFRONT_INTEGER_UNSIGNED_64;
    }
    if (left == CFRONT_INTEGER_SIGNED_64 || right == CFRONT_INTEGER_SIGNED_64) {
        return CFRONT_INTEGER_SIGNED_64;
    }
    if (left == CFRONT_INTEGER_UNSIGNED_32 || right == CFRONT_INTEGER_UNSIGNED_32) {
        return CFRONT_INTEGER_UNSIGNED_32;
    }
    return CFRONT_INTEGER_SIGNED_32;
}

static cfront_integer_t cfront_integer_convert(cfront_integer_t value, cfront_integer_kind_t kind) {
    value.kind = kind;
    value.bits = cfront_integer_normalize_bits(value.bits, kind);
    return value;
}

cfront_integer_t cfront_integer_convert_to_type(cfront_integer_t value,
                                                       const cfront_integer_type_t *target) {
    ctool_u64 mask =
        target->width == 64u ? 0xffffffffffffffffull : ((1ull << target->width) - 1ull);
    cfront_integer_kind_t kind;
    if (target->kind == CTOOL_C_TYPE_BOOL) {
        value.bits = value.bits != 0ull ? 1ull : 0ull;
    } else {
        value.bits &= mask;
        if (target->is_unsigned == CTOOL_FALSE && target->width < 64u &&
            (value.bits & (1ull << (target->width - 1u))) != 0ull) {
            value.bits |= ~mask;
        }
    }
    if (target->rank < 4u) {
        kind = CFRONT_INTEGER_SIGNED_32;
    } else if (target->width == 64u) {
        kind = target->is_unsigned == CTOOL_TRUE ? CFRONT_INTEGER_UNSIGNED_64
                                                 : CFRONT_INTEGER_SIGNED_64;
    } else {
        kind = target->is_unsigned == CTOOL_TRUE ? CFRONT_INTEGER_UNSIGNED_32
                                                 : CFRONT_INTEGER_SIGNED_32;
    }
    value.kind = kind;
    value.bits = cfront_integer_normalize_bits(value.bits, kind);
    return value;
}

static ctool_status_t cfront_integer_overflow(cfront_context_t *context,
                                              const ctool_c_pp_token_t *token) {
    return cfront_emit_failure(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW, token,
                               "signed integer constant expression overflows its target type");
}

static ctool_status_t cfront_parse_integer_suffix(cfront_context_t *context,
                                                  const ctool_c_pp_token_t *token, ctool_u32 index,
                                                  ctool_u32 diagnostic_code,
                                                  ctool_bool *unsigned_out,
                                                  ctool_u32 *long_count_out) {
    ctool_u32 count = token->spelling.size - index;
    const char *suffix = token->spelling.data + index;
    ctool_bool first_u =
        count != 0u && (suffix[0] == 'u' || suffix[0] == 'U') ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_bool last_u = count != 0u && (suffix[count - 1u] == 'u' || suffix[count - 1u] == 'U')
                            ? CTOOL_TRUE
                            : CTOOL_FALSE;
    *unsigned_out = CTOOL_FALSE;
    *long_count_out = 0u;
    if (count == 0u) {
        return CTOOL_OK;
    }
    if (count > 3u || (first_u == CTOOL_TRUE && last_u == CTOOL_TRUE && count != 1u)) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, token,
                                   "integer constant suffix is invalid");
    }
    if (first_u == CTOOL_TRUE || last_u == CTOOL_TRUE) {
        *unsigned_out = CTOOL_TRUE;
        if (first_u == CTOOL_TRUE) {
            suffix++;
        }
        count--;
    }
    if (count == 0u) {
        return CTOOL_OK;
    }
    if (count > 2u || (suffix[0] != 'l' && suffix[0] != 'L') ||
        (count == 2u && suffix[1] != suffix[0])) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, token,
                                   "integer constant suffix is invalid");
    }
    *long_count_out = count;
    return CTOOL_OK;
}

ctool_status_t cfront_parse_number_token(cfront_context_t *context,
                                                const ctool_c_pp_token_t *token,
                                                ctool_u32 diagnostic_code,
                                                cfront_integer_t *value_out,
                                                ctool_c_type_kind_t *type_kind_out) {
    ctool_string_t spelling = token->spelling;
    ctool_u32 base = 10u;
    ctool_u32 index = 0u;
    ctool_u64 value = 0ull;
    ctool_bool saw_digit = CTOOL_FALSE;
    ctool_bool has_unsigned_suffix;
    ctool_u32 long_count;
    ctool_status_t status;
    if (token->kind != CTOOL_C_PP_TOKEN_NUMBER) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, token,
                                   "integer constant expression requires an integer token");
    }
    if (spelling.size >= 2u && spelling.data[0] == '0' &&
        (spelling.data[1] == 'x' || spelling.data[1] == 'X')) {
        base = 16u;
        index = 2u;
    } else if (spelling.size >= 2u && spelling.data[0] == '0' &&
               (spelling.data[1] == 'b' || spelling.data[1] == 'B') &&
               context->request->gnu_extensions == CTOOL_TRUE) {
        base = 2u;
        index = 2u;
    } else if (spelling.size > 1u && spelling.data[0] == '0') {
        base = 8u;
        index = 1u;
        saw_digit = CTOOL_TRUE;
    }
    while (index < spelling.size) {
        ctool_u32 digit;
        if (ctool_c_digit_value(spelling.data[index], &digit) == CTOOL_FALSE || digit >= base) {
            break;
        }
        saw_digit = CTOOL_TRUE;
        if (value > (0xffffffffffffffffull - (ctool_u64)digit) / (ctool_u64)base) {
            return cfront_emit_failure(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW,
                                       token,
                                       "integer constant exceeds the frontend evaluation range");
        }
        value = value * (ctool_u64)base + (ctool_u64)digit;
        index++;
    }
    if (saw_digit == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, token,
                                   "integer constant has no digits");
    }
    status = cfront_parse_integer_suffix(context, token, index, diagnostic_code,
                                         &has_unsigned_suffix, &long_count);
    if (status != CTOOL_OK) {
        return status;
    }
    if (base == 10u && has_unsigned_suffix == CTOOL_FALSE) {
        if (value <= 0x7fffffffull && long_count <= 1u) {
            value_out->kind = CFRONT_INTEGER_SIGNED_32;
        } else if (value <= 0x7fffffffffffffffull) {
            value_out->kind = CFRONT_INTEGER_SIGNED_64;
        } else {
            return cfront_emit_failure(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW,
                                       token,
                                       "decimal integer constant has no representable target type");
        }
    } else if (has_unsigned_suffix == CTOOL_TRUE) {
        value_out->kind = value <= 0xffffffffull && long_count <= 1u ? CFRONT_INTEGER_UNSIGNED_32
                                                                     : CFRONT_INTEGER_UNSIGNED_64;
    } else if (long_count == 0u) {
        value_out->kind = value <= 0x7fffffffull
                              ? CFRONT_INTEGER_SIGNED_32
                              : (value <= 0xffffffffull ? CFRONT_INTEGER_UNSIGNED_32
                                                        : (value <= 0x7fffffffffffffffull
                                                               ? CFRONT_INTEGER_SIGNED_64
                                                               : CFRONT_INTEGER_UNSIGNED_64));
    } else if (long_count == 1u) {
        value_out->kind = value <= 0x7fffffffull
                              ? CFRONT_INTEGER_SIGNED_32
                              : (value <= 0xffffffffull ? CFRONT_INTEGER_UNSIGNED_32
                                                        : (value <= 0x7fffffffffffffffull
                                                               ? CFRONT_INTEGER_SIGNED_64
                                                               : CFRONT_INTEGER_UNSIGNED_64));
    } else {
        value_out->kind =
            value <= 0x7fffffffffffffffull ? CFRONT_INTEGER_SIGNED_64 : CFRONT_INTEGER_UNSIGNED_64;
    }
    value_out->bits = cfront_integer_normalize_bits(value, value_out->kind);
    if (type_kind_out != (ctool_c_type_kind_t *)0) {
        if (value_out->kind == CFRONT_INTEGER_SIGNED_64) {
            *type_kind_out = CTOOL_C_TYPE_SIGNED_LONG_LONG;
        } else if (value_out->kind == CFRONT_INTEGER_UNSIGNED_64) {
            *type_kind_out = CTOOL_C_TYPE_UNSIGNED_LONG_LONG;
        } else if (value_out->kind == CFRONT_INTEGER_UNSIGNED_32) {
            *type_kind_out =
                long_count == 1u ? CTOOL_C_TYPE_UNSIGNED_LONG : CTOOL_C_TYPE_UNSIGNED_INT;
        } else {
            *type_kind_out = long_count == 1u ? CTOOL_C_TYPE_SIGNED_LONG : CTOOL_C_TYPE_SIGNED_INT;
        }
    }
    return CTOOL_OK;
}

ctool_bool cfront_parenthesized_type_name_starts(const cfront_context_t *context) {
    const ctool_c_pp_token_t *after_open;
    if (cfront_peek_is(context, "(") == CTOOL_FALSE || context->position == CFRONT_U32_MAX) {
        return CTOOL_FALSE;
    }
    after_open = cfront_token(context, context->position + 1u);
    return cfront_starts_declaration_specifier(context, after_open);
}

static ctool_status_t
cfront_rewind_query_expressions(cfront_context_t *context, ctool_u32 expression_mark,
                                ctool_u32 child_mark, ctool_u32 initializer_mark,
                                ctool_u32 initializer_element_mark, ctool_arena_mark_t arena_mark,
                                const ctool_c_pp_token_t *operator_token, ctool_status_t status) {
    ctool_status_t initializer_element_status =
        cfront_vector_rewind(&context->initializer_elements, initializer_element_mark);
    ctool_status_t initializer_status =
        cfront_vector_rewind(&context->initializers, initializer_mark);
    ctool_status_t child_status = cfront_vector_rewind(&context->expression_children, child_mark);
    ctool_status_t expression_status = cfront_vector_rewind(&context->expressions, expression_mark);
    if (initializer_element_status != CTOOL_OK || initializer_status != CTOOL_OK ||
        child_status != CTOOL_OK || expression_status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   operator_token, "unevaluated expression scratch rewind failed");
    }
    if (status == CTOOL_OK &&
        ctool_arena_rewind(ctool_job_arena(context->job), arena_mark) != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   operator_token, "unevaluated expression arena rewind failed");
    }
    return status;
}

static ctool_status_t cfront_expression_alignment_now(cfront_context_t *context,
                                                      const cfront_expression_value_t *value,
                                                      const ctool_c_pp_token_t *operator_token,
                                                      ctool_u32 diagnostic_code,
                                                      ctool_u32 *alignment_out) {
    ctool_c_expression_t expression;
    ctool_c_type_layout_t layout;
    cfront_vector_t member_path;
    ctool_u32 binding_reference = CTOOL_C_AST_NONE;
    ctool_u32 member_alignment = 0u;
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    ctool_status_t status =
        cfront_vector_get(&context->expressions, value->expression, &expression);
    cfront_zero(&layout, (ctool_u32)sizeof(layout));
    cfront_zero(&member_path, (ctool_u32)sizeof(member_path));
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   operator_token, "alignment-query expression is unavailable");
    }
    if (expression.kind == CTOOL_C_EXPRESSION_IDENTIFIER) {
        binding_reference = expression.reference;
    }
    if (expression.kind == CTOOL_C_EXPRESSION_MEMBER) {
        status = cfront_vector_open(context, &member_path, (ctool_u32)sizeof(ctool_u32));
        if (status == CTOOL_OK) {
            status = cfront_vector_append(&member_path, &expression.reference, (ctool_u32 *)0);
        }
        if (status == CTOOL_OK) {
            status = cfront_layout_query_now(context, value->type, &member_path, operator_token,
                                             diagnostic_code,
                                             "alignment query requires a complete object type",
                                             &layout, (ctool_u32 *)0, &member_alignment);
        }
        cfront_vector_close(&member_path);
        if (status != CTOOL_OK) {
            return status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
                           status == CTOOL_ERR_NO_MEMORY
                       ? (ctool_job_diagnostic_count(context->job) == diagnostic_count
                              ? cfront_storage_failure(context, status)
                              : status)
                       : status;
        }
    } else {
        status = cfront_layout_query_now(context, value->type, (const cfront_vector_t *)0,
                                         operator_token, diagnostic_code,
                                         "alignment query requires a complete object type", &layout,
                                         (ctool_u32 *)0, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    *alignment_out = member_alignment != 0u ? member_alignment : layout.alignment;
    if (binding_reference < context->bindings.count) {
        ctool_c_binding_t binding;
        status = cfront_binding_get(context, binding_reference, &binding);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       operator_token, "aligned object binding is unavailable");
        }
        if (binding.minimum_alignment > *alignment_out) {
            *alignment_out = binding.minimum_alignment;
        }
    }
    return CTOOL_OK;
}

ctool_status_t cfront_parse_sizeof_query(cfront_context_t *context,
                                                const ctool_c_pp_token_t *operator_token,
                                                ctool_u32 diagnostic_code, ctool_u32 *size_out) {
    cfront_expression_value_t operand;
    ctool_c_type_layout_t layout;
    ctool_u32 expression_mark = cfront_vector_mark(&context->expressions);
    ctool_u32 child_mark = cfront_vector_mark(&context->expression_children);
    ctool_u32 initializer_mark = cfront_vector_mark(&context->initializers);
    ctool_u32 initializer_element_mark = cfront_vector_mark(&context->initializer_elements);
    ctool_arena_mark_t arena_mark = ctool_arena_mark(ctool_job_arena(context->job));
    ctool_u32 operand_type = CTOOL_C_TYPE_NONE;
    ctool_bool expression_operand = CTOOL_FALSE;
    ctool_status_t status = cfront_enter_syntax(context, operator_token);
    cfront_zero(&operand, (ctool_u32)sizeof(operand));
    cfront_zero(&layout, (ctool_u32)sizeof(layout));
    if (status != CTOOL_OK) {
        return status;
    }
    if (cfront_parenthesized_type_name_starts(context) == CTOOL_TRUE) {
        (void)cfront_advance(context);
        status = cfront_parse_type_name(context, &operand_type);
        if (status == CTOOL_OK) {
            status = cfront_expected(context, ")");
        }
    } else {
        expression_operand = CTOOL_TRUE;
        context->constant_evaluation_suppression_depth++;
        status = cfront_parse_body_unary(context, &operand);
        context->constant_evaluation_suppression_depth--;
        if (status == CTOOL_OK) {
            operand_type = operand.type;
        }
    }
    if (status == CTOOL_OK && expression_operand == CTOOL_TRUE &&
        operand.is_bit_field == CTOOL_TRUE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, operator_token,
                                     "sizeof cannot apply to a bit-field");
    }
    if (status == CTOOL_OK) {
        status = cfront_layout_query_now(
            context, operand_type, (const cfront_vector_t *)0, operator_token, diagnostic_code,
            "sizeof requires a complete object type", &layout, (ctool_u32 *)0, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        *size_out = layout.size;
    }
    status = cfront_rewind_query_expressions(context, expression_mark, child_mark, initializer_mark,
                                             initializer_element_mark, arena_mark, operator_token,
                                             status);
    cfront_leave_syntax(context);
    return status;
}

ctool_status_t cfront_parse_alignof_query(cfront_context_t *context,
                                                 const ctool_c_pp_token_t *operator_token,
                                                 ctool_u32 diagnostic_code,
                                                 ctool_u32 *alignment_out) {
    cfront_expression_value_t operand;
    ctool_c_type_layout_t layout;
    ctool_u32 expression_mark = cfront_vector_mark(&context->expressions);
    ctool_u32 child_mark = cfront_vector_mark(&context->expression_children);
    ctool_u32 initializer_mark = cfront_vector_mark(&context->initializers);
    ctool_u32 initializer_element_mark = cfront_vector_mark(&context->initializer_elements);
    ctool_arena_mark_t arena_mark = ctool_arena_mark(ctool_job_arena(context->job));
    ctool_u32 operand_type = CTOOL_C_TYPE_NONE;
    ctool_bool expression_operand = CTOOL_FALSE;
    ctool_bool standard = cfront_token_is(operator_token, "_Alignof") == CTOOL_TRUE;
    ctool_status_t status;
    cfront_zero(&operand, (ctool_u32)sizeof(operand));
    cfront_zero(&layout, (ctool_u32)sizeof(layout));
    if (standard == CTOOL_FALSE && context->request->gnu_extensions == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, diagnostic_code, operator_token,
                                   "GNU alignment queries require GNU extensions");
    }
    status = cfront_enter_syntax(context, operator_token);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cfront_parenthesized_type_name_starts(context) == CTOOL_TRUE) {
        (void)cfront_advance(context);
        status = cfront_parse_type_name(context, &operand_type);
        if (status == CTOOL_OK) {
            status = cfront_expected(context, ")");
        }
    } else if (standard == CTOOL_TRUE) {
        status =
            cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, cfront_peek(context),
                                "_Alignof requires a parenthesized type name");
    } else {
        expression_operand = CTOOL_TRUE;
        context->constant_evaluation_suppression_depth++;
        status = cfront_parse_body_unary(context, &operand);
        context->constant_evaluation_suppression_depth--;
        if (status == CTOOL_OK) {
            operand_type = operand.type;
        }
    }
    if (status == CTOOL_OK && expression_operand == CTOOL_TRUE &&
        operand.is_bit_field == CTOOL_TRUE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, operator_token,
                                     "alignment query cannot apply to a bit-field");
    }
    if (status == CTOOL_OK && expression_operand == CTOOL_TRUE) {
        status = cfront_expression_alignment_now(context, &operand, operator_token, diagnostic_code,
                                                 alignment_out);
    } else if (status == CTOOL_OK) {
        status = cfront_layout_query_now(context, operand_type, (const cfront_vector_t *)0,
                                         operator_token, diagnostic_code,
                                         "alignment query requires a complete object type", &layout,
                                         (ctool_u32 *)0, (ctool_u32 *)0);
        if (status == CTOOL_OK) {
            *alignment_out = layout.alignment;
        }
    }
    status = cfront_rewind_query_expressions(context, expression_mark, child_mark, initializer_mark,
                                             initializer_element_mark, arena_mark, operator_token,
                                             status);
    cfront_leave_syntax(context);
    return status;
}

ctool_status_t cfront_parse_offsetof_query(cfront_context_t *context,
                                                  const ctool_c_pp_token_t *builtin_token,
                                                  ctool_u32 diagnostic_code,
                                                  ctool_u32 *offset_out) {
    cfront_vector_t path;
    cfront_vector_t segment;
    ctool_c_type_layout_t record_layout;
    ctool_c_type_node_t root_node;
    ctool_c_record_member_t final_member;
    const ctool_c_pp_token_t *member_token = (const ctool_c_pp_token_t *)0;
    ctool_u32 root_type = CTOOL_C_TYPE_NONE;
    ctool_u32 current_type = CTOOL_C_TYPE_NONE;
    ctool_u32 root_base = CTOOL_C_TYPE_NONE;
    ctool_u32 root_qualifiers = 0u;
    ctool_bool have_final_member = CTOOL_FALSE;
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    ctool_status_t status;
    cfront_zero(&path, (ctool_u32)sizeof(path));
    cfront_zero(&segment, (ctool_u32)sizeof(segment));
    cfront_zero(&record_layout, (ctool_u32)sizeof(record_layout));
    cfront_zero(&root_node, (ctool_u32)sizeof(root_node));
    cfront_zero(&final_member, (ctool_u32)sizeof(final_member));
    status = cfront_enter_syntax(context, builtin_token);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_expected(context, "(");
    if (status == CTOOL_OK) {
        status = cfront_parse_type_name(context, &root_type);
    }
    if (status == CTOOL_OK) {
        status =
            cfront_underlying_type(context, root_type, &root_base, &root_qualifiers, &root_node);
        (void)root_base;
        (void)root_qualifiers;
        if (status != CTOOL_OK) {
            status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                         builtin_token, "offsetof record type is unavailable");
        } else if (root_node.kind != CTOOL_C_TYPE_RECORD ||
                   root_node.record_complete == CTOOL_FALSE) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, builtin_token,
                                         "offsetof requires a complete record or union type");
        }
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ",");
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_open(context, &path, (ctool_u32)sizeof(ctool_u32));
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_open(context, &segment, (ctool_u32)sizeof(ctool_u32));
    }
    current_type = root_type;
    while (status == CTOOL_OK) {
        ctool_u32 index;
        ctool_u32 member_index = CTOOL_C_AST_NONE;
        member_token = cfront_peek(context);
        if (member_token == (const ctool_c_pp_token_t *)0 ||
            member_token->kind != CTOOL_C_PP_TOKEN_IDENTIFIER) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, member_token,
                                         "offsetof member designator requires an identifier");
            break;
        }
        status = cfront_vector_rewind(&segment, 0u);
        if (status == CTOOL_OK) {
            status = cfront_resolve_member_path(context, current_type, member_token->spelling,
                                                member_token, &segment);
        }
        for (index = 0u; status == CTOOL_OK && index < segment.count; index++) {
            status = cfront_vector_get(&segment, index, &member_index);
            if (status == CTOOL_OK) {
                status = cfront_vector_append(&path, &member_index, (ctool_u32 *)0);
            }
        }
        if (status == CTOOL_OK && member_index != CTOOL_C_AST_NONE) {
            status = cfront_vector_get(&context->members, member_index, &final_member);
            if (status == CTOOL_OK) {
                current_type = final_member.type;
                have_final_member = CTOOL_TRUE;
            }
        }
        if (status != CTOOL_OK) {
            break;
        }
        (void)cfront_advance(context);
        if (cfront_peek_is(context, ".") == CTOOL_TRUE) {
            (void)cfront_advance(context);
            continue;
        }
        if (cfront_peek_is(context, "[") == CTOOL_TRUE) {
            status = cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, diagnostic_code, cfront_peek(context),
                "offsetof array designators are outside this expression slice");
        } else if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
            status =
                cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, cfront_peek(context),
                                    "builtin offsetof member designator is invalid");
        }
        break;
    }
    if (status == CTOOL_OK && have_final_member == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, member_token,
                                     "offsetof requires a member designator");
    }
    if (status == CTOOL_OK && final_member.is_bit_field == CTOOL_TRUE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, member_token,
                                     "offsetof cannot apply to a bit-field");
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ")");
    }
    if (status == CTOOL_OK) {
        status = cfront_layout_query_now(context, root_type, &path, builtin_token, diagnostic_code,
                                         "offsetof requires a complete record or union",
                                         &record_layout, offset_out, (ctool_u32 *)0);
    }
    cfront_vector_close(&segment);
    cfront_vector_close(&path);
    cfront_leave_syntax(context);
    if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
        status == CTOOL_ERR_NO_MEMORY) {
        return ctool_job_diagnostic_count(context->job) == diagnostic_count
                   ? cfront_storage_failure(context, status)
                   : status;
    }
    return status;
}

static ctool_status_t cfront_enumerator_constant(cfront_context_t *context,
                                                 const ctool_c_pp_token_t *token, ctool_u32 type,
                                                 ctool_u64 bits, cfront_integer_t *value_out) {
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_c_type_node_t node;
    ctool_status_t status;
    value_out->bits = bits;
    status = cfront_underlying_type(context, type, &base, &qualifiers, &node);
    (void)base;
    (void)qualifiers;
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "enumerator type is unavailable");
    }
    if (node.kind == CTOOL_C_TYPE_SIGNED_LONG_LONG) {
        value_out->kind = CFRONT_INTEGER_SIGNED_64;
    } else if (node.kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG) {
        value_out->kind = CFRONT_INTEGER_UNSIGNED_64;
    } else if (node.kind == CTOOL_C_TYPE_UNSIGNED_INT || node.kind == CTOOL_C_TYPE_UNSIGNED_LONG) {
        value_out->kind = CFRONT_INTEGER_UNSIGNED_32;
    } else if (node.kind == CTOOL_C_TYPE_SIGNED_INT || node.kind == CTOOL_C_TYPE_SIGNED_LONG) {
        value_out->kind = CFRONT_INTEGER_SIGNED_32;
    } else {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "enumerator binding has a non-integer declared type");
    }
    value_out->bits = cfront_integer_normalize_bits(value_out->bits, value_out->kind);
    return CTOOL_OK;
}

static ctool_status_t
cfront_static_const_integer_initializer(cfront_context_t *context, const ctool_c_pp_token_t *token,
                                        ctool_u32 type, ctool_u32 initializer_index,
                                        cfront_integer_t *value_out, ctool_bool *matched_out) {
    ctool_c_initializer_t initializer;
    ctool_c_type_node_t node;
    cfront_integer_type_t integer;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_status_t status;
    *matched_out = CTOOL_FALSE;
    if (initializer_index == CTOOL_C_AST_NONE || initializer_index >= context->initializers.count) {
        return CTOOL_OK;
    }
    status = cfront_underlying_type(context, type, &base, &qualifiers, &node);
    (void)base;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    qualifiers |= node.qualifiers;
    if ((qualifiers & CTOOL_C_QUAL_CONST) == 0u || (qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u) {
        return CTOOL_OK;
    }
    status = cfront_integer_type(context, type, &integer, &is_integer);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (is_integer == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    status = cfront_vector_get(&context->initializers, initializer_index, &initializer);
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "static constant initializer metadata is unavailable");
    }
    if (initializer.kind != CTOOL_C_INITIALIZER_INTEGER || initializer.type != type) {
        return CTOOL_OK;
    }
    value_out->kind = cfront_static_integer_kind(&integer);
    value_out->bits = cfront_integer_normalize_bits(initializer.integer_bits, value_out->kind);
    *value_out = cfront_integer_convert_to_type(*value_out, &integer);
    *matched_out = CTOOL_TRUE;
    return CTOOL_OK;
}

static ctool_status_t cfront_file_static_const_integer(cfront_context_t *context,
                                                       const ctool_c_pp_token_t *token,
                                                       ctool_u32 binding_index,
                                                       cfront_integer_t *value_out,
                                                       ctool_bool *matched_out) {
    ctool_u32 index;
    *matched_out = CTOOL_FALSE;
    for (index = context->object_definitions.count; index != 0u; index--) {
        cfront_object_definition_t definition;
        ctool_status_t status =
            cfront_vector_get(&context->object_definitions, index - 1u, &definition);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       token, "static constant definition metadata is unavailable");
        }
        if (definition.definition.binding == binding_index &&
            definition.definition.kind == CTOOL_C_OBJECT_DEFINITION_EXPLICIT) {
            return cfront_static_const_integer_initializer(
                context, token, definition.definition.declared_type,
                definition.definition.initializer, value_out, matched_out);
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_parse_constant_primary(cfront_context_t *context,
                                                    cfront_integer_t *value_out) {
    const ctool_c_pp_token_t *token = cfront_peek(context);
    ctool_c_binding_t binding;
    ctool_c_block_binding_t block_binding;
    ctool_u32 parameter;
    ctool_u32 parameter_type;
    ctool_status_t status;
    if (token == (const ctool_c_pp_token_t *)0) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                                   token, "integer constant expression is incomplete");
    }
    if (cfront_token_is(token, "(") == CTOOL_TRUE) {
        status = cfront_enter_syntax(context, token);
        if (status != CTOOL_OK) {
            return status;
        }
        (void)cfront_advance(context);
        status = cfront_parse_constant_conditional(context, value_out);
        if (status == CTOOL_OK) {
            status = cfront_expected(context, ")");
        }
        cfront_leave_syntax(context);
        return status;
    }
    if (token->kind == CTOOL_C_PP_TOKEN_NUMBER) {
        if (context->static_initializer_depth != 0u &&
            cfront_body_floating_constant(token->spelling) == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                       CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, token,
                                       "floating arithmetic static initialization is outside this "
                                       "constant-data slice");
        }
        (void)cfront_advance(context);
        return cfront_parse_number_token(context, token, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                                         value_out, (ctool_c_type_kind_t *)0);
    }
    if (token->kind == CTOOL_C_PP_TOKEN_CHARACTER) {
        ctool_u32 value = 0u;
        status = cfront_decode_character_constant(context, token,
                                                  CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, &value);
        if (status == CTOOL_OK) {
            (void)cfront_advance(context);
            value_out->kind = CFRONT_INTEGER_SIGNED_32;
            value_out->bits = cfront_integer_normalize_bits((ctool_u64)value, value_out->kind);
        }
        return status;
    }
    if (token->kind == CTOOL_C_PP_TOKEN_IDENTIFIER) {
        ctool_bool matched = CTOOL_FALSE;
        ctool_u32 binding_index = CTOOL_C_AST_NONE;
        if (cfront_find_active_block_binding(context, token->spelling, &block_binding,
                                             &binding_index) == CTOOL_TRUE) {
            if (block_binding.kind == CTOOL_C_BINDING_ENUMERATOR) {
                (void)cfront_advance(context);
                return cfront_enumerator_constant(context, token, block_binding.type,
                                                  block_binding.integer_bits, value_out);
            }
            if (context->static_initializer_depth != 0u &&
                block_binding.kind == CTOOL_C_BINDING_OBJECT &&
                block_binding.storage == CTOOL_C_STORAGE_STATIC) {
                status = cfront_static_const_integer_initializer(context, token, block_binding.type,
                                                                 block_binding.initializer,
                                                                 value_out, &matched);
                if (status != CTOOL_OK || matched == CTOOL_TRUE) {
                    if (status == CTOOL_OK) {
                        (void)cfront_advance(context);
                    }
                    return status;
                }
            }
        } else if (cfront_find_active_parameter(context, token->spelling, &parameter,
                                                &parameter_type) == CTOOL_FALSE &&
                   cfront_find_binding(context, token->spelling, &binding) == CTOOL_TRUE) {
            if (binding.kind == CTOOL_C_BINDING_ENUMERATOR) {
                (void)cfront_advance(context);
                return cfront_enumerator_constant(context, token, binding.type,
                                                  binding.integer_bits, value_out);
            }
            if (context->static_initializer_depth != 0u && binding.kind == CTOOL_C_BINDING_OBJECT &&
                cfront_find_file_binding_index(context, token->spelling, &binding,
                                               &binding_index) == CTOOL_TRUE) {
                status = cfront_file_static_const_integer(context, token, binding_index, value_out,
                                                          &matched);
                if (status != CTOOL_OK || matched == CTOOL_TRUE) {
                    if (status == CTOOL_OK) {
                        (void)cfront_advance(context);
                    }
                    return status;
                }
            }
        }
    }
    return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                               token, "integer constant expression operand is unsupported");
}

static ctool_status_t cfront_parse_constant_unary(cfront_context_t *context,
                                                  cfront_integer_t *value_out) {
    if (cfront_parenthesized_type_name_starts(context) == CTOOL_TRUE) {
        const ctool_c_pp_token_t *cast_token = cfront_peek(context);
        cfront_integer_type_t target_integer;
        ctool_u32 target_type = CTOOL_C_TYPE_NONE;
        ctool_bool target_is_integer = CTOOL_FALSE;
        ctool_status_t status = cfront_enter_syntax(context, cast_token);
        if (status != CTOOL_OK) {
            return status;
        }
        (void)cfront_advance(context);
        status = cfront_parse_type_name(context, &target_type);
        if (status == CTOOL_OK) {
            status = cfront_expected(context, ")");
        }
        if (status == CTOOL_OK) {
            status = cfront_integer_type(context, target_type, &target_integer, &target_is_integer);
        }
        if (status == CTOOL_OK && target_is_integer == CTOOL_FALSE) {
            status = cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, cast_token,
                "integer constant expression cast requires an integer target");
        }
        if (status == CTOOL_OK && cfront_peek(context) != (const ctool_c_pp_token_t *)0 &&
            cfront_peek(context)->kind == CTOOL_C_PP_TOKEN_NUMBER &&
            cfront_body_floating_constant(cfront_peek(context)->spelling) == CTOOL_TRUE) {
            status = cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                cfront_peek(context),
                "floating-to-integer casts are outside this constant-expression "
                "slice");
        }
        if (status == CTOOL_OK) {
            status = cfront_parse_constant_unary(context, value_out);
        }
        if (status == CTOOL_OK) {
            *value_out = cfront_integer_convert_to_type(*value_out, &target_integer);
        }
        cfront_leave_syntax(context);
        return status;
    }
    if (cfront_peek_is(context, "!") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *operator_token = cfront_peek(context);
        ctool_status_t status = cfront_enter_syntax(context, operator_token);
        if (status != CTOOL_OK) {
            return status;
        }
        (void)cfront_advance(context);
        status = cfront_parse_constant_unary(context, value_out);
        if (status == CTOOL_OK) {
            value_out->bits = value_out->bits == 0ull ? 1ull : 0ull;
            value_out->kind = CFRONT_INTEGER_SIGNED_32;
        }
        cfront_leave_syntax(context);
        return status;
    }
    if (cfront_peek_is(context, "sizeof") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *operator_token = cfront_advance(context);
        ctool_u32 size = 0u;
        ctool_status_t status = cfront_parse_sizeof_query(
            context, operator_token, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, &size);
        if (status == CTOOL_OK) {
            value_out->bits = size;
            value_out->kind = CFRONT_INTEGER_UNSIGNED_32;
        }
        return status;
    }
    if (cfront_peek_is(context, "_Alignof") == CTOOL_TRUE ||
        cfront_peek_is(context, "__alignof") == CTOOL_TRUE ||
        cfront_peek_is(context, "__alignof__") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *operator_token = cfront_advance(context);
        ctool_u32 alignment = 0u;
        ctool_status_t status = cfront_parse_alignof_query(
            context, operator_token, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, &alignment);
        if (status == CTOOL_OK) {
            value_out->bits = alignment;
            value_out->kind = CFRONT_INTEGER_UNSIGNED_32;
        }
        return status;
    }
    if (cfront_peek_is(context, "__builtin_offsetof") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *builtin_token = cfront_advance(context);
        ctool_u32 offset = 0u;
        ctool_status_t status = cfront_parse_offsetof_query(
            context, builtin_token, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, &offset);
        if (status == CTOOL_OK) {
            value_out->bits = offset;
            value_out->kind = CFRONT_INTEGER_UNSIGNED_32;
        }
        return status;
    }
    if (cfront_peek_is(context, "+") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *operator_token = cfront_peek(context);
        ctool_status_t status = cfront_enter_syntax(context, operator_token);
        if (status != CTOOL_OK) {
            return status;
        }
        (void)cfront_advance(context);
        status = cfront_parse_constant_unary(context, value_out);
        cfront_leave_syntax(context);
        return status;
    }
    if (cfront_peek_is(context, "-") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *operator_token = cfront_peek(context);
        ctool_status_t status = cfront_enter_syntax(context, operator_token);
        if (status != CTOOL_OK) {
            return status;
        }
        (void)cfront_advance(context);
        status = cfront_parse_constant_unary(context, value_out);
        if (status == CTOOL_OK) {
            if (cfront_integer_unsigned(value_out->kind) == CTOOL_FALSE &&
                cfront_integer_magnitude(value_out) == (cfront_integer_width(value_out->kind) == 32u
                                                            ? 0x80000000ull
                                                            : 0x8000000000000000ull) &&
                context->constant_evaluation_suppression_depth == 0u) {
                status = cfront_integer_overflow(context, operator_token);
            } else {
                value_out->bits =
                    cfront_integer_normalize_bits(0ull - value_out->bits, value_out->kind);
            }
        }
        cfront_leave_syntax(context);
        return status;
    }
    if (cfront_peek_is(context, "~") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *operator_token = cfront_peek(context);
        ctool_status_t status = cfront_enter_syntax(context, operator_token);
        if (status != CTOOL_OK) {
            return status;
        }
        (void)cfront_advance(context);
        status = cfront_parse_constant_unary(context, value_out);
        if (status == CTOOL_OK) {
            value_out->bits = cfront_integer_normalize_bits(~value_out->bits, value_out->kind);
        }
        cfront_leave_syntax(context);
        return status;
    }
    return cfront_parse_constant_primary(context, value_out);
}

static ctool_status_t cfront_parse_constant_multiply(cfront_context_t *context,
                                                     cfront_integer_t *value_out) {
    value_out->bits = 0ull;
    value_out->kind = CFRONT_INTEGER_SIGNED_32;
    ctool_status_t status = cfront_parse_constant_unary(context, value_out);
    while (status == CTOOL_OK && (cfront_peek_is(context, "*") == CTOOL_TRUE ||
                                  cfront_peek_is(context, "/") == CTOOL_TRUE ||
                                  cfront_peek_is(context, "%") == CTOOL_TRUE)) {
        const ctool_c_pp_token_t *operator_token = cfront_advance(context);
        cfront_integer_t right = {0ull, CFRONT_INTEGER_SIGNED_32};
        status = cfront_parse_constant_unary(context, &right);
        if (status != CTOOL_OK) {
            break;
        }
        {
            cfront_integer_kind_t kind = cfront_integer_usual_kind(value_out->kind, right.kind);
            cfront_integer_t left = cfront_integer_convert(*value_out, kind);
            right = cfront_integer_convert(right, kind);
            value_out->kind = kind;
            if (cfront_token_is(operator_token, "*") == CTOOL_TRUE) {
                if (cfront_integer_unsigned(kind) == CTOOL_TRUE) {
                    value_out->bits = cfront_integer_normalize_bits(left.bits * right.bits, kind);
                } else {
                    ctool_bool negative =
                        cfront_integer_negative(&left) != cfront_integer_negative(&right)
                            ? CTOOL_TRUE
                            : CTOOL_FALSE;
                    ctool_u64 left_magnitude = cfront_integer_magnitude(&left);
                    ctool_u64 right_magnitude = cfront_integer_magnitude(&right);
                    ctool_u64 limit =
                        negative == CTOOL_TRUE
                            ? (cfront_integer_width(kind) == 32u ? 0x80000000ull
                                                                 : 0x8000000000000000ull)
                            : (cfront_integer_width(kind) == 32u ? 0x7fffffffull
                                                                 : 0x7fffffffffffffffull);
                    if (left_magnitude != 0ull && right_magnitude > limit / left_magnitude &&
                        context->constant_evaluation_suppression_depth == 0u) {
                        return cfront_integer_overflow(context, operator_token);
                    }
                    value_out->bits = left_magnitude * right_magnitude;
                    if (negative == CTOOL_TRUE) {
                        value_out->bits = 0ull - value_out->bits;
                    }
                    value_out->bits = cfront_integer_normalize_bits(value_out->bits, kind);
                }
            } else {
                ctool_u64 divisor = cfront_integer_magnitude(&right);
                if (divisor == 0ull) {
                    if (context->constant_evaluation_suppression_depth == 0u) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                            operator_token, "integer constant expression divides by zero");
                    }
                    value_out->bits = 0ull;
                } else if (cfront_integer_unsigned(kind) == CTOOL_TRUE) {
                    value_out->bits = cfront_token_is(operator_token, "/") == CTOOL_TRUE
                                          ? left.bits / right.bits
                                          : left.bits % right.bits;
                } else {
                    ctool_u64 dividend = cfront_integer_magnitude(&left);
                    if (cfront_integer_negative(&left) == CTOOL_TRUE &&
                        cfront_integer_negative(&right) == CTOOL_TRUE &&
                        dividend == (cfront_integer_width(kind) == 32u ? 0x80000000ull
                                                                       : 0x8000000000000000ull) &&
                        divisor == 1ull && context->constant_evaluation_suppression_depth == 0u) {
                        return cfront_integer_overflow(context, operator_token);
                    }
                    if (cfront_token_is(operator_token, "/") == CTOOL_TRUE) {
                        ctool_bool negative =
                            cfront_integer_negative(&left) != cfront_integer_negative(&right)
                                ? CTOOL_TRUE
                                : CTOOL_FALSE;
                        ctool_u64 quotient = dividend / divisor;
                        ctool_u64 limit =
                            negative == CTOOL_TRUE
                                ? (cfront_integer_width(kind) == 32u ? 0x80000000ull
                                                                     : 0x8000000000000000ull)
                                : (cfront_integer_width(kind) == 32u ? 0x7fffffffull
                                                                     : 0x7fffffffffffffffull);
                        if (quotient > limit &&
                            context->constant_evaluation_suppression_depth == 0u) {
                            return cfront_integer_overflow(context, operator_token);
                        }
                        value_out->bits = negative == CTOOL_TRUE ? 0ull - quotient : quotient;
                    } else {
                        ctool_u64 remainder = dividend % divisor;
                        value_out->bits = cfront_integer_negative(&left) == CTOOL_TRUE
                                              ? 0ull - remainder
                                              : remainder;
                    }
                    value_out->bits = cfront_integer_normalize_bits(value_out->bits, kind);
                }
            }
        }
    }
    return status;
}

static ctool_status_t cfront_parse_constant_add(cfront_context_t *context,
                                                cfront_integer_t *value_out) {
    value_out->bits = 0ull;
    value_out->kind = CFRONT_INTEGER_SIGNED_32;
    ctool_status_t status = cfront_parse_constant_multiply(context, value_out);
    while (status == CTOOL_OK && (cfront_peek_is(context, "+") == CTOOL_TRUE ||
                                  cfront_peek_is(context, "-") == CTOOL_TRUE)) {
        const ctool_c_pp_token_t *operator_token = cfront_advance(context);
        ctool_bool subtract = cfront_token_is(operator_token, "-");
        cfront_integer_t right = {0ull, CFRONT_INTEGER_SIGNED_32};
        status = cfront_parse_constant_multiply(context, &right);
        if (status == CTOOL_OK) {
            cfront_integer_kind_t kind = cfront_integer_usual_kind(value_out->kind, right.kind);
            cfront_integer_t left = cfront_integer_convert(*value_out, kind);
            cfront_integer_t converted_right = cfront_integer_convert(right, kind);
            ctool_u64 bits = subtract == CTOOL_TRUE ? left.bits - converted_right.bits
                                                    : left.bits + converted_right.bits;
            bits = cfront_integer_normalize_bits(bits, kind);
            if (cfront_integer_unsigned(kind) == CTOOL_FALSE) {
                cfront_integer_t result = {bits, kind};
                ctool_bool left_negative = cfront_integer_negative(&left);
                ctool_bool right_negative = cfront_integer_negative(&converted_right);
                ctool_bool result_negative = cfront_integer_negative(&result);
                if ((subtract == CTOOL_FALSE && left_negative == right_negative &&
                     result_negative != left_negative) ||
                    (subtract == CTOOL_TRUE && left_negative != right_negative &&
                     result_negative != left_negative)) {
                    if (context->constant_evaluation_suppression_depth == 0u) {
                        return cfront_integer_overflow(context, operator_token);
                    }
                }
            }
            value_out->kind = kind;
            value_out->bits = bits;
        }
    }
    return status;
}

static ctool_status_t cfront_parse_constant_shift(cfront_context_t *context,
                                                  cfront_integer_t *value_out) {
    value_out->bits = 0ull;
    value_out->kind = CFRONT_INTEGER_SIGNED_32;
    ctool_status_t status = cfront_parse_constant_add(context, value_out);
    while (status == CTOOL_OK && (cfront_peek_is(context, "<<") == CTOOL_TRUE ||
                                  cfront_peek_is(context, ">>") == CTOOL_TRUE)) {
        ctool_bool left = cfront_peek_is(context, "<<");
        const ctool_c_pp_token_t *operator_token = cfront_advance(context);
        cfront_integer_t right = {0ull, CFRONT_INTEGER_SIGNED_32};
        status = cfront_parse_constant_add(context, &right);
        if (status != CTOOL_OK) {
            break;
        }
        if (cfront_integer_negative(&right) == CTOOL_TRUE ||
            right.bits >= (ctool_u64)cfront_integer_width(value_out->kind)) {
            if (context->constant_evaluation_suppression_depth == 0u) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                    operator_token,
                    "integer constant shift count is outside the left operand width");
            }
            value_out->bits = 0ull;
            continue;
        }
        if (left == CTOOL_TRUE) {
            ctool_u32 count = (ctool_u32)right.bits;
            if (cfront_integer_unsigned(value_out->kind) == CTOOL_FALSE) {
                ctool_u64 maximum = cfront_integer_width(value_out->kind) == 32u
                                        ? 0x7fffffffull
                                        : 0x7fffffffffffffffull;
                if (cfront_integer_negative(value_out) == CTOOL_TRUE) {
                    if (context->constant_evaluation_suppression_depth == 0u) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                            operator_token,
                            "signed left shift requires a nonnegative left operand");
                    }
                    value_out->bits = 0ull;
                    continue;
                }
                if (value_out->bits > (maximum >> count) &&
                    context->constant_evaluation_suppression_depth == 0u) {
                    return cfront_integer_overflow(context, operator_token);
                }
            }
            value_out->bits =
                cfront_integer_normalize_bits(value_out->bits << count, value_out->kind);
        } else if (cfront_integer_negative(value_out) == CTOOL_TRUE) {
            ctool_u32 count = (ctool_u32)right.bits;
            if (count != 0u) {
                ctool_u64 mask = cfront_integer_mask(value_out->kind);
                ctool_u64 low = value_out->bits & mask;
                value_out->bits = cfront_integer_normalize_bits(
                    (low >> count) | (mask ^ (mask >> count)), value_out->kind);
            }
        } else {
            value_out->bits >>= (ctool_u32)right.bits;
        }
    }
    return status;
}

static ctool_bool cfront_integer_less_than(cfront_integer_t left, cfront_integer_t right) {
    if (cfront_integer_unsigned(left.kind) == CTOOL_TRUE) {
        return left.bits < right.bits ? CTOOL_TRUE : CTOOL_FALSE;
    }
    {
        ctool_bool left_negative = cfront_integer_negative(&left);
        ctool_bool right_negative = cfront_integer_negative(&right);
        if (left_negative != right_negative) {
            return left_negative;
        }
        if (left_negative == CTOOL_TRUE) {
            return cfront_integer_magnitude(&left) > cfront_integer_magnitude(&right) ? CTOOL_TRUE
                                                                                      : CTOOL_FALSE;
        }
    }
    return left.bits < right.bits ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_status_t cfront_parse_constant_relational(cfront_context_t *context,
                                                       cfront_integer_t *value_out) {
    ctool_status_t status = cfront_parse_constant_shift(context, value_out);
    while (status == CTOOL_OK && (cfront_peek_is(context, "<") == CTOOL_TRUE ||
                                  cfront_peek_is(context, ">") == CTOOL_TRUE ||
                                  cfront_peek_is(context, "<=") == CTOOL_TRUE ||
                                  cfront_peek_is(context, ">=") == CTOOL_TRUE)) {
        const ctool_c_pp_token_t *operator_token = cfront_advance(context);
        cfront_integer_t right = {0ull, CFRONT_INTEGER_SIGNED_32};
        cfront_integer_kind_t kind;
        cfront_integer_t left;
        ctool_bool result;
        status = cfront_parse_constant_shift(context, &right);
        if (status != CTOOL_OK) {
            break;
        }
        kind = cfront_integer_usual_kind(value_out->kind, right.kind);
        left = cfront_integer_convert(*value_out, kind);
        right = cfront_integer_convert(right, kind);
        if (cfront_token_is(operator_token, "<") == CTOOL_TRUE) {
            result = cfront_integer_less_than(left, right);
        } else if (cfront_token_is(operator_token, ">") == CTOOL_TRUE) {
            result = cfront_integer_less_than(right, left);
        } else if (cfront_token_is(operator_token, "<=") == CTOOL_TRUE) {
            result = cfront_integer_less_than(right, left) == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
        } else {
            result = cfront_integer_less_than(left, right) == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
        }
        value_out->bits = result == CTOOL_TRUE ? 1ull : 0ull;
        value_out->kind = CFRONT_INTEGER_SIGNED_32;
    }
    return status;
}

static ctool_status_t cfront_parse_constant_equality(cfront_context_t *context,
                                                     cfront_integer_t *value_out) {
    ctool_status_t status = cfront_parse_constant_relational(context, value_out);
    while (status == CTOOL_OK && (cfront_peek_is(context, "==") == CTOOL_TRUE ||
                                  cfront_peek_is(context, "!=") == CTOOL_TRUE)) {
        ctool_bool equal = cfront_peek_is(context, "==");
        cfront_integer_t right = {0ull, CFRONT_INTEGER_SIGNED_32};
        cfront_integer_kind_t kind;
        cfront_integer_t left;
        (void)cfront_advance(context);
        status = cfront_parse_constant_relational(context, &right);
        if (status != CTOOL_OK) {
            break;
        }
        kind = cfront_integer_usual_kind(value_out->kind, right.kind);
        left = cfront_integer_convert(*value_out, kind);
        right = cfront_integer_convert(right, kind);
        value_out->bits = (left.bits == right.bits) == (equal == CTOOL_TRUE) ? 1ull : 0ull;
        value_out->kind = CFRONT_INTEGER_SIGNED_32;
    }
    return status;
}

static ctool_status_t cfront_parse_constant_and(cfront_context_t *context,
                                                cfront_integer_t *value_out) {
    value_out->bits = 0ull;
    value_out->kind = CFRONT_INTEGER_SIGNED_32;
    ctool_status_t status = cfront_parse_constant_equality(context, value_out);
    while (status == CTOOL_OK && cfront_peek_is(context, "&") == CTOOL_TRUE) {
        cfront_integer_t right = {0ull, CFRONT_INTEGER_SIGNED_32};
        (void)cfront_advance(context);
        status = cfront_parse_constant_equality(context, &right);
        if (status == CTOOL_OK) {
            cfront_integer_kind_t kind = cfront_integer_usual_kind(value_out->kind, right.kind);
            cfront_integer_t left = cfront_integer_convert(*value_out, kind);
            right = cfront_integer_convert(right, kind);
            value_out->kind = kind;
            value_out->bits = cfront_integer_normalize_bits(left.bits & right.bits, kind);
        }
    }
    return status;
}

static ctool_status_t cfront_parse_constant_xor(cfront_context_t *context,
                                                cfront_integer_t *value_out) {
    value_out->bits = 0ull;
    value_out->kind = CFRONT_INTEGER_SIGNED_32;
    ctool_status_t status = cfront_parse_constant_and(context, value_out);
    while (status == CTOOL_OK && cfront_peek_is(context, "^") == CTOOL_TRUE) {
        cfront_integer_t right = {0ull, CFRONT_INTEGER_SIGNED_32};
        (void)cfront_advance(context);
        status = cfront_parse_constant_and(context, &right);
        if (status == CTOOL_OK) {
            cfront_integer_kind_t kind = cfront_integer_usual_kind(value_out->kind, right.kind);
            cfront_integer_t left = cfront_integer_convert(*value_out, kind);
            right = cfront_integer_convert(right, kind);
            value_out->kind = kind;
            value_out->bits = cfront_integer_normalize_bits(left.bits ^ right.bits, kind);
        }
    }
    return status;
}

static ctool_status_t cfront_parse_constant_bitwise_or(cfront_context_t *context,
                                                       cfront_integer_t *value_out) {
    value_out->bits = 0ull;
    value_out->kind = CFRONT_INTEGER_SIGNED_32;
    ctool_status_t status = cfront_parse_constant_xor(context, value_out);
    while (status == CTOOL_OK && cfront_peek_is(context, "|") == CTOOL_TRUE) {
        cfront_integer_t right = {0ull, CFRONT_INTEGER_SIGNED_32};
        (void)cfront_advance(context);
        status = cfront_parse_constant_xor(context, &right);
        if (status == CTOOL_OK) {
            cfront_integer_kind_t kind = cfront_integer_usual_kind(value_out->kind, right.kind);
            cfront_integer_t left = cfront_integer_convert(*value_out, kind);
            right = cfront_integer_convert(right, kind);
            value_out->kind = kind;
            value_out->bits = cfront_integer_normalize_bits(left.bits | right.bits, kind);
        }
    }
    return status;
}

static ctool_status_t cfront_parse_constant_logical_and(cfront_context_t *context,
                                                        cfront_integer_t *value_out) {
    ctool_status_t status = cfront_parse_constant_bitwise_or(context, value_out);
    while (status == CTOOL_OK && cfront_peek_is(context, "&&") == CTOOL_TRUE) {
        cfront_integer_t right = {0ull, CFRONT_INTEGER_SIGNED_32};
        ctool_bool suppress_right =
            context->constant_evaluation_suppression_depth != 0u || value_out->bits == 0ull
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        (void)cfront_advance(context);
        if (suppress_right == CTOOL_TRUE) {
            context->constant_evaluation_suppression_depth++;
        }
        status = cfront_parse_constant_bitwise_or(context, &right);
        if (suppress_right == CTOOL_TRUE) {
            context->constant_evaluation_suppression_depth--;
        }
        if (status == CTOOL_OK) {
            value_out->bits = value_out->bits != 0ull && right.bits != 0ull ? 1ull : 0ull;
            value_out->kind = CFRONT_INTEGER_SIGNED_32;
        }
    }
    return status;
}

static ctool_status_t cfront_parse_constant_logical_or(cfront_context_t *context,
                                                       cfront_integer_t *value_out) {
    ctool_status_t status = cfront_parse_constant_logical_and(context, value_out);
    while (status == CTOOL_OK && cfront_peek_is(context, "||") == CTOOL_TRUE) {
        cfront_integer_t right = {0ull, CFRONT_INTEGER_SIGNED_32};
        ctool_bool suppress_right =
            context->constant_evaluation_suppression_depth != 0u || value_out->bits != 0ull
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        (void)cfront_advance(context);
        if (suppress_right == CTOOL_TRUE) {
            context->constant_evaluation_suppression_depth++;
        }
        status = cfront_parse_constant_logical_and(context, &right);
        if (suppress_right == CTOOL_TRUE) {
            context->constant_evaluation_suppression_depth--;
        }
        if (status == CTOOL_OK) {
            value_out->bits = value_out->bits != 0ull || right.bits != 0ull ? 1ull : 0ull;
            value_out->kind = CFRONT_INTEGER_SIGNED_32;
        }
    }
    return status;
}

ctool_status_t cfront_parse_constant_conditional(cfront_context_t *context,
                                                        cfront_integer_t *value_out) {
    ctool_status_t status = cfront_parse_constant_logical_or(context, value_out);
    if (status == CTOOL_OK && cfront_peek_is(context, "?") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *operator_token = cfront_advance(context);
        cfront_integer_t condition = *value_out;
        cfront_integer_t when_nonzero = {0ull, CFRONT_INTEGER_SIGNED_32};
        cfront_integer_t when_zero = {0ull, CFRONT_INTEGER_SIGNED_32};
        cfront_integer_kind_t result_kind;
        ctool_bool suppress_nonzero =
            context->constant_evaluation_suppression_depth != 0u || condition.bits == 0ull
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool suppress_zero =
            context->constant_evaluation_suppression_depth != 0u || condition.bits != 0ull
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool nonzero_suppression_entered = CTOOL_FALSE;
        ctool_bool zero_suppression_entered = CTOOL_FALSE;
        status = cfront_enter_syntax(context, operator_token);
        if (status != CTOOL_OK) {
            return status;
        }
        if (suppress_nonzero == CTOOL_TRUE) {
            context->constant_evaluation_suppression_depth++;
            nonzero_suppression_entered = CTOOL_TRUE;
        }
        status = cfront_parse_constant_conditional(context, &when_nonzero);
        if (nonzero_suppression_entered == CTOOL_TRUE) {
            context->constant_evaluation_suppression_depth--;
        }
        if (status == CTOOL_OK) {
            status = cfront_expected(context, ":");
        }
        if (status == CTOOL_OK && suppress_zero == CTOOL_TRUE) {
            context->constant_evaluation_suppression_depth++;
            zero_suppression_entered = CTOOL_TRUE;
        }
        if (status == CTOOL_OK) {
            status = cfront_parse_constant_conditional(context, &when_zero);
        }
        if (zero_suppression_entered == CTOOL_TRUE) {
            context->constant_evaluation_suppression_depth--;
        }
        if (status == CTOOL_OK) {
            result_kind = cfront_integer_usual_kind(when_nonzero.kind, when_zero.kind);
            *value_out = cfront_integer_convert(condition.bits != 0ull ? when_nonzero : when_zero,
                                                result_kind);
        }
        cfront_leave_syntax(context);
    }
    return status;
}
