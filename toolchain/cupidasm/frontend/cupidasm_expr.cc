/**
 * @file cupidasm_expr.cc
 * @brief Parse and evaluate CupidASM expressions.
 *
 * Builds expression trees and resolves arithmetic, symbols, and
 * relocation values with the current layout.
 */

#include "cupidasm_internal.h"

asm_expr_t *asm_new_expression(asm_context_t *context, asm_expr_kind_t kind,
                                      const asm_token_t *token) {
    asm_expr_t *expression;
    ctool_status_t status =
        ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*expression),
                               (ctool_u32)sizeof(void *), (void **)&expression);
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, token->line, token->column,
                 "CupidASM expression storage limit exceeded");
        return (asm_expr_t *)0;
    }
    expression->kind = kind;
    expression->path = context->active_path;
    expression->line = token->line;
    expression->column = token->column;
    return expression;
}

static ctool_status_t asm_parse_primary(asm_context_t *context, const asm_token_t *tokens,
                                        ctool_u32 count, ctool_u32 *index,
                                        asm_expr_t **expression_out) {
    const asm_token_t *token;
    asm_expr_t *expression;
    ctool_status_t status;
    if (*index >= count) {
        return CTOOL_ERR_INPUT;
    }
    token = &tokens[*index];
    if (token->kind == ASM_TOKEN_LEFT_PAREN) {
        (*index)++;
        status = asm_parse_expression(context, tokens, count, index, expression_out);
        if (status != CTOOL_OK) {
            return status;
        }
        if (*index >= count || tokens[*index].kind != ASM_TOKEN_RIGHT_PAREN) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_EXPRESSION, token->line,
                     token->column, "expression has no closing parenthesis");
            return CTOOL_ERR_INPUT;
        }
        (*index)++;
        return CTOOL_OK;
    }
    if (token->kind == ASM_TOKEN_NUMBER) {
        expression = asm_new_expression(context, ASM_EXPR_LITERAL, token);
        if (expression == (asm_expr_t *)0) {
            return context->failure_status;
        }
        expression->as.literal = token->number;
    } else if (token->kind == ASM_TOKEN_IDENT) {
        expression = asm_new_expression(context, ASM_EXPR_SYMBOL, token);
        if (expression == (asm_expr_t *)0) {
            return context->failure_status;
        }
        expression->as.symbol = asm_intern_symbol(context, token->text, token->line, token->column);
        if (expression->as.symbol == (asm_symbol_t *)0) {
            return context->failure_status;
        }
    } else if (token->kind == ASM_TOKEN_CURRENT) {
        expression = asm_new_expression(context, ASM_EXPR_CURRENT, token);
        if (expression == (asm_expr_t *)0) {
            return context->failure_status;
        }
    } else if (token->kind == ASM_TOKEN_SECTION_BASE) {
        expression = asm_new_expression(context, ASM_EXPR_SECTION_BASE, token);
        if (expression == (asm_expr_t *)0) {
            return context->failure_status;
        }
    } else {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_EXPRESSION, token->line,
                 token->column, "expected an expression atom");
        return CTOOL_ERR_INPUT;
    }
    (*index)++;
    *expression_out = expression;
    return CTOOL_OK;
}

ctool_status_t asm_parse_unary(asm_context_t *context, const asm_token_t *tokens,
                                      ctool_u32 count, ctool_u32 *index,
                                      asm_expr_t **expression_out) {
    asm_expr_op_t op;
    asm_expr_t *expression;
    ctool_status_t status;
    if (*index >= count ||
        (tokens[*index].kind != ASM_TOKEN_PLUS && tokens[*index].kind != ASM_TOKEN_MINUS &&
         tokens[*index].kind != ASM_TOKEN_TILDE)) {
        return asm_parse_primary(context, tokens, count, index, expression_out);
    }
    op = tokens[*index].kind == ASM_TOKEN_PLUS    ? ASM_EXPR_OP_POSITIVE
         : tokens[*index].kind == ASM_TOKEN_MINUS ? ASM_EXPR_OP_NEGATIVE
                                                  : ASM_EXPR_OP_COMPLEMENT;
    expression = asm_new_expression(context, ASM_EXPR_UNARY, &tokens[*index]);
    if (expression == (asm_expr_t *)0) {
        return context->failure_status;
    }
    expression->as.unary.op = op;
    (*index)++;
    status = asm_parse_unary(context, tokens, count, index, &expression->as.unary.operand);
    if (status != CTOOL_OK) {
        return status;
    }
    *expression_out = expression;
    return CTOOL_OK;
}

ctool_status_t asm_make_binary(asm_context_t *context, const asm_token_t *operator_token,
                                      asm_expr_op_t op, asm_expr_t *left, asm_expr_t *right,
                                      asm_expr_t **expression_out) {
    asm_expr_t *expression = asm_new_expression(context, ASM_EXPR_BINARY, operator_token);
    if (expression == (asm_expr_t *)0) {
        return context->failure_status;
    }
    expression->as.binary.op = op;
    expression->as.binary.left = left;
    expression->as.binary.right = right;
    *expression_out = expression;
    return CTOOL_OK;
}

ctool_status_t asm_parse_multiply(asm_context_t *context, const asm_token_t *tokens,
                                         ctool_u32 count, ctool_u32 *index,
                                         asm_expr_t **expression_out) {
    asm_expr_t *left;
    ctool_status_t status = asm_parse_unary(context, tokens, count, index, &left);
    while (status == CTOOL_OK && *index < count && tokens[*index].kind == ASM_TOKEN_STAR) {
        const asm_token_t *operator_token = &tokens[*index];
        asm_expr_t *right;
        (*index)++;
        status = asm_parse_unary(context, tokens, count, index, &right);
        if (status == CTOOL_OK) {
            status =
                asm_make_binary(context, operator_token, ASM_EXPR_OP_MULTIPLY, left, right, &left);
        }
    }
    if (status == CTOOL_OK) {
        *expression_out = left;
    }
    return status;
}

static ctool_status_t asm_expression_failure(asm_context_t *context, const asm_expr_t *expression,
                                             ctool_bool diagnose, ctool_status_t status,
                                             ctool_u32 code, const char *message) {
    if (diagnose == CTOOL_TRUE) {
        asm_fail(context, status, code, expression->line, expression->column, message);
    }
    return status;
}

ctool_status_t asm_evaluate_symbol(asm_context_t *context, const asm_expr_t *expression,
                                          ctool_u32 current_offset, ctool_bool diagnose,
                                          ctool_u64 *value_out) {
    asm_symbol_t *symbol = expression->as.symbol;
    ctool_status_t status;
    ctool_u64 value;
    if (symbol == (asm_symbol_t *)0 || symbol->declared == CTOOL_FALSE) {
        return asm_expression_failure(context, expression, diagnose, CTOOL_ERR_NOT_FOUND,
                                      CTOOL_ASM_DIAG_UNDEFINED_SYMBOL,
                                      "undefined Cupid ASM symbol");
    }
    if (symbol->kind == ASM_SYMBOL_LABEL) {
        ctool_u64 base = 0ull;
        if (symbol->resolved == CTOOL_FALSE) {
            return CTOOL_ERR_NOT_FOUND;
        }
        if (context->request->artifact == CTOOL_ASM_ARTIFACT_RAW) {
            base = (ctool_u64)context->origin;
        } else if (context->request->artifact == CTOOL_ASM_ARTIFACT_FIXED_IMAGE &&
                   symbol->section != (asm_section_t *)0) {
            base = (ctool_u64)symbol->section->load_address;
        }
        value = symbol->value;
        if (value > ASM_U64_MAX - base) {
            return asm_expression_failure(context, expression, diagnose, CTOOL_ERR_OVERFLOW,
                                          CTOOL_ASM_DIAG_EXPRESSION_OVERFLOW,
                                          "label address overflows");
        }
        *value_out = value + base;
        return CTOOL_OK;
    }
    if ((symbol->kind == ASM_SYMBOL_ABSOLUTE || symbol->kind == ASM_SYMBOL_CONSTANT) &&
        symbol->resolved == CTOOL_TRUE) {
        *value_out = symbol->value;
        return CTOOL_OK;
    }
    if (symbol->definition == (asm_expr_t *)0) {
        return asm_expression_failure(context, expression, diagnose, CTOOL_ERR_NOT_FOUND,
                                      CTOOL_ASM_DIAG_UNDEFINED_SYMBOL,
                                      "undefined Cupid ASM symbol");
    }
    if (symbol->resolving == CTOOL_TRUE) {
        return asm_expression_failure(context, expression, diagnose, CTOOL_ERR_INPUT,
                                      CTOOL_ASM_DIAG_INVALID_EXPRESSION,
                                      "cyclic Cupid ASM definition");
    }
    symbol->resolving = CTOOL_TRUE;
    if (symbol->kind == ASM_SYMBOL_ABSOLUTE &&
        context->request->artifact == CTOOL_ASM_ARTIFACT_FIXED_IMAGE &&
        symbol->section != (asm_section_t *)0) {
        ctool_u32 saved_origin = context->origin;
        context->origin = symbol->section->load_address;
        status = asm_evaluate_expression(context, symbol->definition, symbol->definition_offset,
                                         diagnose, &value);
        context->origin = saved_origin;
    } else {
        status = asm_evaluate_expression(
            context, symbol->definition,
            symbol->kind == ASM_SYMBOL_ABSOLUTE ? symbol->definition_offset : current_offset,
            diagnose, &value);
    }
    symbol->resolving = CTOOL_FALSE;
    if (status == CTOOL_OK && symbol->kind == ASM_SYMBOL_ABSOLUTE) {
        symbol->value = value;
        symbol->resolved = CTOOL_TRUE;
    }
    if (status == CTOOL_OK) {
        *value_out = value;
    }
    return status;
}

ctool_status_t asm_evaluate_expression(asm_context_t *context, const asm_expr_t *expression,
                                              ctool_u32 current_offset, ctool_bool diagnose,
                                              ctool_u64 *value_out) {
    ctool_u64 left;
    ctool_u64 right;
    ctool_status_t status;
    if (expression->kind == ASM_EXPR_LITERAL) {
        *value_out = expression->as.literal;
        return CTOOL_OK;
    }
    if (expression->kind == ASM_EXPR_SYMBOL) {
        return asm_evaluate_symbol(context, expression, current_offset, diagnose, value_out);
    }
    if (expression->kind == ASM_EXPR_CURRENT) {
        *value_out = (ctool_u64)context->origin + (ctool_u64)current_offset;
        return CTOOL_OK;
    }
    if (expression->kind == ASM_EXPR_SECTION_BASE) {
        *value_out = (ctool_u64)context->origin;
        return CTOOL_OK;
    }
    if (expression->kind == ASM_EXPR_UNARY) {
        status = asm_evaluate_expression(context, expression->as.unary.operand, current_offset,
                                         diagnose, &right);
        if (status != CTOOL_OK) {
            return status;
        }
        if (expression->as.unary.op == ASM_EXPR_OP_POSITIVE) {
            *value_out = right;
        } else if (expression->as.unary.op == ASM_EXPR_OP_NEGATIVE) {
            *value_out = 0ull - right;
        } else {
            *value_out = ~right;
        }
        return CTOOL_OK;
    }
    status = asm_evaluate_expression(context, expression->as.binary.left, current_offset, diagnose,
                                     &left);
    if (status != CTOOL_OK) {
        return status;
    }
    status = asm_evaluate_expression(context, expression->as.binary.right, current_offset, diagnose,
                                     &right);
    if (status != CTOOL_OK) {
        return status;
    }
    switch (expression->as.binary.op) {
        case ASM_EXPR_OP_ADD:
            if (left > ASM_U64_MAX - right) {
                return asm_expression_failure(context, expression, diagnose, CTOOL_ERR_OVERFLOW,
                                              CTOOL_ASM_DIAG_EXPRESSION_OVERFLOW,
                                              "expression addition overflows");
            }
            *value_out = left + right;
            return CTOOL_OK;
        case ASM_EXPR_OP_SUBTRACT:
            *value_out = left - right;
            return CTOOL_OK;
        case ASM_EXPR_OP_MULTIPLY:
            if (right != 0ull && left > ASM_U64_MAX / right) {
                return asm_expression_failure(context, expression, diagnose, CTOOL_ERR_OVERFLOW,
                                              CTOOL_ASM_DIAG_EXPRESSION_OVERFLOW,
                                              "expression multiplication overflows");
            }
            *value_out = left * right;
            return CTOOL_OK;
        case ASM_EXPR_OP_SHIFT_LEFT:
            if (right >= 64ull || left > (ASM_U64_MAX >> (ctool_u32)right)) {
                return asm_expression_failure(context, expression, diagnose, CTOOL_ERR_OVERFLOW,
                                              CTOOL_ASM_DIAG_EXPRESSION_OVERFLOW,
                                              "expression left shift overflows");
            }
            *value_out = left << (ctool_u32)right;
            return CTOOL_OK;
        case ASM_EXPR_OP_SHIFT_RIGHT:
            if (right >= 64ull) {
                return asm_expression_failure(context, expression, diagnose, CTOOL_ERR_OVERFLOW,
                                              CTOOL_ASM_DIAG_EXPRESSION_OVERFLOW,
                                              "expression right shift is too large");
            }
            *value_out = left >> (ctool_u32)right;
            return CTOOL_OK;
        default:
            return asm_expression_failure(context, expression, diagnose, CTOOL_ERR_INTERNAL,
                                          CTOOL_ASM_DIAG_INVALID_EXPRESSION,
                                          "unknown Cupid ASM expression operator");
    }
}

ctool_status_t asm_define_symbol(asm_context_t *context, const asm_token_t *name,
                                        asm_symbol_kind_t kind, asm_expr_t *definition,
                                        asm_symbol_t **symbol_out) {
    asm_symbol_t *symbol = asm_intern_symbol(context, name->text, name->line, name->column);
    if (symbol == (asm_symbol_t *)0) {
        return context->failure_status;
    }
    if (symbol->declared == CTOOL_TRUE) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_DUPLICATE_SYMBOL, name->line,
                 name->column, "duplicate Cupid ASM symbol definition");
        return CTOOL_ERR_INPUT;
    }
    symbol->declared = CTOOL_TRUE;
    symbol->kind = kind;
    symbol->definition = definition;
    *symbol_out = symbol;
    return CTOOL_OK;
}
