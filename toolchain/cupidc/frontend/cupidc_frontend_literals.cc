/**
 * @file cupidc_frontend_literals.cc
 * @brief Read literals and evaluate scalar constants in CupidC expressions.
 *
 * Decodes integer, floating and character spellings and computes
 * constant values used by expression checking.
 */

#include "cupidc_frontend_internal.h"

ctool_status_t cfront_integer_type(const cfront_context_t *context, ctool_u32 type,
                                          cfront_integer_type_t *integer_out,
                                          ctool_bool *is_integer_out) {
    ctool_c_type_node_t node;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_status_t status = cfront_underlying_type(context, type, &base, &qualifiers, &node);
    (void)qualifiers;
    *is_integer_out = CTOOL_FALSE;
    if (status != CTOOL_OK) {
        return status;
    }
    if (node.kind == CTOOL_C_TYPE_ENUM) {
        return cfront_integer_type(context, node.referenced_type, integer_out, is_integer_out);
    }
    if (cfront_integer_type_kind(node.kind) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    cfront_zero(integer_out, (ctool_u32)sizeof(*integer_out));
    integer_out->kind = node.kind;
    integer_out->type = base;
    switch (node.kind) {
        case CTOOL_C_TYPE_BOOL:
            integer_out->rank = 1u;
            integer_out->width = 1u;
            integer_out->is_unsigned = CTOOL_TRUE;
            break;
        case CTOOL_C_TYPE_CHAR:
        case CTOOL_C_TYPE_SIGNED_CHAR:
            integer_out->rank = 2u;
            integer_out->width = 8u;
            break;
        case CTOOL_C_TYPE_UNSIGNED_CHAR:
            integer_out->rank = 2u;
            integer_out->width = 8u;
            integer_out->is_unsigned = CTOOL_TRUE;
            break;
        case CTOOL_C_TYPE_SIGNED_SHORT:
            integer_out->rank = 3u;
            integer_out->width = 16u;
            break;
        case CTOOL_C_TYPE_UNSIGNED_SHORT:
            integer_out->rank = 3u;
            integer_out->width = 16u;
            integer_out->is_unsigned = CTOOL_TRUE;
            break;
        case CTOOL_C_TYPE_SIGNED_INT:
            integer_out->rank = 4u;
            integer_out->width = 32u;
            break;
        case CTOOL_C_TYPE_UNSIGNED_INT:
            integer_out->rank = 4u;
            integer_out->width = 32u;
            integer_out->is_unsigned = CTOOL_TRUE;
            break;
        case CTOOL_C_TYPE_SIGNED_LONG:
            integer_out->rank = 5u;
            integer_out->width = 32u;
            break;
        case CTOOL_C_TYPE_UNSIGNED_LONG:
            integer_out->rank = 5u;
            integer_out->width = 32u;
            integer_out->is_unsigned = CTOOL_TRUE;
            break;
        case CTOOL_C_TYPE_SIGNED_LONG_LONG:
            integer_out->rank = 6u;
            integer_out->width = 64u;
            break;
        case CTOOL_C_TYPE_UNSIGNED_LONG_LONG:
            integer_out->rank = 6u;
            integer_out->width = 64u;
            integer_out->is_unsigned = CTOOL_TRUE;
            break;
        default:
            return CTOOL_ERR_INTERNAL;
    }
    *is_integer_out = CTOOL_TRUE;
    return CTOOL_OK;
}

static ctool_c_type_kind_t cfront_unsigned_integer_kind(ctool_c_type_kind_t kind) {
    switch (kind) {
        case CTOOL_C_TYPE_SIGNED_INT:
            return CTOOL_C_TYPE_UNSIGNED_INT;
        case CTOOL_C_TYPE_SIGNED_LONG:
            return CTOOL_C_TYPE_UNSIGNED_LONG;
        case CTOOL_C_TYPE_SIGNED_LONG_LONG:
            return CTOOL_C_TYPE_UNSIGNED_LONG_LONG;
        default:
            return kind;
    }
}

ctool_status_t cfront_common_integer_type(cfront_context_t *context,
                                                 const cfront_integer_type_t *left,
                                                 const cfront_integer_type_t *right,
                                                 const ctool_c_pp_token_t *operator_token,
                                                 ctool_u32 *type_out) {
    ctool_c_type_kind_t kind;
    if (left->kind == right->kind) {
        kind = left->kind;
    } else if (left->is_unsigned == right->is_unsigned) {
        kind = left->rank > right->rank ? left->kind : right->kind;
    } else {
        const cfront_integer_type_t *unsigned_type = left->is_unsigned == CTOOL_TRUE ? left : right;
        const cfront_integer_type_t *signed_type = left->is_unsigned == CTOOL_TRUE ? right : left;
        if (unsigned_type->rank >= signed_type->rank) {
            kind = unsigned_type->kind;
        } else if (signed_type->width > unsigned_type->width) {
            kind = signed_type->kind;
        } else {
            kind = cfront_unsigned_integer_kind(signed_type->kind);
        }
    }
    return cfront_scalar_type(context, kind, operator_token, type_out);
}

ctool_status_t cfront_floating_type(const cfront_context_t *context, ctool_u32 type,
                                           ctool_bool *is_floating_out) {
    ctool_c_type_node_t node;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_status_t status = cfront_underlying_type(context, type, &base, &qualifiers, &node);
    (void)base;
    (void)qualifiers;
    if (status == CTOOL_OK) {
        *is_floating_out = node.kind == CTOOL_C_TYPE_FLOAT || node.kind == CTOOL_C_TYPE_DOUBLE ||
                                   node.kind == CTOOL_C_TYPE_LONG_DOUBLE
                               ? CTOOL_TRUE
                               : CTOOL_FALSE;
    }
    return status;
}

static ctool_bool cfront_decimal_digit(char value) {
    return value >= '0' && value <= '9' ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool cfront_body_floating_constant(ctool_string_t spelling) {
    ctool_u32 index = 0u;
    ctool_u32 digit_count = 0u;
    ctool_bool has_point = CTOOL_FALSE;
    ctool_bool has_exponent = CTOOL_FALSE;
    if (spelling.size >= 2u && spelling.data[0] == '0' &&
        (spelling.data[1] == 'x' || spelling.data[1] == 'X')) {
        for (index = 2u; index < spelling.size; index++) {
            if (spelling.data[index] == '.' || spelling.data[index] == 'p' ||
                spelling.data[index] == 'P') {
                return CTOOL_TRUE;
            }
        }
        return CTOOL_FALSE;
    } else {
        while (index < spelling.size && cfront_decimal_digit(spelling.data[index]) == CTOOL_TRUE) {
            digit_count++;
            index++;
        }
        if (index < spelling.size && spelling.data[index] == '.') {
            has_point = CTOOL_TRUE;
            index++;
            while (index < spelling.size &&
                   cfront_decimal_digit(spelling.data[index]) == CTOOL_TRUE) {
                digit_count++;
                index++;
            }
        }
        if (digit_count == 0u) {
            return CTOOL_FALSE;
        }
        if (index < spelling.size && (spelling.data[index] == 'e' || spelling.data[index] == 'E')) {
            has_exponent = CTOOL_TRUE;
            index++;
        } else if (has_point == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    if (has_exponent == CTOOL_TRUE) {
        ctool_u32 exponent_digits = 0u;
        if (index < spelling.size && (spelling.data[index] == '+' || spelling.data[index] == '-')) {
            index++;
        }
        while (index < spelling.size && cfront_decimal_digit(spelling.data[index]) == CTOOL_TRUE) {
            exponent_digits++;
            index++;
        }
        if (exponent_digits == 0u) {
            return CTOOL_FALSE;
        }
    }
    if (index < spelling.size && (spelling.data[index] == 'f' || spelling.data[index] == 'F' ||
                                  spelling.data[index] == 'l' || spelling.data[index] == 'L')) {
        index++;
    }
    return index == spelling.size ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_u32 cfront_u64_width(ctool_u64 value) {
    ctool_u32 width = 0u;
    while (value != 0ull) {
        value >>= 1u;
        width++;
    }
    return width;
}

ctool_bool cfront_u128_shifted_u64(ctool_u64 value, ctool_u32 shift,
                                          cfront_u128_t *result_out) {
    ctool_u32 width = cfront_u64_width(value);
    if (shift >= 128u || (width != 0u && width > 128u - shift)) {
        return CTOOL_FALSE;
    }
    if (shift == 0u) {
        result_out->high = 0ull;
        result_out->low = value;
    } else if (shift < 64u) {
        result_out->high = value >> (64u - shift);
        result_out->low = value << shift;
    } else {
        result_out->high = value << (shift - 64u);
        result_out->low = 0ull;
    }
    return CTOOL_TRUE;
}

ctool_bool cfront_u128_divide_u64(cfront_u128_t numerator, ctool_u64 denominator,
                                         ctool_u64 *quotient_out, ctool_u64 *remainder_out) {
    ctool_u64 quotient = 0ull;
    ctool_u64 remainder = 0ull;
    ctool_bool quotient_started = CTOOL_FALSE;
    ctool_u32 cursor = 128u;
    if (denominator == 0ull) {
        return CTOOL_FALSE;
    }
    while (cursor != 0u) {
        ctool_u32 bit_index = cursor - 1u;
        ctool_u32 bit = bit_index >= 64u ? (ctool_u32)((numerator.high >> (bit_index - 64u)) & 1ull)
                                         : (ctool_u32)((numerator.low >> bit_index) & 1ull);
        ctool_u64 gap = denominator - remainder;
        ctool_bool subtract =
            remainder >= gap || (bit != 0u && remainder + 1ull == gap) ? CTOOL_TRUE : CTOOL_FALSE;
        ctool_u32 quotient_bit = 0u;
        if (subtract == CTOOL_TRUE) {
            remainder =
                remainder >= gap ? remainder - gap + (ctool_u64)bit : remainder + 1ull - gap;
            quotient_bit = 1u;
        } else {
            remainder = remainder * 2ull + (ctool_u64)bit;
        }
        if (quotient_started == CTOOL_TRUE || quotient_bit != 0u) {
            if (quotient > 0x7fffffffffffffffull) {
                return CTOOL_FALSE;
            }
            quotient = (quotient << 1u) | (ctool_u64)quotient_bit;
            quotient_started = CTOOL_TRUE;
        }
        cursor--;
    }
    *quotient_out = quotient;
    *remainder_out = remainder;
    return CTOOL_TRUE;
}

void cfront_static_address_clear(cfront_expression_value_t *value) {
    value->static_address_known = CTOOL_FALSE;
    value->static_address_kind = CTOOL_C_INITIALIZER_ADDRESS_NONE;
    value->static_address_binding = CTOOL_C_AST_NONE;
    value->static_address_addend = 0;
}

void cfront_constant_value_clear(cfront_expression_value_t *value) {
    value->integer_constant_expression = CTOOL_FALSE;
    value->integer_constant_value_valid = CTOOL_FALSE;
    value->integer_constant_value.bits = 0ull;
    value->integer_constant_value.kind = CFRONT_INTEGER_SIGNED_32;
    value->void_cast_null_pointer_constant = CTOOL_FALSE;
    value->pointer_cast_zero = CTOOL_FALSE;
    cfront_static_address_clear(value);
}

void cfront_constant_integer_set(cfront_expression_value_t *value,
                                        cfront_integer_t constant) {
    cfront_constant_value_clear(value);
    value->integer_constant_expression = CTOOL_TRUE;
    value->integer_constant_value_valid = CTOOL_TRUE;
    value->integer_constant_value = constant;
}

ctool_status_t cfront_constant_integer_convert(cfront_context_t *context,
                                                      ctool_u32 target_type,
                                                      cfront_expression_value_t *value) {
    cfront_integer_type_t integer;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_status_t status;
    if (value->integer_constant_expression == CTOOL_FALSE) {
        value->void_cast_null_pointer_constant = CTOOL_FALSE;
        return CTOOL_OK;
    }
    status = cfront_integer_type(context, target_type, &integer, &is_integer);
    if (status != CTOOL_OK) {
        return status;
    }
    if (is_integer == CTOOL_FALSE) {
        cfront_constant_value_clear(value);
        return CTOOL_OK;
    }
    if (value->integer_constant_value_valid == CTOOL_TRUE) {
        value->integer_constant_value =
            cfront_integer_convert_to_type(value->integer_constant_value, &integer);
    }
    value->void_cast_null_pointer_constant = CTOOL_FALSE;
    return CTOOL_OK;
}

static ctool_bool cfront_integer_value_less_than(cfront_integer_t left, cfront_integer_t right) {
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

void cfront_constant_apply_unary(ctool_c_expression_operator_t operation,
                                        const cfront_expression_value_t *operand,
                                        cfront_expression_value_t *result) {
    cfront_integer_t value = operand->integer_constant_value;
    cfront_constant_value_clear(result);
    if (operand->integer_constant_expression == CTOOL_FALSE) {
        return;
    }
    result->integer_constant_expression = CTOOL_TRUE;
    if (operand->integer_constant_value_valid == CTOOL_FALSE) {
        return;
    }
    switch (operation) {
        case CTOOL_C_EXPRESSION_OPERATOR_UNARY_PLUS:
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE:
            if (cfront_integer_unsigned(value.kind) == CTOOL_FALSE &&
                cfront_integer_magnitude(&value) == (cfront_integer_width(value.kind) == 32u
                                                         ? 0x80000000ull
                                                         : 0x8000000000000000ull)) {
                return;
            }
            value.bits = cfront_integer_normalize_bits(0ull - value.bits, value.kind);
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_BITWISE_NOT:
            value.bits = cfront_integer_normalize_bits(~value.bits, value.kind);
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_NOT:
            value.bits = value.bits == 0ull ? 1ull : 0ull;
            value.kind = CFRONT_INTEGER_SIGNED_32;
            break;
        default:
            result->integer_constant_expression = CTOOL_FALSE;
            return;
    }
    result->integer_constant_value_valid = CTOOL_TRUE;
    result->integer_constant_value = value;
}

void cfront_constant_apply_binary(ctool_c_expression_operator_t operation,
                                         const cfront_expression_value_t *left,
                                         const cfront_expression_value_t *right,
                                         cfront_expression_value_t *result) {
    cfront_integer_t left_value = left->integer_constant_value;
    cfront_integer_t right_value = right->integer_constant_value;
    cfront_integer_t value = {0ull, CFRONT_INTEGER_SIGNED_32};
    ctool_bool valid = CTOOL_TRUE;
    cfront_constant_value_clear(result);
    if (left->integer_constant_expression == CTOOL_FALSE ||
        right->integer_constant_expression == CTOOL_FALSE) {
        return;
    }
    result->integer_constant_expression = CTOOL_TRUE;
    if (operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_AND ||
        operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_OR) {
        if (left->integer_constant_value_valid == CTOOL_FALSE) {
            return;
        }
        if ((operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_AND && left_value.bits == 0ull) ||
            (operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_OR && left_value.bits != 0ull)) {
            value.bits = operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_OR ? 1ull : 0ull;
        } else if (right->integer_constant_value_valid == CTOOL_TRUE) {
            value.bits = right_value.bits != 0ull ? 1ull : 0ull;
        } else {
            return;
        }
        result->integer_constant_value_valid = CTOOL_TRUE;
        result->integer_constant_value = value;
        return;
    }
    if (left->integer_constant_value_valid == CTOOL_FALSE ||
        right->integer_constant_value_valid == CTOOL_FALSE) {
        return;
    }
    value.kind = left_value.kind;
    switch (operation) {
        case CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY:
            if (cfront_integer_unsigned(value.kind) == CTOOL_TRUE) {
                value.bits =
                    cfront_integer_normalize_bits(left_value.bits * right_value.bits, value.kind);
            } else {
                ctool_bool negative =
                    cfront_integer_negative(&left_value) != cfront_integer_negative(&right_value)
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
                ctool_u64 left_magnitude = cfront_integer_magnitude(&left_value);
                ctool_u64 right_magnitude = cfront_integer_magnitude(&right_value);
                ctool_u64 limit =
                    negative == CTOOL_TRUE
                        ? (cfront_integer_width(value.kind) == 32u ? 0x80000000ull
                                                                   : 0x8000000000000000ull)
                        : (cfront_integer_width(value.kind) == 32u ? 0x7fffffffull
                                                                   : 0x7fffffffffffffffull);
                if (left_magnitude != 0ull && right_magnitude > limit / left_magnitude) {
                    valid = CTOOL_FALSE;
                } else {
                    value.bits = left_magnitude * right_magnitude;
                    if (negative == CTOOL_TRUE) {
                        value.bits = 0ull - value.bits;
                    }
                    value.bits = cfront_integer_normalize_bits(value.bits, value.kind);
                }
            }
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_DIVIDE:
        case CTOOL_C_EXPRESSION_OPERATOR_REMAINDER: {
            ctool_u64 divisor = cfront_integer_magnitude(&right_value);
            if (divisor == 0ull) {
                valid = CTOOL_FALSE;
            } else if (cfront_integer_unsigned(value.kind) == CTOOL_TRUE) {
                value.bits = operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE
                                 ? left_value.bits / right_value.bits
                                 : left_value.bits % right_value.bits;
            } else {
                ctool_u64 dividend = cfront_integer_magnitude(&left_value);
                if (cfront_integer_negative(&left_value) == CTOOL_TRUE &&
                    cfront_integer_negative(&right_value) == CTOOL_TRUE &&
                    dividend == (cfront_integer_width(value.kind) == 32u ? 0x80000000ull
                                                                         : 0x8000000000000000ull) &&
                    divisor == 1ull) {
                    valid = CTOOL_FALSE;
                } else if (operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE) {
                    ctool_bool negative = cfront_integer_negative(&left_value) !=
                                                  cfront_integer_negative(&right_value)
                                              ? CTOOL_TRUE
                                              : CTOOL_FALSE;
                    ctool_u64 quotient = dividend / divisor;
                    value.bits = negative == CTOOL_TRUE ? 0ull - quotient : quotient;
                } else {
                    ctool_u64 remainder = dividend % divisor;
                    value.bits = cfront_integer_negative(&left_value) == CTOOL_TRUE
                                     ? 0ull - remainder
                                     : remainder;
                }
                value.bits = cfront_integer_normalize_bits(value.bits, value.kind);
            }
            break;
        }
        case CTOOL_C_EXPRESSION_OPERATOR_ADD:
        case CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT: {
            ctool_bool subtract =
                operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT ? CTOOL_TRUE : CTOOL_FALSE;
            ctool_u64 bits = subtract == CTOOL_TRUE ? left_value.bits - right_value.bits
                                                    : left_value.bits + right_value.bits;
            bits = cfront_integer_normalize_bits(bits, value.kind);
            if (cfront_integer_unsigned(value.kind) == CTOOL_FALSE) {
                cfront_integer_t sum = {bits, value.kind};
                ctool_bool left_negative = cfront_integer_negative(&left_value);
                ctool_bool right_negative = cfront_integer_negative(&right_value);
                ctool_bool result_negative = cfront_integer_negative(&sum);
                if ((subtract == CTOOL_FALSE && left_negative == right_negative &&
                     result_negative != left_negative) ||
                    (subtract == CTOOL_TRUE && left_negative != right_negative &&
                     result_negative != left_negative)) {
                    valid = CTOOL_FALSE;
                }
            }
            value.bits = bits;
            break;
        }
        case CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT:
        case CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT:
            if (cfront_integer_negative(&right_value) == CTOOL_TRUE ||
                right_value.bits >= (ctool_u64)cfront_integer_width(left_value.kind)) {
                valid = CTOOL_FALSE;
            } else if (operation == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT) {
                ctool_u32 count = (ctool_u32)right_value.bits;
                if (cfront_integer_unsigned(left_value.kind) == CTOOL_FALSE &&
                    (cfront_integer_negative(&left_value) == CTOOL_TRUE ||
                     left_value.bits >
                         ((cfront_integer_width(left_value.kind) == 32u ? 0x7fffffffull
                                                                        : 0x7fffffffffffffffull) >>
                          count))) {
                    valid = CTOOL_FALSE;
                } else {
                    value.bits =
                        cfront_integer_normalize_bits(left_value.bits << count, left_value.kind);
                }
            } else if (cfront_integer_negative(&left_value) == CTOOL_TRUE) {
                ctool_u32 count = (ctool_u32)right_value.bits;
                value.bits = left_value.bits;
                if (count != 0u) {
                    ctool_u64 mask = cfront_integer_mask(left_value.kind);
                    ctool_u64 low = left_value.bits & mask;
                    value.bits = cfront_integer_normalize_bits(
                        (low >> count) | (mask ^ (mask >> count)), left_value.kind);
                }
            } else {
                value.bits = left_value.bits >> (ctool_u32)right_value.bits;
            }
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_LESS:
            value.bits =
                cfront_integer_value_less_than(left_value, right_value) == CTOOL_TRUE ? 1ull : 0ull;
            value.kind = CFRONT_INTEGER_SIGNED_32;
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL:
            value.bits =
                cfront_integer_value_less_than(right_value, left_value) == CTOOL_TRUE ? 0ull : 1ull;
            value.kind = CFRONT_INTEGER_SIGNED_32;
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_GREATER:
            value.bits =
                cfront_integer_value_less_than(right_value, left_value) == CTOOL_TRUE ? 1ull : 0ull;
            value.kind = CFRONT_INTEGER_SIGNED_32;
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL:
            value.bits =
                cfront_integer_value_less_than(left_value, right_value) == CTOOL_TRUE ? 0ull : 1ull;
            value.kind = CFRONT_INTEGER_SIGNED_32;
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_EQUAL:
        case CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL: {
            ctool_bool equal = left_value.bits == right_value.bits ? CTOOL_TRUE : CTOOL_FALSE;
            if (operation == CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL) {
                equal = equal == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
            }
            value.bits = equal == CTOOL_TRUE ? 1ull : 0ull;
            value.kind = CFRONT_INTEGER_SIGNED_32;
            break;
        }
        case CTOOL_C_EXPRESSION_OPERATOR_BITWISE_AND:
            value.bits =
                cfront_integer_normalize_bits(left_value.bits & right_value.bits, value.kind);
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_BITWISE_XOR:
            value.bits =
                cfront_integer_normalize_bits(left_value.bits ^ right_value.bits, value.kind);
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR:
            value.bits =
                cfront_integer_normalize_bits(left_value.bits | right_value.bits, value.kind);
            break;
        default:
            result->integer_constant_expression = CTOOL_FALSE;
            return;
    }
    if (valid == CTOOL_TRUE) {
        result->integer_constant_value_valid = CTOOL_TRUE;
        result->integer_constant_value = value;
    }
}

ctool_bool cfront_is_null_pointer_constant(const cfront_expression_value_t *value) {
    return (value->integer_constant_expression == CTOOL_TRUE &&
            value->integer_constant_value_valid == CTOOL_TRUE &&
            value->integer_constant_value.bits == 0ull) ||
                   value->void_cast_null_pointer_constant == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cfront_parse_body_integer_constant(cfront_context_t *context,
                                                         cfront_expression_value_t *value_out) {
    const ctool_c_pp_token_t *token = cfront_peek(context);
    cfront_integer_t value = {0ull, CFRONT_INTEGER_SIGNED_32};
    ctool_c_type_kind_t kind = CTOOL_C_TYPE_SIGNED_INT;
    ctool_c_expression_t expression;
    ctool_u32 type;
    ctool_status_t status;
    if (cfront_body_floating_constant(token->spelling) == CTOOL_TRUE) {
        ctool_u64 bits = 0ull;
        ctool_u32 high_bits = 0u;
        const char *error;
        char suffix = token->spelling.data[token->spelling.size - 1u];
        kind = suffix == 'f' || suffix == 'F'   ? CTOOL_C_TYPE_FLOAT
               : suffix == 'l' || suffix == 'L' ? CTOOL_C_TYPE_LONG_DOUBLE
                                                : CTOOL_C_TYPE_DOUBLE;
        status = ctool_c_floating_bits(token->spelling, kind, &bits, &high_bits, &error);
        if (status != CTOOL_OK) {
            if (status == CTOOL_ERR_INTERNAL || status == CTOOL_ERR_INVALID_ARGUMENT) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           token, "floating conversion produced an invalid encoding");
            }
            return cfront_emit_failure(context, status, CTOOL_C_PARSE_DIAG_EXPRESSION, token, error);
        }
        status = cfront_scalar_type(context, kind, token, &type);
        if (status != CTOOL_OK) {
            return status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
                           status == CTOOL_ERR_NO_MEMORY
                       ? cfront_storage_failure(context, status)
                       : status;
        }
        (void)cfront_advance(context);
        cfront_expression_init(&expression, CTOOL_C_EXPRESSION_FLOATING_CONSTANT, &token->location,
                               &token->physical_location);
        expression.type = type;
        expression.integer_bits = bits;
        expression.floating_high_bits = high_bits;
        status = cfront_append_expression(context, &expression, &value_out->expression);
        if (status == CTOOL_OK) {
            value_out->type = type;
            value_out->is_lvalue = CTOOL_FALSE;
            value_out->is_bit_field = CTOOL_FALSE;
            value_out->bit_width = 0u;
            value_out->address_forbidden = CTOOL_FALSE;
            cfront_constant_value_clear(value_out);
        }
        return status;
    }
    status =
        cfront_parse_number_token(context, token, CTOOL_C_PARSE_DIAG_EXPRESSION, &value, &kind);
    if (status != CTOOL_OK) {
        return status;
    }
    (void)cfront_advance(context);
    status = cfront_scalar_type(context, kind, token, &type);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    cfront_expression_init(&expression, CTOOL_C_EXPRESSION_INTEGER_CONSTANT, &token->location,
                           &token->physical_location);
    expression.type = type;
    expression.integer_bits = value.bits;
    status = cfront_append_expression(context, &expression, &value_out->expression);
    if (status == CTOOL_OK) {
        value_out->type = type;
        value_out->is_lvalue = CTOOL_FALSE;
        value_out->is_bit_field = CTOOL_FALSE;
        value_out->bit_width = 0u;
        value_out->address_forbidden = CTOOL_FALSE;
        cfront_constant_integer_set(value_out, value);
    }
    return status;
}

ctool_status_t cfront_append_folded_u32_constant(cfront_context_t *context,
                                                        const ctool_c_pp_token_t *operator_token,
                                                        ctool_u32 bits,
                                                        cfront_expression_value_t *value_out) {
    ctool_c_expression_t expression;
    ctool_u32 type;
    ctool_status_t status =
        cfront_scalar_type(context, CTOOL_C_TYPE_UNSIGNED_INT, operator_token, &type);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    cfront_expression_init(&expression, CTOOL_C_EXPRESSION_INTEGER_CONSTANT,
                           &operator_token->location, &operator_token->physical_location);
    expression.type = type;
    expression.integer_bits = bits;
    status = cfront_append_expression(context, &expression, &value_out->expression);
    if (status == CTOOL_OK) {
        value_out->type = type;
        value_out->is_lvalue = CTOOL_FALSE;
        value_out->is_bit_field = CTOOL_FALSE;
        value_out->bit_width = 0u;
        value_out->address_forbidden = CTOOL_FALSE;
        {
            cfront_integer_t value = {(ctool_u64)bits, CFRONT_INTEGER_UNSIGNED_32};
            cfront_constant_integer_set(value_out, value);
        }
    }
    return status;
}

ctool_status_t cfront_decode_character_constant(cfront_context_t *context,
                                                       const ctool_c_pp_token_t *token,
                                                       ctool_u32 diagnostic_code,
                                                       ctool_u32 *value_out) {
    ctool_u32 index;
    ctool_u32 value;
    ctool_u32 end;
    if (token->spelling.size < 3u || token->spelling.data[0] != '\'' ||
        token->spelling.data[token->spelling.size - 1u] != '\'') {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, diagnostic_code, token,
                                   "only ordinary narrow character constants are supported");
    }
    index = 1u;
    end = token->spelling.size - 1u;
    value = (ctool_u8)token->spelling.data[index++];
    if (value == (ctool_u32)'\\') {
        char escaped;
        if (index >= end) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, token,
                                       "character constant escape is incomplete");
        }
        escaped = token->spelling.data[index++];
        switch (escaped) {
            case '\'':
            case '"':
            case '?':
            case '\\':
                value = (ctool_u8)escaped;
                break;
            case 'a':
                value = 7u;
                break;
            case 'b':
                value = 8u;
                break;
            case 'f':
                value = 12u;
                break;
            case 'n':
                value = 10u;
                break;
            case 'r':
                value = 13u;
                break;
            case 't':
                value = 9u;
                break;
            case 'v':
                value = 11u;
                break;
            case 'x': {
                ctool_u32 digit;
                ctool_bool saw_digit = CTOOL_FALSE;
                value = 0u;
                while (index < end &&
                       ctool_c_digit_value(token->spelling.data[index], &digit) == CTOOL_TRUE) {
                    saw_digit = CTOOL_TRUE;
                    if (value > (255u - digit) / 16u) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_OVERFLOW, diagnostic_code, token,
                            "narrow character hexadecimal escape exceeds one target byte");
                    }
                    value = value * 16u + digit;
                    index++;
                }
                if (saw_digit == CTOOL_FALSE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, token,
                                               "character hexadecimal escape requires a digit");
                }
                break;
            }
            default:
                if (escaped >= '0' && escaped <= '7') {
                    ctool_u32 count = 1u;
                    value = (ctool_u32)(escaped - '0');
                    while (count < 3u && index < end && token->spelling.data[index] >= '0' &&
                           token->spelling.data[index] <= '7') {
                        value = value * 8u + (ctool_u32)(token->spelling.data[index] - '0');
                        index++;
                        count++;
                    }
                    if (value > 255u) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_OVERFLOW, diagnostic_code, token,
                            "narrow character octal escape exceeds one target byte");
                    }
                } else {
                    return cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, token,
                                               "character constant escape is unsupported");
                }
                break;
        }
    }
    if (index != end) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, diagnostic_code, token,
                                   diagnostic_code == CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION
                                       ? "multi-character constants are outside integer constant "
                                         "expressions"
                                       : "multi-character constants are outside this body slice");
    }
    if ((value & 0x80u) != 0u) {
        value |= 0xffffff00u;
    }
    *value_out = value;
    return CTOOL_OK;
}

ctool_status_t cfront_parse_body_character_constant(cfront_context_t *context,
                                                           cfront_expression_value_t *value_out) {
    const ctool_c_pp_token_t *token = cfront_peek(context);
    ctool_c_expression_t expression;
    ctool_u32 value = 0u;
    ctool_u32 type;
    ctool_status_t status =
        cfront_decode_character_constant(context, token, CTOOL_C_PARSE_DIAG_EXPRESSION, &value);
    if (status != CTOOL_OK) {
        return status;
    }
    (void)cfront_advance(context);
    status = cfront_scalar_type(context, CTOOL_C_TYPE_SIGNED_INT, token, &type);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    cfront_expression_init(&expression, CTOOL_C_EXPRESSION_INTEGER_CONSTANT, &token->location,
                           &token->physical_location);
    expression.type = type;
    expression.integer_bits = value;
    status = cfront_append_expression(context, &expression, &value_out->expression);
    if (status == CTOOL_OK) {
        value_out->type = type;
        value_out->is_lvalue = CTOOL_FALSE;
        value_out->is_bit_field = CTOOL_FALSE;
        value_out->bit_width = 0u;
        value_out->address_forbidden = CTOOL_FALSE;
        {
            cfront_integer_t constant = {
                cfront_integer_normalize_bits((ctool_u64)value, CFRONT_INTEGER_SIGNED_32),
                CFRONT_INTEGER_SIGNED_32};
            cfront_constant_integer_set(value_out, constant);
        }
    }
    return status;
}
