/**
 * @file cupidc_pp_condition.cc
 * @brief Evaluate CupidC preprocessor conditions.
 *
 * Evaluates expanded #if and #elif expressions with signed and unsigned
 * 64-bit arithmetic and short-circuit evaluation.
 */

#include "cupidc_pp_internal.h"

static ctool_status_t pp_validate_condition_name(pp_context_t *context, const pp_token_t *marker,
                                                 const pp_token_t *tokens, ctool_u32 begin,
                                                 ctool_u32 end);

ctool_status_t pp_condition_name(pp_context_t *context, const pp_token_t *marker,
                                        const pp_token_t *tokens, ctool_u32 begin, ctool_u32 end,
                                        ctool_bool negate, ctool_bool *value_out) {
    ctool_bool defined;
    ctool_status_t status = pp_validate_condition_name(context, marker, tokens, begin, end);
    if (status != CTOOL_OK) {
        return status;
    }
    status = pp_reject_reserved_variadic_identifier(context, &tokens[begin]);
    if (status != CTOOL_OK) {
        return status;
    }
    defined = pp_macro_is_defined(context, tokens[begin].spelling);
    *value_out =
        negate == CTOOL_TRUE ? (defined == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE) : defined;
    return CTOOL_OK;
}

static ctool_status_t pp_validate_condition_name(pp_context_t *context, const pp_token_t *marker,
                                                 const pp_token_t *tokens, ctool_u32 begin,
                                                 ctool_u32 end) {
    if (end - begin != 1u || pp_token_is_identifier(&tokens[begin]) == CTOOL_FALSE) {
        return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_CONDITIONAL,
                                  "CupidC conditional requires one macro name");
    }
    return CTOOL_OK;
}

typedef struct {
    ctool_u64 bits;
    ctool_bool is_unsigned;
} pp_if_value_t;

typedef struct {
    pp_context_t *context;
    const pp_token_t *marker;
    pp_expand_node_t *cursor;
    ctool_u32 depth;
} pp_if_parser_t;

static ctool_status_t pp_if_expression_fail(pp_context_t *context, const pp_token_t *marker,
                                            const pp_token_t *token, ctool_status_t status,
                                            const char *message) {
    const pp_token_t *location = token != (const pp_token_t *)0 ? token : marker;
    pp_fail(context, status, CTOOL_C_PP_DIAG_CONDITIONAL_EXPRESSION, location->location.line,
            location->location.column, message);
    return status;
}

static ctool_status_t pp_if_parser_fail(pp_if_parser_t *parser, const pp_token_t *token,
                                        ctool_status_t status, const char *message) {
    return pp_if_expression_fail(parser->context, parser->marker, token, status, message);
}

static ctool_bool pp_if_value_truth(pp_if_value_t value) {
    return value.bits != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
}

static pp_if_value_t pp_if_signed_value(ctool_u64 bits) {
    pp_if_value_t value;
    value.bits = bits;
    value.is_unsigned = CTOOL_FALSE;
    return value;
}

static pp_if_value_t pp_if_unsigned_value(ctool_u64 bits) {
    pp_if_value_t value;
    value.bits = bits;
    value.is_unsigned = CTOOL_TRUE;
    return value;
}

static ctool_bool pp_if_is_negative(pp_if_value_t value) {
    return value.is_unsigned == CTOOL_FALSE && (value.bits & PP_IF_SIGN_BIT) != 0ull ? CTOOL_TRUE
                                                                                     : CTOOL_FALSE;
}

static ctool_u64 pp_if_signed_magnitude(ctool_u64 bits) {
    return (bits & PP_IF_SIGN_BIT) != 0ull ? (~bits) + 1ull : bits;
}

static ctool_bool pp_if_signed_less(ctool_u64 left, ctool_u64 right) {
    ctool_bool left_negative = (left & PP_IF_SIGN_BIT) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_bool right_negative = (right & PP_IF_SIGN_BIT) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
    if (left_negative != right_negative) {
        return left_negative;
    }
    return left < right ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_i32 pp_integer_digit_value(char character) {
    if (character >= '0' && character <= '9') {
        return (ctool_i32)(character - '0');
    }
    if (character >= 'a' && character <= 'f') {
        return (ctool_i32)(character - 'a') + 10;
    }
    if (character >= 'A' && character <= 'F') {
        return (ctool_i32)(character - 'A') + 10;
    }
    return -1;
}

ctool_bool pp_integer_is_u_suffix(char character) {
    return character == 'u' || character == 'U' ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool pp_integer_is_l_suffix(char character) {
    return character == 'l' || character == 'L' ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_status_t pp_if_parse_integer(pp_if_parser_t *parser, const pp_token_t *token,
                                          pp_if_value_t *value_out) {
    ctool_string_t text = token->spelling;
    ctool_u32 index = 0u;
    ctool_u32 base = 10u;
    ctool_bool have_digit = CTOOL_FALSE;
    ctool_bool unsigned_suffix = CTOOL_FALSE;
    ctool_u64 value = 0ull;
    if (text.size == 0u) {
        return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                 "CupidC conditional integer is empty");
    }
    if (text.data[0] == '0') {
        have_digit = CTOOL_TRUE;
        index = 1u;
        base = 8u;
        if (index < text.size && (text.data[index] == 'x' || text.data[index] == 'X')) {
            base = 16u;
            have_digit = CTOOL_FALSE;
            index++;
        } else if (index < text.size && (text.data[index] == 'b' || text.data[index] == 'B')) {
            if (parser->context->request->gnu_extensions == CTOOL_FALSE) {
                return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                         "CupidC binary conditional constants require GNU mode");
            }
            base = 2u;
            have_digit = CTOOL_FALSE;
            index++;
        }
    }
    while (index < text.size) {
        ctool_i32 digit = pp_integer_digit_value(text.data[index]);
        if (digit < 0 || (ctool_u32)digit >= base) {
            break;
        }
        have_digit = CTOOL_TRUE;
        if (value > (PP_IF_U64_MAX - (ctool_u64)(ctool_u32)digit) / (ctool_u64)base) {
            return pp_if_parser_fail(parser, token, CTOOL_ERR_OVERFLOW,
                                     "CupidC conditional integer overflows uintmax");
        }
        value = value * (ctool_u64)base + (ctool_u64)(ctool_u32)digit;
        index++;
    }
    if (have_digit == CTOOL_FALSE) {
        return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                 "CupidC conditional integer has no digits");
    }
    if (index < text.size && pp_integer_is_u_suffix(text.data[index]) == CTOOL_TRUE) {
        unsigned_suffix = CTOOL_TRUE;
        index++;
    }
    if (index < text.size && pp_integer_is_l_suffix(text.data[index]) == CTOOL_TRUE) {
        char first = text.data[index];
        index++;
        if (index < text.size && text.data[index] == first) {
            index++;
        }
    }
    if (unsigned_suffix == CTOOL_FALSE && index < text.size &&
        pp_integer_is_u_suffix(text.data[index]) == CTOOL_TRUE) {
        unsigned_suffix = CTOOL_TRUE;
        index++;
    }
    if (index != text.size) {
        return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                 "CupidC conditional integer suffix is invalid");
    }
    if (unsigned_suffix == CTOOL_TRUE || (base != 10u && value > PP_IF_SIGNED_MAX)) {
        *value_out = pp_if_unsigned_value(value);
        return CTOOL_OK;
    }
    if (value > PP_IF_SIGNED_MAX) {
        if (parser->context->request->gnu_extensions == CTOOL_TRUE) {
            *value_out = pp_if_unsigned_value(value);
            return CTOOL_OK;
        }
        return pp_if_parser_fail(parser, token, CTOOL_ERR_OVERFLOW,
                                 "CupidC decimal conditional integer overflows intmax");
    }
    *value_out = pp_if_signed_value(value);
    return CTOOL_OK;
}

static ctool_status_t pp_if_parse_escape(pp_if_parser_t *parser, const pp_token_t *token,
                                         ctool_u32 end, ctool_u32 *index, ctool_u32 *code_out) {
    ctool_string_t text = token->spelling;
    char character;
    if (*index >= end) {
        return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                 "CupidC character escape is incomplete");
    }
    character = text.data[*index];
    (*index)++;
    if (character != '\\') {
        *code_out = (ctool_u32)(ctool_u8)character;
        return CTOOL_OK;
    }
    if (*index >= end) {
        return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                 "CupidC character escape is incomplete");
    }
    character = text.data[*index];
    (*index)++;
    if (character == '\'' || character == '"' || character == '?' || character == '\\') {
        *code_out = (ctool_u32)(ctool_u8)character;
        return CTOOL_OK;
    }
    if (character == 'a') {
        *code_out = 7u;
        return CTOOL_OK;
    }
    if (character == 'b') {
        *code_out = 8u;
        return CTOOL_OK;
    }
    if (character == 'f') {
        *code_out = 12u;
        return CTOOL_OK;
    }
    if (character == 'n') {
        *code_out = 10u;
        return CTOOL_OK;
    }
    if (character == 'r') {
        *code_out = 13u;
        return CTOOL_OK;
    }
    if (character == 't') {
        *code_out = 9u;
        return CTOOL_OK;
    }
    if (character == 'v') {
        *code_out = 11u;
        return CTOOL_OK;
    }
    if (character >= '0' && character <= '7') {
        ctool_u32 value = (ctool_u32)(character - '0');
        ctool_u32 count = 1u;
        while (*index < end && count < 3u && text.data[*index] >= '0' && text.data[*index] <= '7') {
            value = value * 8u + (ctool_u32)(text.data[*index] - '0');
            (*index)++;
            count++;
        }
        *code_out = value;
        return CTOOL_OK;
    }
    if (character == 'x') {
        ctool_u32 value = 0u;
        ctool_bool have_digit = CTOOL_FALSE;
        while (*index < end) {
            ctool_i32 digit = pp_integer_digit_value(text.data[*index]);
            if (digit < 0) {
                break;
            }
            have_digit = CTOOL_TRUE;
            if (value > (0xffffffffu - (ctool_u32)digit) / 16u) {
                return pp_if_parser_fail(parser, token, CTOOL_ERR_OVERFLOW,
                                         "CupidC hexadecimal character escape overflows");
            }
            value = value * 16u + (ctool_u32)digit;
            (*index)++;
        }
        if (have_digit == CTOOL_FALSE) {
            return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                     "CupidC hexadecimal character escape has no digits");
        }
        *code_out = value;
        return CTOOL_OK;
    }
    if (character == 'u' || character == 'U') {
        ctool_u32 required = character == 'u' ? 4u : 8u;
        ctool_u32 value = 0u;
        ctool_u32 count;
        if (end - *index < required) {
            return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                     "CupidC universal character escape is short");
        }
        for (count = 0u; count < required; count++) {
            ctool_i32 digit = pp_integer_digit_value(text.data[*index]);
            if (digit < 0) {
                return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                         "CupidC universal character escape is invalid");
            }
            value = value * 16u + (ctool_u32)digit;
            (*index)++;
        }
        if (value > 0x10ffffu || (value >= 0xd800u && value <= 0xdfffu) ||
            (value < 0x00a0u && value != 0x0024u && value != 0x0040u && value != 0x0060u)) {
            return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                     "CupidC universal character value is invalid");
        }
        *code_out = value;
        return CTOOL_OK;
    }
    if (character == 'e' && parser->context->request->gnu_extensions == CTOOL_TRUE) {
        *code_out = 27u;
        return CTOOL_OK;
    }
    return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT, "CupidC character escape is invalid");
}

typedef enum {
    PP_IF_CHARACTER_ORDINARY = 0,
    PP_IF_CHARACTER_WIDE,
    PP_IF_CHARACTER_UTF16,
    PP_IF_CHARACTER_UTF32
} pp_if_character_kind_t;

static ctool_status_t pp_if_parse_character(pp_if_parser_t *parser, const pp_token_t *token,
                                            pp_if_value_t *value_out) {
    ctool_string_t text = token->spelling;
    ctool_u32 prefix = 0u;
    pp_if_character_kind_t kind = PP_IF_CHARACTER_ORDINARY;
    ctool_u32 index;
    ctool_u32 end;
    ctool_u32 count = 0u;
    ctool_u64 value = 0ull;
    if (text.size < 3u) {
        return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                 "CupidC character constant is empty");
    }
    if (text.data[0] == 'L') {
        prefix = 1u;
        kind = PP_IF_CHARACTER_WIDE;
    } else if (text.data[0] == 'u') {
        prefix = 1u;
        kind = PP_IF_CHARACTER_UTF16;
    } else if (text.data[0] == 'U') {
        prefix = 1u;
        kind = PP_IF_CHARACTER_UTF32;
    }
    if (text.data[prefix] != '\'' || text.data[text.size - 1u] != '\'') {
        return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                 "CupidC character constant is malformed");
    }
    index = prefix + 1u;
    end = text.size - 1u;
    while (index < end) {
        ctool_u32 code = 0u;
        ctool_status_t status = pp_if_parse_escape(parser, token, end, &index, &code);
        if (status != CTOOL_OK) {
            return status;
        }
        count++;
        if (kind != PP_IF_CHARACTER_ORDINARY && count != 1u) {
            return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                     "CupidC wide character constant has multiple characters");
        }
        if (kind == PP_IF_CHARACTER_ORDINARY) {
            if (code > 0xffu || count > 4u) {
                return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                         "CupidC ordinary character constant is out of range");
            }
            value = (value << 8u) | (ctool_u64)code;
        } else {
            value = (ctool_u64)code;
        }
    }
    if (count == 0u) {
        return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                 "CupidC character constant is empty");
    }
    if (kind == PP_IF_CHARACTER_UTF16) {
        if (value > 0xffffull) {
            return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                     "CupidC char16 constant is out of range");
        }
        *value_out = pp_if_unsigned_value(value);
    } else if (kind == PP_IF_CHARACTER_UTF32) {
        if (value > 0xffffffffull) {
            return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                     "CupidC char32 constant is out of range");
        }
        *value_out = pp_if_unsigned_value(value);
    } else if (kind == PP_IF_CHARACTER_WIDE) {
        if (value > 0xffffffffull) {
            return pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                     "CupidC wide character is out of range");
        }
        if ((value & 0x80000000ull) != 0ull) {
            value |= 0xffffffff00000000ull;
        }
        *value_out = pp_if_signed_value(value);
    } else {
        if (count == 1u && (value & 0x80ull) != 0ull) {
            value |= PP_IF_U64_MAX ^ 0xffull;
        } else if (count > 1u && (value & 0x80000000ull) != 0ull) {
            value |= PP_IF_U64_MAX ^ 0xffffffffull;
        }
        *value_out = pp_if_signed_value(value);
    }
    return CTOOL_OK;
}

static ctool_u32 pp_if_binary_precedence(const pp_token_t *token) {
    if (pp_token_equal_literal(token, "||") == CTOOL_TRUE) {
        return 1u;
    }
    if (pp_token_equal_literal(token, "&&") == CTOOL_TRUE) {
        return 2u;
    }
    if (pp_token_equal_literal(token, "|") == CTOOL_TRUE) {
        return 3u;
    }
    if (pp_token_equal_literal(token, "^") == CTOOL_TRUE) {
        return 4u;
    }
    if (pp_token_equal_literal(token, "&") == CTOOL_TRUE) {
        return 5u;
    }
    if (pp_token_equal_literal(token, "==") == CTOOL_TRUE ||
        pp_token_equal_literal(token, "!=") == CTOOL_TRUE) {
        return 6u;
    }
    if (pp_token_equal_literal(token, "<") == CTOOL_TRUE ||
        pp_token_equal_literal(token, "<=") == CTOOL_TRUE ||
        pp_token_equal_literal(token, ">") == CTOOL_TRUE ||
        pp_token_equal_literal(token, ">=") == CTOOL_TRUE) {
        return 7u;
    }
    if (pp_token_equal_literal(token, "<<") == CTOOL_TRUE ||
        pp_token_equal_literal(token, ">>") == CTOOL_TRUE) {
        return 8u;
    }
    if (pp_token_equal_literal(token, "+") == CTOOL_TRUE ||
        pp_token_equal_literal(token, "-") == CTOOL_TRUE) {
        return 9u;
    }
    if (pp_token_equal_literal(token, "*") == CTOOL_TRUE ||
        pp_token_equal_literal(token, "/") == CTOOL_TRUE ||
        pp_token_equal_literal(token, "%") == CTOOL_TRUE) {
        return 10u;
    }
    return 0u;
}

static ctool_status_t pp_if_parse_expression(pp_if_parser_t *parser, ctool_u32 minimum_precedence,
                                             ctool_bool evaluate, ctool_bool allow_comma,
                                             pp_if_value_t *value_out);

static ctool_status_t pp_if_parse_prefix(pp_if_parser_t *parser, ctool_bool evaluate,
                                         pp_if_value_t *value_out) {
    pp_expand_node_t *node = parser->cursor;
    const pp_token_t *token;
    ctool_status_t status;
    if (node == (pp_expand_node_t *)0) {
        return pp_if_parser_fail(parser, (const pp_token_t *)0, CTOOL_ERR_INPUT,
                                 "CupidC conditional expression needs an operand");
    }
    token = &node->token;
    if (pp_token_equal_literal(token, "+") == CTOOL_TRUE ||
        pp_token_equal_literal(token, "-") == CTOOL_TRUE ||
        pp_token_equal_literal(token, "!") == CTOOL_TRUE ||
        pp_token_equal_literal(token, "~") == CTOOL_TRUE) {
        pp_if_value_t operand = pp_if_signed_value(0ull);
        if (parser->depth == PP_CONDITIONAL_EXPRESSION_DEPTH_LIMIT) {
            return pp_if_parser_fail(parser, token, CTOOL_ERR_LIMIT,
                                     "CupidC conditional expression nesting is too deep");
        }
        parser->depth++;
        parser->cursor = node->next;
        status = pp_if_parse_prefix(parser, evaluate, &operand);
        if (status == CTOOL_OK) {
            if (pp_token_equal_literal(token, "!") == CTOOL_TRUE) {
                *value_out = pp_if_signed_value(
                    evaluate == CTOOL_TRUE && pp_if_value_truth(operand) == CTOOL_FALSE ? 1ull
                                                                                        : 0ull);
            } else if (pp_token_equal_literal(token, "~") == CTOOL_TRUE) {
                *value_out = operand;
                value_out->bits = evaluate == CTOOL_TRUE ? ~operand.bits : 0ull;
            } else if (pp_token_equal_literal(token, "-") == CTOOL_TRUE) {
                *value_out = operand;
                if (evaluate == CTOOL_FALSE) {
                    value_out->bits = 0ull;
                } else if (operand.is_unsigned == CTOOL_FALSE && operand.bits == PP_IF_SIGN_BIT) {
                    status = pp_if_parser_fail(parser, token, CTOOL_ERR_OVERFLOW,
                                               "CupidC conditional unary minus overflows intmax");
                } else {
                    value_out->bits = 0ull - operand.bits;
                }
            } else {
                *value_out = operand;
                if (evaluate == CTOOL_FALSE) {
                    value_out->bits = 0ull;
                }
            }
        }
        parser->depth--;
        return status;
    }
    if (pp_token_equal_literal(token, "(") == CTOOL_TRUE) {
        pp_expand_node_t *close;
        if (parser->depth == PP_CONDITIONAL_EXPRESSION_DEPTH_LIMIT) {
            return pp_if_parser_fail(parser, token, CTOOL_ERR_LIMIT,
                                     "CupidC conditional expression nesting is too deep");
        }
        parser->depth++;
        parser->cursor = node->next;
        status = pp_if_parse_expression(parser, 0u, evaluate, CTOOL_TRUE, value_out);
        close = parser->cursor;
        if (status == CTOOL_OK && (close == (pp_expand_node_t *)0 ||
                                   pp_token_equal_literal(&close->token, ")") == CTOOL_FALSE)) {
            status = pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                       "CupidC conditional parenthesis is not closed");
        }
        if (status == CTOOL_OK && close != (pp_expand_node_t *)0) {
            parser->cursor = close->next;
        }
        parser->depth--;
        return status;
    }
    parser->cursor = node->next;
    if (token->kind == CTOOL_C_PP_TOKEN_NUMBER) {
        status = pp_if_parse_integer(parser, token, value_out);
    } else if (token->kind == CTOOL_C_PP_TOKEN_CHARACTER) {
        status = pp_if_parse_character(parser, token, value_out);
    } else if (token->kind == CTOOL_C_PP_TOKEN_IDENTIFIER) {
        if (pp_token_equal_literal(token, "defined") == CTOOL_TRUE) {
            status = pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                       "CupidC macro expansion produced a defined operator");
        } else {
            *value_out = pp_if_signed_value(0ull);
            status = CTOOL_OK;
        }
    } else {
        status = pp_if_parser_fail(parser, token, CTOOL_ERR_INPUT,
                                   "CupidC conditional operand is not an integer");
    }
    if (status == CTOOL_OK && evaluate == CTOOL_FALSE) {
        value_out->bits = 0ull;
    }
    return status;
}

static ctool_status_t pp_if_apply_binary(pp_if_parser_t *parser, const pp_token_t *operator_token,
                                         pp_if_value_t left, pp_if_value_t right,
                                         ctool_bool evaluate, pp_if_value_t *value_out) {
    ctool_bool common_unsigned = left.is_unsigned == CTOOL_TRUE || right.is_unsigned == CTOOL_TRUE
                                     ? CTOOL_TRUE
                                     : CTOOL_FALSE;
    ctool_bool comparison = pp_token_equal_literal(operator_token, "<") == CTOOL_TRUE ||
                                    pp_token_equal_literal(operator_token, "<=") == CTOOL_TRUE ||
                                    pp_token_equal_literal(operator_token, ">") == CTOOL_TRUE ||
                                    pp_token_equal_literal(operator_token, ">=") == CTOOL_TRUE ||
                                    pp_token_equal_literal(operator_token, "==") == CTOOL_TRUE ||
                                    pp_token_equal_literal(operator_token, "!=") == CTOOL_TRUE ||
                                    pp_token_equal_literal(operator_token, "&&") == CTOOL_TRUE ||
                                    pp_token_equal_literal(operator_token, "||") == CTOOL_TRUE
                                ? CTOOL_TRUE
                                : CTOOL_FALSE;
    if (comparison == CTOOL_TRUE) {
        *value_out = pp_if_signed_value(0ull);
    } else if (pp_token_equal_literal(operator_token, "<<") == CTOOL_TRUE ||
               pp_token_equal_literal(operator_token, ">>") == CTOOL_TRUE) {
        *value_out = left;
        value_out->bits = 0ull;
    } else {
        value_out->bits = 0ull;
        value_out->is_unsigned = common_unsigned;
    }
    if (evaluate == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "&&") == CTOOL_TRUE) {
        value_out->bits =
            pp_if_value_truth(left) == CTOOL_TRUE && pp_if_value_truth(right) == CTOOL_TRUE ? 1ull
                                                                                            : 0ull;
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "||") == CTOOL_TRUE) {
        value_out->bits =
            pp_if_value_truth(left) == CTOOL_TRUE || pp_if_value_truth(right) == CTOOL_TRUE ? 1ull
                                                                                            : 0ull;
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "==") == CTOOL_TRUE ||
        pp_token_equal_literal(operator_token, "!=") == CTOOL_TRUE) {
        ctool_bool equal = left.bits == right.bits ? CTOOL_TRUE : CTOOL_FALSE;
        value_out->bits = pp_token_equal_literal(operator_token, "==") == CTOOL_TRUE
                              ? (equal == CTOOL_TRUE ? 1ull : 0ull)
                              : (equal == CTOOL_TRUE ? 0ull : 1ull);
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "<") == CTOOL_TRUE ||
        pp_token_equal_literal(operator_token, "<=") == CTOOL_TRUE ||
        pp_token_equal_literal(operator_token, ">") == CTOOL_TRUE ||
        pp_token_equal_literal(operator_token, ">=") == CTOOL_TRUE) {
        ctool_bool less = common_unsigned == CTOOL_TRUE
                              ? (left.bits < right.bits ? CTOOL_TRUE : CTOOL_FALSE)
                              : pp_if_signed_less(left.bits, right.bits);
        ctool_bool equal = left.bits == right.bits ? CTOOL_TRUE : CTOOL_FALSE;
        if (pp_token_equal_literal(operator_token, "<") == CTOOL_TRUE) {
            value_out->bits = less == CTOOL_TRUE ? 1ull : 0ull;
        } else if (pp_token_equal_literal(operator_token, "<=") == CTOOL_TRUE) {
            value_out->bits = less == CTOOL_TRUE || equal == CTOOL_TRUE ? 1ull : 0ull;
        } else if (pp_token_equal_literal(operator_token, ">") == CTOOL_TRUE) {
            value_out->bits = less == CTOOL_FALSE && equal == CTOOL_FALSE ? 1ull : 0ull;
        } else {
            value_out->bits = less == CTOOL_FALSE ? 1ull : 0ull;
        }
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "&") == CTOOL_TRUE) {
        value_out->bits = left.bits & right.bits;
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "^") == CTOOL_TRUE) {
        value_out->bits = left.bits ^ right.bits;
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "|") == CTOOL_TRUE) {
        value_out->bits = left.bits | right.bits;
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "<<") == CTOOL_TRUE ||
        pp_token_equal_literal(operator_token, ">>") == CTOOL_TRUE) {
        ctool_u32 count;
        if (pp_if_is_negative(right) == CTOOL_TRUE || right.bits >= 64ull) {
            return pp_if_parser_fail(parser, operator_token, CTOOL_ERR_INPUT,
                                     "CupidC conditional shift count is invalid");
        }
        count = (ctool_u32)right.bits;
        if (pp_token_equal_literal(operator_token, "<<") == CTOOL_TRUE) {
            if (left.is_unsigned == CTOOL_FALSE &&
                ((left.bits & PP_IF_SIGN_BIT) != 0ull ||
                 (count != 0u && left.bits > (PP_IF_SIGNED_MAX >> count)))) {
                return pp_if_parser_fail(parser, operator_token, CTOOL_ERR_OVERFLOW,
                                         "CupidC signed conditional left shift overflows");
            }
            value_out->bits = left.bits << count;
        } else if (left.is_unsigned == CTOOL_TRUE || (left.bits & PP_IF_SIGN_BIT) == 0ull ||
                   count == 0u) {
            value_out->bits = left.bits >> count;
        } else {
            value_out->bits = (left.bits >> count) | (PP_IF_U64_MAX << (64u - count));
        }
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "+") == CTOOL_TRUE) {
        ctool_u64 result = left.bits + right.bits;
        if (common_unsigned == CTOOL_FALSE &&
            ((left.bits ^ result) & (right.bits ^ result) & PP_IF_SIGN_BIT) != 0ull) {
            return pp_if_parser_fail(parser, operator_token, CTOOL_ERR_OVERFLOW,
                                     "CupidC signed conditional addition overflows");
        }
        value_out->bits = result;
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "-") == CTOOL_TRUE) {
        ctool_u64 result = left.bits - right.bits;
        if (common_unsigned == CTOOL_FALSE &&
            ((left.bits ^ right.bits) & (left.bits ^ result) & PP_IF_SIGN_BIT) != 0ull) {
            return pp_if_parser_fail(parser, operator_token, CTOOL_ERR_OVERFLOW,
                                     "CupidC signed conditional subtraction overflows");
        }
        value_out->bits = result;
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "*") == CTOOL_TRUE) {
        if (common_unsigned == CTOOL_TRUE) {
            value_out->bits = left.bits * right.bits;
        } else {
            ctool_bool negative =
                ((left.bits ^ right.bits) & PP_IF_SIGN_BIT) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
            ctool_u64 left_magnitude = pp_if_signed_magnitude(left.bits);
            ctool_u64 right_magnitude = pp_if_signed_magnitude(right.bits);
            ctool_u64 limit = negative == CTOOL_TRUE ? PP_IF_SIGN_BIT : PP_IF_SIGNED_MAX;
            ctool_u64 magnitude;
            if (left_magnitude != 0ull && right_magnitude > limit / left_magnitude) {
                return pp_if_parser_fail(parser, operator_token, CTOOL_ERR_OVERFLOW,
                                         "CupidC signed conditional multiplication overflows");
            }
            magnitude = left_magnitude * right_magnitude;
            value_out->bits =
                negative == CTOOL_TRUE && magnitude != 0ull ? (~magnitude) + 1ull : magnitude;
        }
        return CTOOL_OK;
    }
    if (pp_token_equal_literal(operator_token, "/") == CTOOL_TRUE ||
        pp_token_equal_literal(operator_token, "%") == CTOOL_TRUE) {
        if (right.bits == 0ull) {
            return pp_if_parser_fail(parser, operator_token, CTOOL_ERR_INPUT,
                                     "CupidC conditional division by zero");
        }
        if (common_unsigned == CTOOL_TRUE) {
            value_out->bits = pp_token_equal_literal(operator_token, "/") == CTOOL_TRUE
                                  ? left.bits / right.bits
                                  : left.bits % right.bits;
        } else {
            ctool_bool left_negative =
                (left.bits & PP_IF_SIGN_BIT) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
            ctool_bool right_negative =
                (right.bits & PP_IF_SIGN_BIT) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
            ctool_u64 left_magnitude = pp_if_signed_magnitude(left.bits);
            ctool_u64 right_magnitude = pp_if_signed_magnitude(right.bits);
            ctool_u64 magnitude;
            ctool_bool negative;
            if (left.bits == PP_IF_SIGN_BIT && right.bits == PP_IF_U64_MAX) {
                return pp_if_parser_fail(parser, operator_token, CTOOL_ERR_OVERFLOW,
                                         "CupidC signed conditional division overflows");
            }
            if (pp_token_equal_literal(operator_token, "/") == CTOOL_TRUE) {
                magnitude = left_magnitude / right_magnitude;
                negative = left_negative != right_negative ? CTOOL_TRUE : CTOOL_FALSE;
            } else {
                magnitude = left_magnitude % right_magnitude;
                negative = left_negative;
            }
            value_out->bits =
                negative == CTOOL_TRUE && magnitude != 0ull ? (~magnitude) + 1ull : magnitude;
        }
        return CTOOL_OK;
    }
    return pp_if_parser_fail(parser, operator_token, CTOOL_ERR_INTERNAL,
                             "CupidC conditional operator is not implemented");
}

static ctool_status_t pp_if_parse_expression(pp_if_parser_t *parser, ctool_u32 minimum_precedence,
                                             ctool_bool evaluate, ctool_bool allow_comma,
                                             pp_if_value_t *value_out) {
    pp_if_value_t left = pp_if_signed_value(0ull);
    ctool_status_t status;
    status = pp_if_parse_prefix(parser, evaluate, &left);
    while (status == CTOOL_OK && parser->cursor != (pp_expand_node_t *)0) {
        pp_expand_node_t *operator_node = parser->cursor;
        ctool_u32 precedence = pp_if_binary_precedence(&operator_node->token);
        pp_if_value_t right = pp_if_signed_value(0ull);
        ctool_bool right_evaluate = evaluate;
        if (precedence == 0u || precedence < minimum_precedence) {
            break;
        }
        parser->cursor = operator_node->next;
        if (evaluate == CTOOL_TRUE &&
            pp_token_equal_literal(&operator_node->token, "&&") == CTOOL_TRUE &&
            pp_if_value_truth(left) == CTOOL_FALSE) {
            right_evaluate = CTOOL_FALSE;
        } else if (evaluate == CTOOL_TRUE &&
                   pp_token_equal_literal(&operator_node->token, "||") == CTOOL_TRUE &&
                   pp_if_value_truth(left) == CTOOL_TRUE) {
            right_evaluate = CTOOL_FALSE;
        }
        status =
            pp_if_parse_expression(parser, precedence + 1u, right_evaluate, allow_comma, &right);
        if (status == CTOOL_OK) {
            status =
                pp_if_apply_binary(parser, &operator_node->token, left, right, evaluate, &left);
        }
    }
    if (status == CTOOL_OK && minimum_precedence == 0u && parser->cursor != (pp_expand_node_t *)0 &&
        pp_token_equal_literal(&parser->cursor->token, "?") == CTOOL_TRUE) {
        pp_expand_node_t *question = parser->cursor;
        pp_if_value_t when_true = pp_if_signed_value(0ull);
        pp_if_value_t when_false = pp_if_signed_value(0ull);
        pp_expand_node_t *colon;
        ctool_bool condition = pp_if_value_truth(left);
        if (parser->depth == PP_CONDITIONAL_EXPRESSION_DEPTH_LIMIT) {
            return pp_if_parser_fail(parser, &question->token, CTOOL_ERR_LIMIT,
                                     "CupidC conditional expression nesting is too deep");
        }
        parser->depth++;
        parser->cursor = question->next;
        status = pp_if_parse_expression(
            parser, 0u,
            evaluate == CTOOL_TRUE && condition == CTOOL_TRUE ? CTOOL_TRUE : CTOOL_FALSE,
            CTOOL_TRUE, &when_true);
        colon = parser->cursor;
        if (status == CTOOL_OK && (colon == (pp_expand_node_t *)0 ||
                                   pp_token_equal_literal(&colon->token, ":") == CTOOL_FALSE)) {
            status = pp_if_parser_fail(parser, &question->token, CTOOL_ERR_INPUT,
                                       "CupidC conditional operator requires a colon");
        }
        if (status == CTOOL_OK && colon != (pp_expand_node_t *)0) {
            parser->cursor = colon->next;
            status = pp_if_parse_expression(
                parser, 0u,
                evaluate == CTOOL_TRUE && condition == CTOOL_FALSE ? CTOOL_TRUE : CTOOL_FALSE,
                CTOOL_FALSE, &when_false);
        }
        if (status == CTOOL_OK) {
            ctool_bool result_unsigned =
                when_true.is_unsigned == CTOOL_TRUE || when_false.is_unsigned == CTOOL_TRUE
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
            *value_out = condition == CTOOL_TRUE ? when_true : when_false;
            value_out->is_unsigned = result_unsigned;
            if (evaluate == CTOOL_FALSE) {
                value_out->bits = 0ull;
            }
            left = *value_out;
        }
        parser->depth--;
    }
    while (status == CTOOL_OK && minimum_precedence == 0u && allow_comma == CTOOL_TRUE &&
           parser->cursor != (pp_expand_node_t *)0 &&
           pp_token_equal_literal(&parser->cursor->token, ",") == CTOOL_TRUE) {
        pp_expand_node_t *comma = parser->cursor;
        pp_if_value_t right = pp_if_signed_value(0ull);
        if (evaluate == CTOOL_TRUE) {
            status = pp_if_parser_fail(parser, &comma->token, CTOOL_ERR_INPUT,
                                       "CupidC conditional comma operator is evaluated");
            break;
        }
        parser->cursor = comma->next;
        status = pp_if_parse_expression(parser, 0u, CTOOL_FALSE, CTOOL_FALSE, &right);
        if (status == CTOOL_OK) {
            left = right;
            left.bits = 0ull;
        }
    }
    if (status == CTOOL_OK) {
        *value_out = left;
    }
    return status;
}

static ctool_status_t pp_expand_condition_tokens(pp_context_t *context, const pp_token_t *tokens,
                                                 ctool_u32 begin, ctool_u32 end,
                                                 pp_expand_list_t *expanded_out) {
    pp_expand_list_t work;
    ctool_u32 index;
    ctool_status_t status;
    pp_expand_list_zero(&work);
    for (index = begin; index < end; index++) {
        pp_token_t token;
        status = pp_presume_token(context, &tokens[index], &token);
        if (status != CTOOL_OK) {
            return status;
        }
        status = pp_expand_list_append_copy(context, &work, &token, (const pp_hide_t *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        if (token.kind == CTOOL_C_PP_TOKEN_IDENTIFIER &&
            pp_token_equal_literal(&token, "defined") == CTOOL_TRUE) {
            work.tail->condition_defined = CTOOL_TRUE;
        }
    }
    pp_expand_list_zero(expanded_out);
    return pp_expand_work(context, &work, expanded_out);
}

ctool_status_t pp_evaluate_condition(pp_context_t *context, const pp_token_t *marker,
                                            const pp_token_t *tokens, ctool_u32 begin,
                                            ctool_u32 end, ctool_bool *value_out) {
    ctool_arena_t *arena = ctool_job_arena(context->job);
    ctool_arena_mark_t mark;
    ctool_u32 saved_expansion_node_count;
    ctool_bool saved_condition_expression;
    pp_expand_list_t expanded;
    pp_if_parser_t parser;
    pp_if_value_t value = pp_if_signed_value(0ull);
    ctool_status_t status;
    ctool_status_t rewound;
    if (begin == end) {
        return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_CONDITIONAL,
                                  "CupidC conditional requires an expression");
    }
    mark = ctool_arena_mark(arena);
    pp_expand_list_zero(&expanded);
    saved_expansion_node_count = context->expansion_node_count;
    saved_condition_expression = context->condition_expression;
    context->condition_expression = CTOOL_TRUE;
    status = pp_expand_condition_tokens(context, tokens, begin, end, &expanded);
    if (status == CTOOL_OK && expanded.head == (pp_expand_node_t *)0) {
        status = pp_if_expression_fail(context, marker, marker, CTOOL_ERR_INPUT,
                                       "CupidC conditional macro expansion is empty");
    }
    if (status == CTOOL_OK) {
        parser.context = context;
        parser.marker = marker;
        parser.cursor = expanded.head;
        parser.depth = 0u;
        status = pp_if_parse_expression(&parser, 0u, CTOOL_TRUE, CTOOL_FALSE, &value);
        if (status == CTOOL_OK && parser.cursor != (pp_expand_node_t *)0) {
            status = pp_if_parser_fail(&parser, &parser.cursor->token, CTOOL_ERR_INPUT,
                                       "CupidC conditional expression has trailing tokens");
        }
        if (status == CTOOL_OK) {
            *value_out = pp_if_value_truth(value);
        }
    }
    context->condition_expression = saved_condition_expression;
    context->expansion_node_count = saved_expansion_node_count;
    rewound = ctool_arena_rewind(arena, mark);
    if (rewound != CTOOL_OK) {
        if (status == CTOOL_OK) {
            pp_fail(context, rewound, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                    marker->location.column,
                    "CupidC conditional scratch storage could not be rewound");
        }
        return rewound;
    }
    return status;
}
