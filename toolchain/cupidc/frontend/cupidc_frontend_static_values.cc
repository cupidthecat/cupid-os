/**
 * @file cupidc_frontend_static_values.cc
 * @brief Evaluate typed scalar values for CupidC static initialization.
 *
 * Checks arithmetic, conversion, and truth operations on constants
 * in static initialization expressions.
 */

#define CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL
#include "cupidc_frontend_internal.h"
#undef CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL

static ctool_status_t cfront_static_scalar_truth(cfront_context_t *context,
                                                 const cfront_static_scalar_t *value,
                                                 const ctool_c_pp_location_t *location,
                                                 ctool_bool *truth_out) {
    if (value->kind == CFRONT_STATIC_SCALAR_INTEGER) {
        *truth_out = value->integer.bits != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
        return CTOOL_OK;
    }
    if (value->kind == CFRONT_STATIC_SCALAR_FLOATING) {
        cfront_static_floating_t floating;
        ctool_status_t status =
            cfront_static_decode_scalar_floating(context, value, location, &floating);
        if (status != CTOOL_OK) {
            return status;
        }
        *truth_out = floating.zero == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
        return CTOOL_OK;
    }
    return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                        location,
                                        "static scalar truth conversion metadata is invalid");
}

cfront_integer_kind_t cfront_static_integer_kind(const cfront_integer_type_t *integer) {
    if (integer->width == 64u) {
        return integer->is_unsigned == CTOOL_TRUE ? CFRONT_INTEGER_UNSIGNED_64
                                                  : CFRONT_INTEGER_SIGNED_64;
    }
    return integer->is_unsigned == CTOOL_TRUE && integer->rank >= 4u ? CFRONT_INTEGER_UNSIGNED_32
                                                                     : CFRONT_INTEGER_SIGNED_32;
}

void cfront_static_integer_to_long_double(const cfront_integer_t *integer,
                                                 ctool_u64 *significand_out,
                                                 ctool_u32 *high_bits_out) {
    ctool_u64 magnitude = cfront_integer_magnitude(integer);
    ctool_u32 width = cfront_u64_width(magnitude);
    if (width == 0u) {
        *significand_out = 0ull;
        *high_bits_out = 0u;
        return;
    }
    *significand_out = magnitude << (64u - width);
    *high_bits_out =
        (cfront_integer_negative(integer) == CTOOL_TRUE ? 0x8000u : 0u) | (0x3fffu + width - 1u);
}

static ctool_status_t cfront_static_integer_to_floating(
    cfront_context_t *context, const cfront_integer_t *integer, ctool_c_type_kind_t target_kind,
    const ctool_c_pp_location_t *location, ctool_u64 *bits_out, ctool_u32 *high_bits_out) {
    cfront_u128_t magnitude;
    *high_bits_out = 0u;
    if (target_kind == CTOOL_C_TYPE_LONG_DOUBLE) {
        cfront_static_integer_to_long_double(integer, bits_out, high_bits_out);
        return CTOOL_OK;
    }
    magnitude.high = 0ull;
    magnitude.low = cfront_integer_magnitude(integer);
    return cfront_static_pack_exact_u128(context, target_kind, cfront_integer_negative(integer),
                                         magnitude, 0, location, bits_out);
}

static ctool_status_t cfront_static_floating_to_integer(
    cfront_context_t *context, ctool_c_type_kind_t source_kind, ctool_u64 source_bits,
    ctool_u32 source_high_bits, const cfront_integer_type_t *target,
    const ctool_c_pp_location_t *location, cfront_integer_t *integer_out) {
    cfront_static_floating_t source;
    ctool_u32 precision = 64u;
    ctool_u32 fraction_width = 0u;
    ctool_i32 minimum_exponent = 0;
    ctool_i32 maximum_exponent = 0;
    ctool_u32 bias = 0u;
    ctool_u64 sign_mask = 0ull;
    ctool_i32 scale;
    ctool_u64 magnitude;
    ctool_u64 limit;
    ctool_status_t status =
        source_kind == CTOOL_C_TYPE_LONG_DOUBLE
            ? cfront_static_decode_long_double(context, source_bits, source_high_bits, location,
                                               &source)
            : cfront_static_decode_floating(context, source_kind, source_bits, location, &source);
    if (status != CTOOL_OK) {
        return status;
    }
    if (source.nan == CTOOL_TRUE || source.infinity == CTOOL_TRUE) {
        return cfront_emit_location_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, location,
            "static floating-to-integer conversion exceeds its destination range");
    }
    if (source_kind != CTOOL_C_TYPE_LONG_DOUBLE &&
        cfront_static_floating_format(source_kind, &precision, &fraction_width, &minimum_exponent,
                                      &maximum_exponent, &bias, &sign_mask) == CTOOL_FALSE) {
        return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                            CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                            "static floating source type is invalid");
    }
    (void)fraction_width;
    (void)minimum_exponent;
    (void)maximum_exponent;
    (void)bias;
    (void)sign_mask;
    if (source.zero == CTOOL_TRUE || source.exponent < 0) {
        magnitude = 0ull;
    } else {
        scale = source.exponent - (ctool_i32)(precision - 1u);
        if (scale >= 0) {
            if ((ctool_u32)scale >= 64u ||
                cfront_u64_width(source.significand) > 64u - (ctool_u32)scale) {
                return cfront_emit_location_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, location,
                    "static floating-to-integer conversion exceeds its destination range");
            }
            magnitude = source.significand << (ctool_u32)scale;
        } else {
            ctool_u32 shift = (ctool_u32)(0 - scale);
            magnitude = shift >= 64u ? 0ull : source.significand >> shift;
        }
    }
    if (target->is_unsigned == CTOOL_TRUE) {
        limit = target->width == 64u ? 0xffffffffffffffffull : (1ull << target->width) - 1ull;
        if ((source.negative == CTOOL_TRUE && magnitude != 0ull) || magnitude > limit) {
            return cfront_emit_location_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, location,
                "static floating-to-integer conversion exceeds its destination range");
        }
    } else {
        limit = 1ull << (target->width - 1u);
        if (magnitude > (source.negative == CTOOL_TRUE ? limit : limit - 1ull)) {
            return cfront_emit_location_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, location,
                "static floating-to-integer conversion exceeds its destination range");
        }
    }
    integer_out->kind = cfront_static_integer_kind(target);
    integer_out->bits = source.negative == CTOOL_TRUE ? 0ull - magnitude : magnitude;
    *integer_out = cfront_integer_convert_to_type(*integer_out, target);
    return CTOOL_OK;
}

static ctool_status_t cfront_static_floating_to_long_double(cfront_context_t *context,
                                                            const cfront_static_scalar_t *value,
                                                            const ctool_c_pp_location_t *location,
                                                            ctool_u64 *significand_out,
                                                            ctool_u32 *high_bits_out) {
    cfront_static_floating_t source;
    ctool_u32 precision;
    ctool_i32 biased_exponent;
    ctool_status_t status = cfront_static_decode_scalar_floating(context, value, location, &source);
    if (status != CTOOL_OK) {
        return status;
    }
    if (source.nan == CTOOL_TRUE || source.infinity == CTOOL_TRUE) {
        *significand_out = source.nan == CTOOL_TRUE ? 0xc000000000000000ull : 0x8000000000000000ull;
        *high_bits_out = (source.negative == CTOOL_TRUE ? 0x8000u : 0u) | 0x7fffu;
        return CTOOL_OK;
    }
    if (source.zero == CTOOL_TRUE) {
        *significand_out = 0ull;
        *high_bits_out = source.negative == CTOOL_TRUE ? 0x8000u : 0u;
        return CTOOL_OK;
    }
    precision = cfront_static_floating_precision(source.kind);
    biased_exponent = source.exponent + 0x3fff;
    if (biased_exponent <= 0 || biased_exponent > 0x7ffe) {
        return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                            CTOOL_C_PARSE_DIAG_INTERNAL, location,
                                            "static floating conversion exponent is invalid");
    }
    *significand_out = source.significand << (64u - precision);
    *high_bits_out = (source.negative == CTOOL_TRUE ? 0x8000u : 0u) | (ctool_u32)biased_exponent;
    return CTOOL_OK;
}

static ctool_status_t cfront_static_long_double_to_floating(cfront_context_t *context,
                                                            const cfront_static_scalar_t *value,
                                                            ctool_c_type_kind_t target_kind,
                                                            const ctool_c_pp_location_t *location,
                                                            ctool_u64 *bits_out) {
    cfront_static_floating_t source;
    ctool_u32 precision = cfront_static_floating_precision(target_kind);
    ctool_u32 shift = 64u - (precision + 3u);
    ctool_u64 extended;
    ctool_status_t status = cfront_static_decode_scalar_floating(context, value, location, &source);
    if (status != CTOOL_OK) {
        return status;
    }
    if (source.nan == CTOOL_TRUE || source.infinity == CTOOL_TRUE) {
        *bits_out = cfront_static_floating_special_bits(target_kind, source.negative, source.nan);
        return CTOOL_OK;
    }
    extended = cfront_static_shift_right_jam_u64(source.significand, shift);
    return cfront_static_pack_rounded(context, target_kind, source.negative, source.exponent,
                                      extended, location, bits_out);
}

static ctool_status_t cfront_static_expression_child(cfront_context_t *context,
                                                     const ctool_c_expression_t *expression,
                                                     ctool_u32 offset, ctool_u32 *child_out) {
    if (offset >= expression->child_count ||
        expression->first_child >= context->expression_children.count ||
        offset > context->expression_children.count - expression->first_child - 1u ||
        cfront_vector_get(&context->expression_children, expression->first_child + offset,
                          child_out) != CTOOL_OK) {
        return cfront_emit_location_failure(
            context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, &expression->location,
            "static scalar expression child metadata is unavailable");
    }
    return CTOOL_OK;
}

ctool_status_t cfront_convert_static_scalar(cfront_context_t *context, ctool_u32 target_type,
                                                   const ctool_c_pp_location_t *location,
                                                   cfront_static_scalar_t *value,
                                                   ctool_bool *matched_out) {
    cfront_integer_type_t target_integer;
    ctool_bool target_is_integer = CTOOL_FALSE;
    ctool_c_type_node_t target;
    ctool_u32 target_base;
    ctool_u32 target_qualifiers;
    ctool_status_t status =
        cfront_integer_type(context, target_type, &target_integer, &target_is_integer);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    status =
        cfront_underlying_type(context, target_type, &target_base, &target_qualifiers, &target);
    (void)target_base;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (((target_qualifiers | target.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u) {
        return cfront_emit_location_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, location,
            "atomic static scalar conversion is outside this constant-data slice");
    }
    if (target_is_integer == CTOOL_TRUE) {
        if (target_integer.kind == CTOOL_C_TYPE_BOOL) {
            ctool_bool truth;
            status = cfront_static_scalar_truth(context, value, location, &truth);
            if (status != CTOOL_OK) {
                return status;
            }
            value->integer.kind = CFRONT_INTEGER_SIGNED_32;
            value->integer.bits = truth == CTOOL_TRUE ? 1ull : 0ull;
            value->integer = cfront_integer_convert_to_type(value->integer, &target_integer);
        } else if (value->kind == CFRONT_STATIC_SCALAR_INTEGER) {
            value->integer = cfront_integer_convert_to_type(value->integer, &target_integer);
        } else if (value->kind == CFRONT_STATIC_SCALAR_FLOATING) {
            status = cfront_static_floating_to_integer(
                context, value->floating_kind, value->floating_bits, value->floating_high_bits,
                &target_integer, location, &value->integer);
            if (status != CTOOL_OK) {
                return status;
            }
        } else {
            *matched_out = CTOOL_FALSE;
            return CTOOL_OK;
        }
        value->kind = CFRONT_STATIC_SCALAR_INTEGER;
        value->floating_high_bits = 0u;
        *matched_out = CTOOL_TRUE;
        return CTOOL_OK;
    }
    if (target.kind == CTOOL_C_TYPE_LONG_DOUBLE) {
        if (value->kind == CFRONT_STATIC_SCALAR_FLOATING &&
            value->floating_kind == CTOOL_C_TYPE_LONG_DOUBLE) {
            *matched_out = CTOOL_TRUE;
            return CTOOL_OK;
        }
        if (value->kind == CFRONT_STATIC_SCALAR_INTEGER) {
            cfront_static_integer_to_long_double(&value->integer, &value->floating_bits,
                                                 &value->floating_high_bits);
            value->kind = CFRONT_STATIC_SCALAR_FLOATING;
            value->floating_kind = CTOOL_C_TYPE_LONG_DOUBLE;
            *matched_out = CTOOL_TRUE;
            return CTOOL_OK;
        }
        if (value->kind == CFRONT_STATIC_SCALAR_FLOATING) {
            status = cfront_static_floating_to_long_double(
                context, value, location, &value->floating_bits, &value->floating_high_bits);
            if (status != CTOOL_OK) {
                return status;
            }
            value->floating_kind = CTOOL_C_TYPE_LONG_DOUBLE;
            *matched_out = CTOOL_TRUE;
            return CTOOL_OK;
        }
        return cfront_emit_location_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, location,
            "static conversion to long double is outside this constant-data slice");
    }
    if (target.kind == CTOOL_C_TYPE_FLOAT || target.kind == CTOOL_C_TYPE_DOUBLE) {
        ctool_u64 bits;
        if (value->kind == CFRONT_STATIC_SCALAR_FLOATING &&
            value->floating_kind == CTOOL_C_TYPE_LONG_DOUBLE) {
            status =
                cfront_static_long_double_to_floating(context, value, target.kind, location, &bits);
        } else if (value->kind == CFRONT_STATIC_SCALAR_INTEGER) {
            status = cfront_static_integer_to_floating(context, &value->integer, target.kind,
                                                       location, &bits, &value->floating_high_bits);
        } else if (value->kind == CFRONT_STATIC_SCALAR_FLOATING &&
                   value->floating_kind != CTOOL_C_TYPE_LONG_DOUBLE) {
            status = cfront_convert_static_floating_bits(context, value->floating_kind,
                                                         value->floating_bits, target.kind, &bits);
        } else {
            *matched_out = CTOOL_FALSE;
            return CTOOL_OK;
        }
        if (status != CTOOL_OK) {
            return status;
        }
        value->kind = CFRONT_STATIC_SCALAR_FLOATING;
        value->floating_kind = target.kind;
        value->floating_bits = bits;
        value->floating_high_bits = 0u;
        *matched_out = CTOOL_TRUE;
        return CTOOL_OK;
    }
    *matched_out = CTOOL_FALSE;
    return CTOOL_OK;
}

ctool_status_t cfront_evaluate_static_scalar(cfront_context_t *context,
                                                    ctool_u32 expression_index, ctool_u32 depth,
                                                    const ctool_c_pp_location_t *fallback_location,
                                                    cfront_static_scalar_t *value_out,
                                                    ctool_bool *matched_out) {
    ctool_c_expression_t expression;
    const ctool_c_pp_location_t *current_location;
    ctool_status_t status;
    cfront_zero(value_out, (ctool_u32)sizeof(*value_out));
    *matched_out = CTOOL_FALSE;
    if (expression_index >= context->expressions.count) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context),
                                   "static scalar expression metadata is unavailable");
    }
    status = cfront_vector_get(&context->expressions, expression_index, &expression);
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context),
                                   "static scalar expression metadata is unavailable");
    }
    current_location = fallback_location;
    if (expression.location.line != 0u || expression.location.column != 0u) {
        current_location = &expression.location;
    }
    if (depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
        if (current_location != (const ctool_c_pp_location_t *)0) {
            return cfront_emit_location_failure(
                context, CTOOL_ERR_LIMIT, CTOOL_C_PARSE_DIAG_LIMIT, current_location,
                "static scalar expression exceeds the public nesting limit");
        }
        return cfront_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_PARSE_DIAG_LIMIT,
                                   cfront_peek(context),
                                   "static scalar expression exceeds the public nesting limit");
    }
    if (expression.kind == CTOOL_C_EXPRESSION_INTEGER_CONSTANT) {
        cfront_integer_type_t integer;
        ctool_bool is_integer = CTOOL_FALSE;
        status = cfront_integer_type(context, expression.type, &integer, &is_integer);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (is_integer == CTOOL_FALSE) {
            return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                                CTOOL_C_PARSE_DIAG_INTERNAL, &expression.location,
                                                "static integer constant metadata is invalid");
        }
        value_out->kind = CFRONT_STATIC_SCALAR_INTEGER;
        value_out->integer.kind = cfront_static_integer_kind(&integer);
        value_out->integer.bits =
            cfront_integer_normalize_bits(expression.integer_bits, value_out->integer.kind);
        value_out->integer = cfront_integer_convert_to_type(value_out->integer, &integer);
        *matched_out = CTOOL_TRUE;
        return CTOOL_OK;
    }
    if (expression.kind == CTOOL_C_EXPRESSION_IDENTIFIER ||
        expression.kind == CTOOL_C_EXPRESSION_BLOCK_BINDING) {
        ctool_u32 type = CTOOL_C_TYPE_NONE;
        ctool_u64 bits = 0ull;
        cfront_integer_type_t integer;
        ctool_bool is_enumerator = CTOOL_FALSE;
        ctool_bool is_integer = CTOOL_FALSE;
        if (expression.kind == CTOOL_C_EXPRESSION_IDENTIFIER) {
            ctool_c_binding_t binding;
            status = cfront_vector_get(&context->bindings, expression.reference, &binding);
            if (status != CTOOL_OK) {
                return cfront_emit_location_failure(
                    context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, &expression.location,
                    "static enumerator binding metadata is unavailable");
            }
            if (binding.kind == CTOOL_C_BINDING_ENUMERATOR) {
                type = binding.type;
                bits = binding.integer_bits;
                is_enumerator = CTOOL_TRUE;
            }
        } else {
            ctool_c_block_binding_t binding;
            status = cfront_vector_get(&context->block_bindings, expression.reference, &binding);
            if (status != CTOOL_OK) {
                return cfront_emit_location_failure(
                    context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, &expression.location,
                    "static block enumerator metadata is unavailable");
            }
            if (binding.kind == CTOOL_C_BINDING_ENUMERATOR) {
                type = binding.type;
                bits = binding.integer_bits;
                is_enumerator = CTOOL_TRUE;
            }
        }
        if (is_enumerator == CTOOL_FALSE) {
            return CTOOL_OK;
        }
        status = cfront_integer_type(context, type, &integer, &is_integer);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (is_integer == CTOOL_FALSE) {
            return cfront_emit_location_failure(
                context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, &expression.location,
                "static enumerator type is not a represented integer");
        }
        value_out->kind = CFRONT_STATIC_SCALAR_INTEGER;
        value_out->integer.kind = cfront_static_integer_kind(&integer);
        value_out->integer.bits = cfront_integer_normalize_bits(bits, value_out->integer.kind);
        value_out->integer = cfront_integer_convert_to_type(value_out->integer, &integer);
        *matched_out = CTOOL_TRUE;
        return CTOOL_OK;
    }
    if (expression.kind == CTOOL_C_EXPRESSION_FLOATING_CONSTANT) {
        ctool_c_type_node_t source;
        ctool_u32 source_base;
        ctool_u32 source_qualifiers;
        cfront_static_floating_t decoded;
        status = cfront_underlying_type(context, expression.type, &source_base, &source_qualifiers,
                                        &source);
        (void)source_base;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if ((source.kind != CTOOL_C_TYPE_FLOAT && source.kind != CTOOL_C_TYPE_DOUBLE &&
             source.kind != CTOOL_C_TYPE_LONG_DOUBLE) ||
            ((source_qualifiers | source.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u) {
            return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                                CTOOL_C_PARSE_DIAG_INTERNAL, &expression.location,
                                                "static floating constant metadata is invalid");
        }
        if (source.kind == CTOOL_C_TYPE_LONG_DOUBLE) {
            if (cfront_decode_static_long_double_payload(
                    expression.integer_bits, expression.floating_high_bits,
                    (cfront_static_long_double_decoded_t *)0) == CTOOL_FALSE ||
                (expression.floating_high_bits & 0x8000u) != 0u) {
                return cfront_emit_location_failure(
                    context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, &expression.location,
                    "static long-double constant metadata is invalid");
            }
        } else {
            if (expression.floating_high_bits != 0u) {
                return cfront_emit_location_failure(
                    context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, &expression.location,
                    "static floating constant metadata is invalid");
            }
            status = cfront_static_decode_floating(context, source.kind, expression.integer_bits,
                                                   &expression.location, &decoded);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        value_out->kind = CFRONT_STATIC_SCALAR_FLOATING;
        value_out->floating_kind = source.kind;
        value_out->floating_bits = expression.integer_bits;
        value_out->floating_high_bits = expression.floating_high_bits;
        *matched_out = CTOOL_TRUE;
        return CTOOL_OK;
    }
    if (expression.kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION ||
        expression.kind == CTOOL_C_EXPRESSION_CAST) {
        ctool_u32 child;
        ctool_bool child_matched = CTOOL_FALSE;
        if (expression.child_count != 1u) {
            return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                                CTOOL_C_PARSE_DIAG_INTERNAL, &expression.location,
                                                "static scalar conversion metadata is invalid");
        }
        status = cfront_static_expression_child(context, &expression, 0u, &child);
        if (status == CTOOL_OK) {
            status = cfront_evaluate_static_scalar(context, child, depth + 1u, current_location,
                                                   value_out, &child_matched);
        }
        if (status != CTOOL_OK || child_matched == CTOOL_FALSE) {
            return status;
        }
        return cfront_convert_static_scalar(context, expression.type, &expression.location,
                                            value_out, matched_out);
    }
    if (expression.kind == CTOOL_C_EXPRESSION_UNARY) {
        ctool_u32 child;
        ctool_bool child_matched = CTOOL_FALSE;
        if (expression.child_count != 1u ||
            (expression.operation != CTOOL_C_EXPRESSION_OPERATOR_UNARY_PLUS &&
             expression.operation != CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE &&
             expression.operation != CTOOL_C_EXPRESSION_OPERATOR_BITWISE_NOT &&
             expression.operation != CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_NOT)) {
            return CTOOL_OK;
        }
        status = cfront_static_expression_child(context, &expression, 0u, &child);
        if (status == CTOOL_OK) {
            status = cfront_evaluate_static_scalar(context, child, depth + 1u, current_location,
                                                   value_out, &child_matched);
        }
        if (status != CTOOL_OK || child_matched == CTOOL_FALSE) {
            return status;
        }
        if (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_NOT) {
            ctool_bool truth;
            status = cfront_static_scalar_truth(context, value_out, &expression.location, &truth);
            if (status != CTOOL_OK) {
                return status;
            }
            value_out->kind = CFRONT_STATIC_SCALAR_INTEGER;
            value_out->integer.kind = CFRONT_INTEGER_SIGNED_32;
            value_out->integer.bits = truth == CTOOL_TRUE ? 0ull : 1ull;
        } else if (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_NOT) {
            if (value_out->kind != CFRONT_STATIC_SCALAR_INTEGER) {
                return CTOOL_OK;
            }
            value_out->integer.bits =
                cfront_integer_normalize_bits(~value_out->integer.bits, value_out->integer.kind);
        } else if (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE) {
            if (value_out->kind == CFRONT_STATIC_SCALAR_FLOATING) {
                if (value_out->floating_kind == CTOOL_C_TYPE_LONG_DOUBLE) {
                    value_out->floating_high_bits ^= 0x8000u;
                } else {
                    value_out->floating_bits ^= value_out->floating_kind == CTOOL_C_TYPE_FLOAT
                                                    ? 0x0000000080000000ull
                                                    : 0x8000000000000000ull;
                }
            } else if (value_out->kind == CFRONT_STATIC_SCALAR_INTEGER) {
                if (cfront_integer_unsigned(value_out->integer.kind) == CTOOL_FALSE &&
                    cfront_integer_magnitude(&value_out->integer) ==
                        (cfront_integer_width(value_out->integer.kind) == 32u
                             ? 0x80000000ull
                             : 0x8000000000000000ull)) {
                    return cfront_emit_location_failure(
                        context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW,
                        &expression.location,
                        "static integer unary negation overflows its target type");
                }
                value_out->integer.bits = cfront_integer_normalize_bits(
                    0ull - value_out->integer.bits, value_out->integer.kind);
            } else {
                return CTOOL_OK;
            }
        }
        *matched_out = CTOOL_TRUE;
        return CTOOL_OK;
    }
    if (expression.kind == CTOOL_C_EXPRESSION_BINARY) {
        cfront_static_scalar_t left;
        cfront_static_scalar_t right;
        ctool_bool left_matched = CTOOL_FALSE;
        ctool_bool right_matched = CTOOL_FALSE;
        ctool_u32 left_child;
        ctool_u32 right_child;
        if (expression.child_count != 2u) {
            return cfront_emit_location_failure(context, CTOOL_ERR_INTERNAL,
                                                CTOOL_C_PARSE_DIAG_INTERNAL, &expression.location,
                                                "static scalar binary metadata is invalid");
        }
        status = cfront_static_expression_child(context, &expression, 0u, &left_child);
        if (status == CTOOL_OK) {
            status = cfront_static_expression_child(context, &expression, 1u, &right_child);
        }
        if (status == CTOOL_OK) {
            status = cfront_evaluate_static_scalar(context, left_child, depth + 1u,
                                                   current_location, &left, &left_matched);
        }
        if (status == CTOOL_OK && left_matched == CTOOL_TRUE &&
            (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_AND ||
             expression.operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_OR)) {
            ctool_bool left_truth;
            ctool_bool right_truth = CTOOL_FALSE;
            status = cfront_static_scalar_truth(context, &left, &expression.location, &left_truth);
            if (status != CTOOL_OK) {
                return status;
            }
            if ((expression.operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_AND &&
                 left_truth == CTOOL_FALSE) ||
                (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_OR &&
                 left_truth == CTOOL_TRUE)) {
                right_truth = expression.operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_OR
                                  ? CTOOL_TRUE
                                  : CTOOL_FALSE;
            } else {
                status = cfront_evaluate_static_scalar(context, right_child, depth + 1u,
                                                       current_location, &right, &right_matched);
                if (status != CTOOL_OK || right_matched == CTOOL_FALSE) {
                    return status;
                }
                status =
                    cfront_static_scalar_truth(context, &right, &expression.location, &right_truth);
                if (status != CTOOL_OK) {
                    return status;
                }
            }
            value_out->kind = CFRONT_STATIC_SCALAR_INTEGER;
            value_out->integer.kind = CFRONT_INTEGER_SIGNED_32;
            value_out->integer.bits = right_truth == CTOOL_TRUE ? 1ull : 0ull;
            *matched_out = CTOOL_TRUE;
            return CTOOL_OK;
        }
        if (status == CTOOL_OK && left_matched == CTOOL_TRUE) {
            status = cfront_evaluate_static_scalar(context, right_child, depth + 1u,
                                                   current_location, &right, &right_matched);
        }
        if (status != CTOOL_OK || left_matched == CTOOL_FALSE || right_matched == CTOOL_FALSE) {
            return status;
        }
        if (left.kind == CFRONT_STATIC_SCALAR_FLOATING &&
            right.kind == CFRONT_STATIC_SCALAR_FLOATING &&
            left.floating_kind == right.floating_kind &&
            (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_LESS ||
             expression.operation == CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL ||
             expression.operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER ||
             expression.operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL ||
             expression.operation == CTOOL_C_EXPRESSION_OPERATOR_EQUAL ||
             expression.operation == CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL)) {
            ctool_bool comparison_result;
            status = cfront_static_compare_floating(context, &left, &right, expression.operation,
                                                    &expression.location, &comparison_result);
            if (status != CTOOL_OK) {
                return status;
            }
            value_out->kind = CFRONT_STATIC_SCALAR_INTEGER;
            value_out->integer.kind = CFRONT_INTEGER_SIGNED_32;
            value_out->integer.bits = comparison_result == CTOOL_TRUE ? 1ull : 0ull;
            *matched_out = CTOOL_TRUE;
            return CTOOL_OK;
        }
        if (left.kind == CFRONT_STATIC_SCALAR_FLOATING &&
            right.kind == CFRONT_STATIC_SCALAR_FLOATING &&
            left.floating_kind == right.floating_kind) {
            ctool_u64 bits;
            if (left.floating_kind == CTOOL_C_TYPE_LONG_DOUBLE) {
                ctool_u32 high_bits;
                if (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_ADD ||
                    expression.operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT) {
                    status = cfront_static_add_long_double(
                        context, left.floating_bits, left.floating_high_bits, right.floating_bits,
                        right.floating_high_bits,
                        expression.operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT ? CTOOL_TRUE
                                                                                     : CTOOL_FALSE,
                        &expression.location, &bits, &high_bits);
                } else if (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY) {
                    status = cfront_static_multiply_long_double(
                        context, left.floating_bits, left.floating_high_bits, right.floating_bits,
                        right.floating_high_bits, &expression.location, &bits, &high_bits);
                } else if (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE) {
                    status = cfront_static_divide_long_double(
                        context, left.floating_bits, left.floating_high_bits, right.floating_bits,
                        right.floating_high_bits, &expression.location, &bits, &high_bits);
                } else {
                    return CTOOL_OK;
                }
                if (status != CTOOL_OK) {
                    return status;
                }
                value_out->kind = CFRONT_STATIC_SCALAR_FLOATING;
                value_out->floating_kind = CTOOL_C_TYPE_LONG_DOUBLE;
                value_out->floating_bits = bits;
                value_out->floating_high_bits = high_bits;
                *matched_out = CTOOL_TRUE;
                return CTOOL_OK;
            }
            if (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_ADD ||
                expression.operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT) {
                status = cfront_static_add_floating(
                    context, left.floating_kind, left.floating_bits, right.floating_bits,
                    expression.operation == CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT ? CTOOL_TRUE
                                                                                 : CTOOL_FALSE,
                    &expression.location, &bits);
            } else if (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY) {
                status = cfront_static_multiply_floating(context, left.floating_kind,
                                                         left.floating_bits, right.floating_bits,
                                                         &expression.location, &bits);
            } else if (expression.operation == CTOOL_C_EXPRESSION_OPERATOR_DIVIDE) {
                status =
                    cfront_static_divide_floating(context, left.floating_kind, left.floating_bits,
                                                  right.floating_bits, &expression.location, &bits);
            } else {
                return CTOOL_OK;
            }
            if (status != CTOOL_OK) {
                return status;
            }
            value_out->kind = CFRONT_STATIC_SCALAR_FLOATING;
            value_out->floating_kind = left.floating_kind;
            value_out->floating_bits = bits;
            *matched_out = CTOOL_TRUE;
            return CTOOL_OK;
        }
        if (left.kind == CFRONT_STATIC_SCALAR_INTEGER &&
            right.kind == CFRONT_STATIC_SCALAR_INTEGER) {
            cfront_expression_value_t left_value;
            cfront_expression_value_t right_value;
            cfront_expression_value_t result_value;
            cfront_zero(&left_value, (ctool_u32)sizeof(left_value));
            cfront_zero(&right_value, (ctool_u32)sizeof(right_value));
            cfront_zero(&result_value, (ctool_u32)sizeof(result_value));
            cfront_constant_integer_set(&left_value, left.integer);
            cfront_constant_integer_set(&right_value, right.integer);
            cfront_constant_apply_binary(expression.operation, &left_value, &right_value,
                                         &result_value);
            if (result_value.integer_constant_expression == CTOOL_FALSE ||
                result_value.integer_constant_value_valid == CTOOL_FALSE) {
                return cfront_emit_location_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                    &expression.location,
                    "static integer arithmetic is not a valid constant expression");
            }
            value_out->kind = CFRONT_STATIC_SCALAR_INTEGER;
            value_out->integer = result_value.integer_constant_value;
            *matched_out = CTOOL_TRUE;
            return CTOOL_OK;
        }
        return CTOOL_OK;
    }
    if (expression.kind == CTOOL_C_EXPRESSION_CONDITIONAL) {
        cfront_static_scalar_t condition;
        ctool_bool condition_matched = CTOOL_FALSE;
        ctool_bool condition_truth;
        ctool_u32 child;
        ctool_u32 selected;
        if (expression.child_count != 3u) {
            return cfront_emit_location_failure(
                context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, &expression.location,
                "static conditional expression metadata is invalid");
        }
        status = cfront_static_expression_child(context, &expression, 0u, &child);
        if (status == CTOOL_OK) {
            status = cfront_evaluate_static_scalar(context, child, depth + 1u, current_location,
                                                   &condition, &condition_matched);
        }
        if (status != CTOOL_OK || condition_matched == CTOOL_FALSE) {
            return status;
        }
        status =
            cfront_static_scalar_truth(context, &condition, &expression.location, &condition_truth);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_static_expression_child(context, &expression,
                                                condition_truth == CTOOL_TRUE ? 1u : 2u, &selected);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_evaluate_static_scalar(context, selected, depth + 1u, current_location,
                                               value_out, matched_out);
        return status;
    }
    return CTOOL_OK;
}

ctool_bool cfront_static_initializer_has_floating_syntax(const cfront_context_t *context,
                                                                ctool_bool literals_only) {
    ctool_u32 position = context->position;
    ctool_u32 depth = 0u;
    while (position < context->tape->token_count) {
        const ctool_c_pp_token_t *token = &context->tape->tokens[position++];
        if (token->kind == CTOOL_C_PP_TOKEN_NUMBER &&
            cfront_body_floating_constant(token->spelling) == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
        if (literals_only == CTOOL_FALSE && (cfront_token_is(token, "float") == CTOOL_TRUE ||
                                             cfront_token_is(token, "double") == CTOOL_TRUE)) {
            return CTOOL_TRUE;
        }
        if (literals_only == CTOOL_FALSE && token->kind == CTOOL_C_PP_TOKEN_IDENTIFIER) {
            ctool_u32 type;
            ctool_u32 base;
            ctool_u32 qualifiers;
            ctool_c_type_node_t node;
            if (cfront_find_typedef(context, token->spelling, &type) == CTOOL_TRUE &&
                cfront_underlying_type(context, type, &base, &qualifiers, &node) == CTOOL_OK &&
                (node.kind == CTOOL_C_TYPE_FLOAT || node.kind == CTOOL_C_TYPE_DOUBLE ||
                 node.kind == CTOOL_C_TYPE_LONG_DOUBLE)) {
                (void)base;
                (void)qualifiers;
                return CTOOL_TRUE;
            }
        }
        if (cfront_token_is(token, "(") == CTOOL_TRUE ||
            cfront_token_is(token, "[") == CTOOL_TRUE) {
            depth++;
            continue;
        }
        if (cfront_token_is(token, ")") == CTOOL_TRUE ||
            cfront_token_is(token, "]") == CTOOL_TRUE) {
            if (depth != 0u) {
                depth--;
            }
            continue;
        }
        if (depth == 0u && (cfront_token_is(token, ",") == CTOOL_TRUE ||
                            cfront_token_is(token, ";") == CTOOL_TRUE ||
                            cfront_token_is(token, "}") == CTOOL_TRUE)) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_FALSE;
}
