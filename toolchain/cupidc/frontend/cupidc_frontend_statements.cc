/**
 * @file cupidc_frontend_statements.cc
 * @brief Parse CupidC statements and control flow.
 *
 * Tracks loop and switch contexts, function labels, and return values
 * while building statement nodes.
 */

#include "cupidc_frontend_internal.h"

static ctool_status_t cfront_parse_statement(cfront_context_t *context, ctool_u32 *statement_out);

ctool_status_t cfront_require_controlling_value(cfront_context_t *context,
                                                       const ctool_c_pp_token_t *token,
                                                       cfront_expression_value_t *value) {
    cfront_scalar_value_kind_t kind = CFRONT_SCALAR_VALUE_OTHER;
    ctool_status_t status = cfront_classify_scalar_value(context, value, &kind);
    if (status != CTOOL_OK || kind == CFRONT_SCALAR_VALUE_INTEGER ||
        kind == CFRONT_SCALAR_VALUE_POINTER || kind == CFRONT_SCALAR_VALUE_FLOATING) {
        return status;
    }
    if (kind == CFRONT_SCALAR_VALUE_ATOMIC_FLOATING) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, token,
            "atomic floating controlling expressions are outside this body slice");
    }
    return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, token,
                               "controlling expression requires scalar type");
}

static ctool_status_t cfront_publish_constant_condition(cfront_context_t *context,
                                                        const ctool_c_pp_token_t *token,
                                                        const cfront_expression_value_t *value) {
    ctool_c_expression_t expression;
    ctool_status_t status;
    if (value->integer_constant_expression == CTOOL_FALSE ||
        value->integer_constant_value_valid == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    if (value->expression >= context->expressions.count ||
        cfront_vector_get(&context->expressions, value->expression, &expression) != CTOOL_OK ||
        (expression.semantic_flags & (CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION |
                                      CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION_NONZERO)) !=
            0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "controlling-expression constant metadata is invalid");
    }
    expression.semantic_flags |= CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION;
    if (value->integer_constant_value.bits != 0ull) {
        expression.semantic_flags |= CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION_NONZERO;
    }
    status = cfront_vector_replace(context, &context->expressions, value->expression, &expression);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

static ctool_status_t cfront_require_expression_terminator(cfront_context_t *context,
                                                           const char *terminator,
                                                           const char *missing_message) {
    if (cfront_peek_is(context, terminator) == CTOOL_TRUE) {
        return CTOOL_OK;
    }
    if (cfront_peek_is(context, ",") == CTOOL_TRUE || cfront_peek_is(context, "?") == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   cfront_peek(context),
                                   "expression operator is outside this function-body slice");
    }
    return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                               cfront_peek(context), missing_message);
}

static ctool_status_t cfront_parse_expression_statement(cfront_context_t *context,
                                                        const char *missing_terminator_message,
                                                        ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *first = cfront_peek(context);
    cfront_expression_value_t value;
    ctool_c_statement_t statement;
    ctool_status_t status = CTOOL_OK;
    cfront_zero(&value, (ctool_u32)sizeof(value));
    value.expression = CTOOL_C_AST_NONE;
    if (cfront_peek_is(context, ";") == CTOOL_FALSE) {
        status = cfront_parse_body_expression(context, &value);
        if (status == CTOOL_OK) {
            status = cfront_require_expression_terminator(context, ";", missing_terminator_message);
        }
        if (status == CTOOL_OK) {
            status = cfront_apply_default_conversion(context, &value);
        }
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ";");
    }
    if (status == CTOOL_OK) {
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_EXPRESSION, first);
        statement.expression = value.expression;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    return status;
}

static ctool_status_t cfront_parse_loop_jump_statement(cfront_context_t *context,
                                                       ctool_c_statement_kind_t kind,
                                                       ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *token = cfront_advance(context);
    ctool_c_statement_t statement;
    ctool_bool allowed = kind == CTOOL_C_STATEMENT_BREAK ? context->breakable_statement_depth != 0u
                                                         : context->iteration_statement_depth != 0u;
    ctool_status_t status;
    if (allowed == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, token,
                                   kind == CTOOL_C_STATEMENT_BREAK
                                       ? "break statement requires an enclosing loop or switch"
                                       : "continue statement requires an enclosing loop");
    }
    if (cfront_peek_is(context, ";") == CTOOL_FALSE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN, cfront_peek(context),
            kind == CTOOL_C_STATEMENT_BREAK ? "break statement requires a semicolon"
                                            : "continue statement requires a semicolon");
    }
    status = cfront_expected(context, ";");
    if (status == CTOOL_OK) {
        cfront_statement_init(&statement, kind, token);
        status = cfront_append_statement(context, &statement, statement_out);
    }
    return status;
}

static ctool_bool cfront_label_identifier(const cfront_context_t *context,
                                          const ctool_c_pp_token_t *token) {
    return token != (const ctool_c_pp_token_t *)0 && token->kind == CTOOL_C_PP_TOKEN_IDENTIFIER &&
                   cfront_reserved_identifier(context, token) == CTOOL_FALSE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cfront_labeled_statement_starts(const cfront_context_t *context) {
    const ctool_c_pp_token_t *name = cfront_peek(context);
    const ctool_c_pp_token_t *colon = context->position == 0xffffffffu
                                          ? (const ctool_c_pp_token_t *)0
                                          : cfront_token(context, context->position + 1u);
    return cfront_label_identifier(context, name) == CTOOL_TRUE &&
                   cfront_token_is(colon, ":") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cfront_find_function_label(cfront_context_t *context, ctool_string_t name,
                                                 ctool_u32 *index_out,
                                                 cfront_function_label_t *label_out,
                                                 ctool_bool *found_out) {
    ctool_u32 index;
    if (context->in_function_body == CTOOL_FALSE ||
        context->active_function_first_label > context->labels.count) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context),
                                   "function label lookup has no active function");
    }
    *found_out = CTOOL_FALSE;
    for (index = context->active_function_first_label; index < context->labels.count; index++) {
        cfront_function_label_t label;
        if (cfront_vector_get(&context->labels, index, &label) != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context), "function label table is unavailable");
        }
        if (cfront_string_equal(label.label.name, name) == CTOOL_TRUE) {
            *index_out = index;
            *label_out = label;
            *found_out = CTOOL_TRUE;
            return CTOOL_OK;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_get_or_add_function_label(cfront_context_t *context,
                                                       const ctool_c_pp_token_t *name_token,
                                                       ctool_bool goto_reference,
                                                       ctool_u32 *index_out,
                                                       cfront_function_label_t *label_out) {
    ctool_bool found = CTOOL_FALSE;
    ctool_status_t status =
        cfront_find_function_label(context, name_token->spelling, index_out, label_out, &found);
    if (status != CTOOL_OK) {
        return status;
    }
    if (found == CTOOL_FALSE) {
        cfront_zero(label_out, (ctool_u32)sizeof(*label_out));
        label_out->label.name = name_token->spelling;
        label_out->label.statement = CTOOL_C_AST_NONE;
        label_out->label.location = name_token->location;
        label_out->label.physical_location = name_token->physical_location;
        label_out->first_goto_token =
            goto_reference == CTOOL_TRUE ? name_token : (const ctool_c_pp_token_t *)0;
        status = cfront_vector_append(&context->labels, label_out, index_out);
        return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
    }
    if (goto_reference == CTOOL_TRUE &&
        label_out->first_goto_token == (const ctool_c_pp_token_t *)0) {
        label_out->first_goto_token = name_token;
        status = cfront_vector_replace(context, &context->labels, *index_out, label_out);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_parse_goto_statement(cfront_context_t *context,
                                                  ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *goto_token = cfront_advance(context);
    const ctool_c_pp_token_t *name_token = cfront_peek(context);
    cfront_function_label_t label;
    ctool_u32 label_index = CTOOL_C_AST_NONE;
    ctool_c_statement_t statement;
    ctool_status_t status;
    if (cfront_peek_is(context, "*") == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   name_token, "computed goto is outside this function-body slice");
    }
    if (cfront_label_identifier(context, name_token) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   name_token, "goto statement requires a label identifier");
    }
    status =
        cfront_get_or_add_function_label(context, name_token, CTOOL_TRUE, &label_index, &label);
    if (status == CTOOL_OK) {
        (void)cfront_advance(context);
        if (cfront_peek_is(context, ";") == CTOOL_FALSE) {
            status =
                cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                    cfront_peek(context), "goto statement requires a semicolon");
        }
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ";");
    }
    if (status == CTOOL_OK) {
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_GOTO, goto_token);
        statement.label = label_index;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    return status;
}

static ctool_status_t cfront_parse_labeled_statement(cfront_context_t *context,
                                                     ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *name_token = cfront_peek(context);
    cfront_function_label_t label;
    ctool_c_statement_t statement;
    ctool_u32 label_index = CTOOL_C_AST_NONE;
    ctool_u32 body = CTOOL_C_AST_NONE;
    ctool_status_t status = cfront_enter_syntax(context, name_token);
    if (status != CTOOL_OK) {
        return status;
    }
    status =
        cfront_get_or_add_function_label(context, name_token, CTOOL_FALSE, &label_index, &label);
    if (status == CTOOL_OK && label.defined == CTOOL_TRUE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_REDEFINITION,
                                     name_token, "label is already defined in this function");
    }
    if (status == CTOOL_OK) {
        label.defined = CTOOL_TRUE;
        label.label.location = name_token->location;
        label.label.physical_location = name_token->physical_location;
        status = cfront_vector_replace(context, &context->labels, label_index, &label);
        if (status != CTOOL_OK) {
            status = cfront_storage_failure(context, status);
        }
    }
    if (status == CTOOL_OK) {
        (void)cfront_advance(context);
        status = cfront_expected(context, ":");
    }
    if (status == CTOOL_OK && (cfront_peek(context) == (const ctool_c_pp_token_t *)0 ||
                               cfront_peek_is(context, "}") == CTOOL_TRUE)) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                     cfront_peek(context), "label requires a statement");
    }
    if (status == CTOOL_OK) {
        status = cfront_parse_statement(context, &body);
    }
    if (status == CTOOL_OK) {
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_LABEL, name_token);
        statement.label = label_index;
        statement.body = body;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    if (status == CTOOL_OK) {
        label.label.statement = *statement_out;
        status = cfront_vector_replace(context, &context->labels, label_index, &label);
        if (status != CTOOL_OK) {
            status = cfront_storage_failure(context, status);
        }
    }
    cfront_leave_syntax(context);
    return status;
}

static ctool_status_t cfront_require_switch_value(cfront_context_t *context,
                                                  const ctool_c_pp_token_t *token,
                                                  cfront_expression_value_t *value) {
    cfront_integer_type_t integer;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_status_t status =
        cfront_apply_default_or_integer_promotion(context, token, value, &is_integer);
    if (status != CTOOL_OK) {
        return status;
    }
    if (is_integer == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, token,
                                   "switch controlling expression requires integer type");
    }
    status = cfront_integer_type(context, value->type, &integer, &is_integer);
    if (status != CTOOL_OK || is_integer == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "promoted switch controlling type is unavailable");
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_current_switch_context(cfront_context_t *context,
                                                    const ctool_c_pp_token_t *token,
                                                    cfront_switch_context_t *switch_out,
                                                    ctool_u32 *index_out) {
    ctool_u32 index;
    if (context->switch_contexts.count == 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, token,
                                   cfront_token_is(token, "case") == CTOOL_TRUE
                                       ? "case label requires an enclosing switch"
                                       : "default label requires an enclosing switch");
    }
    index = context->switch_contexts.count - 1u;
    if (cfront_vector_get(&context->switch_contexts, index, switch_out) != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "active switch context is unavailable");
    }
    *index_out = index;
    return CTOOL_OK;
}

static ctool_status_t cfront_append_case_constant(cfront_context_t *context,
                                                  const ctool_c_pp_token_t *token, ctool_u32 type,
                                                  ctool_u64 bits, ctool_u32 *expression_out) {
    ctool_c_expression_t expression;
    cfront_expression_init(&expression, CTOOL_C_EXPRESSION_INTEGER_CONSTANT, &token->location,
                           &token->physical_location);
    expression.type = type;
    expression.integer_bits = bits;
    return cfront_append_expression(context, &expression, expression_out);
}

static ctool_status_t cfront_parse_case_statement(cfront_context_t *context,
                                                  ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *case_token = cfront_advance(context);
    const ctool_c_pp_token_t *value_token = cfront_peek(context);
    cfront_switch_context_t active;
    cfront_integer_type_t controlling_integer;
    cfront_integer_t value = {0ull, CFRONT_INTEGER_SIGNED_32};
    ctool_c_statement_t statement;
    ctool_u32 first_binding = context->block_bindings.count;
    ctool_u32 active_index = CTOOL_C_AST_NONE;
    ctool_u32 expression = CTOOL_C_AST_NONE;
    ctool_u32 body = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_status_t status =
        cfront_current_switch_context(context, case_token, &active, &active_index);
    (void)active_index;
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_enter_syntax(context, case_token);
    if (status != CTOOL_OK) {
        return status;
    }
    if (value_token == (const ctool_c_pp_token_t *)0 ||
        cfront_token_is(value_token, ":") == CTOOL_TRUE) {
        status =
            cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                                value_token, "case label requires an integer constant expression");
    } else {
        status = cfront_parse_constant_conditional(context, &value);
    }
    if (status == CTOOL_OK && cfront_peek_is(context, ",") == CTOOL_TRUE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                     CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, cfront_peek(context),
                                     "case label does not permit a comma operator");
    }
    if (status == CTOOL_OK && cfront_peek_is(context, ":") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                     cfront_peek(context), "case label requires a colon");
    }
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, active.controlling_type, &controlling_integer,
                                     &is_integer);
    }
    if (status == CTOOL_OK && is_integer == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                     case_token, "switch case conversion type is not integer");
    }
    if (status == CTOOL_OK) {
        value = cfront_integer_convert_to_type(value, &controlling_integer);
        for (index = active.first_case;
             status == CTOOL_OK && index < context->switch_case_values.count; index++) {
            ctool_u64 prior = 0ull;
            if (cfront_vector_get(&context->switch_case_values, index, &prior) != CTOOL_OK) {
                status =
                    cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                        case_token, "switch case value is unavailable");
            } else if (prior == value.bits) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, value_token,
                    "case value duplicates an earlier label in this switch");
            }
        }
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_append(&context->switch_case_values, &value.bits, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            status = cfront_storage_failure(context, status);
        }
    }
    if (status == CTOOL_OK) {
        status = cfront_append_case_constant(context, value_token, active.controlling_type,
                                             value.bits, &expression);
    }
    if (status == CTOOL_OK) {
        status = cfront_attach_expression_block_bindings(
            context, expression, first_binding, context->block_bindings.count - first_binding, 0u,
            case_token);
    }
    if (status == CTOOL_OK) {
        (void)cfront_advance(context);
        if (cfront_peek(context) == (const ctool_c_pp_token_t *)0 ||
            cfront_peek_is(context, "}") == CTOOL_TRUE) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                         cfront_peek(context), "case label requires a statement");
        } else {
            status = cfront_parse_statement(context, &body);
        }
    }
    if (status == CTOOL_OK) {
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_CASE, case_token);
        statement.expression = expression;
        statement.body = body;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    cfront_leave_syntax(context);
    return status;
}

static ctool_status_t cfront_parse_default_statement(cfront_context_t *context,
                                                     ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *default_token = cfront_advance(context);
    cfront_switch_context_t active;
    ctool_c_statement_t statement;
    ctool_u32 active_index = CTOOL_C_AST_NONE;
    ctool_u32 body = CTOOL_C_AST_NONE;
    ctool_status_t status =
        cfront_current_switch_context(context, default_token, &active, &active_index);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_enter_syntax(context, default_token);
    if (status != CTOOL_OK) {
        return status;
    }
    if (active.has_default == CTOOL_TRUE) {
        status =
            cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                default_token, "switch statement has more than one default label");
    } else if (cfront_peek_is(context, ":") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                     cfront_peek(context), "default label requires a colon");
    } else {
        active.has_default = CTOOL_TRUE;
        status = cfront_vector_replace(context, &context->switch_contexts, active_index, &active);
        if (status != CTOOL_OK) {
            status = cfront_storage_failure(context, status);
        }
    }
    if (status == CTOOL_OK) {
        (void)cfront_advance(context);
        if (cfront_peek(context) == (const ctool_c_pp_token_t *)0 ||
            cfront_peek_is(context, "}") == CTOOL_TRUE) {
            status =
                cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                    cfront_peek(context), "default label requires a statement");
        } else {
            status = cfront_parse_statement(context, &body);
        }
    }
    if (status == CTOOL_OK) {
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_DEFAULT, default_token);
        statement.body = body;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    cfront_leave_syntax(context);
    return status;
}

static ctool_status_t cfront_parse_switch_statement(cfront_context_t *context,
                                                    ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *switch_token = cfront_advance(context);
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    ctool_u32 switch_mark = cfront_vector_mark(&context->switch_contexts);
    ctool_u32 case_mark = cfront_vector_mark(&context->switch_case_values);
    ctool_u32 condition = CTOOL_C_AST_NONE;
    ctool_u32 body = CTOOL_C_AST_NONE;
    ctool_bool breakable_entered = CTOOL_FALSE;
    ctool_status_t status = cfront_enter_syntax(context, switch_token);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cfront_peek_is(context, "(") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                     cfront_peek(context),
                                     "switch statement requires an opening parenthesis");
    } else {
        status = cfront_expected(context, "(");
    }
    if (status == CTOOL_OK) {
        const ctool_c_pp_token_t *condition_token = cfront_peek(context);
        cfront_expression_value_t value;
        cfront_zero(&value, (ctool_u32)sizeof(value));
        if (cfront_peek_is(context, ")") == CTOOL_TRUE) {
            status =
                cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                    condition_token, "switch controlling expression is required");
        } else {
            status = cfront_parse_body_expression(context, &value);
        }
        if (status == CTOOL_OK) {
            status = cfront_require_expression_terminator(
                context, ")", "switch controlling expression requires a closing parenthesis");
        }
        if (status == CTOOL_OK) {
            status = cfront_require_switch_value(context, condition_token, &value);
        }
        if (status == CTOOL_OK) {
            cfront_switch_context_t active;
            condition = value.expression;
            active.controlling_type = value.type;
            active.first_case = case_mark;
            active.has_default = CTOOL_FALSE;
            status = cfront_vector_append(&context->switch_contexts, &active, (ctool_u32 *)0);
            if (status != CTOOL_OK) {
                status = cfront_storage_failure(context, status);
            }
        }
        if (status == CTOOL_OK) {
            status = cfront_expected(context, ")");
        }
    }
    if (status == CTOOL_OK && (cfront_peek(context) == (const ctool_c_pp_token_t *)0 ||
                               cfront_peek_is(context, "}") == CTOOL_TRUE ||
                               cfront_peek_is(context, "else") == CTOOL_TRUE)) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                     cfront_peek(context), "switch statement requires a body");
    }
    if (status == CTOOL_OK) {
        context->breakable_statement_depth++;
        breakable_entered = CTOOL_TRUE;
        status = cfront_parse_statement(context, &body);
    }
    if (breakable_entered == CTOOL_TRUE) {
        context->breakable_statement_depth--;
    }
    if (status == CTOOL_OK) {
        ctool_c_statement_t statement;
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_SWITCH, switch_token);
        statement.condition = condition;
        statement.body = body;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    {
        ctool_status_t case_rewind_status =
            cfront_vector_rewind(&context->switch_case_values, case_mark);
        ctool_status_t switch_rewind_status =
            cfront_vector_rewind(&context->switch_contexts, switch_mark);
        if (case_rewind_status != CTOOL_OK || switch_rewind_status != CTOOL_OK) {
            status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                         switch_token, "switch context rewind failed");
        }
    }
    cfront_leave_syntax(context);
    if (status != CTOOL_OK &&
        (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
         status == CTOOL_ERR_NO_MEMORY) &&
        ctool_job_diagnostic_count(context->job) == diagnostic_count) {
        return cfront_storage_failure(context, status);
    }
    return status;
}

static ctool_status_t cfront_parse_for_statement(cfront_context_t *context,
                                                 ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *for_token = cfront_advance(context);
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    ctool_u32 initializer = CTOOL_C_AST_NONE;
    ctool_u32 condition = CTOOL_C_AST_NONE;
    ctool_u32 iteration = CTOOL_C_AST_NONE;
    ctool_u32 body = CTOOL_C_AST_NONE;
    ctool_bool scope_entered = CTOOL_FALSE;
    ctool_bool loop_entered = CTOOL_FALSE;
    ctool_status_t status = cfront_enter_syntax(context, for_token);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cfront_peek_is(context, "(") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                     cfront_peek(context),
                                     "for statement requires an opening parenthesis");
    } else {
        status = cfront_expected(context, "(");
    }
    if (status == CTOOL_OK) {
        status = cfront_enter_block_scope(context);
        if (status == CTOOL_OK) {
            scope_entered = CTOOL_TRUE;
        }
    }
    if (status == CTOOL_OK && cfront_peek_is(context, ";") == CTOOL_TRUE) {
        (void)cfront_advance(context);
    } else if (status == CTOOL_OK && cfront_peek_is(context, "_Static_assert") == CTOOL_TRUE) {
        status = cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, cfront_peek(context),
            "for initializer static assertions are outside this body slice");
    } else if (status == CTOOL_OK &&
               cfront_starts_declaration_specifier(context, cfront_peek(context)) == CTOOL_TRUE) {
        status = cfront_parse_block_declaration(context, CTOOL_TRUE, &initializer);
    } else if (status == CTOOL_OK) {
        status = cfront_parse_expression_statement(context, "for initializer requires a semicolon",
                                                   &initializer);
    }
    if (status == CTOOL_OK && cfront_peek_is(context, ";") == CTOOL_TRUE) {
        (void)cfront_advance(context);
    } else if (status == CTOOL_OK) {
        const ctool_c_pp_token_t *condition_token = cfront_peek(context);
        cfront_expression_value_t value;
        cfront_zero(&value, (ctool_u32)sizeof(value));
        status = cfront_parse_body_expression(context, &value);
        if (status == CTOOL_OK) {
            status = cfront_require_expression_terminator(
                context, ";", "for controlling expression requires a semicolon");
        }
        if (status == CTOOL_OK) {
            status = cfront_require_controlling_value(context, condition_token, &value);
        }
        if (status == CTOOL_OK) {
            status = cfront_publish_constant_condition(context, condition_token, &value);
        }
        if (status == CTOOL_OK) {
            condition = value.expression;
            status = cfront_expected(context, ";");
        }
    }
    if (status == CTOOL_OK && cfront_peek_is(context, ")") == CTOOL_TRUE) {
        (void)cfront_advance(context);
    } else if (status == CTOOL_OK) {
        cfront_expression_value_t value;
        cfront_zero(&value, (ctool_u32)sizeof(value));
        status = cfront_parse_body_expression(context, &value);
        if (status == CTOOL_OK) {
            status = cfront_require_expression_terminator(
                context, ")", "for iteration expression requires a closing parenthesis");
        }
        if (status == CTOOL_OK) {
            status = cfront_apply_default_conversion(context, &value);
        }
        if (status == CTOOL_OK) {
            iteration = value.expression;
            status = cfront_expected(context, ")");
        }
    }
    if (status == CTOOL_OK) {
        context->breakable_statement_depth++;
        context->iteration_statement_depth++;
        loop_entered = CTOOL_TRUE;
        status = cfront_parse_statement(context, &body);
    }
    if (loop_entered == CTOOL_TRUE) {
        context->iteration_statement_depth--;
        context->breakable_statement_depth--;
    }
    if (status == CTOOL_OK) {
        ctool_c_statement_t statement;
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_FOR, for_token);
        statement.initializer_statement = initializer;
        statement.condition = condition;
        statement.iteration = iteration;
        statement.body = body;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    if (scope_entered == CTOOL_TRUE) {
        ctool_status_t scope_status = cfront_leave_block_scope(context);
        if (status == CTOOL_OK && scope_status != CTOOL_OK) {
            status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                         for_token, "for statement scope rewind failed");
        }
    }
    cfront_leave_syntax(context);
    if (status != CTOOL_OK &&
        (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
         status == CTOOL_ERR_NO_MEMORY) &&
        ctool_job_diagnostic_count(context->job) == diagnostic_count) {
        return cfront_storage_failure(context, status);
    }
    return status;
}

static ctool_status_t cfront_parse_if_statement(cfront_context_t *context,
                                                ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *if_token = cfront_advance(context);
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    ctool_u32 condition = CTOOL_C_AST_NONE;
    ctool_u32 body = CTOOL_C_AST_NONE;
    ctool_u32 else_body = CTOOL_C_AST_NONE;
    ctool_status_t status = cfront_enter_syntax(context, if_token);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cfront_peek_is(context, "(") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                     cfront_peek(context),
                                     "if statement requires an opening parenthesis");
    } else {
        status = cfront_expected(context, "(");
    }
    if (status == CTOOL_OK) {
        const ctool_c_pp_token_t *condition_token = cfront_peek(context);
        cfront_expression_value_t value;
        cfront_zero(&value, (ctool_u32)sizeof(value));
        status = cfront_parse_body_expression(context, &value);
        if (status == CTOOL_OK) {
            status = cfront_require_expression_terminator(
                context, ")", "if controlling expression requires a closing parenthesis");
        }
        if (status == CTOOL_OK) {
            status = cfront_require_controlling_value(context, condition_token, &value);
        }
        if (status == CTOOL_OK) {
            status = cfront_publish_constant_condition(context, condition_token, &value);
        }
        if (status == CTOOL_OK) {
            condition = value.expression;
            status = cfront_expected(context, ")");
        }
    }
    if (status == CTOOL_OK && (cfront_peek(context) == (const ctool_c_pp_token_t *)0 ||
                               cfront_peek_is(context, "}") == CTOOL_TRUE ||
                               cfront_peek_is(context, "else") == CTOOL_TRUE)) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                     cfront_peek(context), "if statement requires a body");
    }
    if (status == CTOOL_OK) {
        status = cfront_parse_statement(context, &body);
    }
    if (status == CTOOL_OK && cfront_peek_is(context, "else") == CTOOL_TRUE) {
        (void)cfront_advance(context);
        if (cfront_peek(context) == (const ctool_c_pp_token_t *)0 ||
            cfront_peek_is(context, "}") == CTOOL_TRUE ||
            cfront_peek_is(context, "else") == CTOOL_TRUE) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                         cfront_peek(context), "else clause requires a body");
        } else {
            status = cfront_parse_statement(context, &else_body);
        }
    }
    if (status == CTOOL_OK) {
        ctool_c_statement_t statement;
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_IF, if_token);
        statement.condition = condition;
        statement.body = body;
        statement.else_body = else_body;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    cfront_leave_syntax(context);
    if (status != CTOOL_OK &&
        (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
         status == CTOOL_ERR_NO_MEMORY) &&
        ctool_job_diagnostic_count(context->job) == diagnostic_count) {
        return cfront_storage_failure(context, status);
    }
    return status;
}

static ctool_status_t cfront_parse_while_statement(cfront_context_t *context,
                                                   ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *while_token = cfront_advance(context);
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    ctool_u32 condition = CTOOL_C_AST_NONE;
    ctool_u32 body = CTOOL_C_AST_NONE;
    ctool_bool loop_entered = CTOOL_FALSE;
    ctool_status_t status = cfront_enter_syntax(context, while_token);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cfront_peek_is(context, "(") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                     cfront_peek(context),
                                     "while statement requires an opening parenthesis");
    } else {
        status = cfront_expected(context, "(");
    }
    if (status == CTOOL_OK) {
        const ctool_c_pp_token_t *condition_token = cfront_peek(context);
        cfront_expression_value_t value;
        cfront_zero(&value, (ctool_u32)sizeof(value));
        if (cfront_peek_is(context, ")") == CTOOL_TRUE) {
            status =
                cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                    condition_token, "while controlling expression is required");
        } else {
            status = cfront_parse_body_expression(context, &value);
        }
        if (status == CTOOL_OK) {
            status = cfront_require_expression_terminator(
                context, ")", "while controlling expression requires a closing parenthesis");
        }
        if (status == CTOOL_OK) {
            status = cfront_require_controlling_value(context, condition_token, &value);
        }
        if (status == CTOOL_OK) {
            status = cfront_publish_constant_condition(context, condition_token, &value);
        }
        if (status == CTOOL_OK) {
            condition = value.expression;
            status = cfront_expected(context, ")");
        }
    }
    if (status == CTOOL_OK && (cfront_peek(context) == (const ctool_c_pp_token_t *)0 ||
                               cfront_peek_is(context, "}") == CTOOL_TRUE ||
                               cfront_peek_is(context, "else") == CTOOL_TRUE)) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                     cfront_peek(context), "while statement requires a body");
    }
    if (status == CTOOL_OK) {
        context->breakable_statement_depth++;
        context->iteration_statement_depth++;
        loop_entered = CTOOL_TRUE;
        status = cfront_parse_statement(context, &body);
    }
    if (loop_entered == CTOOL_TRUE) {
        context->iteration_statement_depth--;
        context->breakable_statement_depth--;
    }
    if (status == CTOOL_OK) {
        ctool_c_statement_t statement;
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_WHILE, while_token);
        statement.condition = condition;
        statement.body = body;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    cfront_leave_syntax(context);
    if (status != CTOOL_OK &&
        (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
         status == CTOOL_ERR_NO_MEMORY) &&
        ctool_job_diagnostic_count(context->job) == diagnostic_count) {
        return cfront_storage_failure(context, status);
    }
    return status;
}

static ctool_status_t cfront_parse_do_statement(cfront_context_t *context,
                                                ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *do_token = cfront_advance(context);
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    ctool_u32 condition = CTOOL_C_AST_NONE;
    ctool_u32 body = CTOOL_C_AST_NONE;
    ctool_bool loop_entered = CTOOL_FALSE;
    ctool_status_t status = cfront_enter_syntax(context, do_token);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cfront_peek(context) == (const ctool_c_pp_token_t *)0 ||
        cfront_peek_is(context, "}") == CTOOL_TRUE ||
        cfront_peek_is(context, "else") == CTOOL_TRUE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                     cfront_peek(context), "do statement requires a body");
    }
    if (status == CTOOL_OK) {
        context->breakable_statement_depth++;
        context->iteration_statement_depth++;
        loop_entered = CTOOL_TRUE;
        status = cfront_parse_statement(context, &body);
    }
    if (loop_entered == CTOOL_TRUE) {
        context->iteration_statement_depth--;
        context->breakable_statement_depth--;
    }
    if (status == CTOOL_OK && cfront_peek_is(context, "while") == CTOOL_FALSE) {
        status =
            cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                cfront_peek(context), "do statement requires while after its body");
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, "while");
    }
    if (status == CTOOL_OK && cfront_peek_is(context, "(") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                     cfront_peek(context),
                                     "do statement requires an opening parenthesis after while");
    } else if (status == CTOOL_OK) {
        status = cfront_expected(context, "(");
    }
    if (status == CTOOL_OK) {
        const ctool_c_pp_token_t *condition_token = cfront_peek(context);
        cfront_expression_value_t value;
        cfront_zero(&value, (ctool_u32)sizeof(value));
        if (cfront_peek_is(context, ")") == CTOOL_TRUE) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                         condition_token, "do controlling expression is required");
        } else {
            status = cfront_parse_body_expression(context, &value);
        }
        if (status == CTOOL_OK) {
            status = cfront_require_expression_terminator(
                context, ")", "do controlling expression requires a closing parenthesis");
        }
        if (status == CTOOL_OK) {
            status = cfront_require_controlling_value(context, condition_token, &value);
        }
        if (status == CTOOL_OK) {
            status = cfront_publish_constant_condition(context, condition_token, &value);
        }
        if (status == CTOOL_OK) {
            condition = value.expression;
            status = cfront_expected(context, ")");
        }
    }
    if (status == CTOOL_OK && cfront_peek_is(context, ";") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                     cfront_peek(context), "do statement requires a semicolon");
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ";");
    }
    if (status == CTOOL_OK) {
        ctool_c_statement_t statement;
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_DO, do_token);
        statement.condition = condition;
        statement.body = body;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    cfront_leave_syntax(context);
    if (status != CTOOL_OK &&
        (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
         status == CTOOL_ERR_NO_MEMORY) &&
        ctool_job_diagnostic_count(context->job) == diagnostic_count) {
        return cfront_storage_failure(context, status);
    }
    return status;
}

static ctool_status_t cfront_parse_return_statement(cfront_context_t *context,
                                                    ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *return_token = cfront_advance(context);
    const ctool_c_pp_token_t *value_token = cfront_peek(context);
    ctool_c_type_node_t function;
    ctool_c_type_node_t result;
    cfront_integer_type_t result_integer;
    cfront_expression_value_t value;
    ctool_c_statement_t statement;
    ctool_u32 function_base;
    ctool_u32 function_qualifiers;
    ctool_u32 result_base;
    ctool_u32 result_qualifiers;
    ctool_bool result_is_integer = CTOOL_FALSE;
    ctool_bool has_value = cfront_peek_is(context, ";") == CTOOL_FALSE ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_status_t status = cfront_underlying_type(context, context->active_function_type,
                                                   &function_base, &function_qualifiers, &function);
    (void)function_base;
    (void)function_qualifiers;
    if (status == CTOOL_OK && function.kind == CTOOL_C_TYPE_FUNCTION) {
        status = cfront_underlying_type(context, function.referenced_type, &result_base,
                                        &result_qualifiers, &result);
    }
    (void)result_base;
    (void)result_qualifiers;
    if (status != CTOOL_OK || function.kind != CTOOL_C_TYPE_FUNCTION) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   return_token, "active function result type is unavailable");
    }
    if (result.kind == CTOOL_C_TYPE_VOID) {
        if (has_value == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                       value_token, "void function cannot return a value");
        }
    } else if (has_value == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   cfront_peek(context),
                                   "non-void function requires a return value");
    }
    if (has_value == CTOOL_TRUE) {
        status = cfront_integer_type(context, function.referenced_type, &result_integer,
                                     &result_is_integer);
        (void)result_integer;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (result_is_integer == CTOOL_FALSE && result.kind != CTOOL_C_TYPE_POINTER &&
            result.kind != CTOOL_C_TYPE_RECORD && result.kind != CTOOL_C_TYPE_FLOAT &&
            result.kind != CTOOL_C_TYPE_DOUBLE && result.kind != CTOOL_C_TYPE_LONG_DOUBLE) {
            return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                       return_token,
                                       "non-scalar function returns are outside this body slice");
        }
        cfront_zero(&value, (ctool_u32)sizeof(value));
        status = cfront_parse_body_expression(context, &value);
        if (status == CTOOL_OK && cfront_peek_is(context, ";") == CTOOL_FALSE) {
            status = cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                         CTOOL_C_PARSE_DIAG_EXPRESSION, cfront_peek(context),
                                         "expression operator is outside this function-body slice");
        }
        if (status == CTOOL_OK) {
            status = cfront_apply_assignment_conversion(
                context, function.referenced_type, value_token,
                "return expression is not convertible to function result type", &value);
        }
    } else {
        cfront_zero(&value, (ctool_u32)sizeof(value));
        value.expression = CTOOL_C_AST_NONE;
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ";");
    }
    if (status == CTOOL_OK) {
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_RETURN, return_token);
        statement.expression = value.expression;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    return status;
}

static ctool_status_t cfront_parse_statement_inner(cfront_context_t *context,
                                                   ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *first = cfront_peek(context);
    if (cfront_labeled_statement_starts(context) == CTOOL_TRUE) {
        return cfront_parse_labeled_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "{") == CTOOL_TRUE) {
        return cfront_parse_compound_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "return") == CTOOL_TRUE) {
        return cfront_parse_return_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "for") == CTOOL_TRUE) {
        return cfront_parse_for_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "if") == CTOOL_TRUE) {
        return cfront_parse_if_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "while") == CTOOL_TRUE) {
        return cfront_parse_while_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "do") == CTOOL_TRUE) {
        return cfront_parse_do_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "switch") == CTOOL_TRUE) {
        return cfront_parse_switch_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "case") == CTOOL_TRUE) {
        return cfront_parse_case_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "default") == CTOOL_TRUE) {
        return cfront_parse_default_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "break") == CTOOL_TRUE) {
        return cfront_parse_loop_jump_statement(context, CTOOL_C_STATEMENT_BREAK, statement_out);
    }
    if (cfront_peek_is(context, "continue") == CTOOL_TRUE) {
        return cfront_parse_loop_jump_statement(context, CTOOL_C_STATEMENT_CONTINUE, statement_out);
    }
    if (cfront_peek_is(context, "goto") == CTOOL_TRUE) {
        return cfront_parse_goto_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "else") == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, first,
                                   "else requires a matching if statement");
    }
    if (cfront_body_starts_gnu_assembly(context) == CTOOL_TRUE) {
        return cfront_parse_gnu_assembly_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "_Static_assert") == CTOOL_TRUE ||
        cfront_starts_declaration_specifier(context, first) == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, first,
                                   "declaration is not a statement; use a compound statement");
    }
    if (cfront_body_statement_keyword(context) == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   first, "statement form is outside this function-body slice");
    }
    return cfront_parse_expression_statement(context, "expression statement requires a semicolon",
                                             statement_out);
}

static ctool_status_t cfront_parse_statement(cfront_context_t *context, ctool_u32 *statement_out) {
    ctool_status_t status;
    context->statement_nesting_depth++;
    status = cfront_parse_statement_inner(context, statement_out);
    context->statement_nesting_depth--;
    return status;
}

static ctool_status_t cfront_parse_block_item(cfront_context_t *context, ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *first = cfront_peek(context);
    if (cfront_labeled_statement_starts(context) == CTOOL_TRUE) {
        return cfront_parse_statement(context, statement_out);
    }
    if (cfront_peek_is(context, "_Static_assert") == CTOOL_TRUE) {
        ctool_u32 first_binding = context->block_bindings.count;
        ctool_c_statement_t statement;
        ctool_status_t status = cfront_parse_static_assert(context);
        if (status != CTOOL_OK) {
            return status;
        }
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_DECLARATION, first);
        statement.first_block_binding = first_binding;
        statement.block_binding_count = context->block_bindings.count - first_binding;
        return cfront_append_statement(context, &statement, statement_out);
    }
    if (cfront_starts_declaration_specifier(context, first) == CTOOL_TRUE) {
        return cfront_parse_block_declaration(context, CTOOL_FALSE, statement_out);
    }
    return cfront_parse_statement(context, statement_out);
}

ctool_status_t cfront_parse_compound_statement(cfront_context_t *context,
                                                      ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *open = cfront_peek(context);
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    cfront_vector_t children;
    ctool_u32 first_child;
    ctool_u32 index;
    ctool_bool scope_entered = CTOOL_FALSE;
    ctool_status_t status = cfront_enter_syntax(context, open);
    cfront_zero(&children, (ctool_u32)sizeof(children));
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_expected(context, "{");
    if (status == CTOOL_OK) {
        status = cfront_enter_block_scope(context);
        if (status == CTOOL_OK) {
            scope_entered = CTOOL_TRUE;
        }
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_open(context, &children, (ctool_u32)sizeof(ctool_u32));
    }
    while (status == CTOOL_OK && cfront_peek_is(context, "}") == CTOOL_FALSE) {
        ctool_u32 child;
        if (cfront_peek(context) == (const ctool_c_pp_token_t *)0) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                         open, "function compound statement is unterminated");
            break;
        }
        status = cfront_parse_block_item(context, &child);
        if (status == CTOOL_OK) {
            status = cfront_vector_append(&children, &child, (ctool_u32 *)0);
        }
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, "}");
    }
    first_child = context->statement_children.count;
    for (index = 0u; status == CTOOL_OK && index < children.count; index++) {
        ctool_u32 child;
        status = cfront_vector_get(&children, index, &child);
        if (status == CTOOL_OK) {
            status = cfront_vector_append(&context->statement_children, &child, (ctool_u32 *)0);
        }
    }
    if (status == CTOOL_OK) {
        ctool_c_statement_t statement;
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_COMPOUND, open);
        statement.first_child = first_child;
        statement.child_count = children.count;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    cfront_vector_close(&children);
    if (scope_entered == CTOOL_TRUE) {
        ctool_status_t scope_status = cfront_leave_block_scope(context);
        if (status == CTOOL_OK && scope_status != CTOOL_OK) {
            status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                         open, "block scope rewind failed");
        }
    }
    cfront_leave_syntax(context);
    if (status != CTOOL_OK &&
        (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
         status == CTOOL_ERR_NO_MEMORY) &&
        ctool_job_diagnostic_count(context->job) == diagnostic_count) {
        return cfront_storage_failure(context, status);
    }
    return status;
}
