/**
 * @file cupidc_lex.cc
 * @brief Expand shell CupidC source and scan its tokens.
 *
 * Each invocation keeps macros, conditional branches and included paths
 * together. The driver supplies the source reader and memory allocator.
 * The scanner writes into the current token or the lookahead buffer.
 * Checkpoints let the parser retry a declaration or expression without
 * losing the current token, the pending token or the source line.
 * Decimal literals round directly to binary32 or binary64.
 */

#include "cupidc.h"
#include "string.h"

static int cc_is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int cc_is_alpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int cc_is_digit(char c) {
    return c >= '0' && c <= '9';
}

static int cc_is_alnum(char c) {
    return cc_is_alpha(c) || cc_is_digit(c);
}

static int cc_is_hexdigit(char c) {
    return cc_is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static char cc_peek_char(cc_state_t *cc) {
    if (cc->source[cc->pos] == '\0')
        return '\0';
    return cc->source[cc->pos];
}

static char cc_next_char(cc_state_t *cc) {
    char c = cc->source[cc->pos];
    if (c == '\0')
        return '\0';
    if (c == '\n')
        cc->line++;
    cc->pos++;
    return c;
}

static char cc_peek_char2(cc_state_t *cc) {
    if (cc->source[cc->pos] == '\0')
        return '\0';
    if (cc->source[cc->pos + 1] == '\0')
        return '\0';
    return cc->source[cc->pos + 1];
}

static int cc_is_integer_suffix(char c) {
    return c == 'u' || c == 'U' || c == 'l' || c == 'L';
}

static void cc_token_error(cc_token_t *token, const char *message) {
    int i = 0;
    while (message[i] && i < CC_MAX_STRING - 1) {
        token->text[i] = message[i];
        i++;
    }
    token->text[i] = '\0';
    token->type = CC_TOK_ERROR;
}

static void cc_finish_integer_literal(cc_state_t *cc, cc_token_t *token, int length,
                                      uint64_t value, int hexadecimal, const char *error) {
    char previous = '\0';
    int unsigned_suffix = 0;
    char first_long = '\0';
    int long_count = 0;
    int suffix_valid = 1;
    while (cc_is_integer_suffix(cc_peek_char(cc))) {
        char c = cc_next_char(cc);
        if (length < CC_MAX_IDENT - 1)
            token->text[length++] = c;
        else if (error == NULL)
            error = "numeric literal exceeds 95 characters";
        if (c == 'u' || c == 'U') {
            if (unsigned_suffix)
                suffix_valid = 0;
            unsigned_suffix = 1;
        } else {
            if (long_count == 0)
                first_long = c;
            else if (long_count != 1 || c != first_long || previous != first_long)
                suffix_valid = 0;
            long_count++;
        }
        previous = c;
    }
    if (error == NULL && !suffix_valid)
        error = "invalid integer literal suffix";
    if (error == NULL && !hexadecimal && !unsigned_suffix && value > 0x7fffffffffffffffULL)
        error = "integer literal overflow";
    if (error != NULL) {
        cc_token_error(token, error);
        return;
    }
    int wide = long_count == 2 || value > 0xffffffffULL;
    token->text[length] = '\0';
    token->type = wide ? CC_TOK_WIDE_NUMBER : CC_TOK_NUMBER;
    token->int_value = (int32_t)(uint32_t)value;
    token->int_high = (uint32_t)(value >> 32);
    token->int_is_unsigned =
        unsigned_suffix || value > (wide ? 0x7fffffffffffffffULL : 0x7fffffffULL);
}

/*
 * The 1536-bit workspace covers a full 95-character numeric token at the
 * binary64 subnormal boundary, including the shift needed for final rounding.
 */
#define CC_DECIMAL_BIG_LIMBS 48

typedef struct {
    uint32_t limb[CC_DECIMAL_BIG_LIMBS];
    uint32_t used;
} cc_big_uint_t;

static void cc_big_zero(cc_big_uint_t *value) {
    uint32_t index;
    value->used = 0u;
    for (index = 0u; index < CC_DECIMAL_BIG_LIMBS; index++)
        value->limb[index] = 0u;
}

static void cc_big_set_u32(cc_big_uint_t *value, uint32_t initial) {
    cc_big_zero(value);
    if (initial != 0u) {
        value->limb[0] = initial;
        value->used = 1u;
    }
}

static void cc_big_normalize(cc_big_uint_t *value) {
    while (value->used != 0u && value->limb[value->used - 1u] == 0u)
        value->used--;
}

static int cc_big_is_zero(const cc_big_uint_t *value) {
    return value->used == 0u;
}

static int cc_big_multiply_add(cc_big_uint_t *value, uint32_t multiplier, uint32_t addend) {
    uint64_t carry = (uint64_t)addend;
    uint32_t index;
    for (index = 0u; index < value->used; index++) {
        uint64_t product = (uint64_t)value->limb[index] * (uint64_t)multiplier + carry;
        value->limb[index] = (uint32_t)product;
        carry = product >> 32;
    }
    if (carry != 0ull) {
        if (value->used == CC_DECIMAL_BIG_LIMBS)
            return 0;
        value->limb[value->used++] = (uint32_t)carry;
    } else if (value->used == 0u && addend != 0u) {
        value->limb[0] = addend;
        value->used = 1u;
    }
    return 1;
}

static int cc_big_multiply_power_ten(cc_big_uint_t *value, uint32_t power) {
    while (power != 0u) {
        if (!cc_big_multiply_add(value, 10u, 0u))
            return 0;
        power--;
    }
    return 1;
}

static uint32_t cc_u32_width(uint32_t value) {
    uint32_t width = 0u;
    while (value != 0u) {
        value >>= 1;
        width++;
    }
    return width;
}

static uint32_t cc_big_width(const cc_big_uint_t *value) {
    if (value->used == 0u)
        return 0u;
    return (value->used - 1u) * 32u + cc_u32_width(value->limb[value->used - 1u]);
}

static int cc_big_compare(const cc_big_uint_t *left, const cc_big_uint_t *right) {
    uint32_t index;
    if (left->used != right->used)
        return left->used < right->used ? -1 : 1;
    index = left->used;
    while (index != 0u) {
        index--;
        if (left->limb[index] != right->limb[index])
            return left->limb[index] < right->limb[index] ? -1 : 1;
    }
    return 0;
}

static void cc_big_subtract(cc_big_uint_t *left, const cc_big_uint_t *right) {
    uint64_t borrow = 0ull;
    uint32_t index;
    for (index = 0u; index < left->used; index++) {
        uint64_t minuend = (uint64_t)left->limb[index];
        uint64_t subtrahend = (index < right->used ? (uint64_t)right->limb[index] : 0ull) + borrow;
        if (minuend < subtrahend) {
            left->limb[index] = (uint32_t)((1ull << 32) + minuend - subtrahend);
            borrow = 1ull;
        } else {
            left->limb[index] = (uint32_t)(minuend - subtrahend);
            borrow = 0ull;
        }
    }
    cc_big_normalize(left);
}

static int cc_big_shift_left_copy(const cc_big_uint_t *value, uint32_t shift,
                                  cc_big_uint_t *result) {
    uint32_t word_shift = shift / 32u;
    uint32_t bit_shift = shift % 32u;
    uint32_t index;
    cc_big_zero(result);
    if (value->used == 0u)
        return 1;
    if (word_shift >= CC_DECIMAL_BIG_LIMBS)
        return 0;
    for (index = 0u; index < value->used; index++) {
        uint32_t destination = index + word_shift;
        uint64_t part;
        if (destination >= CC_DECIMAL_BIG_LIMBS)
            return 0;
        part = (uint64_t)value->limb[index] << bit_shift;
        result->limb[destination] |= (uint32_t)part;
        if ((part >> 32) != 0ull) {
            if (destination + 1u >= CC_DECIMAL_BIG_LIMBS)
                return 0;
            result->limb[destination + 1u] |= (uint32_t)(part >> 32);
        }
    }
    result->used = value->used + word_shift + (bit_shift != 0u ? 1u : 0u);
    if (result->used > CC_DECIMAL_BIG_LIMBS)
        result->used = CC_DECIMAL_BIG_LIMBS;
    cc_big_normalize(result);
    return 1;
}

static void cc_big_shift_right_one(cc_big_uint_t *value) {
    uint32_t carry = 0u;
    uint32_t index = value->used;
    while (index != 0u) {
        uint32_t next_carry;
        index--;
        next_carry = value->limb[index] & 1u;
        value->limb[index] = (value->limb[index] >> 1) | (carry << 31);
        carry = next_carry;
    }
    cc_big_normalize(value);
}

static int cc_big_binary_exponent(const cc_big_uint_t *numerator, const cc_big_uint_t *denominator,
                                  int32_t *exponent_out) {
    int32_t exponent = (int32_t)cc_big_width(numerator) - (int32_t)cc_big_width(denominator);
    cc_big_uint_t scaled;
    if (exponent >= 0) {
        if (!cc_big_shift_left_copy(denominator, (uint32_t)exponent, &scaled))
            return 0;
        if (cc_big_compare(numerator, &scaled) < 0)
            exponent--;
    } else {
        if (!cc_big_shift_left_copy(numerator, (uint32_t)(0 - exponent), &scaled))
            return 0;
        if (cc_big_compare(&scaled, denominator) < 0)
            exponent--;
    }
    *exponent_out = exponent;
    return 1;
}

static int cc_big_round_ratio(const cc_big_uint_t *numerator_source,
                              const cc_big_uint_t *denominator_source, int32_t binary_scale,
                              uint64_t *rounded_out) {
    cc_big_uint_t numerator = *numerator_source;
    cc_big_uint_t denominator = *denominator_source;
    cc_big_uint_t shifted;
    cc_big_uint_t divisor;
    cc_big_uint_t remainder;
    cc_big_uint_t doubled;
    uint64_t quotient = 0ull;
    uint32_t quotient_shift;

    if (binary_scale >= 0) {
        if (!cc_big_shift_left_copy(&numerator, (uint32_t)binary_scale, &shifted))
            return 0;
        numerator = shifted;
    } else {
        if (!cc_big_shift_left_copy(&denominator, (uint32_t)(0 - binary_scale), &shifted))
            return 0;
        denominator = shifted;
    }

    remainder = numerator;
    if (cc_big_compare(&remainder, &denominator) >= 0) {
        quotient_shift = cc_big_width(&remainder) - cc_big_width(&denominator);
        if (quotient_shift >= 64u ||
            !cc_big_shift_left_copy(&denominator, quotient_shift, &divisor))
            return 0;
        for (;;) {
            if (cc_big_compare(&remainder, &divisor) >= 0) {
                cc_big_subtract(&remainder, &divisor);
                quotient |= 1ull << quotient_shift;
            }
            if (quotient_shift == 0u)
                break;
            quotient_shift--;
            cc_big_shift_right_one(&divisor);
        }
    }

    if (!cc_big_shift_left_copy(&remainder, 1u, &doubled))
        return 0;
    if (cc_big_compare(&doubled, &denominator) > 0 ||
        (cc_big_compare(&doubled, &denominator) == 0 && (quotient & 1ull) != 0ull))
        quotient++;
    *rounded_out = quotient;
    return 1;
}

/*
 * Convert one decimal token with integer arithmetic. The result is rounded
 * once to the requested IEEE width using round-to-nearest, ties-to-even.
 */
static const char *cc_decimal_floating_bits(const char *text, int target_bits, uint64_t *bits_out) {
    int index = 0;
    int digit_count = 0;
    int significant_digits = 0;
    int fractional_digits = 0;
    int after_point = 0;
    int exponent_negative = 0;
    uint32_t exponent_magnitude = 0u;
    cc_big_uint_t numerator;
    cc_big_uint_t denominator;
    int32_t decimal_exponent;
    int32_t adjusted_decimal_exponent;
    int32_t binary_exponent;
    uint32_t precision = target_bits == 32 ? 24u : 53u;
    int32_t minimum_normal_exponent = target_bits == 32 ? -126 : -1022;
    int32_t minimum_subnormal_exponent = target_bits == 32 ? -149 : -1074;
    int32_t maximum_binary_exponent = target_bits == 32 ? 127 : 1023;
    int32_t maximum_decimal_exponent = target_bits == 32 ? 38 : 308;
    int32_t minimum_decimal_exponent = target_bits == 32 ? -46 : -324;
    uint32_t exponent_bias = target_bits == 32 ? 127u : 1023u;
    uint32_t mantissa_width = target_bits == 32 ? 23u : 52u;
    uint64_t rounded;
    uint64_t normal_significand = 1ull << (precision - 1u);
    uint64_t infinity_bits = target_bits == 32 ? 0x7f800000ull : 0x7ff0000000000000ull;

    if (target_bits != 32 && target_bits != 64)
        return "decimal floating literal has an invalid target width";

    cc_big_zero(&numerator);
    while (text[index] != '\0' && text[index] != 'e' && text[index] != 'E') {
        char character = text[index++];
        uint32_t digit;
        if (character == '.') {
            if (after_point)
                return "decimal floating literal has more than one decimal point";
            after_point = 1;
            continue;
        }
        if (!cc_is_digit(character))
            return "decimal floating literal contains an invalid digit";
        digit_count++;
        digit = (uint32_t)(character - '0');
        if (significant_digits != 0 || digit != 0u)
            significant_digits++;
        if (after_point)
            fractional_digits++;
        if (!cc_big_multiply_add(&numerator, 10u, digit))
            return "decimal floating literal is too long";
    }

    if (digit_count == 0)
        return "decimal floating literal requires a digit";

    if (text[index] == 'e' || text[index] == 'E') {
        int exponent_digits = 0;
        index++;
        if (text[index] == '+' || text[index] == '-') {
            exponent_negative = text[index] == '-';
            index++;
        }
        while (cc_is_digit(text[index])) {
            uint32_t digit = (uint32_t)(text[index] - '0');
            if (exponent_magnitude > 1000u || exponent_magnitude * 10u + digit > 10000u)
                exponent_magnitude = 10000u;
            else
                exponent_magnitude = exponent_magnitude * 10u + digit;
            exponent_digits++;
            index++;
        }
        if (exponent_digits == 0)
            return "decimal floating literal exponent requires a digit";
    }

    if (text[index] != '\0')
        return "decimal floating literal has an invalid suffix";

    decimal_exponent =
        (exponent_negative ? 0 - (int32_t)exponent_magnitude : (int32_t)exponent_magnitude) -
        (int32_t)fractional_digits;

    if (cc_big_is_zero(&numerator)) {
        *bits_out = 0ull;
        return NULL;
    }

    adjusted_decimal_exponent = decimal_exponent + (int32_t)significant_digits - 1;
    if (adjusted_decimal_exponent > maximum_decimal_exponent) {
        *bits_out = infinity_bits;
        return NULL;
    }
    if (adjusted_decimal_exponent < minimum_decimal_exponent) {
        *bits_out = 0ull;
        return NULL;
    }

    cc_big_set_u32(&denominator, 1u);
    if (decimal_exponent >= 0) {
        if (!cc_big_multiply_power_ten(&numerator, (uint32_t)decimal_exponent))
            return "decimal floating literal exceeds the conversion capacity";
    } else if (!cc_big_multiply_power_ten(&denominator, (uint32_t)(0 - decimal_exponent))) {
        return "decimal floating literal exceeds the conversion capacity";
    }

    if (!cc_big_binary_exponent(&numerator, &denominator, &binary_exponent))
        return "decimal floating literal exceeds the conversion capacity";

    if (binary_exponent > maximum_binary_exponent) {
        *bits_out = infinity_bits;
        return NULL;
    }

    if (binary_exponent >= minimum_normal_exponent) {
        if (!cc_big_round_ratio(&numerator, &denominator,
                                (int32_t)(precision - 1u) - binary_exponent, &rounded))
            return "decimal floating literal exceeds the conversion capacity";
        if (rounded == (1ull << precision)) {
            rounded >>= 1;
            binary_exponent++;
        }
        if (binary_exponent > maximum_binary_exponent) {
            *bits_out = infinity_bits;
            return NULL;
        }
        if (rounded < normal_significand || rounded >= (1ull << precision))
            return "decimal floating literal conversion failed";
        *bits_out =
            ((uint64_t)((uint32_t)(binary_exponent + (int32_t)exponent_bias)) << mantissa_width) |
            (rounded - normal_significand);
        return NULL;
    }

    if (!cc_big_round_ratio(&numerator, &denominator, 0 - minimum_subnormal_exponent, &rounded))
        return "decimal floating literal exceeds the conversion capacity";
    if (rounded > normal_significand)
        return "decimal floating literal conversion failed";
    if (rounded == normal_significand)
        *bits_out = 1ull << mantissa_width;
    else
        *bits_out = rounded;
    return NULL;
}

static double cc_decimal_bits_as_double(uint64_t bits, int source_bits) {
    if (source_bits == 32) {
        uint32_t narrow_bits = (uint32_t)bits;
        float narrow;
        memcpy(&narrow, &narrow_bits, 4);
        return (double)narrow;
    }
    {
        double wide;
        memcpy(&wide, &bits, 8);
        return wide;
    }
}

static int cc_skip_whitespace(cc_state_t *cc) {
    for (;;) {
        char c = cc_peek_char(cc);

        /* Whitespace */
        if (cc_is_space(c)) {
            cc_next_char(cc);
            continue;
        }

        /* Line comment: // ... */
        if (c == '/' && cc_peek_char2(cc) == '/') {
            cc_next_char(cc);
            cc_next_char(cc);
            while (cc_peek_char(cc) != '\0' && cc_peek_char(cc) != '\n') {
                cc_next_char(cc);
            }
            continue;
        }

        /* Return the opening line if the comment reaches end of input. */
        if (c == '/' && cc_peek_char2(cc) == '*') {
            int line = cc->line;
            cc_next_char(cc);
            cc_next_char(cc);
            while (cc_peek_char(cc) != '*' || cc_peek_char2(cc) != '/') {
                if (cc_next_char(cc) == '\0')
                    return line;
            }
            cc_next_char(cc);
            cc_next_char(cc);
            continue;
        }
        return 0;
    }
}

static cc_token_type_t cc_check_keyword(const char *text) {
    if (strcmp(text, "int") == 0)
        return CC_TOK_INT;
    if (strcmp(text, "char") == 0)
        return CC_TOK_CHAR;
    if (strcmp(text, "void") == 0)
        return CC_TOK_VOID;
    if (strcmp(text, "U0") == 0)
        return CC_TOK_U0;
    if (strcmp(text, "U8") == 0)
        return CC_TOK_U8;
    if (strcmp(text, "uint8_t") == 0)
        return CC_TOK_U8;
    if (strcmp(text, "U16") == 0)
        return CC_TOK_U16;
    if (strcmp(text, "uint16_t") == 0)
        return CC_TOK_U16;
    if (strcmp(text, "U32") == 0)
        return CC_TOK_U32;
    if (strcmp(text, "uint32_t") == 0)
        return CC_TOK_U32;
    if (strcmp(text, "I8") == 0)
        return CC_TOK_I8;
    if (strcmp(text, "int8_t") == 0)
        return CC_TOK_I8;
    if (strcmp(text, "I16") == 0)
        return CC_TOK_I16;
    if (strcmp(text, "int16_t") == 0)
        return CC_TOK_I16;
    if (strcmp(text, "I32") == 0)
        return CC_TOK_I32;
    if (strcmp(text, "int32_t") == 0)
        return CC_TOK_I32;
    if (strcmp(text, "float") == 0)
        return CC_TOK_FLOAT;
    if (strcmp(text, "double") == 0)
        return CC_TOK_DOUBLE;
    if (strcmp(text, "float4") == 0)
        return CC_TOK_FLOAT4;
    if (strcmp(text, "double2") == 0)
        return CC_TOK_DOUBLE2;
    if (strcmp(text, "bool") == 0)
        return CC_TOK_BOOL;
    if (strcmp(text, "Bool") == 0)
        return CC_TOK_BOOL;
    if (strcmp(text, "if") == 0)
        return CC_TOK_IF;
    if (strcmp(text, "else") == 0)
        return CC_TOK_ELSE;
    if (strcmp(text, "while") == 0)
        return CC_TOK_WHILE;
    if (strcmp(text, "for") == 0)
        return CC_TOK_FOR;
    if (strcmp(text, "do") == 0)
        return CC_TOK_DO;
    if (strcmp(text, "return") == 0)
        return CC_TOK_RETURN;
    if (strcmp(text, "asm") == 0)
        return CC_TOK_ASM;
    if (strcmp(text, "break") == 0)
        return CC_TOK_BREAK;
    if (strcmp(text, "continue") == 0)
        return CC_TOK_CONTINUE;
    if (strcmp(text, "struct") == 0)
        return CC_TOK_STRUCT;
    if (strcmp(text, "class") == 0)
        return CC_TOK_CLASS;
    if (strcmp(text, "sizeof") == 0)
        return CC_TOK_SIZEOF;
    if (strcmp(text, "switch") == 0)
        return CC_TOK_SWITCH;
    if (strcmp(text, "case") == 0)
        return CC_TOK_CASE;
    if (strcmp(text, "default") == 0)
        return CC_TOK_DEFAULT;
    if (strcmp(text, "new") == 0)
        return CC_TOK_NEW;
    if (strcmp(text, "del") == 0)
        return CC_TOK_DEL;
    if (strcmp(text, "enum") == 0)
        return CC_TOK_ENUM;
    if (strcmp(text, "unsigned") == 0)
        return CC_TOK_UNSIGNED;
    if (strcmp(text, "signed") == 0)
        return CC_TOK_SIGNED;
    if (strcmp(text, "long") == 0)
        return CC_TOK_LONG;
    if (strcmp(text, "short") == 0)
        return CC_TOK_SHORT;
    if (strcmp(text, "U64") == 0)
        return CC_TOK_U64;
    if (strcmp(text, "uint64_t") == 0)
        return CC_TOK_U64;
    if (strcmp(text, "I64") == 0)
        return CC_TOK_I64;
    if (strcmp(text, "int64_t") == 0)
        return CC_TOK_I64;
    if (strcmp(text, "typedef") == 0)
        return CC_TOK_TYPEDEF;
    if (strcmp(text, "const") == 0)
        return CC_TOK_CONST;
    if (strcmp(text, "static") == 0)
        return CC_TOK_STATIC;
    if (strcmp(text, "extern") == 0)
        return CC_TOK_EXTERN;
    if (strcmp(text, "inline") == 0)
        return CC_TOK_INLINE;
    if (strcmp(text, "register") == 0)
        return CC_TOK_REGISTER;
    if (strcmp(text, "restrict") == 0)
        return CC_TOK_RESTRICT;
    if (strcmp(text, "__restrict") == 0)
        return CC_TOK_RESTRICT;
    if (strcmp(text, "__restrict__") == 0)
        return CC_TOK_RESTRICT;
    if (strcmp(text, "goto") == 0)
        return CC_TOK_GOTO;
    if (strcmp(text, "__attribute__") == 0)
        return CC_TOK_ATTRIBUTE;
    if (strcmp(text, "volatile") == 0)
        return CC_TOK_VOLATILE;
    if (strcmp(text, "reg") == 0)
        return CC_TOK_REG;
    if (strcmp(text, "noreg") == 0)
        return CC_TOK_NOREG;
    return CC_TOK_IDENT;
}

void cc_lex_init(cc_state_t *cc, const char *source) {
    cc->source = source;
    cc->pos = 0;
    cc->line = 1;
    cc->has_peek = 0;
}

static char cc_parse_escape(cc_state_t *cc) {
    char c = cc_next_char(cc);
    switch (c) {
        case 'n':
            return '\n';
        case 't':
            return '\t';
        case 'r':
            return '\r';
        case 'b':
            return '\b';
        case '\\':
            return '\\';
        case '\'':
            return '\'';
        case '"':
            return '"';
        case '0':
            return '\0';
        case 'x': {
            /* Hexadecimal escape: \xNN */
            char h1 = cc_next_char(cc);
            char h2 = cc_next_char(cc);
            int v1 = (h1 >= '0' && h1 <= '9')   ? (h1 - '0')
                     : (h1 >= 'a' && h1 <= 'f') ? (h1 - 'a' + 10)
                     : (h1 >= 'A' && h1 <= 'F') ? (h1 - 'A' + 10)
                                                : 0;
            int v2 = (h2 >= '0' && h2 <= '9')   ? (h2 - '0')
                     : (h2 >= 'a' && h2 <= 'f') ? (h2 - 'a' + 10)
                     : (h2 >= 'A' && h2 <= 'F') ? (h2 - 'A' + 10)
                                                : 0;
            return (char)((v1 << 4) | v2);
        }
        default:
            return c;
    }
}

static void cc_scan_token(cc_state_t *cc, cc_token_t *tok) {
    int comment_line = cc_skip_whitespace(cc);
    memset(tok, 0, sizeof(*tok));
    if (comment_line) {
        tok->line = comment_line;
        cc_token_error(tok, "unterminated block comment");
        return;
    }
    tok->line = cc->line;

    char c = cc_peek_char(cc);

    /* End of file */
    if (c == '\0') {
        tok->type = CC_TOK_EOF;
        tok->text[0] = '\0';
        return;
    }

    /* Identifier or keyword */
    if (cc_is_alpha(c)) {
        int i = 0;
        while (cc_is_alnum(cc_peek_char(cc)) && i < CC_MAX_IDENT - 1) {
            tok->text[i++] = cc_next_char(cc);
        }
        tok->text[i] = '\0';
        if (cc_is_alnum(cc_peek_char(cc))) {
            while (cc_is_alnum(cc_peek_char(cc)))
                cc_next_char(cc);
            cc_token_error(tok, "identifier exceeds 95 characters");
            return;
        }
        tok->type = cc_check_keyword(tok->text);

        /* Built-in constants: NULL, true, false -> integer literals */
        if (tok->type == CC_TOK_IDENT) {
            if (strcmp(tok->text, "NULL") == 0) {
                tok->type = CC_TOK_NUMBER;
                tok->int_value = 0;
            } else if (strcmp(tok->text, "true") == 0) {
                tok->type = CC_TOK_NUMBER;
                tok->int_value = 1;
            } else if (strcmp(tok->text, "false") == 0) {
                tok->type = CC_TOK_NUMBER;
                tok->int_value = 0;
            }
        }

        return;
    }

    /* Number literal (integer or float) */
    /* Also handle leading-dot floats like .5 - '.' followed by a digit. */
    if (cc_is_digit(c) || (c == '.' && cc_is_digit(cc_peek_char2(cc)))) {
        int i = 0;
        uint64_t integer_value = 0u;
        int is_float = 0;
        int f_suffix = 0;
        int literal_too_long = 0;
        int integer_overflow = 0;

        /* Check for hex: 0x... or 0X... (integer only - no hex floats) */
        if (c == '0' && (cc_peek_char2(cc) == 'x' || cc_peek_char2(cc) == 'X')) {
            int hex_digits = 0;
            tok->text[i++] = cc_next_char(cc); /* '0' */
            tok->text[i++] = cc_next_char(cc); /* 'x'/'X' */
            while (cc_is_hexdigit(cc_peek_char(cc))) {
                char h = cc_next_char(cc);
                uint32_t digit = 0u;
                hex_digits++;
                if (i < CC_MAX_IDENT - 1)
                    tok->text[i++] = h;
                else
                    literal_too_long = 1;
                if (h >= '0' && h <= '9')
                    digit = (uint32_t)(h - '0');
                else if (h >= 'a' && h <= 'f')
                    digit = (uint32_t)(h - 'a' + 10);
                else if (h >= 'A' && h <= 'F')
                    digit = (uint32_t)(h - 'A' + 10);
                if (!integer_overflow) {
                    if (integer_value > 0x0fffffffffffffffULL)
                        integer_overflow = 1;
                    else
                        integer_value = integer_value * 16u + digit;
                }
            }

            const char *error = NULL;
            if (hex_digits == 0)
                error = "expected hexadecimal digits";
            else if (literal_too_long)
                error = "numeric literal exceeds 95 characters";
            else if (integer_overflow)
                error = "integer literal overflow";
            cc_finish_integer_literal(cc, tok, i, integer_value, 1, error);
            return;
        }

        /* Decimal integer part (may be empty for ".5") */
        while (cc_is_digit(cc_peek_char(cc))) {
            char d = cc_next_char(cc);
            if (i < CC_MAX_IDENT - 1) {
                tok->text[i++] = d;
            } else {
                literal_too_long = 1;
            }
            if (!integer_overflow) {
                uint32_t digit = (uint32_t)(d - '0');
                if (integer_value > 1844674407370955161ULL ||
                    (integer_value == 1844674407370955161ULL && digit > 5u))
                    integer_overflow = 1;
                else
                    integer_value = integer_value * 10u + digit;
            }
        }

        /* Fractional part */
        if (cc_peek_char(cc) == '.') {
            is_float = 1;
            if (i < CC_MAX_IDENT - 1)
                tok->text[i++] = cc_next_char(cc); /* '.' */
            else {
                cc_next_char(cc);
                literal_too_long = 1;
            }
            while (cc_is_digit(cc_peek_char(cc))) {
                char digit = cc_next_char(cc);
                if (i < CC_MAX_IDENT - 1)
                    tok->text[i++] = digit;
                else
                    literal_too_long = 1;
            }
        }

        /* Exponent */
        if (cc_peek_char(cc) == 'e' || cc_peek_char(cc) == 'E') {
            is_float = 1;
            if (i < CC_MAX_IDENT - 1)
                tok->text[i++] = cc_next_char(cc); /* 'e'/'E' */
            else {
                cc_next_char(cc);
                literal_too_long = 1;
            }
            if (cc_peek_char(cc) == '+' || cc_peek_char(cc) == '-') {
                char sign = cc_next_char(cc);
                if (i < CC_MAX_IDENT - 1)
                    tok->text[i++] = sign;
                else
                    literal_too_long = 1;
            }
            while (cc_is_digit(cc_peek_char(cc))) {
                char digit = cc_next_char(cc);
                if (i < CC_MAX_IDENT - 1)
                    tok->text[i++] = digit;
                else
                    literal_too_long = 1;
            }
        }

        /* 'f'/'F' suffix forces 32-bit; consume but don't add to text */
        if (cc_peek_char(cc) == 'f' || cc_peek_char(cc) == 'F') {
            is_float = 1;
            f_suffix = 1;
            if (i >= CC_MAX_IDENT - 1)
                literal_too_long = 1;
            cc_next_char(cc);
        }

        if (is_float) {
            uint64_t literal_bits;
            int literal_width = f_suffix ? 32 : 64;
            const char *literal_error;
            if (literal_too_long) {
                cc_token_error(tok, "numeric literal exceeds 95 characters");
                return;
            }
            tok->text[i] = '\0';
            literal_error = cc_decimal_floating_bits(tok->text, literal_width, &literal_bits);
            if (literal_error != NULL) {
                cc_token_error(tok, literal_error);
                return;
            }
            tok->type = CC_TOK_FLIT;
            tok->fval = cc_decimal_bits_as_double(literal_bits, literal_width);
            tok->flit_bits = literal_width;
            return;
        }

        const char *error = NULL;
        if (literal_too_long)
            error = "numeric literal exceeds 95 characters";
        else if (integer_overflow)
            error = "integer literal overflow";
        cc_finish_integer_literal(cc, tok, i, integer_value, 0, error);
        return;
    }

    /* String literal */
    if (c == '"') {
        cc_next_char(cc); /* consume opening quote */
        int i = 0;
        int overflow = 0;
        while (cc_peek_char(cc) != '"' && cc_peek_char(cc) != '\0') {
            char value;
            if (cc_peek_char(cc) == '\\') {
                cc_next_char(cc); /* consume backslash */
                value = cc_parse_escape(cc);
            } else {
                value = cc_next_char(cc);
            }
            if (i < CC_MAX_STRING - 1)
                tok->text[i++] = value;
            else
                overflow = 1;
        }
        tok->text[i] = '\0';
        tok->int_value = i; /* store string length */
        if (cc_next_char(cc) != '"') {
            cc_token_error(tok, "unterminated string literal");
            return;
        }
        if (overflow) {
            cc_token_error(tok, "string literal is too long; split it into adjacent literals");
            return;
        }
        tok->type = CC_TOK_STRING;
        return;
    }

    /* Character literal */
    if (c == '\'') {
        cc_next_char(cc); /* consume opening quote */
        if (cc_peek_char(cc) == '\\') {
            cc_next_char(cc);
            tok->int_value = (int32_t)(unsigned char)cc_parse_escape(cc);
        } else {
            tok->int_value = (int32_t)(unsigned char)cc_next_char(cc);
        }
        tok->text[0] = (char)tok->int_value;
        tok->text[1] = '\0';
        if (cc_peek_char(cc) != '\'') {
            cc_token_error(tok, "unterminated character literal");
            return;
        }
        cc_next_char(cc);
        tok->type = CC_TOK_CHAR_LIT;
        return;
    }

    /* Operators and delimiters */
    cc_next_char(cc); /* consume first character */

    switch (c) {
        case '+':
            if (cc_peek_char(cc) == '+') {
                cc_next_char(cc);
                tok->type = CC_TOK_PLUSPLUS;
                tok->text[0] = '+';
                tok->text[1] = '+';
                tok->text[2] = '\0';
            } else if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_PLUSEQ;
                tok->text[0] = '+';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else {
                tok->type = CC_TOK_PLUS;
                tok->text[0] = '+';
                tok->text[1] = '\0';
            }
            break;

        case '-':
            if (cc_peek_char(cc) == '-') {
                cc_next_char(cc);
                tok->type = CC_TOK_MINUSMINUS;
                tok->text[0] = '-';
                tok->text[1] = '-';
                tok->text[2] = '\0';
            } else if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_MINUSEQ;
                tok->text[0] = '-';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else if (cc_peek_char(cc) == '>') {
                cc_next_char(cc);
                tok->type = CC_TOK_ARROW;
                tok->text[0] = '-';
                tok->text[1] = '>';
                tok->text[2] = '\0';
            } else {
                tok->type = CC_TOK_MINUS;
                tok->text[0] = '-';
                tok->text[1] = '\0';
            }
            break;

        case '*':
            if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_STAREQ;
                tok->text[0] = '*';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else {
                tok->type = CC_TOK_STAR;
                tok->text[0] = '*';
                tok->text[1] = '\0';
            }
            break;

        case '/':
            if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_SLASHEQ;
                tok->text[0] = '/';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else {
                tok->type = CC_TOK_SLASH;
                tok->text[0] = '/';
                tok->text[1] = '\0';
            }
            break;

        case '%':
            if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_PERCENTEQ;
                tok->text[0] = '%';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else {
                tok->type = CC_TOK_PERCENT;
                tok->text[0] = '%';
                tok->text[1] = '\0';
            }
            break;

        case '=':
            if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_EQEQ;
                tok->text[0] = '=';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else {
                tok->type = CC_TOK_EQ;
                tok->text[0] = '=';
                tok->text[1] = '\0';
            }
            break;

        case '!':
            if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_NE;
                tok->text[0] = '!';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else {
                tok->type = CC_TOK_NOT;
                tok->text[0] = '!';
                tok->text[1] = '\0';
            }
            break;

        case '<':
            if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_LE;
                tok->text[0] = '<';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else if (cc_peek_char(cc) == '<') {
                cc_next_char(cc);
                if (cc_peek_char(cc) == '=') {
                    cc_next_char(cc);
                    tok->type = CC_TOK_SHLEQ;
                    tok->text[0] = '<';
                    tok->text[1] = '<';
                    tok->text[2] = '=';
                    tok->text[3] = '\0';
                } else {
                    tok->type = CC_TOK_SHL;
                    tok->text[0] = '<';
                    tok->text[1] = '<';
                    tok->text[2] = '\0';
                }
            } else {
                tok->type = CC_TOK_LT;
                tok->text[0] = '<';
                tok->text[1] = '\0';
            }
            break;

        case '>':
            if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_GE;
                tok->text[0] = '>';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else if (cc_peek_char(cc) == '>') {
                cc_next_char(cc);
                if (cc_peek_char(cc) == '=') {
                    cc_next_char(cc);
                    tok->type = CC_TOK_SHREQ;
                    tok->text[0] = '>';
                    tok->text[1] = '>';
                    tok->text[2] = '=';
                    tok->text[3] = '\0';
                } else {
                    tok->type = CC_TOK_SHR;
                    tok->text[0] = '>';
                    tok->text[1] = '>';
                    tok->text[2] = '\0';
                }
            } else {
                tok->type = CC_TOK_GT;
                tok->text[0] = '>';
                tok->text[1] = '\0';
            }
            break;

        case '&':
            if (cc_peek_char(cc) == '&') {
                cc_next_char(cc);
                tok->type = CC_TOK_AND;
                tok->text[0] = '&';
                tok->text[1] = '&';
                tok->text[2] = '\0';
            } else if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_ANDEQ;
                tok->text[0] = '&';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else {
                tok->type = CC_TOK_AMP;
                tok->text[0] = '&';
                tok->text[1] = '\0';
            }
            break;

        case '|':
            if (cc_peek_char(cc) == '|') {
                cc_next_char(cc);
                tok->type = CC_TOK_OR;
                tok->text[0] = '|';
                tok->text[1] = '|';
                tok->text[2] = '\0';
            } else if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_OREQ;
                tok->text[0] = '|';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else {
                tok->type = CC_TOK_BOR;
                tok->text[0] = '|';
                tok->text[1] = '\0';
            }
            break;

        case '^':
            if (cc_peek_char(cc) == '=') {
                cc_next_char(cc);
                tok->type = CC_TOK_XOREQ;
                tok->text[0] = '^';
                tok->text[1] = '=';
                tok->text[2] = '\0';
            } else {
                tok->type = CC_TOK_BXOR;
                tok->text[0] = '^';
                tok->text[1] = '\0';
            }
            break;

        case '~':
            tok->type = CC_TOK_BNOT;
            tok->text[0] = '~';
            tok->text[1] = '\0';
            break;

        case '(':
            tok->type = CC_TOK_LPAREN;
            tok->text[0] = '(';
            tok->text[1] = '\0';
            break;
        case ')':
            tok->type = CC_TOK_RPAREN;
            tok->text[0] = ')';
            tok->text[1] = '\0';
            break;
        case '{':
            tok->type = CC_TOK_LBRACE;
            tok->text[0] = '{';
            tok->text[1] = '\0';
            break;
        case '}':
            tok->type = CC_TOK_RBRACE;
            tok->text[0] = '}';
            tok->text[1] = '\0';
            break;
        case '[':
            tok->type = CC_TOK_LBRACK;
            tok->text[0] = '[';
            tok->text[1] = '\0';
            break;
        case ']':
            tok->type = CC_TOK_RBRACK;
            tok->text[0] = ']';
            tok->text[1] = '\0';
            break;
        case ';':
            tok->type = CC_TOK_SEMICOLON;
            tok->text[0] = ';';
            tok->text[1] = '\0';
            break;
        case ',':
            tok->type = CC_TOK_COMMA;
            tok->text[0] = ',';
            tok->text[1] = '\0';
            break;
        case '.':
            if (cc_peek_char(cc) == '.' && cc_peek_char2(cc) == '.') {
                cc_next_char(cc);
                cc_next_char(cc);
                tok->type = CC_TOK_ELLIPSIS;
                tok->text[0] = '.';
                tok->text[1] = '.';
                tok->text[2] = '.';
                tok->text[3] = '\0';
            } else {
                tok->type = CC_TOK_DOT;
                tok->text[0] = '.';
                tok->text[1] = '\0';
            }
            break;
        case ':':
            tok->type = CC_TOK_COLON;
            tok->text[0] = ':';
            tok->text[1] = '\0';
            break;
        case '?':
            tok->type = CC_TOK_QUESTION;
            tok->text[0] = '?';
            tok->text[1] = '\0';
            break;

        default:
            tok->type = CC_TOK_ERROR;
            tok->text[0] = c;
            tok->text[1] = '\0';
            break;
    }

    return;
}

cc_token_type_t cc_lex_advance(cc_state_t *cc) {
    if (cc->has_peek) {
        cc->cur = cc->peek_buf;
        cc->has_peek = 0;
    } else {
        cc_scan_token(cc, &cc->cur);
    }
    return cc->cur.type;
}

cc_token_t cc_lex_next(cc_state_t *cc) {
    cc_lex_advance(cc);
    return cc->cur;
}

static void cc_lex_fill_peek(cc_state_t *cc) {
    if (!cc->has_peek) {
        cc_scan_token(cc, &cc->peek_buf);
        cc->has_peek = 1;
    }
}

cc_token_t cc_lex_peek(cc_state_t *cc) {
    cc_lex_fill_peek(cc);
    return cc->peek_buf;
}

cc_token_type_t cc_lex_peek_type(cc_state_t *cc) {
    cc_lex_fill_peek(cc);
    return cc->peek_buf.type;
}

void cc_checkpoint_lexer(cc_state_t *cc, cc_lexer_checkpoint_t *checkpoint) {
    checkpoint->pos = cc->pos;
    checkpoint->line = cc->line;
    checkpoint->cur = cc->cur;
    checkpoint->peek_buf = cc->peek_buf;
    checkpoint->has_peek = cc->has_peek;
}

void cc_restore_lexer(cc_state_t *cc, const cc_lexer_checkpoint_t *checkpoint) {
    cc->pos = checkpoint->pos;
    cc->line = checkpoint->line;
    cc->cur = checkpoint->cur;
    cc->peek_buf = checkpoint->peek_buf;
    cc->has_peek = checkpoint->has_peek;
}

int cc_take_floating_literal(cc_state_t *cc, cc_token_t *token, int *negate) {
    cc_token_type_t type = cc_lex_peek_type(cc);
    *negate = type == CC_TOK_MINUS;
    if (type == CC_TOK_FLIT) {
        *token = cc_lex_next(cc);
        return 1;
    }
    if (type != CC_TOK_MINUS && type != CC_TOK_PLUS)
        return 0;

    cc_lexer_checkpoint_t checkpoint;
    cc_checkpoint_lexer(cc, &checkpoint);
    cc_lex_advance(cc);
    if (cc_lex_peek_type(cc) == CC_TOK_FLIT) {
        *token = cc_lex_next(cc);
        return 1;
    }
    cc_restore_lexer(cc, &checkpoint);
    return 0;
}

/* Pack a wide literal directly into its IEEE payload, using nearest-even
 * rounding. An intermediate binary64 value can lose a binary32 tie bit. */
uint64_t cc_integer_fp_bits(uint64_t magnitude, int is_unsigned, int is_double) {
    int negative = !is_unsigned && (magnitude >> 63) != 0;
    if (negative)
        magnitude = 0ULL - magnitude;
    if (!magnitude)
        return 0;

    int fraction_bits = is_double ? 52 : 23;
    int leading_bit = 0;
    for (uint64_t remaining = magnitude; remaining > 1; remaining >>= 1)
        leading_bit++;

    uint64_t hidden_bit = 1ULL << fraction_bits;
    uint64_t significand;
    if (leading_bit > fraction_bits) {
        int discarded_bits = leading_bit - fraction_bits;
        significand = magnitude >> discarded_bits;
        uint64_t discarded = magnitude - (significand << discarded_bits);
        uint64_t halfway = 1ULL << (discarded_bits - 1);
        if (discarded > halfway || (discarded == halfway && (significand & 1ULL)))
            significand++;
        if (significand == (hidden_bit << 1)) {
            significand = hidden_bit;
            leading_bit++;
        }
    } else {
        significand = magnitude << (fraction_bits - leading_bit);
    }

    int biased_exponent = leading_bit + (is_double ? 1023 : 127);
    uint64_t sign = (uint64_t)negative << (is_double ? 63 : 31);
    return sign | ((uint64_t)biased_exponent << fraction_bits) | (significand - hidden_bit);
}

/* The lexer supplies binary64 bits even for a token rounded to binary32.
 * Recover the integral magnitude before testing the destination range. */
int cc_fp_literal_integer_value(double number, int negate, int is_unsigned,
                                       uint32_t width, uint64_t *value) {
    uint64_t bits;
    memcpy(&bits, &number, 8);
    int exponent = (int)((bits >> 52) & 0x7ffu) - 1023;
    if (exponent >= 64)
        return 0;
    if (exponent < 0) {
        *value = 0;
        return 1;
    }

    uint64_t significand = (bits & 0xfffffffffffffULL) | (1ULL << 52);
    uint64_t magnitude = exponent >= 52 ? significand << (exponent - 52)
                                         : significand >> (52 - exponent);
    int negative = (int)(bits >> 63) != negate;
    uint64_t sign_bit = 1ULL << (width * 8u - 1u);
    if (is_unsigned) {
        if (negative || magnitude > (sign_bit | (sign_bit - 1ULL)))
            return 0;
    } else if (magnitude > sign_bit || (!negative && magnitude == sign_bit)) {
        return 0;
    }
    *value = negative ? 0ULL - magnitude : magnitude;
    return 1;
}

/* Source expansion before tokenization */

#define CC_PP_MAX_MACROS 128
#define CC_PP_MAX_MACRO_VALUE 256
#define CC_PP_MAX_INCLUDE_DEPTH 8
#define CC_PP_MAX_PATH 256
#define CC_PP_MAX_COND_DEPTH 32
#define CC_PP_MAX_SEEN_FILES 64

typedef struct {
    char name[CC_MAX_IDENT];
    char value[CC_PP_MAX_MACRO_VALUE];
    uint32_t name_len;
    uint32_t value_len;
} cc_pp_macro_t;

typedef struct {
    cc_pp_macro_t macros[CC_PP_MAX_MACROS];
    char seen_files[CC_PP_MAX_SEEN_FILES][CC_PP_MAX_PATH];
} cc_pp_tables_t;

typedef struct {
    cc_pp_tables_t *tables;
    int macro_count;

    int active;
    int cond_depth;
    int cond_parent[CC_PP_MAX_COND_DEPTH];
    int cond_seen_else[CC_PP_MAX_COND_DEPTH];

    char *out;
    uint32_t out_len;

    const char *error_msg;

    int jit_mode;
    int exe_depth;
    int exe_skipped;
    int exe_func_counter;

    const cc_source_io_t *io;
    int seen_count;
} cc_pp_state_t;

static int cc_pp_word_eq(const char *start, const char *end, const char *word) {
    int i = 0;
    while (start + i < end && word[i]) {
        if (start[i] != word[i])
            return 0;
        i++;
    }
    return (start + i == end) && (word[i] == '\0');
}

static void cc_pp_set_error(cc_pp_state_t *pp, const char *msg) {
    if (pp->error_msg)
        return;
    pp->error_msg = msg;
}

static void cc_pp_append_char(cc_pp_state_t *pp, char c) {
    if (pp->error_msg)
        return;
    if (pp->out_len >= CC_PP_MAX_OUTPUT - 1u) {
        cc_pp_set_error(pp, "expanded source too large");
        return;
    }
    pp->out[pp->out_len++] = c;
}

static void cc_pp_append(cc_pp_state_t *pp, const char *start, uint32_t length) {
    if (pp->error_msg || !length)
        return;
    if (length >= CC_PP_MAX_OUTPUT - pp->out_len) {
        cc_pp_set_error(pp, "expanded source too large");
        return;
    }
    memcpy(pp->out + pp->out_len, start, length);
    pp->out_len += length;
}

static void cc_pp_append_uint_dec(cc_pp_state_t *pp, uint32_t v) {
    char buf[16];
    int i = 0;
    if (v == 0) {
        cc_pp_append_char(pp, '0');
        return;
    }
    while (v > 0 && i < (int)(sizeof(buf) - 1)) {
        buf[i++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (i > 0) {
        cc_pp_append_char(pp, buf[--i]);
    }
}

static const char *cc_pp_exe_body_end(const char *start, const char *end, int *depth) {
    const char *p = start;
    int in_str = 0;
    char q = '\0';
    while (p < end) {
        if (!in_str && *p == '/' && (p + 1) < end && p[1] == '/') {
            break;
        }
        if (!in_str && (*p == '"' || *p == '\'')) {
            in_str = 1;
            q = *p;
            p++;
            continue;
        }
        if (in_str) {
            if (*p == '\\' && (p + 1) < end) {
                p += 2;
                continue;
            }
            if (*p == q) {
                in_str = 0;
            }
            p++;
            continue;
        }
        if (*p == '{') {
            (*depth)++;
        } else if (*p == '}') {
            (*depth)--;
            if (*depth == 0)
                return p + 1;
        }
        p++;
    }
    return end;
}

static int cc_pp_find_macro(cc_pp_state_t *pp, const char *name, uint32_t length) {
    for (int i = 0; i < pp->macro_count; i++) {
        cc_pp_macro_t *macro = &pp->tables->macros[i];
        if (macro->name_len == length && memcmp(macro->name, name, length) == 0)
            return i;
    }
    return -1;
}

static void cc_pp_set_macro(cc_pp_state_t *pp, const char *name, uint32_t name_len,
                            const char *value, uint32_t value_len) {
    if (name_len >= CC_MAX_IDENT || value_len >= CC_PP_MAX_MACRO_VALUE) {
        cc_pp_set_error(pp, name_len >= CC_MAX_IDENT ? "macro name too long" : "macro value too long");
        return;
    }
    int idx = cc_pp_find_macro(pp, name, name_len);
    if (idx < 0) {
        if (pp->macro_count >= CC_PP_MAX_MACROS) {
            cc_pp_set_error(pp, "too many #define macros");
            return;
        }
        idx = pp->macro_count++;
    }
    cc_pp_macro_t *macro = &pp->tables->macros[idx];
    memcpy(macro->name, name, name_len);
    macro->name_len = name_len;
    memcpy(macro->value, value, value_len);
    macro->value_len = value_len;
}

/* Replace comments before interpreting directives, including skipped branches.
 * Keep newlines so parser diagnostics still refer to the source file. */
static void cc_pp_remove_comments(cc_pp_state_t *pp, char *source) {
    char *read = source;
    char *out = source;
    while (*read) {
        if (*read == '"' || *read == '\'') {
            char quote = *read;
            *out++ = *read++;
            while (*read) {
                char ch = *read++;
                *out++ = ch;
                if (ch == '\\' && *read)
                    *out++ = *read++;
                else if (ch == quote || ch == '\n')
                    break;
            }
        } else if (read[0] == '/' && read[1] == '/') {
            *out++ = ' ';
            read += 2;
            while (*read && *read != '\n')
                read++;
        } else if (read[0] == '/' && read[1] == '*') {
            *out++ = ' ';
            read += 2;
            while (*read && (read[0] != '*' || read[1] != '/')) {
                if (*read == '\n')
                    *out++ = '\n';
                read++;
            }
            if (!*read) {
                cc_pp_set_error(pp, "unterminated block comment");
                break;
            }
            read += 2;
        } else {
            *out++ = *read++;
        }
    }
    *out = '\0';
}

static int cc_pp_macro_operand(const char *p, const char *end, char *name) {
    if (p == end || !cc_is_alpha(*p))
        return 0;
    const char *start = p++;
    while (p < end && cc_is_alnum(*p))
        p++;
    size_t length = (size_t)(p - start);
    while (p < end && cc_is_space(*p))
        p++;
    if (length >= CC_MAX_IDENT || p != end)
        return 0;
    memcpy(name, start, length);
    name[length] = '\0';
    return 1;
}

static void cc_pp_undef_macro(cc_pp_state_t *pp, const char *p, const char *end) {
    char name[CC_MAX_IDENT];
    if (!cc_pp_macro_operand(p, end, name)) {
        cc_pp_set_error(pp, "#undef requires one macro name");
        return;
    }
    int idx = cc_pp_find_macro(pp, name, strlen(name));
    if (idx >= 0) {
        pp->macro_count--;
        if (idx != pp->macro_count)
            pp->tables->macros[idx] = pp->tables->macros[pp->macro_count];
    }
}

static int cc_pp_resolve_include(const char *base_path, const char *inc_path, size_t inc_len,
                                 char *out_path) {
    const char *slash = inc_path[0] == '/' ? NULL : strrchr(base_path, '/');
    size_t dir_len = slash ? (size_t)(slash - base_path + 1) : 0;
    if (inc_len >= CC_PP_MAX_PATH || dir_len >= CC_PP_MAX_PATH - inc_len)
        return 0;
    memcpy(out_path, base_path, dir_len);
    memcpy(out_path + dir_len, inc_path, inc_len);
    out_path[dir_len + inc_len] = '\0';
    return 1;
}

/* Copy unchanged spans together. A file with no active definitions needs
 * no second scan for identifiers after comment removal. */
static void cc_pp_expand_line(cc_pp_state_t *pp, const char *start, const char *end) {
    const char *p = start;
    if (pp->macro_count == 0) {
        cc_pp_append(pp, start, (uint32_t)(end - start));
        return;
    }
    while (!pp->error_msg && p < end) {
        if (*p == '"' || *p == '\'') {
            char quote = *p++;
            while (p < end) {
                char c = *p++;
                if (c == '\\' && p < end)
                    p++;
                else if (c == quote)
                    break;
            }
        } else if (cc_is_alpha(*p)) {
            const char *name = p++;
            while (p < end && cc_is_alnum(*p))
                p++;
            int idx = cc_pp_find_macro(pp, name, (uint32_t)(p - name));
            if (idx >= 0) {
                cc_pp_append(pp, start, (uint32_t)(name - start));
                cc_pp_append(pp, pp->tables->macros[idx].value, pp->tables->macros[idx].value_len);
                start = p;
            }
        } else {
            p++;
        }
    }
    cc_pp_append(pp, start, (uint32_t)(end - start));
}

static void cc_pp_exe_line(cc_pp_state_t *pp, const char *start, const char *end) {
    const char *body_end = cc_pp_exe_body_end(start, end, &pp->exe_depth);
    cc_pp_expand_line(pp, pp->jit_mode ? start : body_end, end);
}

static void cc_pp_process_file(cc_pp_state_t *pp, const char *path, int depth);

static int cc_pp_file_seen(cc_pp_state_t *pp, const char *path) {
    for (int i = 0; i < pp->seen_count; i++) {
        if (strcmp(pp->tables->seen_files[i], path) == 0)
            return 1;
    }
    return 0;
}

static void cc_pp_add_seen(cc_pp_state_t *pp, const char *path) {
    if (cc_pp_file_seen(pp, path))
        return;
    if (pp->seen_count >= CC_PP_MAX_SEEN_FILES) {
        cc_pp_set_error(pp, "too many #pragma once files");
        return;
    }
    size_t length = strlen(path);
    if (length >= CC_PP_MAX_PATH) {
        cc_pp_set_error(pp, "#pragma once path is too long");
        return;
    }
    memcpy(pp->tables->seen_files[pp->seen_count], path, length + 1);
    pp->seen_count++;
}

static void cc_pp_handle_directive(cc_pp_state_t *pp, const char *cur_path, const char *line_start,
                                   const char *line_end, int depth, int file_cond_depth) {
    const char *p = line_start;
    while (p < line_end && cc_is_space(*p))
        p++;
    if (p >= line_end || *p != '#')
        return;
    p++; /* consume '#' */

    while (p < line_end && cc_is_space(*p))
        p++;

    const char *kw_start = p;
    while (p < line_end && cc_is_alpha(*p))
        p++;
    const char *kw_end = p;

    while (p < line_end && cc_is_space(*p))
        p++;

    if (cc_pp_word_eq(kw_start, kw_end, "include")) {
        if (!pp->active)
            return;
        if (p >= line_end || *p != '"') {
            cc_pp_set_error(pp, "malformed #include (expected one quoted path)");
            return;
        }
        const char *inc_path = ++p;
        while (p < line_end && *p != '"')
            p++;
        if (p == line_end || p == inc_path) {
            cc_pp_set_error(pp, "malformed #include (expected one quoted path)");
            return;
        }
        size_t inc_len = (size_t)(p - inc_path);
        p++;
        while (p < line_end && cc_is_space(*p))
            p++;
        if (p != line_end) {
            cc_pp_set_error(pp, "malformed #include (expected one quoted path)");
            return;
        }
        char resolved[CC_PP_MAX_PATH];
        if (!cc_pp_resolve_include(cur_path, inc_path, inc_len, resolved)) {
            cc_pp_set_error(pp, "#include path is too long");
            return;
        }
        if (cc_pp_file_seen(pp, resolved))
            return;
        cc_pp_process_file(pp, resolved, depth + 1);
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "pragma")) {
        const char *kw2_start;
        const char *kw2_end;
        if (!pp->active)
            return;
        while (p < line_end && cc_is_space(*p))
            p++;
        kw2_start = p;
        while (p < line_end && cc_is_alpha(*p))
            p++;
        kw2_end = p;
        if (cc_pp_word_eq(kw2_start, kw2_end, "once")) {
            cc_pp_add_seen(pp, cur_path);
        }
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "undef")) {
        if (pp->active)
            cc_pp_undef_macro(pp, p, line_end);
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "define")) {
        if (!pp->active)
            return;

        if (p >= line_end || !cc_is_alpha(*p)) {
            cc_pp_set_error(pp, "malformed #define");
            return;
        }

        const char *name = p++;
        while (p < line_end && cc_is_alnum(*p))
            p++;
        uint32_t name_len = (uint32_t)(p - name);

        if (p < line_end && *p == '(') {
            /* Function-like macros are not yet supported. */
            return;
        }

        while (p < line_end && cc_is_space(*p))
            p++;

        const char *val_start = p;
        const char *val_end = line_end;
        while (val_end > val_start && cc_is_space(*(val_end - 1)))
            val_end--;

        cc_pp_set_macro(pp, name, name_len, val_start, (uint32_t)(val_end - val_start));
        return;
    }

    int ifdef = cc_pp_word_eq(kw_start, kw_end, "ifdef");
    if (ifdef || cc_pp_word_eq(kw_start, kw_end, "ifndef")) {
        if (pp->cond_depth >= CC_PP_MAX_COND_DEPTH) {
            cc_pp_set_error(pp, "preprocessor nesting too deep");
            return;
        }
        char name[CC_MAX_IDENT];
        if (!cc_pp_macro_operand(p, line_end, name)) {
            cc_pp_set_error(pp, ifdef ? "#ifdef requires one macro name" : "#ifndef requires one macro name");
            return;
        }
        int defined = cc_pp_find_macro(pp, name, strlen(name)) >= 0;
        pp->cond_parent[pp->cond_depth] = pp->active;
        pp->cond_seen_else[pp->cond_depth] = 0;
        pp->active = pp->active && (ifdef ? defined : !defined);
        pp->cond_depth++;
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "else")) {
        if (pp->cond_depth == file_cond_depth) {
            cc_pp_set_error(pp, "unmatched #else");
            return;
        }
        if (p != line_end) {
            cc_pp_set_error(pp, "#else takes no operands");
            return;
        }
        int idx = pp->cond_depth - 1;
        if (pp->cond_seen_else[idx]) {
            cc_pp_set_error(pp, "duplicate #else");
            return;
        }
        pp->active = pp->cond_parent[idx] && !pp->active;
        pp->cond_seen_else[idx] = 1;
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "endif")) {
        if (pp->cond_depth == file_cond_depth) {
            cc_pp_set_error(pp, "unmatched #endif");
            return;
        }
        if (p != line_end) {
            cc_pp_set_error(pp, "#endif takes no operands");
            return;
        }
        pp->cond_depth--;
        pp->active = pp->cond_parent[pp->cond_depth];
        return;
    }

    if (cc_pp_word_eq(kw_start, kw_end, "exe")) {
        if (!pp->active)
            return;

        while (p < line_end && cc_is_space(*p))
            p++;
        if (p >= line_end || *p != '{') {
            cc_pp_set_error(pp, "malformed #exe (expected '{')");
            return;
        }

        if (pp->jit_mode) {
            int exe_id;
            if (pp->exe_func_counter >= CC_PP_MAX_EXE_FUNCS) {
                cc_pp_set_error(pp, "too many #exe blocks");
                return;
            }
            exe_id = pp->exe_func_counter++;

            cc_pp_append(pp, "void __cc_exe_", sizeof("void __cc_exe_") - 1u);
            cc_pp_append_uint_dec(pp, (uint32_t)exe_id);
            cc_pp_append(pp, "(void) ", sizeof("(void) ") - 1u);
        } else {
            pp->exe_skipped = 1;
        }
        cc_pp_exe_line(pp, p, line_end);
        return;
    }
}

static void cc_pp_process_file(cc_pp_state_t *pp, const char *path, int depth) {
    if (pp->error_msg)
        return;
    if (depth > CC_PP_MAX_INCLUDE_DEPTH) {
        cc_pp_set_error(pp, "include depth exceeded");
        return;
    }

    char *source = pp->io->read(path, depth > 0);
    if (!source) {
        cc_pp_set_error(pp, "cannot read source/include file");
        return;
    }

    cc_pp_remove_comments(pp, source);
    int file_cond_depth = pp->cond_depth;
    const char *p = source;
    while (!pp->error_msg && *p) {
        const char *line_start = p;
        while (*p && *p != '\n')
            p++;
        const char *line_end = p;

        if (pp->exe_depth > 0) {
            cc_pp_exe_line(pp, line_start, line_end);
        } else {
            const char *s = line_start;
            while (s < line_end && cc_is_space(*s))
                s++;

            if (s < line_end && *s == '#') {
                cc_pp_handle_directive(pp, path, line_start, line_end, depth, file_cond_depth);
            } else if (pp->active) {
                cc_pp_expand_line(pp, line_start, line_end);
            }
        }

        if (*p == '\n') {
            cc_pp_append_char(pp, '\n');
            p++;
        }
    }

    if (pp->exe_depth > 0)
        cc_pp_set_error(pp, "unterminated #exe block");
    if (pp->cond_depth != file_cond_depth)
        cc_pp_set_error(pp, "unterminated #ifdef/#ifndef block");
    pp->io->release(source);
}

const char *cc_expand_source(const cc_source_io_t *io, const char *path, int jit_mode,
                             char *out, int *exe_skipped) {
    /* Only entries below the two counts are live. Leave the backing
     * tables off the kernel stack and initialize each slot on first use. */
    cc_pp_state_t pp;
    memset(&pp, 0, sizeof(pp));
    pp.tables = io->allocate(sizeof(*pp.tables));
    if (!pp.tables)
        return "out of memory for preprocessor";
    pp.io = io;
    pp.active = 1;
    pp.jit_mode = jit_mode;
    pp.out = out;
    cc_pp_process_file(&pp, path, 0);
    out[pp.out_len] = '\0';
    *exe_skipped = pp.exe_skipped;
    io->release(pp.tables);
    return pp.error_msg;
}
