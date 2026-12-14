/**
 * @file cupidc_frontend_floating_constants.cc
 * @brief Compute floating-point constants for CupidC initializers.
 *
 * Converts floating formats and evaluates arithmetic before emitting
 * the representation required by a static object.
 */

#define CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL
#include "cupidc_frontend_internal.h"
#undef CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL

static ctool_u64 cfront_round_floating_shift(ctool_u64 value, ctool_u32 shift) {
    ctool_u64 truncated;
    ctool_u64 remainder;
    ctool_u64 halfway;
    if (shift == 0u) {
        return value;
    }
    if (shift > 64u) {
        return 0ull;
    }
    if (shift == 64u) {
        return value > 0x8000000000000000ull ? 1ull : 0ull;
    }
    truncated = value >> shift;
    remainder = value & ((1ull << shift) - 1ull);
    halfway = 1ull << (shift - 1u);
    if (remainder > halfway || (remainder == halfway && (truncated & 1ull) != 0ull)) {
        truncated++;
    }
    return truncated;
}

ctool_status_t cfront_convert_static_floating_bits(cfront_context_t *context,
                                                          ctool_c_type_kind_t source_kind,
                                                          ctool_u64 source_bits,
                                                          ctool_c_type_kind_t target_kind,
                                                          ctool_u64 *target_bits_out) {
    if (source_kind == target_kind) {
        *target_bits_out =
            target_kind == CTOOL_C_TYPE_FLOAT ? source_bits & 0x00000000ffffffffull : source_bits;
        return CTOOL_OK;
    }
    if (source_kind == CTOOL_C_TYPE_FLOAT && target_kind == CTOOL_C_TYPE_DOUBLE) {
        ctool_u32 narrow = (ctool_u32)source_bits;
        ctool_u32 exponent = (narrow >> 23u) & 0xffu;
        ctool_u32 fraction = narrow & 0x007fffffu;
        ctool_u64 sign = (ctool_u64)(narrow & 0x80000000u) << 32u;
        if (exponent == 0xffu) {
            ctool_u64 payload = (ctool_u64)fraction << 29u;
            if (fraction != 0u && payload == 0ull) {
                payload = 1ull;
            }
            *target_bits_out = sign | 0x7ff0000000000000ull | payload;
            return CTOOL_OK;
        }
        if (exponent == 0u) {
            ctool_u32 highest;
            ctool_i32 unbiased;
            ctool_u64 significand;
            if (fraction == 0u) {
                *target_bits_out = sign;
                return CTOOL_OK;
            }
            highest = 22u;
            while ((fraction & (1u << highest)) == 0u) {
                highest--;
            }
            unbiased = (ctool_i32)highest - 149;
            significand = (ctool_u64)fraction << (52u - highest);
            *target_bits_out = sign | ((ctool_u64)(unbiased + 1023) << 52u) |
                               (significand & 0x000fffffffffffffull);
            return CTOOL_OK;
        }
        *target_bits_out =
            sign | ((ctool_u64)(exponent + 896u) << 52u) | ((ctool_u64)fraction << 29u);
        return CTOOL_OK;
    }
    if (source_kind == CTOOL_C_TYPE_DOUBLE && target_kind == CTOOL_C_TYPE_FLOAT) {
        ctool_u32 exponent = (ctool_u32)((source_bits >> 52u) & 0x7ffull);
        ctool_u64 fraction = source_bits & 0x000fffffffffffffull;
        ctool_u32 sign = (ctool_u32)((source_bits >> 32u) & 0x80000000ull);
        ctool_i32 unbiased;
        ctool_u64 significand;
        ctool_u64 rounded;
        ctool_u32 target_exponent;
        if (exponent == 0x7ffu) {
            ctool_u32 payload = (ctool_u32)(fraction >> 29u) & 0x007fffffu;
            if (fraction != 0ull && payload == 0u) {
                payload = 1u;
            }
            *target_bits_out = (ctool_u64)(sign | 0x7f800000u | payload);
            return CTOOL_OK;
        }
        if (exponent == 0u) {
            *target_bits_out = (ctool_u64)sign;
            return CTOOL_OK;
        }
        unbiased = (ctool_i32)exponent - 1023;
        significand = 0x0010000000000000ull | fraction;
        if (unbiased > 127) {
            *target_bits_out = (ctool_u64)(sign | 0x7f800000u);
            return CTOOL_OK;
        }
        if (unbiased >= -126) {
            rounded = cfront_round_floating_shift(significand, 29u);
            if (rounded == 0x01000000ull) {
                rounded >>= 1u;
                unbiased++;
                if (unbiased > 127) {
                    *target_bits_out = (ctool_u64)(sign | 0x7f800000u);
                    return CTOOL_OK;
                }
            }
            target_exponent = (ctool_u32)(unbiased + 127);
            *target_bits_out =
                (ctool_u64)(sign | (target_exponent << 23u) | ((ctool_u32)rounded & 0x007fffffu));
            return CTOOL_OK;
        }
        rounded = cfront_round_floating_shift(significand, (ctool_u32)(-unbiased - 97));
        if (rounded >= 0x00800000ull) {
            *target_bits_out = (ctool_u64)(sign | 0x00800000u);
        } else {
            *target_bits_out = (ctool_u64)(sign | (ctool_u32)rounded);
        }
        return CTOOL_OK;
    }
    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                               cfront_peek(context),
                               "static floating conversion metadata is invalid");
}

ctool_status_t cfront_static_decode_long_double(cfront_context_t *context,
                                                       ctool_u64 significand, ctool_u32 high_bits,
                                                       const ctool_c_pp_location_t *location,
                                                       cfront_static_floating_t *value_out) {
    cfront_static_long_double_decoded_t decoded;
    cfront_zero(value_out, (ctool_u32)sizeof(*value_out));
    if (cfront_decode_static_long_double_payload(significand, high_bits, &decoded) == CTOOL_FALSE) {
        return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                            CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                            "static long-double constant metadata is invalid");
    }
    value_out->kind = CTOOL_C_TYPE_LONG_DOUBLE;
    value_out->negative = decoded.negative;
    value_out->zero = decoded.zero;
    value_out->infinity = decoded.infinity;
    value_out->nan = decoded.nan;
    value_out->exponent = decoded.exponent;
    value_out->significand = decoded.significand;
    return CTOOL_OK;
}

ctool_bool cfront_static_floating_format(ctool_c_type_kind_t kind, ctool_u32 *precision_out,
                                                ctool_u32 *fraction_width_out,
                                                ctool_i32 *minimum_exponent_out,
                                                ctool_i32 *maximum_exponent_out,
                                                ctool_u32 *bias_out, ctool_u64 *sign_mask_out) {
    if (kind == CTOOL_C_TYPE_FLOAT) {
        *precision_out = 24u;
        *fraction_width_out = 23u;
        *minimum_exponent_out = -126;
        *maximum_exponent_out = 127;
        *bias_out = 127u;
        *sign_mask_out = 0x0000000080000000ull;
        return CTOOL_TRUE;
    }
    if (kind == CTOOL_C_TYPE_DOUBLE) {
        *precision_out = 53u;
        *fraction_width_out = 52u;
        *minimum_exponent_out = -1022;
        *maximum_exponent_out = 1023;
        *bias_out = 1023u;
        *sign_mask_out = 0x8000000000000000ull;
        return CTOOL_TRUE;
    }
    return CTOOL_FALSE;
}

ctool_u64 cfront_static_floating_special_bits(ctool_c_type_kind_t kind, ctool_bool negative,
                                                     ctool_bool nan) {
    ctool_u64 sign = negative == CTOOL_TRUE ? (kind == CTOOL_C_TYPE_FLOAT ? 0x0000000080000000ull
                                                                          : 0x8000000000000000ull)
                                            : 0ull;
    return sign | (kind == CTOOL_C_TYPE_FLOAT
                       ? (nan == CTOOL_TRUE ? 0x000000007fc00000ull : 0x000000007f800000ull)
                       : (nan == CTOOL_TRUE ? 0x7ff8000000000000ull : 0x7ff0000000000000ull));
}

ctool_u64 cfront_static_shift_right_jam_u64(ctool_u64 value, ctool_u32 distance) {
    if (distance == 0u) {
        return value;
    }
    if (distance < 64u) {
        ctool_u64 discarded = value & ((1ull << distance) - 1ull);
        return (value >> distance) | (discarded != 0ull ? 1ull : 0ull);
    }
    return value != 0ull ? 1ull : 0ull;
}

static ctool_u32 cfront_static_u128_width(cfront_u128_t value) {
    return value.high != 0ull ? 64u + cfront_u64_width(value.high) : cfront_u64_width(value.low);
}

static cfront_u128_t cfront_static_multiply_u64(ctool_u64 left, ctool_u64 right) {
    ctool_u64 left_low = left & 0xffffffffull;
    ctool_u64 left_high = left >> 32u;
    ctool_u64 right_low = right & 0xffffffffull;
    ctool_u64 right_high = right >> 32u;
    ctool_u64 low_product = left_low * right_low;
    ctool_u64 middle = left_high * right_low + (low_product >> 32u);
    ctool_u64 middle_low = middle & 0xffffffffull;
    ctool_u64 middle_high = middle >> 32u;
    cfront_u128_t result;
    middle_low += left_low * right_high;
    result.high = left_high * right_high + middle_high + (middle_low >> 32u);
    result.low = (middle_low << 32u) | (low_product & 0xffffffffull);
    return result;
}

static ctool_u64 cfront_static_shift_right_jam_u128(cfront_u128_t value, ctool_u32 distance) {
    ctool_u64 result;
    ctool_bool discarded = CTOOL_FALSE;
    if (distance == 0u) {
        return value.low;
    }
    if (distance < 64u) {
        result = (value.high << (64u - distance)) | (value.low >> distance);
        discarded = (value.low & ((1ull << distance) - 1ull)) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
    } else if (distance == 64u) {
        result = value.high;
        discarded = value.low != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
    } else if (distance < 128u) {
        ctool_u32 high_distance = distance - 64u;
        result = value.high >> high_distance;
        discarded = value.low != 0ull || (value.high & ((1ull << high_distance) - 1ull)) != 0ull
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
    } else {
        result = 0ull;
        discarded = value.high != 0ull || value.low != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return result | (discarded == CTOOL_TRUE ? 1ull : 0ull);
}

static ctool_i32 cfront_static_compare_u128(cfront_u128_t left, cfront_u128_t right) {
    if (left.high != right.high) {
        return left.high < right.high ? -1 : 1;
    }
    if (left.low != right.low) {
        return left.low < right.low ? -1 : 1;
    }
    return 0;
}

static cfront_u128_t cfront_static_add_u128(cfront_u128_t left, cfront_u128_t right) {
    cfront_u128_t result;
    result.low = left.low + right.low;
    result.high = left.high + right.high + (result.low < left.low ? 1ull : 0ull);
    return result;
}

static cfront_u128_t cfront_static_subtract_u128(cfront_u128_t left, cfront_u128_t right) {
    cfront_u128_t result;
    result.low = left.low - right.low;
    result.high = left.high - right.high - (left.low < right.low ? 1ull : 0ull);
    return result;
}

static ctool_u64 cfront_static_round_u128_to_u64(cfront_u128_t value, ctool_u32 distance,
                                                 ctool_bool *carry_out) {
    ctool_u64 quotient = 0ull;
    ctool_bool guard = CTOOL_FALSE;
    ctool_bool sticky = CTOOL_FALSE;
    *carry_out = CTOOL_FALSE;
    if (distance == 0u) {
        return value.low;
    }
    if (distance < 64u) {
        quotient = (value.high << (64u - distance)) | (value.low >> distance);
        guard = ((value.low >> (distance - 1u)) & 1ull) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
        sticky =
            (value.low & ((1ull << (distance - 1u)) - 1ull)) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
    } else if (distance == 64u) {
        quotient = value.high;
        guard = (value.low & 0x8000000000000000ull) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
        sticky = (value.low & 0x7fffffffffffffffull) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
    } else if (distance < 128u) {
        ctool_u32 high_distance = distance - 64u;
        quotient = value.high >> high_distance;
        guard = ((value.high >> (high_distance - 1u)) & 1ull) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
        sticky = value.low != 0ull || (value.high & ((1ull << (high_distance - 1u)) - 1ull)) != 0ull
                     ? CTOOL_TRUE
                     : CTOOL_FALSE;
    } else if (distance == 128u) {
        guard = (value.high & 0x8000000000000000ull) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
        sticky = value.low != 0ull || (value.high & 0x7fffffffffffffffull) != 0ull ? CTOOL_TRUE
                                                                                   : CTOOL_FALSE;
    }
    if (guard == CTOOL_TRUE && (sticky == CTOOL_TRUE || (quotient & 1ull) != 0ull)) {
        if (quotient == 0xffffffffffffffffull) {
            *carry_out = CTOOL_TRUE;
            return 0ull;
        }
        quotient++;
    }
    return quotient;
}

ctool_status_t cfront_static_pack_rounded(cfront_context_t *context,
                                                 ctool_c_type_kind_t kind, ctool_bool negative,
                                                 ctool_i32 exponent, ctool_u64 extended,
                                                 const ctool_c_pp_location_t *location,
                                                 ctool_u64 *bits_out) {
    ctool_u32 precision;
    ctool_u32 fraction_width;
    ctool_i32 minimum_exponent;
    ctool_i32 maximum_exponent;
    ctool_u32 bias;
    ctool_u64 sign_mask;
    ctool_u32 width;
    ctool_u32 target_width;
    ctool_u64 rounded;
    ctool_u64 round_bits;
    ctool_u64 hidden;
    ctool_u64 fraction;
    ctool_u64 exponent_bits;
    if (cfront_static_floating_format(kind, &precision, &fraction_width, &minimum_exponent,
                                      &maximum_exponent, &bias, &sign_mask) == CTOOL_FALSE) {
        return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                            CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                            "static floating result type is invalid");
    }
    if (extended == 0ull) {
        *bits_out = negative == CTOOL_TRUE ? sign_mask : 0ull;
        return CTOOL_OK;
    }
    width = cfront_u64_width(extended);
    target_width = precision + 3u;
    if (width > target_width) {
        ctool_u32 shift = width - target_width;
        extended = cfront_static_shift_right_jam_u64(extended, shift);
        exponent += (ctool_i32)shift;
    } else if (width < target_width) {
        ctool_u32 shift = target_width - width;
        extended <<= shift;
        exponent -= (ctool_i32)shift;
    }
    if (exponent < minimum_exponent) {
        extended =
            cfront_static_shift_right_jam_u64(extended, (ctool_u32)(minimum_exponent - exponent));
        exponent = minimum_exponent;
    }
    round_bits = extended & 7ull;
    rounded = extended >> 3u;
    if (round_bits > 4ull || (round_bits == 4ull && (rounded & 1ull) != 0ull)) {
        rounded++;
    }
    if (rounded == 0ull) {
        *bits_out = negative == CTOOL_TRUE ? sign_mask : 0ull;
        return CTOOL_OK;
    }
    hidden = 1ull << (precision - 1u);
    if (rounded >= (hidden << 1u)) {
        rounded >>= 1u;
        exponent++;
    }
    if (exponent > maximum_exponent) {
        *bits_out = cfront_static_floating_special_bits(kind, negative, CTOOL_FALSE);
        return CTOOL_OK;
    }
    fraction = rounded & (hidden - 1ull);
    exponent_bits = exponent == minimum_exponent && rounded < hidden
                        ? 0ull
                        : (ctool_u64)((ctool_u32)(exponent + (ctool_i32)bias));
    *bits_out =
        (negative == CTOOL_TRUE ? sign_mask : 0ull) | (exponent_bits << fraction_width) | fraction;
    return CTOOL_OK;
}

ctool_status_t cfront_static_pack_exact_u128(cfront_context_t *context,
                                                    ctool_c_type_kind_t kind, ctool_bool negative,
                                                    cfront_u128_t magnitude, ctool_i32 scale,
                                                    const ctool_c_pp_location_t *location,
                                                    ctool_u64 *bits_out) {
    ctool_u32 precision;
    ctool_u32 fraction_width;
    ctool_i32 minimum_exponent;
    ctool_i32 maximum_exponent;
    ctool_u32 bias;
    ctool_u64 sign_mask;
    ctool_u32 width;
    ctool_u32 shift = 0u;
    ctool_u64 extended;
    if (cfront_static_floating_format(kind, &precision, &fraction_width, &minimum_exponent,
                                      &maximum_exponent, &bias, &sign_mask) == CTOOL_FALSE) {
        return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                            CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                            "static floating result type is invalid");
    }
    (void)fraction_width;
    (void)minimum_exponent;
    (void)maximum_exponent;
    (void)bias;
    (void)sign_mask;
    width = cfront_static_u128_width(magnitude);
    if (width == 0u) {
        return cfront_static_pack_rounded(context, kind, negative, 0, 0ull, location, bits_out);
    }
    if (width > precision + 3u) {
        shift = width - (precision + 3u);
    }
    extended = cfront_static_shift_right_jam_u128(magnitude, shift);
    return cfront_static_pack_rounded(context, kind, negative,
                                      scale + (ctool_i32)shift + (ctool_i32)precision + 2, extended,
                                      location, bits_out);
}

static void cfront_static_long_double_special(ctool_bool negative, ctool_bool nan,
                                              ctool_u64 *significand_out,
                                              ctool_u32 *high_bits_out) {
    *significand_out = nan == CTOOL_TRUE ? 0xc000000000000000ull : 0x8000000000000000ull;
    *high_bits_out = (negative == CTOOL_TRUE ? 0x8000u : 0u) | 0x7fffu;
}

static void cfront_static_long_double_zero(ctool_bool negative, ctool_u64 *significand_out,
                                           ctool_u32 *high_bits_out) {
    *significand_out = 0ull;
    *high_bits_out = negative == CTOOL_TRUE ? 0x8000u : 0u;
}

static ctool_status_t cfront_static_pack_long_double_u128(
    cfront_context_t *context, ctool_bool negative, cfront_u128_t magnitude, ctool_i32 scale,
    const ctool_c_pp_location_t *location, ctool_u64 *significand_out, ctool_u32 *high_bits_out) {
    ctool_u32 width = cfront_static_u128_width(magnitude);
    ctool_i32 exponent;
    ctool_i32 quantum_scale;
    ctool_i32 distance;
    ctool_u64 rounded;
    ctool_bool carry = CTOOL_FALSE;
    if (width == 0u) {
        cfront_static_long_double_zero(negative, significand_out, high_bits_out);
        return CTOOL_OK;
    }
    exponent = scale + (ctool_i32)width - 1;
    quantum_scale = exponent >= -16382 ? exponent - 63 : -16445;
    distance = quantum_scale - scale;
    if (distance <= 0) {
        ctool_u32 shift = (ctool_u32)(0 - distance);
        if (magnitude.high != 0ull || shift >= 64u ||
            cfront_u64_width(magnitude.low) > 64u - shift) {
            return cfront_emit_location_failure(
                context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, location,
                "static long-double packing exceeded its integer workspace");
        }
        rounded = magnitude.low << shift;
    } else {
        rounded = cfront_static_round_u128_to_u64(magnitude, (ctool_u32)distance, &carry);
    }
    if (carry == CTOOL_TRUE) {
        rounded = 0x8000000000000000ull;
        exponent++;
    }
    if (rounded == 0ull) {
        cfront_static_long_double_zero(negative, significand_out, high_bits_out);
        return CTOOL_OK;
    }
    if (exponent > 16383) {
        cfront_static_long_double_special(negative, CTOOL_FALSE, significand_out, high_bits_out);
        return CTOOL_OK;
    }
    if (exponent >= -16382) {
        if ((rounded & 0x8000000000000000ull) == 0ull) {
            return cfront_emit_location_failure(
                context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, location,
                "static long-double normal result is not normalized");
        }
        *significand_out = rounded;
        *high_bits_out = (negative == CTOOL_TRUE ? 0x8000u : 0u) | (ctool_u32)(exponent + 0x3fff);
        return CTOOL_OK;
    }
    if (rounded >= 0x8000000000000000ull) {
        *significand_out = 0x8000000000000000ull;
        *high_bits_out = (negative == CTOOL_TRUE ? 0x8000u : 0u) | 1u;
        return CTOOL_OK;
    }
    *significand_out = rounded;
    *high_bits_out = negative == CTOOL_TRUE ? 0x8000u : 0u;
    return CTOOL_OK;
}

ctool_status_t cfront_static_decode_floating(cfront_context_t *context,
                                                    ctool_c_type_kind_t kind, ctool_u64 bits,
                                                    const ctool_c_pp_location_t *location,
                                                    cfront_static_floating_t *value_out) {
    ctool_u32 precision;
    ctool_u32 fraction_width;
    ctool_i32 minimum_exponent;
    ctool_i32 maximum_exponent;
    ctool_u32 bias;
    ctool_u64 sign_mask;
    ctool_u64 exponent_mask;
    ctool_u64 fraction_mask;
    ctool_u64 raw_exponent;
    ctool_u64 fraction;
    cfront_zero(value_out, (ctool_u32)sizeof(*value_out));
    if (cfront_static_floating_format(kind, &precision, &fraction_width, &minimum_exponent,
                                      &maximum_exponent, &bias, &sign_mask) == CTOOL_FALSE ||
        (kind == CTOOL_C_TYPE_FLOAT && (bits & 0xffffffff00000000ull) != 0ull)) {
        return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                            CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                            "static floating constant metadata is invalid");
    }
    (void)maximum_exponent;
    exponent_mask = kind == CTOOL_C_TYPE_FLOAT ? 0xffull : 0x7ffull;
    fraction_mask = (1ull << fraction_width) - 1ull;
    raw_exponent = (bits >> fraction_width) & exponent_mask;
    fraction = bits & fraction_mask;
    value_out->kind = kind;
    value_out->negative = (bits & sign_mask) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
    if (raw_exponent == exponent_mask) {
        value_out->infinity = fraction == 0ull ? CTOOL_TRUE : CTOOL_FALSE;
        value_out->nan = fraction != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
        return CTOOL_OK;
    }
    if (raw_exponent == 0ull) {
        ctool_u32 width;
        ctool_u32 shift;
        if (fraction == 0ull) {
            value_out->zero = CTOOL_TRUE;
            return CTOOL_OK;
        }
        width = cfront_u64_width(fraction);
        shift = precision - width;
        value_out->significand = fraction << shift;
        value_out->exponent = minimum_exponent - (ctool_i32)shift;
        return CTOOL_OK;
    }
    value_out->exponent = (ctool_i32)raw_exponent - (ctool_i32)bias;
    value_out->significand = (1ull << (precision - 1u)) | fraction;
    return CTOOL_OK;
}

ctool_status_t cfront_static_decode_scalar_floating(cfront_context_t *context,
                                                           const cfront_static_scalar_t *value,
                                                           const ctool_c_pp_location_t *location,
                                                           cfront_static_floating_t *value_out) {
    if (value->kind != CFRONT_STATIC_SCALAR_FLOATING) {
        return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                            CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                            "static floating scalar metadata is invalid");
    }
    if (value->floating_kind == CTOOL_C_TYPE_LONG_DOUBLE) {
        return cfront_static_decode_long_double(context, value->floating_bits,
                                                value->floating_high_bits, location, value_out);
    }
    if (value->floating_high_bits != 0u) {
        return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                            CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                            "static floating scalar metadata is invalid");
    }
    return cfront_static_decode_floating(context, value->floating_kind, value->floating_bits,
                                         location, value_out);
}

ctool_status_t cfront_static_add_long_double(
    cfront_context_t *context, ctool_u64 left_significand, ctool_u32 left_high_bits,
    ctool_u64 right_significand, ctool_u32 right_high_bits, ctool_bool subtract,
    const ctool_c_pp_location_t *location, ctool_u64 *significand_out, ctool_u32 *high_bits_out) {
    cfront_static_floating_t left;
    cfront_static_floating_t right;
    cfront_static_floating_t dominant;
    cfront_static_floating_t smaller;
    cfront_u128_t dominant_magnitude;
    cfront_u128_t smaller_magnitude;
    cfront_u128_t result;
    ctool_u32 exponent_distance;
    ctool_i32 magnitude_order;
    ctool_bool result_negative;
    ctool_status_t status = cfront_static_decode_long_double(context, left_significand,
                                                             left_high_bits, location, &left);
    if (status == CTOOL_OK) {
        status = cfront_static_decode_long_double(context, right_significand, right_high_bits,
                                                  location, &right);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (subtract == CTOOL_TRUE) {
        right.negative = right.negative == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
    }
    if (left.nan == CTOOL_TRUE || right.nan == CTOOL_TRUE ||
        (left.infinity == CTOOL_TRUE && right.infinity == CTOOL_TRUE &&
         left.negative != right.negative)) {
        cfront_static_long_double_special(CTOOL_FALSE, CTOOL_TRUE, significand_out, high_bits_out);
        return CTOOL_OK;
    }
    if (left.infinity == CTOOL_TRUE) {
        cfront_static_long_double_special(left.negative, CTOOL_FALSE, significand_out,
                                          high_bits_out);
        return CTOOL_OK;
    }
    if (right.infinity == CTOOL_TRUE) {
        cfront_static_long_double_special(right.negative, CTOOL_FALSE, significand_out,
                                          high_bits_out);
        return CTOOL_OK;
    }
    if (left.zero == CTOOL_TRUE && right.zero == CTOOL_TRUE) {
        cfront_static_long_double_zero(
            left.negative == CTOOL_TRUE && right.negative == CTOOL_TRUE ? CTOOL_TRUE : CTOOL_FALSE,
            significand_out, high_bits_out);
        return CTOOL_OK;
    }
    if (left.zero == CTOOL_TRUE) {
        cfront_u128_t magnitude;
        magnitude.high = 0ull;
        magnitude.low = right.significand;
        return cfront_static_pack_long_double_u128(context, right.negative, magnitude,
                                                   right.exponent - 63, location, significand_out,
                                                   high_bits_out);
    }
    if (right.zero == CTOOL_TRUE) {
        cfront_u128_t magnitude;
        magnitude.high = 0ull;
        magnitude.low = left.significand;
        return cfront_static_pack_long_double_u128(context, left.negative, magnitude,
                                                   left.exponent - 63, location, significand_out,
                                                   high_bits_out);
    }

    magnitude_order = left.exponent != right.exponent
                          ? (left.exponent < right.exponent ? -1 : 1)
                          : (left.significand == right.significand
                                 ? 0
                                 : (left.significand < right.significand ? -1 : 1));
    if (magnitude_order >= 0) {
        dominant = left;
        smaller = right;
    } else {
        dominant = right;
        smaller = left;
    }
    result_negative = dominant.negative;
    exponent_distance = (ctool_u32)(dominant.exponent - smaller.exponent);
    if (exponent_distance > 64u) {
        cfront_u128_t magnitude;
        magnitude.high = 0ull;
        magnitude.low = dominant.significand;
        if (exponent_distance == 65u && dominant.negative != smaller.negative &&
            dominant.significand == 0x8000000000000000ull &&
            smaller.significand > 0x8000000000000000ull) {
            magnitude.low = 0xffffffffffffffffull;
            return cfront_static_pack_long_double_u128(context, result_negative, magnitude,
                                                       dominant.exponent - 64, location,
                                                       significand_out, high_bits_out);
        }
        return cfront_static_pack_long_double_u128(context, result_negative, magnitude,
                                                   dominant.exponent - 63, location,
                                                   significand_out, high_bits_out);
    }
    if (cfront_u128_shifted_u64(dominant.significand, exponent_distance, &dominant_magnitude) ==
        CTOOL_FALSE) {
        return cfront_emit_location_failure(
            context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, location,
            "static long-double addition exceeded its integer workspace");
    }
    smaller_magnitude.high = 0ull;
    smaller_magnitude.low = smaller.significand;
    if (dominant.negative == smaller.negative) {
        result = cfront_static_add_u128(dominant_magnitude, smaller_magnitude);
    } else if (cfront_static_compare_u128(dominant_magnitude, smaller_magnitude) >= 0) {
        result = cfront_static_subtract_u128(dominant_magnitude, smaller_magnitude);
    } else {
        result = cfront_static_subtract_u128(smaller_magnitude, dominant_magnitude);
        result_negative = smaller.negative;
    }
    if (result.high == 0ull && result.low == 0ull) {
        result_negative = CTOOL_FALSE;
    }
    return cfront_static_pack_long_double_u128(context, result_negative, result,
                                               smaller.exponent - 63, location, significand_out,
                                               high_bits_out);
}

ctool_status_t
cfront_static_multiply_long_double(cfront_context_t *context, ctool_u64 left_significand,
                                   ctool_u32 left_high_bits, ctool_u64 right_significand,
                                   ctool_u32 right_high_bits, const ctool_c_pp_location_t *location,
                                   ctool_u64 *significand_out, ctool_u32 *high_bits_out) {
    cfront_static_floating_t left;
    cfront_static_floating_t right;
    ctool_bool negative;
    cfront_u128_t product;
    ctool_status_t status = cfront_static_decode_long_double(context, left_significand,
                                                             left_high_bits, location, &left);
    if (status == CTOOL_OK) {
        status = cfront_static_decode_long_double(context, right_significand, right_high_bits,
                                                  location, &right);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    negative = left.negative != right.negative ? CTOOL_TRUE : CTOOL_FALSE;
    if (left.nan == CTOOL_TRUE || right.nan == CTOOL_TRUE ||
        ((left.infinity == CTOOL_TRUE || right.infinity == CTOOL_TRUE) &&
         (left.zero == CTOOL_TRUE || right.zero == CTOOL_TRUE))) {
        cfront_static_long_double_special(CTOOL_FALSE, CTOOL_TRUE, significand_out, high_bits_out);
        return CTOOL_OK;
    }
    if (left.infinity == CTOOL_TRUE || right.infinity == CTOOL_TRUE) {
        cfront_static_long_double_special(negative, CTOOL_FALSE, significand_out, high_bits_out);
        return CTOOL_OK;
    }
    if (left.zero == CTOOL_TRUE || right.zero == CTOOL_TRUE) {
        cfront_static_long_double_zero(negative, significand_out, high_bits_out);
        return CTOOL_OK;
    }
    product = cfront_static_multiply_u64(left.significand, right.significand);
    return cfront_static_pack_long_double_u128(context, negative, product,
                                               left.exponent + right.exponent - 126, location,
                                               significand_out, high_bits_out);
}

ctool_status_t
cfront_static_divide_long_double(cfront_context_t *context, ctool_u64 left_significand,
                                 ctool_u32 left_high_bits, ctool_u64 right_significand,
                                 ctool_u32 right_high_bits, const ctool_c_pp_location_t *location,
                                 ctool_u64 *significand_out, ctool_u32 *high_bits_out) {
    cfront_static_floating_t left;
    cfront_static_floating_t right;
    cfront_u128_t extended;
    ctool_u64 remainder;
    ctool_i32 exponent;
    ctool_u32 bit_index;
    ctool_bool negative;
    ctool_status_t status = cfront_static_decode_long_double(context, left_significand,
                                                             left_high_bits, location, &left);
    if (status == CTOOL_OK) {
        status = cfront_static_decode_long_double(context, right_significand, right_high_bits,
                                                  location, &right);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    negative = left.negative != right.negative ? CTOOL_TRUE : CTOOL_FALSE;
    if (left.nan == CTOOL_TRUE || right.nan == CTOOL_TRUE ||
        (left.zero == CTOOL_TRUE && right.zero == CTOOL_TRUE) ||
        (left.infinity == CTOOL_TRUE && right.infinity == CTOOL_TRUE)) {
        cfront_static_long_double_special(CTOOL_FALSE, CTOOL_TRUE, significand_out, high_bits_out);
        return CTOOL_OK;
    }
    if (left.infinity == CTOOL_TRUE || right.zero == CTOOL_TRUE) {
        cfront_static_long_double_special(negative, CTOOL_FALSE, significand_out, high_bits_out);
        return CTOOL_OK;
    }
    if (left.zero == CTOOL_TRUE || right.infinity == CTOOL_TRUE) {
        cfront_static_long_double_zero(negative, significand_out, high_bits_out);
        return CTOOL_OK;
    }
    exponent = left.exponent - right.exponent;
    if (left.significand >= right.significand) {
        remainder = left.significand - right.significand;
    } else {
        remainder = left.significand - (right.significand - left.significand);
        exponent--;
    }
    extended.high = 0ull;
    extended.low = 1ull;
    for (bit_index = 0u; bit_index < 66u; bit_index++) {
        ctool_u64 gap = right.significand - remainder;
        ctool_u64 quotient_bit;
        if (remainder >= gap) {
            remainder -= gap;
            quotient_bit = 1ull;
        } else {
            remainder *= 2ull;
            quotient_bit = 0ull;
        }
        extended.high = (extended.high << 1u) | (extended.low >> 63u);
        extended.low = (extended.low << 1u) | quotient_bit;
    }
    if (remainder != 0ull) {
        extended.low |= 1ull;
    }
    return cfront_static_pack_long_double_u128(context, negative, extended, exponent - 66, location,
                                               significand_out, high_bits_out);
}

ctool_status_t cfront_static_add_floating(cfront_context_t *context,
                                                 ctool_c_type_kind_t kind, ctool_u64 left_bits,
                                                 ctool_u64 right_bits, ctool_bool subtract,
                                                 const ctool_c_pp_location_t *location,
                                                 ctool_u64 *bits_out) {
    cfront_static_floating_t left;
    cfront_static_floating_t right;
    ctool_u32 precision;
    ctool_u32 fraction_width;
    ctool_i32 minimum_exponent;
    ctool_i32 maximum_exponent;
    ctool_u32 bias;
    ctool_u64 sign_mask;
    ctool_u64 left_extended;
    ctool_u64 right_extended;
    ctool_u64 result;
    ctool_i32 exponent;
    ctool_status_t status =
        cfront_static_decode_floating(context, kind, left_bits, location, &left);
    if (status == CTOOL_OK) {
        status = cfront_static_decode_floating(context, kind, right_bits, location, &right);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (subtract == CTOOL_TRUE) {
        right.negative = right.negative == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
        right_bits ^= kind == CTOOL_C_TYPE_FLOAT ? 0x0000000080000000ull : 0x8000000000000000ull;
    }
    if (left.nan == CTOOL_TRUE || right.nan == CTOOL_TRUE ||
        (left.infinity == CTOOL_TRUE && right.infinity == CTOOL_TRUE &&
         left.negative != right.negative)) {
        *bits_out = cfront_static_floating_special_bits(kind, CTOOL_FALSE, CTOOL_TRUE);
        return CTOOL_OK;
    }
    if (left.infinity == CTOOL_TRUE) {
        *bits_out = cfront_static_floating_special_bits(kind, left.negative, CTOOL_FALSE);
        return CTOOL_OK;
    }
    if (right.infinity == CTOOL_TRUE) {
        *bits_out = cfront_static_floating_special_bits(kind, right.negative, CTOOL_FALSE);
        return CTOOL_OK;
    }
    if (left.zero == CTOOL_TRUE && right.zero == CTOOL_TRUE) {
        *bits_out =
            left.negative == CTOOL_TRUE && right.negative == CTOOL_TRUE
                ? (kind == CTOOL_C_TYPE_FLOAT ? 0x0000000080000000ull : 0x8000000000000000ull)
                : 0ull;
        return CTOOL_OK;
    }
    if (left.zero == CTOOL_TRUE) {
        *bits_out = right_bits;
        return CTOOL_OK;
    }
    if (right.zero == CTOOL_TRUE) {
        *bits_out = left_bits;
        return CTOOL_OK;
    }
    if (cfront_static_floating_format(kind, &precision, &fraction_width, &minimum_exponent,
                                      &maximum_exponent, &bias, &sign_mask) == CTOOL_FALSE) {
        return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                            CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                            "static floating result type is invalid");
    }
    (void)precision;
    (void)fraction_width;
    (void)minimum_exponent;
    (void)maximum_exponent;
    (void)bias;
    (void)sign_mask;
    if (left.exponent < right.exponent) {
        cfront_static_floating_t temporary_value = left;
        ctool_u64 temporary_bits = left_bits;
        left = right;
        right = temporary_value;
        left_bits = right_bits;
        right_bits = temporary_bits;
    }
    exponent = left.exponent;
    left_extended = left.significand << 3u;
    right_extended = cfront_static_shift_right_jam_u64(right.significand << 3u,
                                                       (ctool_u32)(left.exponent - right.exponent));
    if (left.negative == right.negative) {
        result = left_extended + right_extended;
    } else if (left_extended >= right_extended) {
        result = left_extended - right_extended;
    } else {
        result = right_extended - left_extended;
        left.negative = right.negative;
    }
    if (result == 0ull) {
        left.negative = CTOOL_FALSE;
    }
    return cfront_static_pack_rounded(context, kind, left.negative, exponent, result, location,
                                      bits_out);
}

ctool_status_t cfront_static_multiply_floating(cfront_context_t *context,
                                                      ctool_c_type_kind_t kind, ctool_u64 left_bits,
                                                      ctool_u64 right_bits,
                                                      const ctool_c_pp_location_t *location,
                                                      ctool_u64 *bits_out) {
    cfront_static_floating_t left;
    cfront_static_floating_t right;
    ctool_u32 precision;
    ctool_u32 fraction_width;
    ctool_i32 minimum_exponent;
    ctool_i32 maximum_exponent;
    ctool_u32 bias;
    ctool_u64 sign_mask;
    ctool_bool negative;
    cfront_u128_t product;
    ctool_status_t status =
        cfront_static_decode_floating(context, kind, left_bits, location, &left);
    if (status == CTOOL_OK) {
        status = cfront_static_decode_floating(context, kind, right_bits, location, &right);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    negative = left.negative != right.negative ? CTOOL_TRUE : CTOOL_FALSE;
    if (left.nan == CTOOL_TRUE || right.nan == CTOOL_TRUE ||
        ((left.infinity == CTOOL_TRUE || right.infinity == CTOOL_TRUE) &&
         (left.zero == CTOOL_TRUE || right.zero == CTOOL_TRUE))) {
        *bits_out = cfront_static_floating_special_bits(kind, CTOOL_FALSE, CTOOL_TRUE);
        return CTOOL_OK;
    }
    if (left.infinity == CTOOL_TRUE || right.infinity == CTOOL_TRUE) {
        *bits_out = cfront_static_floating_special_bits(kind, negative, CTOOL_FALSE);
        return CTOOL_OK;
    }
    if (left.zero == CTOOL_TRUE || right.zero == CTOOL_TRUE) {
        *bits_out = negative == CTOOL_TRUE ? (kind == CTOOL_C_TYPE_FLOAT ? 0x0000000080000000ull
                                                                         : 0x8000000000000000ull)
                                           : 0ull;
        return CTOOL_OK;
    }
    if (cfront_static_floating_format(kind, &precision, &fraction_width, &minimum_exponent,
                                      &maximum_exponent, &bias, &sign_mask) == CTOOL_FALSE) {
        return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                            CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                            "static floating result type is invalid");
    }
    (void)fraction_width;
    (void)minimum_exponent;
    (void)maximum_exponent;
    (void)bias;
    (void)sign_mask;
    product = cfront_static_multiply_u64(left.significand, right.significand);
    return cfront_static_pack_exact_u128(
        context, kind, negative, product,
        left.exponent + right.exponent - (ctool_i32)(2u * (precision - 1u)), location, bits_out);
}

ctool_status_t cfront_static_divide_floating(cfront_context_t *context,
                                                    ctool_c_type_kind_t kind, ctool_u64 left_bits,
                                                    ctool_u64 right_bits,
                                                    const ctool_c_pp_location_t *location,
                                                    ctool_u64 *bits_out) {
    cfront_static_floating_t left;
    cfront_static_floating_t right;
    ctool_u32 precision;
    ctool_u32 fraction_width;
    ctool_i32 minimum_exponent;
    ctool_i32 maximum_exponent;
    ctool_u32 bias;
    ctool_u64 sign_mask;
    ctool_bool negative;
    ctool_u32 shift;
    ctool_i32 exponent;
    cfront_u128_t numerator;
    ctool_u64 quotient;
    ctool_u64 remainder;
    ctool_status_t status =
        cfront_static_decode_floating(context, kind, left_bits, location, &left);
    if (status == CTOOL_OK) {
        status = cfront_static_decode_floating(context, kind, right_bits, location, &right);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    negative = left.negative != right.negative ? CTOOL_TRUE : CTOOL_FALSE;
    if (left.nan == CTOOL_TRUE || right.nan == CTOOL_TRUE ||
        (left.zero == CTOOL_TRUE && right.zero == CTOOL_TRUE) ||
        (left.infinity == CTOOL_TRUE && right.infinity == CTOOL_TRUE)) {
        *bits_out = cfront_static_floating_special_bits(kind, CTOOL_FALSE, CTOOL_TRUE);
        return CTOOL_OK;
    }
    if (left.infinity == CTOOL_TRUE || right.zero == CTOOL_TRUE) {
        *bits_out = cfront_static_floating_special_bits(kind, negative, CTOOL_FALSE);
        return CTOOL_OK;
    }
    if (left.zero == CTOOL_TRUE || right.infinity == CTOOL_TRUE) {
        *bits_out = negative == CTOOL_TRUE ? (kind == CTOOL_C_TYPE_FLOAT ? 0x0000000080000000ull
                                                                         : 0x8000000000000000ull)
                                           : 0ull;
        return CTOOL_OK;
    }
    if (cfront_static_floating_format(kind, &precision, &fraction_width, &minimum_exponent,
                                      &maximum_exponent, &bias, &sign_mask) == CTOOL_FALSE) {
        return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                            CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                            "static floating result type is invalid");
    }
    (void)fraction_width;
    (void)minimum_exponent;
    (void)maximum_exponent;
    (void)bias;
    (void)sign_mask;
    exponent = left.exponent - right.exponent;
    if (left.significand < right.significand) {
        shift = precision + 3u;
        exponent--;
    } else {
        shift = precision + 2u;
    }
    if (cfront_u128_shifted_u64(left.significand, shift, &numerator) == CTOOL_FALSE ||
        cfront_u128_divide_u64(numerator, right.significand, &quotient, &remainder) ==
            CTOOL_FALSE) {
        return cfront_emit_location_failure(
            context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, location,
            "static floating division exceeded its integer workspace");
    }
    if (remainder != 0ull) {
        quotient |= 1ull;
    }
    return cfront_static_pack_rounded(context, kind, negative, exponent, quotient, location,
                                      bits_out);
}

ctool_u32 cfront_static_floating_precision(ctool_c_type_kind_t kind) {
    if (kind == CTOOL_C_TYPE_FLOAT) {
        return 24u;
    }
    if (kind == CTOOL_C_TYPE_DOUBLE) {
        return 53u;
    }
    return 64u;
}

static ctool_i32 cfront_static_floating_magnitude_order(const cfront_static_floating_t *left,
                                                        const cfront_static_floating_t *right) {
    ctool_u64 left_significand;
    ctool_u64 right_significand;
    if (left->infinity != right->infinity) {
        return left->infinity == CTOOL_TRUE ? 1 : -1;
    }
    if (left->infinity == CTOOL_TRUE) {
        return 0;
    }
    if (left->zero != right->zero) {
        return left->zero == CTOOL_TRUE ? -1 : 1;
    }
    if (left->zero == CTOOL_TRUE) {
        return 0;
    }
    if (left->exponent != right->exponent) {
        return left->exponent < right->exponent ? -1 : 1;
    }
    left_significand = left->significand << (64u - cfront_static_floating_precision(left->kind));
    right_significand = right->significand << (64u - cfront_static_floating_precision(right->kind));
    if (left_significand == right_significand) {
        return 0;
    }
    return left_significand < right_significand ? -1 : 1;
}

ctool_status_t cfront_static_compare_floating(cfront_context_t *context,
                                                     const cfront_static_scalar_t *left_value,
                                                     const cfront_static_scalar_t *right_value,
                                                     ctool_c_expression_operator_t operation,
                                                     const ctool_c_pp_location_t *location,
                                                     ctool_bool *result_out) {
    cfront_static_floating_t left;
    cfront_static_floating_t right;
    ctool_bool unordered;
    ctool_bool equal;
    ctool_bool less;
    ctool_i32 magnitude_order = 0;
    ctool_status_t status =
        cfront_static_decode_scalar_floating(context, left_value, location, &left);
    if (status == CTOOL_OK) {
        status = cfront_static_decode_scalar_floating(context, right_value, location, &right);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    unordered = left.nan == CTOOL_TRUE || right.nan == CTOOL_TRUE ? CTOOL_TRUE : CTOOL_FALSE;
    if (unordered == CTOOL_FALSE) {
        magnitude_order = cfront_static_floating_magnitude_order(&left, &right);
    }
    equal = unordered == CTOOL_FALSE && ((left.zero == CTOOL_TRUE && right.zero == CTOOL_TRUE) ||
                                         (left.negative == right.negative && magnitude_order == 0))
                ? CTOOL_TRUE
                : CTOOL_FALSE;
    less = CTOOL_FALSE;
    if (unordered == CTOOL_FALSE && equal == CTOOL_FALSE) {
        if (left.negative != right.negative) {
            less = left.negative;
        } else if (left.negative == CTOOL_TRUE) {
            less = magnitude_order > 0 ? CTOOL_TRUE : CTOOL_FALSE;
        } else {
            less = magnitude_order < 0 ? CTOOL_TRUE : CTOOL_FALSE;
        }
    }
    switch (operation) {
        case CTOOL_C_EXPRESSION_OPERATOR_LESS:
            *result_out = less;
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL:
            *result_out = unordered == CTOOL_FALSE && (less == CTOOL_TRUE || equal == CTOOL_TRUE)
                              ? CTOOL_TRUE
                              : CTOOL_FALSE;
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_GREATER:
            *result_out = unordered == CTOOL_FALSE && less == CTOOL_FALSE && equal == CTOOL_FALSE
                              ? CTOOL_TRUE
                              : CTOOL_FALSE;
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL:
            *result_out = unordered == CTOOL_FALSE && (less == CTOOL_FALSE || equal == CTOOL_TRUE)
                              ? CTOOL_TRUE
                              : CTOOL_FALSE;
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_EQUAL:
            *result_out = equal;
            break;
        case CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL:
            *result_out = equal == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
            break;
        default:
            return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                                CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                                "static floating comparison metadata is invalid");
    }
    return CTOOL_OK;
}
