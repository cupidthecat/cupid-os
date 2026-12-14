/**
 * @file cupidc_constants.cc
 * @brief Evaluate integer constant expressions for bounds and pointer checks.
 *
 * Bounds and static initializers need a value at compile time. Runtime
 * expressions use the same arithmetic to recognize null pointer constants.
 */

#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "cupidc_types.h"
#include "cupidc_values.h"
#include "string.h"

/* Sign-extend signed words so conversion to a wide integer keeps their value.
 * Every operation reduces its result to the target type before reuse. */
cc_const_int_value_t cc_const_int(uint64_t bits, cc_type_t type) {
    if (type == TYPE_INT)
        bits = (uint64_t)(int64_t)(int32_t)bits;
    else if (type == TYPE_UINT)
        bits = (uint32_t)bits;
    cc_const_int_value_t result = {bits, type};
    return result;
}

static int cc_const_int_is_unsigned(cc_type_t type) {
    return type == TYPE_UINT || type == TYPE_U64;
}

static cc_type_t cc_const_int_common_type(cc_type_t left, cc_type_t right) {
    if (left == TYPE_U64 || right == TYPE_U64)
        return TYPE_U64;
    if (left == TYPE_I64 || right == TYPE_I64)
        return TYPE_I64;
    return left == TYPE_UINT || right == TYPE_UINT ? TYPE_UINT : TYPE_INT;
}

static int64_t cc_const_int_minimum(cc_type_t type) {
    return cc_is_wide_integer_type(type) ? (-9223372036854775807LL - 1) : (-2147483647 - 1);
}

static int64_t cc_const_int_maximum(cc_type_t type) {
    return cc_is_wide_integer_type(type) ? 9223372036854775807LL : 2147483647;
}

/* Keep diagnostics separate from the arithmetic. Runtime expression metadata
 * can stop tracking a constant without rejecting the emitted expression. */
static const char *cc_eval_const_int_binary(cc_token_type_t op, cc_const_int_value_t lhs,
                                            cc_const_int_value_t rhs, int evaluate,
                                            cc_const_int_value_t *out) {
    int shift = op == CC_TOK_SHL || op == CC_TOK_SHR;
    int truth = (op >= CC_TOK_EQEQ && op <= CC_TOK_GE) || op == CC_TOK_AND || op == CC_TOK_OR;
    cc_type_t type = shift ? lhs.type : cc_const_int_common_type(lhs.type, rhs.type);
    cc_type_t result_type = truth ? TYPE_INT : type;
    if (!evaluate) {
        *out = cc_const_int(0, result_type);
        return NULL;
    }

    uint64_t left = cc_const_int(lhs.bits, type).bits;
    uint64_t right = shift ? rhs.bits : cc_const_int(rhs.bits, type).bits;
    int64_t a = (int64_t)left;
    int64_t b = (int64_t)right;
    int is_unsigned = cc_const_int_is_unsigned(type);
    int64_t minimum = cc_const_int_minimum(type);
    int64_t maximum = cc_const_int_maximum(type);
    const char *overflow = "constant integer expression overflow";
    uint64_t result;

    switch (op) {
        case CC_TOK_PLUS:
            if (!is_unsigned && ((b > 0 && a > maximum - b) || (b < 0 && a < minimum - b)))
                return overflow;
            result = left + right;
            break;
        case CC_TOK_MINUS:
            if (!is_unsigned && ((b < 0 && a > maximum + b) || (b > 0 && a < minimum + b)))
                return overflow;
            result = left - right;
            break;
        case CC_TOK_STAR:
            if (!is_unsigned && a != 0 && b != 0) {
                if (a > 0) {
                    if ((b > 0 && a > maximum / b) || (b < 0 && b < minimum / a))
                        return overflow;
                } else if ((b > 0 && a < minimum / b) || (b < 0 && a < maximum / b)) {
                    return overflow;
                }
            }
            result = left * right;
            break;
        case CC_TOK_SLASH:
        case CC_TOK_PERCENT:
            if (right == 0)
                return "constant integer expression division by zero";
            if (!is_unsigned && a == minimum && b == -1)
                return overflow;
            if (is_unsigned)
                result = op == CC_TOK_SLASH ? left / right : left % right;
            else
                result = (uint64_t)(op == CC_TOK_SLASH ? a / b : a % b);
            break;
        case CC_TOK_SHL:
        case CC_TOK_SHR: {
            uint32_t width = cc_is_wide_integer_type(type) ? 64u : 32u;
            if (right >= width)
                return "constant integer expression shift count is out of range";
            uint32_t count = (uint32_t)right;
            if (op == CC_TOK_SHL) {
                if (!is_unsigned && (a < 0 || a > (maximum >> count)))
                    return overflow;
                result = left << count;
            } else {
                result = is_unsigned ? left >> count : (uint64_t)(a >> count);
            }
            break;
        }
        case CC_TOK_AMP:
            result = left & right;
            break;
        case CC_TOK_BOR:
            result = left | right;
            break;
        case CC_TOK_BXOR:
            result = left ^ right;
            break;
        case CC_TOK_EQEQ:
            result = left == right;
            break;
        case CC_TOK_NE:
            result = left != right;
            break;
        case CC_TOK_LT:
            result = is_unsigned ? left < right : a < b;
            break;
        case CC_TOK_GT:
            result = is_unsigned ? left > right : a > b;
            break;
        case CC_TOK_LE:
            result = is_unsigned ? left <= right : a <= b;
            break;
        case CC_TOK_GE:
            result = is_unsigned ? left >= right : a >= b;
            break;
        case CC_TOK_AND:
            result = left != 0 && right != 0;
            break;
        case CC_TOK_OR:
            result = left != 0 || right != 0;
            break;
        default:
            return "invalid constant integer operator";
    }
    *out = cc_const_int(result, result_type);
    return NULL;
}

static int cc_parse_const_int_value(cc_state_t *cc, int min_prec, int evaluate,
                                    cc_const_int_value_t *out);

static cc_type_t cc_const_cast_type(cc_state_t *cc) {
    int old_struct = cc->declarator.struct_index;
    cc_type_t old_base = cc->declarator.base;
    int old_depth = cc->declarator.pointer_depth;
    int old_count = cc->declarator.array_count;
    uint32_t old_const = cc->declarator.const_qualifiers;
    uint32_t old_base_const = cc->declarator.base_const_qualifiers;
    int old_typedef = cc->declarator.typedef_index;
    cc_type_t target = cc_parse_type(cc);
    int is_array = cc->declarator.array_count != 0;
    cc->declarator.struct_index = old_struct;
    cc->declarator.base = old_base;
    cc->declarator.pointer_depth = old_depth;
    cc->declarator.array_count = old_count;
    cc->declarator.const_qualifiers = old_const;
    cc->declarator.base_const_qualifiers = old_base_const;
    cc->declarator.typedef_index = old_typedef;
    if (is_array || (!cc_is_integer_scalar_type(target) && !cc_is_wide_integer_type(target))) {
        cc_error(cc, "constant integer cast requires an integer type");
        return TYPE_INT;
    }
    return target;
}

static int cc_parse_const_int_primary(cc_state_t *cc, int evaluate, cc_const_int_value_t *out) {
    cc_token_t token = cc_next(cc);
    if (token.type == CC_TOK_LPAREN) {
        if (cc_is_type_or_typedef(cc, cc_lex_peek(cc))) {
            cc_type_t target = cc_const_cast_type(cc);
            if (cc->error || !cc_expect(cc, CC_TOK_RPAREN) ||
                !cc_parse_const_int_primary(cc, evaluate, out))
                return 0;
            uint64_t bits = out->bits;
            if (target == TYPE_CHAR)
                *out = cc_const_int((uint8_t)bits, TYPE_INT);
            else if (target == TYPE_SHORT)
                *out = cc_const_int((uint64_t)(int64_t)(int16_t)bits, TYPE_INT);
            else if (target == TYPE_USHORT)
                *out = cc_const_int((uint16_t)bits, TYPE_INT);
            else
                *out = cc_const_int(bits, target);
            return 1;
        }
        return cc_parse_const_int_value(cc, 1, evaluate, out) && cc_expect(cc, CC_TOK_RPAREN);
    }
    if (token.type == CC_TOK_MINUS || token.type == CC_TOK_PLUS || token.type == CC_TOK_NOT ||
        token.type == CC_TOK_BNOT) {
        if (!cc_parse_const_int_primary(cc, evaluate, out))
            return 0;
        if (token.type == CC_TOK_NOT) {
            *out = cc_const_int(evaluate && out->bits == 0, TYPE_INT);
        } else if (evaluate && token.type == CC_TOK_MINUS) {
            if (!cc_const_int_is_unsigned(out->type) &&
                (int64_t)out->bits == cc_const_int_minimum(out->type)) {
                cc_error(cc, "constant integer expression overflow");
                return 0;
            }
            *out = cc_const_int(0ULL - out->bits, out->type);
        } else if (evaluate && token.type == CC_TOK_BNOT) {
            *out = cc_const_int(~out->bits, out->type);
        }
        return 1;
    }
    if (token.type == CC_TOK_WIDE_NUMBER) {
        *out = cc_const_int(cc_wide_literal_value(&token),
                            token.int_is_unsigned ? TYPE_U64 : TYPE_I64);
        return 1;
    }
    if (token.type == CC_TOK_NUMBER || token.type == CC_TOK_CHAR_LIT) {
        cc_type_t type =
            token.type == CC_TOK_NUMBER && token.int_is_unsigned ? TYPE_UINT : TYPE_INT;
        *out = cc_const_int((uint32_t)token.int_value, type);
        return 1;
    }
    if (token.type == CC_TOK_IDENT) {
        cc_symbol_t *sym = cc_sym_find(cc, token.text);
        if (sym && sym->is_const_int) {
            uint64_t bits = ((uint64_t)sym->const_int_high << 32) | sym->const_int_low;
            *out = cc_const_int(bits, sym->type);
            return 1;
        }
    }
    cc_error(cc, "expected constant integer");
    return 0;
}

static int cc_parse_const_int_value(cc_state_t *cc, int min_prec, int evaluate,
                                    cc_const_int_value_t *out) {
    if (!cc_parse_const_int_primary(cc, evaluate, out))
        return 0;
    while (!cc->error) {
        cc_token_type_t op = cc_lex_peek_type(cc);
        int prec = cc_precedence(op);
        if (prec < min_prec)
            break;
        cc_advance(cc);
        int rhs_active = evaluate && !(op == CC_TOK_AND && out->bits == 0) &&
                         !(op == CC_TOK_OR && out->bits != 0);
        cc_const_int_value_t rhs;
        if (!cc_parse_const_int_value(cc, prec + 1, rhs_active, &rhs))
            return 0;
        const char *diagnostic = cc_eval_const_int_binary(op, *out, rhs, evaluate, out);
        if (diagnostic) {
            cc_error(cc, diagnostic);
            return 0;
        }
    }
    if (min_prec == 1 && cc_match(cc, CC_TOK_QUESTION)) {
        int take_true = out->bits != 0;
        cc_const_int_value_t when_true, when_false;
        if (!cc_parse_const_int_value(cc, 1, evaluate && take_true, &when_true) ||
            !cc_expect(cc, CC_TOK_COLON) ||
            !cc_parse_const_int_value(cc, 1, evaluate && !take_true, &when_false))
            return 0;
        cc_type_t type = cc_const_int_common_type(when_true.type, when_false.type);
        *out = cc_const_int(take_true ? when_true.bits : when_false.bits, type);
    }
    return !cc->error;
}

int cc_parse_const_int_value_expr(cc_state_t *cc, cc_const_int_value_t *out) {
    return cc_parse_const_int_value(cc, 1, 1, out);
}

int cc_parse_const_int_expr(cc_state_t *cc, int32_t *out) {
    cc_const_int_value_t value;
    if (!cc_parse_const_int_value_expr(cc, &value))
        return 0;
    int is_unsigned = cc_const_int_is_unsigned(value.type);
    cc_type_t word_type = is_unsigned ? TYPE_UINT : TYPE_INT;
    if (cc_const_int(value.bits, word_type).bits != value.bits) {
        cc_error(cc, "constant integer expression does not fit a word");
        return 0;
    }
    *out = (int32_t)value.bits;
    return 1;
}

static uint32_t cc_integer_storage_width(cc_type_t type) {
    if (cc_is_wide_integer_type(type))
        return 8;
    if (cc_is_halfword_type(type))
        return 2;
    return type == TYPE_CHAR ? 1u : 4u;
}

static int cc_parse_static_integer_initializer(cc_state_t *cc, cc_type_t type, uint64_t *bits) {
    cc_token_t token;
    int negate;
    if (cc_take_floating_literal(cc, &token, &negate)) {
        int is_unsigned =
            type == TYPE_CHAR || type == TYPE_USHORT || type == TYPE_UINT || type == TYPE_U64;
        if (!cc_fp_literal_integer_value(token.fval, negate, is_unsigned,
                                         cc_integer_storage_width(type), bits)) {
            cc_error(cc, cc_is_wide_integer_type(type)
                             ? "floating literal is out of range for wide integer initializer"
                             : "floating literal is out of range for integer initializer");
            return 0;
        }
        return 1;
    }

    cc_const_int_value_t value;
    if (!cc_parse_const_int_value_expr(cc, &value))
        return 0;
    *bits = value.bits;
    return 1;
}

/* File and REPL enumerators retain the type of each explicit value. The
 * implicit successor uses that type, including its existing unsigned wrap. */
int cc_parse_enum_definition(cc_state_t *cc) {
    cc_advance(cc); /* enum */
    if (cc_lex_peek_type(cc) == CC_TOK_IDENT)
        cc_advance(cc); /* optional tag */
    if (!cc_expect(cc, CC_TOK_LBRACE))
        return 0;
    cc_const_int_value_t next = cc_const_int(0, TYPE_INT);
    int next_overflow = 0;
    while (cc_lex_peek_type(cc) != CC_TOK_RBRACE) {
        cc_token_t name = cc_next(cc);
        if (name.type != CC_TOK_IDENT) {
            cc_error(cc, "expected enum constant name");
            return 0;
        }
        if (cc_match(cc, CC_TOK_EQ)) {
            if (!cc_parse_const_int_value_expr(cc, &next))
                return 0;
        } else if (next_overflow) {
            cc_error(cc, "enum value overflow");
            return 0;
        }

        uint32_t width = cc_integer_storage_width(next.type);
        cc_symbol_t *symbol = cc_sym_add(cc, name.text, SYM_GLOBAL, next.type);
        if (!symbol || !cc_data_reserve(cc, width))
            return 0;
        uint32_t offset = cc->data_pos;
        symbol->address = cc->data_base + offset;
        symbol->is_const_int = 1;
        symbol->const_int_low = (uint32_t)next.bits;
        symbol->const_int_high = (uint32_t)(next.bits >> 32);
        cc->data_pos += width;
        if (!cc_write_constant_bytes(cc, offset, width, next.bits))
            return 0;

        next_overflow = !cc_const_int_is_unsigned(next.type) &&
                        (int64_t)next.bits == cc_const_int_maximum(next.type);
        if (!next_overflow)
            next = cc_const_int(next.bits + 1ULL, next.type);
        if (cc_lex_peek_type(cc) != CC_TOK_RBRACE && !cc_expect(cc, CC_TOK_COMMA))
            return 0;
    }
    return cc_expect(cc, CC_TOK_RBRACE);
}

int cc_parse_static_scalar_initializer(cc_state_t *cc, uint32_t offset, cc_type_t type,
                                       int align_strings) {
    int floating = cc_is_floating_scalar_type(type);
    int wide = cc_is_wide_integer_type(type);
    uint32_t width = type == TYPE_DOUBLE ? 8u : cc_integer_storage_width(type);
    if (!floating && !wide && cc_lex_peek_type(cc) == CC_TOK_STRING) {
        uint32_t address = cc_emit_adjacent_string_literal(cc, cc_next(cc));
        if (!address)
            return 0;
        if (align_strings)
            cc->data_pos = (cc->data_pos + 3u) & ~3u;
        return cc_patch_data32(cc, offset, address);
    }
    if (wide || cc_is_integer_scalar_type(type)) {
        uint64_t bits;
        return cc_parse_static_integer_initializer(cc, type, &bits) &&
               cc_write_constant_bytes(cc, offset, width, bits);
    }
    if (floating) {
        cc_token_t token;
        int negate;
        if (cc_take_floating_literal(cc, &token, &negate)) {
            uint64_t bits;
            double value = negate ? -token.fval : token.fval;
            if (type == TYPE_DOUBLE) {
                memcpy(&bits, &value, 8);
            } else {
                uint32_t word;
                float narrowed = (float)value;
                memcpy(&word, &narrowed, 4);
                bits = word;
            }
            return cc_write_constant_bytes(cc, offset, width, bits);
        }
    }

    cc_const_int_value_t value;
    if (!cc_parse_const_int_value_expr(cc, &value))
        return 0;
    uint64_t bits = value.bits;
    if (floating)
        bits = cc_integer_fp_bits(bits, cc_const_int_is_unsigned(value.type), type == TYPE_DOUBLE);
    return cc_write_constant_bytes(cc, offset, width, bits);
}

/* Preserve only integer constant expressions whose value can be reproduced
 * without invoking undefined arithmetic. The emitted runtime expression is
 * still authoritative; this side channel exists solely for C null pointer
 * constant rules and never folds or replaces generated code. */
int cc_eval_integer_constant_binary(cc_token_type_t op, uint32_t left_value, int left_is_unsigned,
                                    uint32_t right_value, int right_is_unsigned,
                                    cc_type_t operation_type, uint32_t *result,
                                    int *result_is_unsigned) {
    int shift = op == CC_TOK_SHL || op == CC_TOK_SHR;
    int unsigned_left = operation_type == TYPE_UINT || (!shift && left_is_unsigned);
    cc_const_int_value_t lhs = cc_const_int(left_value, unsigned_left ? TYPE_UINT : TYPE_INT);
    cc_const_int_value_t rhs = cc_const_int(right_value, right_is_unsigned ? TYPE_UINT : TYPE_INT);
    cc_const_int_value_t value;
    if (cc_eval_const_int_binary(op, lhs, rhs, 1, &value))
        return 0;
    *result = (uint32_t)value.bits;
    *result_is_unsigned = cc_const_int_is_unsigned(value.type);
    return 1;
}
