/**
 * @file wide_ops.cc
 * @brief Check wide arithmetic, conditions and helper calls.
 *
 * Compare the emitted instructions and helper results with known answers.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "symbolic.h"

static const char active_x25519_wide_multiply_body[] =
    "static void fe_mul_u32(fe r, const fe a, uint32_t n) {\n"
    "    uint64_t r0 = (uint64_t)a[0] * n;\n"
    "    uint64_t r1 = (uint64_t)a[1] * n;\n"
    "    uint64_t r2 = (uint64_t)a[2] * n;\n"
    "    uint64_t r3 = (uint64_t)a[3] * n;\n"
    "    uint64_t r4 = (uint64_t)a[4] * n;\n"
    "    uint64_t r5 = (uint64_t)a[5] * n;\n"
    "    uint64_t r6 = (uint64_t)a[6] * n;\n"
    "    uint64_t r7 = (uint64_t)a[7] * n;\n"
    "    fe_carry(r, r0, r1, r2, r3, r4, r5, r6, r7);\n"
    "}\n";

static const char active_x25519_wide_multiply_body_crlf[] =
    "static void fe_mul_u32(fe r, const fe a, uint32_t n) {\r\n"
    "    uint64_t r0 = (uint64_t)a[0] * n;\r\n"
    "    uint64_t r1 = (uint64_t)a[1] * n;\r\n"
    "    uint64_t r2 = (uint64_t)a[2] * n;\r\n"
    "    uint64_t r3 = (uint64_t)a[3] * n;\r\n"
    "    uint64_t r4 = (uint64_t)a[4] * n;\r\n"
    "    uint64_t r5 = (uint64_t)a[5] * n;\r\n"
    "    uint64_t r6 = (uint64_t)a[6] * n;\r\n"
    "    uint64_t r7 = (uint64_t)a[7] * n;\r\n"
    "    fe_carry(r, r0, r1, r2, r3, r4, r5, r6, r7);\r\n"
    "}\r\n";

static const char active_cfront_wide_divide_remainder_body_first[] =
    "static ctool_status_t cfront_parse_constant_multiply(\n"
    "    cfront_context_t *context, cfront_integer_t *value_out) {\n"
    "  value_out->bits = 0ull;\n"
    "  value_out->kind = CFRONT_INTEGER_SIGNED_32;\n"
    "  ctool_status_t status = cfront_parse_constant_unary(context, value_out);\n"
    "  while (status == CTOOL_OK &&\n"
    "         (cfront_peek_is(context, \"*\") == CTOOL_TRUE ||\n"
    "          cfront_peek_is(context, \"/\") == CTOOL_TRUE ||\n"
    "          cfront_peek_is(context, \"%\") == CTOOL_TRUE)) {\n"
    "    const ctool_c_pp_token_t *operator_token = cfront_advance(context);\n"
    "    cfront_integer_t right = {0ull, CFRONT_INTEGER_SIGNED_32};\n"
    "    status = cfront_parse_constant_unary(context, &right);\n"
    "    if (status != CTOOL_OK) {\n"
    "      break;\n"
    "    }\n"
    "    {\n"
    "      cfront_integer_kind_t kind =\n"
    "          cfront_integer_usual_kind(value_out->kind, right.kind);\n"
    "      cfront_integer_t left = cfront_integer_convert(*value_out, kind);\n"
    "      right = cfront_integer_convert(right, kind);\n"
    "      value_out->kind = kind;\n"
    "      if (cfront_token_is(operator_token, \"*\") == CTOOL_TRUE) {\n"
    "        if (cfront_integer_unsigned(kind) == CTOOL_TRUE) {\n"
    "          value_out->bits = cfront_integer_normalize_bits(\n"
    "              left.bits * right.bits, kind);\n"
    "        } else {\n"
    "          ctool_bool negative =\n"
    "              cfront_integer_negative(&left) != cfront_integer_negative(&right)\n"
    "                  ? CTOOL_TRUE\n"
    "                  : CTOOL_FALSE;\n"
    "          ctool_u64 left_magnitude = cfront_integer_magnitude(&left);\n"
    "          ctool_u64 right_magnitude = cfront_integer_magnitude(&right);\n"
    "          ctool_u64 limit =\n"
    "              negative == CTOOL_TRUE\n"
    "                  ? (cfront_integer_width(kind) == 32u\n"
    "                         ? 0x80000000ull\n"
    "                         : 0x8000000000000000ull)\n"
    "                  : (cfront_integer_width(kind) == 32u\n"
    "                         ? 0x7fffffffull\n"
    "                         : 0x7fffffffffffffffull);\n"
    "          if (left_magnitude != 0ull &&\n"
    "              right_magnitude > limit / left_magnitude &&\n"
    "              context->constant_evaluation_suppression_depth == 0u) {\n"
    "            return cfront_integer_overflow(context, operator_token);\n"
    "          }\n"
    "          value_out->bits = left_magnitude * right_magnitude;\n"
    "          if (negative == CTOOL_TRUE) {\n"
    "            value_out->bits = 0ull - value_out->bits;\n"
    "          }\n"
    "          value_out->bits =\n"
    "              cfront_integer_normalize_bits(value_out->bits, kind);\n"
    "        }\n";

static const char active_cfront_wide_divide_remainder_body_second[] =
    "      } else {\n"
    "        ctool_u64 divisor = cfront_integer_magnitude(&right);\n"
    "        if (divisor == 0ull) {\n"
    "          if (context->constant_evaluation_suppression_depth == 0u) {\n"
    "            return cfront_emit_failure(\n"
    "                context, CTOOL_ERR_INPUT,\n"
    "                CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, operator_token,\n"
    "                \"integer constant expression divides by zero\");\n"
    "          }\n"
    "          value_out->bits = 0ull;\n"
    "        } else if (cfront_integer_unsigned(kind) == CTOOL_TRUE) {\n"
    "          value_out->bits =\n"
    "              cfront_token_is(operator_token, \"/\") == CTOOL_TRUE\n"
    "                  ? left.bits / right.bits\n"
    "                  : left.bits % right.bits;\n"
    "        } else {\n"
    "          ctool_u64 dividend = cfront_integer_magnitude(&left);\n"
    "          if (cfront_integer_negative(&left) == CTOOL_TRUE &&\n"
    "              cfront_integer_negative(&right) == CTOOL_TRUE &&\n"
    "              dividend == (cfront_integer_width(kind) == 32u\n"
    "                                ? 0x80000000ull\n"
    "                                : 0x8000000000000000ull) &&\n"
    "              divisor == 1ull &&\n"
    "              context->constant_evaluation_suppression_depth == 0u) {\n"
    "            return cfront_integer_overflow(context, operator_token);\n"
    "          }\n"
    "          if (cfront_token_is(operator_token, \"/\") == CTOOL_TRUE) {\n"
    "            ctool_bool negative =\n"
    "                cfront_integer_negative(&left) !=\n"
    "                        cfront_integer_negative(&right)\n"
    "                    ? CTOOL_TRUE\n"
    "                    : CTOOL_FALSE;\n"
    "            ctool_u64 quotient = dividend / divisor;\n"
    "            ctool_u64 limit =\n"
    "                negative == CTOOL_TRUE\n"
    "                    ? (cfront_integer_width(kind) == 32u\n"
    "                           ? 0x80000000ull\n"
    "                           : 0x8000000000000000ull)\n"
    "                    : (cfront_integer_width(kind) == 32u\n"
    "                           ? 0x7fffffffull\n"
    "                           : 0x7fffffffffffffffull);\n"
    "            if (quotient > limit &&\n"
    "                context->constant_evaluation_suppression_depth == 0u) {\n"
    "              return cfront_integer_overflow(context, operator_token);\n"
    "            }\n"
    "            value_out->bits =\n"
    "                negative == CTOOL_TRUE ? 0ull - quotient : quotient;\n"
    "          } else {\n"
    "            ctool_u64 remainder = dividend % divisor;\n"
    "            value_out->bits = cfront_integer_negative(&left) == CTOOL_TRUE\n"
    "                                  ? 0ull - remainder\n"
    "                                  : remainder;\n"
    "          }\n"
    "          value_out->bits =\n"
    "              cfront_integer_normalize_bits(value_out->bits, kind);\n"
    "        }\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "  return status;\n"
    "}\n";

static const char wide_multiplication_object_source[] =
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "typedef long long ctool_i64;\n"
    "ctool_u64 multiply_unsigned(ctool_u64 left, ctool_u64 right) {\n"
    "  return left * right;\n"
    "}\n"
    "ctool_i64 multiply_signed(ctool_i64 left, ctool_i64 right) {\n"
    "  return left * right;\n"
    "}\n"
    "ctool_u64 multiply_mixed(ctool_i64 left, ctool_u64 right) {\n"
    "  return left * right;\n"
    "}\n"
    "ctool_u64 multiply_wide_narrow(ctool_u64 left, ctool_u32 right) {\n"
    "  return left * right;\n"
    "}\n"
    "ctool_u64 multiply_chained(ctool_u64 left, ctool_u64 right,\n"
    "                             ctool_u64 third) {\n"
    "  return (left * right) * third;\n"
    "}\n"
    "ctool_u64 multiply_then_reuse_left(ctool_u64 left,\n"
    "                                    ctool_u64 right) {\n"
    "  return (left * right) + left;\n"
    "}\n";

static const char wide_division_object_source[] =
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "typedef long long ctool_i64;\n"
    "ctool_u64 divide_unsigned(ctool_u64 left, ctool_u64 right) {\n"
    "  return left / right;\n"
    "}\n"
    "ctool_u64 remainder_unsigned(ctool_u64 left, ctool_u64 right) {\n"
    "  return left % right;\n"
    "}\n"
    "ctool_i64 divide_signed(ctool_i64 left, ctool_i64 right) {\n"
    "  return left / right;\n"
    "}\n"
    "ctool_i64 remainder_signed(ctool_i64 left, ctool_i64 right) {\n"
    "  return left % right;\n"
    "}\n"
    "ctool_u64 divide_mixed(ctool_i64 left, ctool_u64 right) {\n"
    "  return left / right;\n"
    "}\n"
    "ctool_u64 remainder_mixed(ctool_i64 left, ctool_u64 right) {\n"
    "  return left % right;\n"
    "}\n"
    "ctool_u64 divide_wide_narrow(ctool_u64 left, ctool_u32 right) {\n"
    "  return left / right;\n"
    "}\n"
    "ctool_u64 remainder_wide_narrow(ctool_u64 left, ctool_u32 right) {\n"
    "  return left % right;\n"
    "}\n"
    "ctool_u64 divide_chained(ctool_u64 value, ctool_u64 first,\n"
    "                         ctool_u64 second) {\n"
    "  return (value / first) / second;\n"
    "}\n"
    "ctool_u64 quotient_plus_remainder(ctool_u64 left,\n"
    "                                  ctool_u64 right) {\n"
    "  return (left / right) + (left % right);\n"
    "}\n"
    "ctool_u64 divide_then_reuse_left(ctool_u64 left,\n"
    "                                 ctool_u64 right) {\n"
    "  return (left / right) + left;\n"
    "}\n";

static const char wide_condition_object_source[] =
    "typedef unsigned long long ctool_u64;\n"
    "typedef long long ctool_i64;\n"
    "typedef int ctool_bool;\n"
    "typedef struct {\n"
    "  ctool_u64 bits;\n"
    "  ctool_bool is_unsigned;\n"
    "} pp_if_value_t;\n"
    "enum { CTOOL_FALSE = 0, CTOOL_TRUE = 1 };\n"
    "#define PP_IF_SIGN_BIT 0x8000000000000000ull\n"
    "int signed_less(ctool_i64 left, ctool_i64 right) { return left < right; }\n"
    "int signed_less_equal(ctool_i64 left, ctool_i64 right) { return left <= right; }\n"
    "int signed_greater(ctool_i64 left, ctool_i64 right) { return left > right; }\n"
    "int signed_greater_equal(ctool_i64 left, ctool_i64 right) { return left >= right; }\n"
    "int signed_equal(ctool_i64 left, ctool_i64 right) { return left == right; }\n"
    "int signed_not_equal(ctool_i64 left, ctool_i64 right) { return left != right; }\n"
    "int unsigned_less(ctool_u64 left, ctool_u64 right) { return left < right; }\n"
    "int unsigned_less_equal(ctool_u64 left, ctool_u64 right) { return left <= right; }\n"
    "int unsigned_greater(ctool_u64 left, ctool_u64 right) { return left > right; }\n"
    "int unsigned_greater_equal(ctool_u64 left, ctool_u64 right) { return left >= right; }\n"
    "int unsigned_equal(ctool_u64 left, ctool_u64 right) { return left == right; }\n"
    "int unsigned_not_equal(ctool_u64 left, ctool_u64 right) { return left != right; }\n"
    "int mixed_less(ctool_i64 left, ctool_u64 right) { return left < right; }\n"
    "int wide_not(ctool_u64 value) { return !value; }\n"
    "int wide_and(ctool_u64 value) {\n"
    "  int observed = 0;\n"
    "  value && (observed = 1);\n"
    "  return observed;\n"
    "}\n"
    "int wide_or(ctool_u64 value) {\n"
    "  int observed = 0;\n"
    "  value || (observed = 1);\n"
    "  return observed;\n"
    "}\n"
    "int wide_select(ctool_u64 value) { return value ? 7 : 9; }\n"
    "int wide_if(ctool_u64 value) {\n"
    "  if (value) return 11;\n"
    "  return 13;\n"
    "}\n"
    "int wide_while(ctool_u64 value) {\n"
    "  int result = 0;\n"
    "  while (value) { result = 17; break; }\n"
    "  return result;\n"
    "}\n"
    "int wide_do(ctool_u64 value) {\n"
    "  int result = 0;\n"
    "  do { result++; } while (value && result < 2);\n"
    "  return result;\n"
    "}\n"
    "int wide_for(ctool_u64 value) {\n"
    "  int result = 0;\n"
    "  for (; value;) { result = 29; break; }\n"
    "  return result;\n"
    "}\n"
    "static ctool_bool pp_if_value_truth(pp_if_value_t value) {\n"
    "  return value.bits != 0ull ? CTOOL_TRUE : CTOOL_FALSE;\n"
    "}\n"
    "static ctool_bool pp_if_is_negative(pp_if_value_t value) {\n"
    "  return value.is_unsigned == CTOOL_FALSE &&\n"
    "                 (value.bits & PP_IF_SIGN_BIT) != 0ull\n"
    "             ? CTOOL_TRUE\n"
    "             : CTOOL_FALSE;\n"
    "}\n"
    "static ctool_bool pp_if_signed_less(ctool_u64 left, ctool_u64 right) {\n"
    "  ctool_bool left_negative =\n"
    "      (left & PP_IF_SIGN_BIT) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;\n"
    "  ctool_bool right_negative =\n"
    "      (right & PP_IF_SIGN_BIT) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;\n"
    "  if (left_negative != right_negative) {\n"
    "    return left_negative;\n"
    "  }\n"
    "  return left < right ? CTOOL_TRUE : CTOOL_FALSE;\n"
    "}\n";

static const char wide_switch_object_source[] = "typedef unsigned long long ctool_u64;\n"
                                                "typedef long long ctool_i64;\n"
                                                "int signed_wide_switch(ctool_i64 value) {\n"
                                                "  switch (value) {\n"
                                                "  case -0x112233445566778ll:\n"
                                                "    return 11;\n"
                                                "  case 0x1122334455667788ll:\n"
                                                "    return 13;\n"
                                                "  default:\n"
                                                "    return 17;\n"
                                                "  }\n"
                                                "}\n"
                                                "int unsigned_wide_switch(ctool_u64 value) {\n"
                                                "  switch (value) {\n"
                                                "  case 0x1122334455667788ull:\n"
                                                "    return 19;\n"
                                                "  case 0x8877665544332211ull:\n"
                                                "    return 23;\n"
                                                "  default:\n"
                                                "    return 29;\n"
                                                "  }\n"
                                                "}\n";

static const char active_pp_if_value_truth_object[] =
    "static ctool_bool pp_if_value_truth(pp_if_value_t value) {\n"
    "  return value.bits != 0ull ? CTOOL_TRUE : CTOOL_FALSE;\n"
    "}\n";

static const char active_pp_if_is_negative_object[] =
    "static ctool_bool pp_if_is_negative(pp_if_value_t value) {\n"
    "  return value.is_unsigned == CTOOL_FALSE &&\n"
    "                 (value.bits & PP_IF_SIGN_BIT) != 0ull\n"
    "             ? CTOOL_TRUE\n"
    "             : CTOOL_FALSE;\n"
    "}\n";

static const char active_pp_if_signed_less_object[] =
    "static ctool_bool pp_if_signed_less(ctool_u64 left, ctool_u64 right) {\n"
    "  ctool_bool left_negative =\n"
    "      (left & PP_IF_SIGN_BIT) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;\n"
    "  ctool_bool right_negative =\n"
    "      (right & PP_IF_SIGN_BIT) != 0ull ? CTOOL_TRUE : CTOOL_FALSE;\n"
    "  if (left_negative != right_negative) {\n"
    "    return left_negative;\n"
    "  }\n"
    "  return left < right ? CTOOL_TRUE : CTOOL_FALSE;\n"
    "}\n";

static int validate_wide_shift_branches(ctool_job_t *job, const ctool_elf32_section_t *text,
                                        const ctool_elf32_symbol_t *symbol, const char *context) {
    ctool_u32 cursor = 0u;
    ctool_u32 zero_branches = 0u;
    ctool_u32 repeat_branches = 0u;
    if (job == NULL || text == NULL || symbol == NULL || context == NULL ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    while (cursor < symbol->size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_u32 target;
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_JE ||
            decoded.instruction.mnemonic == CTOOL_X86_MN_JNE) {
            if (!call_alignment_branch_target(&decoded, symbol->value + cursor, text->contents.size,
                                              &target) ||
                target < symbol->value || target >= symbol->value + symbol->size) {
                (void)fprintf(stderr, "%s: branch leaves its function\n", context);
                return 0;
            }
            if (decoded.instruction.mnemonic == CTOOL_X86_MN_JE) {
                zero_branches++;
            } else {
                repeat_branches++;
            }
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && zero_branches == 1u && repeat_branches == 1u ? 1 : 0;
}

int validate_wide_operation_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 extracted[] = {0xefu, 0xcdu, 0xabu, 0x89u, 0x67u, 0x45u, 0x23u, 0x81u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *shift_left = obj_test_find_symbol(object, "shift_left");
    const ctool_elf32_symbol_t *shift_right_unsigned =
        obj_test_find_symbol(object, "shift_right_unsigned");
    const ctool_elf32_symbol_t *shift_right_signed =
        obj_test_find_symbol(object, "shift_right_signed");
    const ctool_elf32_symbol_t *extract_byte = obj_test_find_symbol(object, "extract_byte");
    const ctool_elf32_symbol_t *add_unsigned = obj_test_find_symbol(object, "add_unsigned");
    const ctool_elf32_symbol_t *add_signed = obj_test_find_symbol(object, "add_signed");
    const ctool_elf32_symbol_t *subtract_unsigned =
        obj_test_find_symbol(object, "subtract_unsigned");
    const ctool_elf32_symbol_t *subtract_signed = obj_test_find_symbol(object, "subtract_signed");
    const ctool_elf32_symbol_t *chained_add_subtract =
        obj_test_find_symbol(object, "chained_add_subtract");
    const ctool_elf32_symbol_t *plus_unsigned = obj_test_find_symbol(object, "plus_unsigned");
    const ctool_elf32_symbol_t *negate_unsigned = obj_test_find_symbol(object, "negate_unsigned");
    const ctool_elf32_symbol_t *not_unsigned = obj_test_find_symbol(object, "not_unsigned");
    const ctool_elf32_symbol_t *pp_if_signed_magnitude =
        obj_test_find_symbol(object, "pp_if_signed_magnitude");
    const ctool_u32 bitwise_arguments[] = {0x89abcdefu, 0x81234567u, 0xaa55aa55u, 0x0ff00ff0u};
    const ctool_u32 add_arguments[] = {0xffffffffu, 0x11223344u, 1u, 0u};
    const ctool_u32 add_full_width_arguments[] = {0x50607080u, 0x10203040u, 0x05060708u,
                                                  0x01020304u};
    const ctool_u32 add_signed_arguments[] = {0xfffffffeu, 0xffffffffu, 1u, 0u};
    const ctool_u32 subtract_arguments[] = {0u, 0x11223345u, 1u, 0u};
    const ctool_u32 subtract_wrap_arguments[] = {0u, 0u, 1u, 0u};
    const ctool_u32 subtract_signed_arguments[] = {0u, 1u, 1u, 0u};
    const ctool_u32 subtract_signed_negative_arguments[] = {0xffffffffu, 0xffffffffu, 1u, 0u};
    const ctool_u32 chained_arguments[] = {0x50607080u, 0x10203040u, 0x05060708u, 0x01020304u};
    const ctool_u32 unary_zero_arguments[] = {0u, 0u};
    const ctool_u32 unary_full_arguments[] = {0x89abcdefu, 0x81234567u};
    const ctool_u32 unary_sign_boundary_arguments[] = {0u, 0x80000000u};
    const ctool_u32 unary_carry_arguments[] = {0xffffffffu, 0u};
    const ctool_u32 unary_signed_arguments[] = {0u, 0xffffffffu};
    const ctool_u32 magnitude_positive_arguments[] = {0x89abcdefu, 0x01234567u};
    const ctool_u32 magnitude_negative_one_arguments[] = {0xffffffffu, 0xffffffffu};
    const ctool_u32 magnitude_boundary_arguments[] = {0u, 0x80000000u};
    ctool_u32 shift_arguments[] = {0x89abcdefu, 0x81234567u, 0u};
    const uint64_t value = UINT64_C(0x8123456789abcdef);
    ctool_u32 index;
    if (job == NULL || object == NULL || text == NULL || text->contents.data == NULL ||
        text->contents.size != 3140u || structure_text_fingerprint(text->contents) != 0x2671ac44u ||
        object->symbol_count != 26u || object->relocation_count != 0u ||
        text->relocation_count != 0u) {
        (void)fprintf(stderr, "wide operation object inventory differs\n");
        return 0;
    }
    if (!wide_function_symbol_is_valid(object, text, shift_left) ||
        !wide_function_symbol_is_valid(object, text, shift_right_unsigned) ||
        !wide_function_symbol_is_valid(object, text, shift_right_signed) ||
        !wide_function_symbol_is_valid(object, text, add_unsigned) ||
        !wide_function_symbol_is_valid(object, text, add_signed) ||
        !wide_function_symbol_is_valid(object, text, subtract_unsigned) ||
        !wide_function_symbol_is_valid(object, text, subtract_signed) ||
        !wide_function_symbol_is_valid(object, text, chained_add_subtract) ||
        !wide_function_symbol_is_valid(object, text, plus_unsigned) ||
        !wide_function_symbol_is_valid(object, text, negate_unsigned) ||
        !wide_function_symbol_is_valid(object, text, not_unsigned) ||
        !wide_function_symbol_is_valid(object, text, pp_if_signed_magnitude) ||
        !wide_function_symbol_is_valid(object, text, extract_byte) ||
        !validate_wide_shift_branches(job, text, shift_left, "wide left shift") ||
        !validate_wide_shift_branches(job, text, shift_right_unsigned,
                                      "unsigned wide right shift") ||
        !validate_wide_shift_branches(job, text, shift_right_signed, "signed wide right shift") ||
        !validate_wide_shift_branches(job, text, extract_byte, "wide byte extraction")) {
        return 0;
    }
    if (!validate_wide_snapshot_function(job, text, plus_unsigned, 0u, 0u, 1u, 0,
                                         "wide unary plus snapshot") ||
        !validate_wide_snapshot_function(job, text, negate_unsigned, 1u, 1u, 2u, 0,
                                         "wide unary negation snapshot") ||
        !validate_wide_snapshot_function(job, text, not_unsigned, 1u, 1u, 2u, 0,
                                         "wide bitwise complement snapshot")) {
        return 0;
    }
    for (index = 0u; index < 64u; index++) {
        uint64_t expected_left = value << index;
        uint64_t expected_unsigned = value >> index;
        uint64_t expected_signed =
            index == 0u ? value : (value >> index) | (~UINT64_C(0) << (64u - index));
        shift_arguments[2] = index;
        if (!expect_wide_oracle_result(job, object, text, "shift_left", shift_arguments, 3u,
                                       (ctool_u32)expected_left, (ctool_u32)(expected_left >> 32u),
                                       "wide left shift") ||
            !expect_wide_oracle_result(job, object, text, "shift_right_unsigned", shift_arguments,
                                       3u, (ctool_u32)expected_unsigned,
                                       (ctool_u32)(expected_unsigned >> 32u),
                                       "unsigned wide right shift") ||
            !expect_wide_oracle_result(job, object, text, "shift_right_signed", shift_arguments, 3u,
                                       (ctool_u32)expected_signed,
                                       (ctool_u32)(expected_signed >> 32u),
                                       "signed wide right shift")) {
            return 0;
        }
    }
    if (!expect_wide_oracle_result(job, object, text, "bitwise_and", bitwise_arguments, 4u,
                                   0x88018845u, 0x01200560u, "wide bitwise AND") ||
        !expect_wide_oracle_result(job, object, text, "bitwise_mixed", bitwise_arguments, 4u,
                                   0x88018845u, 0x01200560u, "mixed-signedness wide bitwise AND") ||
        !expect_wide_oracle_result(job, object, text, "bitwise_enum", bitwise_arguments, 4u,
                                   0x88018845u, 0x01200560u, "wide enum bitwise AND") ||
        !expect_wide_oracle_result(job, object, text, "bitwise_or", bitwise_arguments, 4u,
                                   0xabffefffu, 0x8ff34ff7u, "wide bitwise OR") ||
        !expect_wide_oracle_result(job, object, text, "bitwise_xor", bitwise_arguments, 4u,
                                   0x23fe67bau, 0x8ed34a97u, "wide bitwise XOR") ||
        !expect_wide_oracle_result(job, object, text, "add_unsigned", add_arguments, 4u, 0u,
                                   0x11223345u, "unsigned wide addition carry") ||
        !expect_wide_oracle_result(job, object, text, "add_unsigned", add_full_width_arguments, 4u,
                                   0x55667788u, 0x11223344u,
                                   "unsigned wide addition full-width result") ||
        !expect_wide_oracle_result(job, object, text, "add_signed", add_signed_arguments, 4u,
                                   0xffffffffu, 0xffffffffu, "signed wide addition") ||
        !expect_wide_oracle_result(job, object, text, "subtract_unsigned", subtract_arguments, 4u,
                                   0xffffffffu, 0x11223344u, "unsigned wide subtraction borrow") ||
        !expect_wide_oracle_result(job, object, text, "subtract_unsigned", subtract_wrap_arguments,
                                   4u, 0xffffffffu, 0xffffffffu,
                                   "unsigned wide subtraction wrap") ||
        !expect_wide_oracle_result(job, object, text, "subtract_signed", subtract_signed_arguments,
                                   4u, 0xffffffffu, 0u, "signed wide subtraction borrow") ||
        !expect_wide_oracle_result(job, object, text, "subtract_signed",
                                   subtract_signed_negative_arguments, 4u, 0xfffffffeu, 0xffffffffu,
                                   "signed wide subtraction negative result") ||
        !expect_wide_oracle_result(job, object, text, "chained_add_subtract", chained_arguments, 4u,
                                   0x05060708u, 0x01020304u, "fresh wide arithmetic snapshots") ||
        !expect_wide_oracle_result(job, object, text, "plus_unsigned", unary_full_arguments, 2u,
                                   0x89abcdefu, 0x81234567u, "unsigned wide unary plus") ||
        !expect_wide_oracle_result(job, object, text, "plus_signed", unary_sign_boundary_arguments,
                                   2u, 0u, 0x80000000u, "signed wide unary plus boundary") ||
        !expect_wide_oracle_result(job, object, text, "negate_unsigned", unary_zero_arguments, 2u,
                                   0u, 0u, "unsigned wide negation zero") ||
        !expect_wide_oracle_result(job, object, text, "negate_unsigned", unary_carry_arguments, 2u,
                                   1u, 0xffffffffu, "unsigned wide negation carry") ||
        !expect_wide_oracle_result(job, object, text, "negate_unsigned",
                                   unary_sign_boundary_arguments, 2u, 0u, 0x80000000u,
                                   "unsigned wide negation boundary") ||
        !expect_wide_oracle_result(job, object, text, "negate_signed", unary_signed_arguments, 2u,
                                   0u, 1u, "signed wide negation") ||
        !expect_wide_oracle_result(job, object, text, "not_unsigned", unary_zero_arguments, 2u,
                                   0xffffffffu, 0xffffffffu, "unsigned wide bitwise complement") ||
        !expect_wide_oracle_result(job, object, text, "not_signed", unary_sign_boundary_arguments,
                                   2u, 0xffffffffu, 0x7fffffffu,
                                   "signed wide bitwise complement boundary") ||
        !expect_wide_oracle_result(job, object, text, "negate_twice_unsigned", unary_full_arguments,
                                   2u, 0x89abcdefu, 0x81234567u,
                                   "unsigned wide negation involution") ||
        !expect_wide_oracle_result(job, object, text, "not_twice_signed", unary_full_arguments, 2u,
                                   0x89abcdefu, 0x81234567u, "signed wide complement involution") ||
        !expect_wide_oracle_result(job, object, text, "negate_then_add_unsigned",
                                   unary_full_arguments, 2u, 0u, 0u,
                                   "fresh wide negation result") ||
        !expect_wide_oracle_result(job, object, text, "not_then_xor_unsigned", unary_full_arguments,
                                   2u, 0xffffffffu, 0xffffffffu, "fresh wide complement result") ||
        !expect_wide_oracle_result(job, object, text, "pp_if_signed_magnitude",
                                   magnitude_positive_arguments, 2u, 0x89abcdefu, 0x01234567u,
                                   "active positive magnitude") ||
        !expect_wide_oracle_result(job, object, text, "pp_if_signed_magnitude",
                                   magnitude_negative_one_arguments, 2u, 1u, 0u,
                                   "active negative-one magnitude") ||
        !expect_wide_oracle_result(job, object, text, "pp_if_signed_magnitude",
                                   magnitude_boundary_arguments, 2u, 0u, 0x80000000u,
                                   "active signed-boundary magnitude")) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(extracted) / sizeof(extracted[0])); index++) {
        shift_arguments[2] = index;
        if (!expect_wide_oracle_low_result(job, object, text, "extract_byte", shift_arguments, 3u,
                                           (ctool_u32)extracted[index], "wide byte extraction")) {
            return 0;
        }
    }
    return 1;
}

static int validate_wide_multiplication_object(ctool_job_t *job,
                                               const ctool_elf32_object_t *object) {
    static const char *const function_names[] = {"multiply_unsigned", "multiply_signed",
                                                 "multiply_mixed",    "multiply_wide_narrow",
                                                 "multiply_chained",  "multiply_then_reuse_left"};
    static const ctool_u32 function_sizes[] = {154u, 154u, 154u, 154u, 259u, 224u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 fingerprint = text == NULL ? 0u : structure_text_fingerprint(text->contents);
    const ctool_u32 zero_arguments[] = {0x89abcdefu, 0x01234567u, 0u, 0u};
    const ctool_u32 identity_arguments[] = {0x89abcdefu, 0x01234567u, 1u, 0u};
    const ctool_u32 carry_arguments[] = {0xffffffffu, 0u, 0xffffffffu, 0u};
    const ctool_u32 cross_word_arguments[] = {0u, 1u, 2u, 0u};
    const ctool_u32 high_bit_arguments[] = {0u, 0x80000000u, 2u, 0u};
    const ctool_u32 signed_negative_arguments[] = {0xfffffffdu, 0xffffffffu, 7u, 0u};
    const ctool_u32 signed_boundary_arguments[] = {0u, 0x80000000u, 1u, 0u};
    const ctool_u32 signed_both_negative_arguments[] = {0xfffffffdu, 0xffffffffu, 0xfffffff9u,
                                                        0xffffffffu};
    const ctool_u32 wide_narrow_arguments[] = {1u, 1u, 3u};
    const ctool_u32 chained_arguments[] = {1u, 1u, 0xffffffffu, 0u, 2u, 0u};
    const ctool_u32 reused_arguments[] = {1u, 1u, 0xffffffffu, 0u};
    ctool_u32 expected_offset = 0u;
    ctool_u32 multiply_count = 0u;
    ctool_u32 signed_multiply_count = 0u;
    ctool_u32 call_count = 0u;
    ctool_u32 divide_count = 0u;
    ctool_u32 return_count = 0u;
    ctool_u32 index;
    if (job == NULL || object == NULL || text == NULL || text->type != CTOOL_ELF32_SHT_PROGBITS ||
        text->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR) ||
        text->alignment != 1u || text->contents.data == NULL || text->contents.size != 1099u ||
        fingerprint != 0x87da0c0bu || text->relocation_count != 0u ||
        object->relocation_count != 0u || object->symbol_count != 7u) {
        (void)fprintf(stderr,
                      "wide multiplication ELF inventory differs: text=%u "
                      "fingerprint=%08x symbols=%u relocations=%u\n",
                      text == NULL ? 0u : text->contents.size, fingerprint,
                      object == NULL ? 0u : object->symbol_count,
                      object == NULL ? 0u : object->relocation_count);
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
         index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, function_names[index]);
        ctool_u32 cursor = 0u;
        ctool_x86_mnemonic_t last = CTOOL_X86_MN_INVALID;
        if (function == NULL || function->size != function_sizes[index] ||
            !obj_test_symbol_matches(function, index + 1u, CTOOL_ELF32_BIND_GLOBAL,
                                     CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                     text->file_index, expected_offset, function_sizes[index])) {
            (void)fprintf(stderr, "wide multiplication symbol %s differs at %u\n",
                          function_names[index], (unsigned int)expected_offset);
            return 0;
        }
        while (cursor < function->size) {
            ctool_x86_decoded_t decoded;
            const ctool_x86_instruction_t *instruction;
            ctool_bytes_t remaining = ctool_bytes(text->contents.data + function->value + cursor,
                                                  function->size - cursor);
            ctool_status_t status;
            (void)memset(&decoded, 0xa5, sizeof(decoded));
            status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
            if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
                decoded.consumed == 0u) {
                (void)fprintf(stderr, "wide multiplication decode failed in %s at %u\n",
                              function_names[index], (unsigned int)cursor);
                return 0;
            }
            instruction = &decoded.instruction;
            last = instruction->mnemonic;
            if (instruction->mnemonic == CTOOL_X86_MN_MUL) {
                if (instruction->operand_count != 1u ||
                    instruction->operands[0].width_bits != 32u) {
                    (void)fprintf(stderr, "wide multiplication MUL form differs in %s\n",
                                  function_names[index]);
                    return 0;
                }
                multiply_count++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_IMUL) {
                if (instruction->operand_count != 2u ||
                    instruction->operands[0].kind != CTOOL_X86_OPERAND_REGISTER ||
                    instruction->operands[0].as.reg.class_id != CTOOL_X86_REG_GPR32 ||
                    instruction->operands[0].width_bits != 32u ||
                    instruction->operands[1].width_bits != 32u) {
                    (void)fprintf(stderr, "wide multiplication IMUL form differs in %s\n",
                                  function_names[index]);
                    return 0;
                }
                signed_multiply_count++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_CALL) {
                call_count++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_DIV ||
                       instruction->mnemonic == CTOOL_X86_MN_IDIV) {
                divide_count++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_RET) {
                return_count++;
            }
            cursor += decoded.consumed;
        }
        if (cursor != function->size || last != CTOOL_X86_MN_RET) {
            (void)fprintf(stderr, "wide multiplication function %s boundary differs\n",
                          function_names[index]);
            return 0;
        }
        expected_offset += function_sizes[index];
    }
    if (expected_offset != text->contents.size || multiply_count != 7u ||
        signed_multiply_count != 14u || call_count != 0u || divide_count != 0u ||
        return_count != 6u) {
        (void)fprintf(stderr,
                      "wide multiplication instruction inventory differs: "
                      "mul=%u imul=%u call=%u divide=%u return=%u text=%u "
                      "fingerprint=%08x\n",
                      (unsigned int)multiply_count, (unsigned int)signed_multiply_count,
                      (unsigned int)call_count, (unsigned int)divide_count,
                      (unsigned int)return_count, (unsigned int)text->contents.size,
                      (unsigned int)fingerprint);
        return 0;
    }
    return expect_wide_oracle_result(job, object, text, "multiply_unsigned", zero_arguments, 4u, 0u,
                                     0u, "unsigned wide multiplication by zero") &&
                   expect_wide_oracle_result(job, object, text, "multiply_unsigned",
                                             identity_arguments, 4u, 0x89abcdefu, 0x01234567u,
                                             "unsigned wide multiplication identity") &&
                   expect_wide_oracle_result(job, object, text, "multiply_unsigned",
                                             carry_arguments, 4u, 1u, 0xfffffffeu,
                                             "unsigned wide multiplication low-word carry") &&
                   expect_wide_oracle_result(job, object, text, "multiply_unsigned",
                                             cross_word_arguments, 4u, 0u, 2u,
                                             "unsigned wide multiplication cross word") &&
                   expect_wide_oracle_result(job, object, text, "multiply_unsigned",
                                             high_bit_arguments, 4u, 0u, 0u,
                                             "unsigned wide multiplication wrap") &&
                   expect_wide_oracle_result(job, object, text, "multiply_signed",
                                             signed_negative_arguments, 4u, 0xffffffebu,
                                             0xffffffffu, "signed wide multiplication negative") &&
                   expect_wide_oracle_result(job, object, text, "multiply_signed",
                                             signed_boundary_arguments, 4u, 0u, 0x80000000u,
                                             "signed wide multiplication boundary") &&
                   expect_wide_oracle_result(job, object, text, "multiply_signed",
                                             signed_both_negative_arguments, 4u, 21u, 0u,
                                             "signed wide multiplication positive") &&
                   expect_wide_oracle_result(job, object, text, "multiply_mixed",
                                             signed_negative_arguments, 4u, 0xffffffebu,
                                             0xffffffffu, "mixed-signedness wide multiplication") &&
                   expect_wide_oracle_result(job, object, text, "multiply_wide_narrow",
                                             wide_narrow_arguments, 3u, 3u, 3u,
                                             "wide multiplication by represented narrow value") &&
                   expect_wide_oracle_result(job, object, text, "multiply_chained",
                                             chained_arguments, 6u, 0xfffffffeu, 0xffffffffu,
                                             "chained wide multiplication snapshots") &&
                   expect_wide_oracle_result(job, object, text, "multiply_then_reuse_left",
                                             reused_arguments, 4u, 0u, 1u,
                                             "wide multiplication preserves its left snapshot")
               ? 1
               : 0;
}

typedef struct {
    ctool_x86_mnemonic_t mnemonic;
    ctool_u32 count;
} wide_division_opcode_expectation_t;

static int validate_wide_division_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const char *const function_names[] = {
        "divide_unsigned",         "remainder_unsigned",    "divide_signed",
        "remainder_signed",        "divide_mixed",          "remainder_mixed",
        "divide_wide_narrow",      "remainder_wide_narrow", "divide_chained",
        "quotient_plus_remainder", "divide_then_reuse_left"};
    static const ctool_u32 function_sizes[] = {353u, 353u, 421u, 421u, 353u, 353u,
                                               353u, 353u, 657u, 727u, 423u};
    static const wide_division_opcode_expectation_t expected_opcodes[] = {
        {CTOOL_X86_MN_ADC, 2u},    {CTOOL_X86_MN_ADD, 2u},    {CTOOL_X86_MN_CALL, 0u},
        {CTOOL_X86_MN_CLD, 24u},   {CTOOL_X86_MN_CMP, 26u},   {CTOOL_X86_MN_DEC, 13u},
        {CTOOL_X86_MN_DIV, 0u},    {CTOOL_X86_MN_IDIV, 0u},   {CTOOL_X86_MN_INC, 13u},
        {CTOOL_X86_MN_JA, 13u},    {CTOOL_X86_MN_JB, 39u},    {CTOOL_X86_MN_JNE, 13u},
        {CTOOL_X86_MN_LEA, 78u},   {CTOOL_X86_MN_LEAVE, 11u}, {CTOOL_X86_MN_MOV, 667u},
        {CTOOL_X86_MN_MOVSB, 24u}, {CTOOL_X86_MN_POP, 115u},  {CTOOL_X86_MN_PUSH, 126u},
        {CTOOL_X86_MN_RCL, 52u},   {CTOOL_X86_MN_RET, 11u},   {CTOOL_X86_MN_SAR, 17u},
        {CTOOL_X86_MN_SBB, 30u},   {CTOOL_X86_MN_SHL, 26u},   {CTOOL_X86_MN_SUB, 54u},
        {CTOOL_X86_MN_XOR, 62u}};
    static const ctool_x86_mnemonic_t loop_branch_sequence[] = {
        CTOOL_X86_MN_JB, CTOOL_X86_MN_JA, CTOOL_X86_MN_JB, CTOOL_X86_MN_JB, CTOOL_X86_MN_JNE};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    ctool_u32 opcode_counts[CTOOL_X86_MN_COUNT] = {0u};
    ctool_u32 fingerprint = text == NULL ? 0u : structure_text_fingerprint(text->contents);
    const ctool_u32 zero_arguments[] = {0u, 0u, 7u, 0u};
    const ctool_u32 low_arguments[] = {100u, 0u, 7u, 0u};
    const ctool_u32 identity_arguments[] = {0xffffffffu, 0xffffffffu, 1u, 0u};
    const ctool_u32 equal_arguments[] = {0x89abcdefu, 0x01234567u, 0x89abcdefu, 0x01234567u};
    const ctool_u32 high_dividend_arguments[] = {0x76543210u, 0xfedcba98u, 3u, 0u};
    const ctool_u32 high_divisor_arguments[] = {0x76543210u, 0xfedcba98u, 0x23456789u, 1u};
    const ctool_u32 high_bit_divisor_arguments[] = {0xffffffffu, 0xffffffffu, 1u, 0x80000000u};
    const ctool_u32 larger_divisor_arguments[] = {0u, 1u, 0u, 2u};
    const ctool_u32 signed_positive_positive_arguments[] = {100u, 0u, 7u, 0u};
    const ctool_u32 signed_negative_positive_arguments[] = {0xffffff9cu, 0xffffffffu, 7u, 0u};
    const ctool_u32 signed_positive_negative_arguments[] = {100u, 0u, 0xfffffff9u, 0xffffffffu};
    const ctool_u32 signed_both_negative_arguments[] = {0xffffff9cu, 0xffffffffu, 0xfffffff9u,
                                                        0xffffffffu};
    const ctool_u32 signed_boundary_arguments[] = {0u, 0x80000000u, 1u, 0u};
    const ctool_u32 mixed_divide_arguments[] = {0xffffffffu, 0xffffffffu, 2u, 0u};
    const ctool_u32 mixed_remainder_arguments[] = {0xfffffffeu, 0xffffffffu, 3u, 0u};
    const ctool_u32 wide_narrow_arguments[] = {1u, 1u, 3u};
    const ctool_u32 chained_arguments[] = {0x76543210u, 0xfedcba98u, 3u, 0u, 5u, 0u};
    const ctool_u32 reused_arguments[] = {1u, 1u, 3u, 0u};
    ctool_u32 expected_offset = 0u;
    ctool_u32 operation_count = 0u;
    ctool_u32 index;
    ctool_bool inventory_matches = CTOOL_TRUE;
    if (job == NULL || object == NULL || text == NULL || text->type != CTOOL_ELF32_SHT_PROGBITS ||
        text->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR) ||
        text->alignment != 1u || text->contents.data == NULL || text->relocation_count != 0u ||
        object->relocation_count != 0u || rel_text != NULL || object->symbol_count != 12u) {
        (void)fprintf(stderr,
                      "wide division ELF shape differs: text=%u symbols=%u "
                      "relocations=%u rel-text=%s\n",
                      text == NULL ? 0u : text->contents.size,
                      object == NULL ? 0u : object->symbol_count,
                      object == NULL ? 0u : object->relocation_count,
                      rel_text == NULL ? "absent" : "present");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
         index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, function_names[index]);
        ctool_u32 branch_pcs[5] = {0u};
        ctool_u32 branch_targets[5] = {0u};
        ctool_u32 branch_count = 0u;
        ctool_u32 loop_rcl_count = 0u;
        ctool_u32 loop_shl_count = 0u;
        ctool_u32 cursor = 0u;
        ctool_x86_mnemonic_t last = CTOOL_X86_MN_INVALID;
        if (!wide_function_symbol_is_valid(object, text, function) ||
            !obj_test_symbol_matches(function, index + 1u, CTOOL_ELF32_BIND_GLOBAL,
                                     CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                     text->file_index, expected_offset, function->size)) {
            (void)fprintf(stderr, "wide division symbol %s differs at %u\n", function_names[index],
                          (unsigned int)expected_offset);
            return 0;
        }
        if (function->size != function_sizes[index]) {
            inventory_matches = CTOOL_FALSE;
        }
        while (cursor < function->size) {
            ctool_x86_decoded_t decoded;
            const ctool_x86_instruction_t *instruction;
            ctool_bytes_t remaining = ctool_bytes(text->contents.data + function->value + cursor,
                                                  function->size - cursor);
            ctool_status_t status;
            (void)memset(&decoded, 0xa5, sizeof(decoded));
            status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
            if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
                decoded.consumed == 0u || decoded.instruction.mnemonic <= CTOOL_X86_MN_INVALID ||
                decoded.instruction.mnemonic >= CTOOL_X86_MN_COUNT) {
                (void)fprintf(stderr, "wide division decode failed in %s at %u\n",
                              function_names[index], (unsigned int)cursor);
                return 0;
            }
            instruction = &decoded.instruction;
            opcode_counts[instruction->mnemonic]++;
            last = instruction->mnemonic;
            if (instruction->mnemonic == CTOOL_X86_MN_RCL) {
                loop_rcl_count++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_SHL) {
                loop_shl_count++;
            }
            if (instruction->mnemonic == CTOOL_X86_MN_JA ||
                instruction->mnemonic == CTOOL_X86_MN_JB ||
                instruction->mnemonic == CTOOL_X86_MN_JNE) {
                ctool_u32 pc = function->value + cursor;
                if (branch_count >= (ctool_u32)(sizeof(loop_branch_sequence) /
                                                sizeof(loop_branch_sequence[0])) ||
                    instruction->mnemonic != loop_branch_sequence[branch_count] ||
                    !call_alignment_branch_target(&decoded, pc, text->contents.size,
                                                  &branch_targets[branch_count]) ||
                    branch_targets[branch_count] < function->value ||
                    branch_targets[branch_count] >= function->value + function->size) {
                    (void)fprintf(stderr,
                                  "wide division branch sequence differs in %s "
                                  "at %u\n",
                                  function_names[index], (unsigned int)cursor);
                    return 0;
                }
                branch_pcs[branch_count] = pc;
                branch_count++;
                if (branch_count ==
                    (ctool_u32)(sizeof(loop_branch_sequence) / sizeof(loop_branch_sequence[0]))) {
                    ctool_x86_decoded_t subtract_decoded;
                    ctool_x86_decoded_t continue_decoded;
                    ctool_x86_decoded_t repeat_decoded;
                    ctool_u32 block_cursor = branch_targets[0];
                    ctool_u32 block_subtract_count = 0u;
                    ctool_u32 block_borrow_count = 0u;
                    ctool_u32 block_increment_count = 0u;
                    if (loop_shl_count != 2u || loop_rcl_count != 4u ||
                        branch_targets[0] != branch_targets[1] ||
                        branch_targets[2] != branch_targets[3] ||
                        branch_targets[0] <= branch_pcs[3] ||
                        branch_targets[0] >= branch_targets[2] ||
                        branch_targets[2] >= branch_pcs[4] || branch_targets[4] >= branch_pcs[0]) {
                        (void)fprintf(stderr, "wide division loop targets differ in %s\n",
                                      function_names[index]);
                        return 0;
                    }
                    (void)memset(&subtract_decoded, 0xa5, sizeof(subtract_decoded));
                    (void)memset(&continue_decoded, 0xa5, sizeof(continue_decoded));
                    (void)memset(&repeat_decoded, 0xa5, sizeof(repeat_decoded));
                    if (ctool_x86_decode(job, CTOOL_X86_MODE_32,
                                         ctool_bytes(text->contents.data + branch_targets[0],
                                                     text->contents.size - branch_targets[0]),
                                         0u, &subtract_decoded) != CTOOL_OK ||
                        subtract_decoded.kind != CTOOL_X86_DECODE_KNOWN ||
                        subtract_decoded.instruction.mnemonic != CTOOL_X86_MN_MOV ||
                        ctool_x86_decode(job, CTOOL_X86_MODE_32,
                                         ctool_bytes(text->contents.data + branch_targets[2],
                                                     text->contents.size - branch_targets[2]),
                                         0u, &continue_decoded) != CTOOL_OK ||
                        continue_decoded.kind != CTOOL_X86_DECODE_KNOWN ||
                        continue_decoded.instruction.mnemonic != CTOOL_X86_MN_DEC ||
                        ctool_x86_decode(job, CTOOL_X86_MODE_32,
                                         ctool_bytes(text->contents.data + branch_targets[4],
                                                     text->contents.size - branch_targets[4]),
                                         0u, &repeat_decoded) != CTOOL_OK ||
                        repeat_decoded.kind != CTOOL_X86_DECODE_KNOWN ||
                        repeat_decoded.instruction.mnemonic != CTOOL_X86_MN_MOV) {
                        (void)fprintf(stderr, "wide division loop target opcode differs in %s\n",
                                      function_names[index]);
                        return 0;
                    }
                    while (block_cursor < branch_targets[2]) {
                        ctool_x86_decoded_t block_decoded;
                        ctool_bytes_t block_remaining = ctool_bytes(
                            text->contents.data + block_cursor, branch_targets[2] - block_cursor);
                        (void)memset(&block_decoded, 0xa5, sizeof(block_decoded));
                        if (ctool_x86_decode(job, CTOOL_X86_MODE_32, block_remaining, 0u,
                                             &block_decoded) != CTOOL_OK ||
                            block_decoded.kind != CTOOL_X86_DECODE_KNOWN ||
                            block_decoded.consumed == 0u ||
                            block_decoded.consumed > branch_targets[2] - block_cursor) {
                            (void)fprintf(stderr, "wide division subtract block differs in %s\n",
                                          function_names[index]);
                            return 0;
                        }
                        if (block_decoded.instruction.mnemonic == CTOOL_X86_MN_SUB) {
                            block_subtract_count++;
                        } else if (block_decoded.instruction.mnemonic == CTOOL_X86_MN_SBB) {
                            block_borrow_count++;
                        } else if (block_decoded.instruction.mnemonic == CTOOL_X86_MN_INC) {
                            block_increment_count++;
                        }
                        block_cursor += block_decoded.consumed;
                    }
                    if (block_cursor != branch_targets[2] || block_subtract_count != 1u ||
                        block_borrow_count != 1u || block_increment_count != 1u) {
                        (void)fprintf(stderr, "wide division subtract target differs in %s\n",
                                      function_names[index]);
                        return 0;
                    }
                    operation_count++;
                    branch_count = 0u;
                    loop_rcl_count = 0u;
                    loop_shl_count = 0u;
                }
            }
            cursor += decoded.consumed;
        }
        if (cursor != function->size || last != CTOOL_X86_MN_RET || branch_count != 0u ||
            loop_rcl_count != 0u || loop_shl_count != 0u) {
            (void)fprintf(stderr, "wide division function %s boundary differs\n",
                          function_names[index]);
            return 0;
        }
        expected_offset += function->size;
    }
    if (expected_offset != text->contents.size || operation_count != 13u ||
        text->contents.size != 4767u || fingerprint != 0xa6dff957u) {
        inventory_matches = CTOOL_FALSE;
    }
    for (index = 1u; index < (ctool_u32)CTOOL_X86_MN_COUNT; index++) {
        ctool_u32 expected = 0u;
        ctool_u32 expectation;
        for (expectation = 0u;
             expectation < (ctool_u32)(sizeof(expected_opcodes) / sizeof(expected_opcodes[0]));
             expectation++) {
            if ((ctool_u32)expected_opcodes[expectation].mnemonic == index) {
                expected = expected_opcodes[expectation].count;
                break;
            }
        }
        if (opcode_counts[index] != expected) {
            inventory_matches = CTOOL_FALSE;
        }
    }
    if (inventory_matches == CTOOL_FALSE) {
        (void)fprintf(stderr,
                      "wide division inventory: text=%u fingerprint=%08x "
                      "symbols=%u relocations=%u\n",
                      (unsigned int)text->contents.size, (unsigned int)fingerprint,
                      (unsigned int)object->symbol_count, (unsigned int)object->relocation_count);
        for (index = 0u; index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
             index++) {
            const ctool_elf32_symbol_t *function =
                obj_test_find_symbol(object, function_names[index]);
            (void)fprintf(stderr, "  %s=%u\n", function_names[index],
                          function == NULL ? 0u : (unsigned int)function->size);
        }
        for (index = 1u; index < (ctool_u32)CTOOL_X86_MN_COUNT; index++) {
            if (opcode_counts[index] != 0u) {
                (void)fprintf(stderr, "  %s=%u\n",
                              ctool_x86_mnemonic_name((ctool_x86_mnemonic_t)index).data,
                              (unsigned int)opcode_counts[index]);
            }
        }
        return 0;
    }
    return expect_wide_oracle_result(job, object, text, "divide_unsigned", zero_arguments, 4u, 0u,
                                     0u, "unsigned zero dividend quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_unsigned",
                                             zero_arguments, 4u, 0u, 0u,
                                             "unsigned zero dividend remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_unsigned",
                                             identity_arguments, 4u, 0xffffffffu, 0xffffffffu,
                                             "unsigned quotient identity") &&
                   expect_wide_oracle_result(job, object, text, "remainder_unsigned",
                                             identity_arguments, 4u, 0u, 0u,
                                             "unsigned remainder identity") &&
                   expect_wide_oracle_result(job, object, text, "divide_unsigned", equal_arguments,
                                             4u, 1u, 0u, "unsigned equal operands quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_unsigned",
                                             equal_arguments, 4u, 0u, 0u,
                                             "unsigned equal operands remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_unsigned", low_arguments,
                                             4u, 14u, 0u, "unsigned low-word wide quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_unsigned", low_arguments,
                                             4u, 2u, 0u, "unsigned low-word wide remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_unsigned",
                                             high_dividend_arguments, 4u, 0xd21c10b0u, 0x54f43e32u,
                                             "unsigned high-word dividend quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_unsigned",
                                             high_dividend_arguments, 4u, 0u, 0u,
                                             "unsigned high-word dividend remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_unsigned",
                                             high_divisor_arguments, 4u, 0xe0000000u, 0u,
                                             "unsigned high-word divisor quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_unsigned",
                                             high_divisor_arguments, 4u, 0x96543210u, 0u,
                                             "unsigned high-word divisor remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_unsigned",
                                             high_bit_divisor_arguments, 4u, 1u, 0u,
                                             "unsigned high-bit divisor quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_unsigned",
                                             high_bit_divisor_arguments, 4u, 0xfffffffeu,
                                             0x7fffffffu, "unsigned high-bit divisor remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_unsigned",
                                             larger_divisor_arguments, 4u, 0u, 0u,
                                             "unsigned larger divisor quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_unsigned",
                                             larger_divisor_arguments, 4u, 0u, 1u,
                                             "unsigned larger divisor remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_signed",
                                             signed_positive_positive_arguments, 4u, 14u, 0u,
                                             "signed positive operands quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_signed",
                                             signed_positive_positive_arguments, 4u, 2u, 0u,
                                             "signed positive operands remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_signed",
                                             signed_negative_positive_arguments, 4u, 0xfffffff2u,
                                             0xffffffffu, "signed negative dividend quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_signed",
                                             signed_negative_positive_arguments, 4u, 0xfffffffeu,
                                             0xffffffffu, "signed negative dividend remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_signed",
                                             signed_positive_negative_arguments, 4u, 0xfffffff2u,
                                             0xffffffffu, "signed negative divisor quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_signed",
                                             signed_positive_negative_arguments, 4u, 2u, 0u,
                                             "signed negative divisor remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_signed",
                                             signed_both_negative_arguments, 4u, 14u, 0u,
                                             "signed two-negative quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_signed",
                                             signed_both_negative_arguments, 4u, 0xfffffffeu,
                                             0xffffffffu, "signed two-negative remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_signed",
                                             signed_boundary_arguments, 4u, 0u, 0x80000000u,
                                             "signed minimum quotient") &&
                   expect_wide_oracle_result(job, object, text, "remainder_signed",
                                             signed_boundary_arguments, 4u, 0u, 0u,
                                             "signed minimum remainder") &&
                   expect_wide_oracle_result(job, object, text, "divide_mixed",
                                             mixed_divide_arguments, 4u, 0xffffffffu, 0x7fffffffu,
                                             "mixed signedness converts dividend") &&
                   expect_wide_oracle_result(job, object, text, "remainder_mixed",
                                             mixed_remainder_arguments, 4u, 2u, 0u,
                                             "mixed signedness remainder conversion") &&
                   expect_wide_oracle_result(job, object, text, "divide_wide_narrow",
                                             wide_narrow_arguments, 3u, 0x55555555u, 0u,
                                             "wide quotient converts narrow divisor") &&
                   expect_wide_oracle_result(job, object, text, "remainder_wide_narrow",
                                             wide_narrow_arguments, 3u, 2u, 0u,
                                             "wide remainder converts narrow divisor") &&
                   expect_wide_oracle_result(job, object, text, "divide_chained", chained_arguments,
                                             6u, 0x2a059cf0u, 0x10fda60au,
                                             "chained wide quotient snapshots") &&
                   expect_wide_oracle_result(job, object, text, "quotient_plus_remainder",
                                             reused_arguments, 4u, 0x55555557u, 0u,
                                             "wide quotient and remainder reuse inputs") &&
                   expect_wide_oracle_result(job, object, text, "divide_then_reuse_left",
                                             reused_arguments, 4u, 0x55555556u, 1u,
                                             "wide divide preserves its left snapshot")
               ? 1
               : 0;
}

int validate_active_wide_helper_object(const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *put = obj_test_find_symbol(object, "ctool_buffer_put_le64");
    const ctool_elf32_symbol_t *patch = obj_test_find_symbol(object, "ctool_buffer_patch_le64");
    ctool_u32 ctool_bytes_calls = 0u;
    ctool_u32 append_calls = 0u;
    ctool_u32 patch_calls = 0u;
    ctool_u32 index;
    if (object == NULL || text == NULL || rel_text == NULL ||
        !wide_function_symbol_is_valid(object, text, put) ||
        !wide_function_symbol_is_valid(object, text, patch) || object->relocation_count != 3u ||
        text->relocation_count != 3u) {
        (void)fprintf(stderr, "active wide helper object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        const ctool_elf32_symbol_t *target =
            obj_test_find_symbol_file_index(object, relocation->symbol_file_index);
        const ctool_elf32_symbol_t *caller;
        if (relocation->offset >= put->value && relocation->offset - put->value < put->size) {
            caller = put;
        } else if (relocation->offset >= patch->value &&
                   relocation->offset - patch->value < patch->size) {
            caller = patch;
        } else {
            return 0;
        }
        if (target == NULL || target->placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
            relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->type != CTOOL_ELF32_R_386_PC32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != -4 || caller->size < 4u || relocation->offset < caller->value ||
            relocation->offset - caller->value > caller->size - 4u) {
            return 0;
        }
        if (obj_test_string_equal(target->name, "ctool_bytes") != 0 && caller == put) {
            ctool_bytes_calls++;
        } else if (obj_test_string_equal(target->name, "ctool_buffer_append") != 0 &&
                   caller == put) {
            append_calls++;
        } else if (obj_test_string_equal(target->name, "ctool_buffer_patch") != 0 &&
                   caller == patch) {
            patch_calls++;
        } else {
            return 0;
        }
    }
    return ctool_bytes_calls == 1u && append_calls == 1u && patch_calls == 1u ? 1 : 0;
}

static int wide_condition_result_matches(ctool_job_t *job, const ctool_elf32_object_t *object,
                                         const ctool_elf32_section_t *text, const char *name,
                                         const ctool_u32 *arguments, ctool_u32 argument_count,
                                         ctool_u32 expected) {
    const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, name);
    ctool_u32 low = 0u;
    ctool_u32 high = 0u;
    if (!wide_function_symbol_is_valid(object, text, symbol) ||
        !wide_oracle_execute_arguments(job, object, text, symbol, arguments, argument_count, &low,
                                       &high) ||
        low != expected) {
        (void)fprintf(stderr, "%s returned %u instead of %u\n", name, (unsigned int)low,
                      (unsigned int)expected);
        return 0;
    }
    return 1;
}

static int validate_wide_condition_execution(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const char *const signed_names[] = {"signed_less",    "signed_less_equal",
                                               "signed_greater", "signed_greater_equal",
                                               "signed_equal",   "signed_not_equal"};
    static const char *const unsigned_names[] = {"unsigned_less",    "unsigned_less_equal",
                                                 "unsigned_greater", "unsigned_greater_equal",
                                                 "unsigned_equal",   "unsigned_not_equal"};
    static const ctool_u32 signed_expected[][6] = {{1u, 1u, 0u, 0u, 0u, 1u},
                                                   {0u, 1u, 0u, 1u, 1u, 0u},
                                                   {1u, 1u, 0u, 0u, 0u, 1u},
                                                   {1u, 1u, 0u, 0u, 0u, 1u}};
    static const ctool_u32 unsigned_expected[][6] = {{0u, 0u, 1u, 1u, 0u, 1u},
                                                     {0u, 1u, 0u, 1u, 1u, 0u},
                                                     {1u, 1u, 0u, 0u, 0u, 1u},
                                                     {0u, 0u, 1u, 1u, 0u, 1u}};
    static const ctool_u32 signed_arguments[][4] = {{0xffffffffu, 0xffffffffu, 0u, 0u},
                                                    {0x76543210u, 1u, 0x76543210u, 1u},
                                                    {0u, 1u, 0xffffffffu, 1u},
                                                    {0u, 0x80000000u, 0u, 1u}};
    static const ctool_u32 unsigned_arguments[][4] = {{0xffffffffu, 0xffffffffu, 0u, 0u},
                                                      {0x76543210u, 1u, 0x76543210u, 1u},
                                                      {0u, 1u, 0xffffffffu, 1u},
                                                      {0u, 0x80000000u, 0u, 1u}};
    static const char *const condition_names[] = {"wide_not",    "wide_and", "wide_or",
                                                  "wide_select", "wide_if",  "wide_while",
                                                  "wide_do",     "wide_for"};
    static const ctool_u32 zero_expected[] = {1u, 0u, 1u, 9u, 13u, 0u, 1u, 0u};
    static const ctool_u32 high_expected[] = {0u, 1u, 0u, 7u, 11u, 17u, 2u, 29u};
    static const ctool_u32 zero_argument[] = {0u, 0u};
    static const ctool_u32 high_argument[] = {0u, 1u};
    static const ctool_u32 mixed_negative[] = {0xffffffffu, 0xffffffffu, 1u, 0u};
    static const ctool_u32 mixed_positive[] = {0u, 0u, 0xffffffffu, 0xffffffffu};
    static const ctool_u32 truth_zero[] = {0u, 0u, 0u};
    static const ctool_u32 truth_high[] = {0u, 1u, 0u};
    static const ctool_u32 negative_signed[] = {0u, 0x80000000u, 0u};
    static const ctool_u32 negative_unsigned[] = {0u, 0x80000000u, 1u};
    static const ctool_u32 signed_less_arguments[] = {0u, 0x80000000u, 0u, 0u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 operation;
    ctool_u32 vector;
    ctool_u32 fingerprint = text == NULL ? 0u : structure_text_fingerprint(text->contents);
    if (text == NULL || text->contents.data == NULL || text->contents.size != 3305u ||
        fingerprint != 0xf15f1cc3u || object->symbol_count != 25u ||
        object->relocation_count != 0u) {
        (void)fprintf(stderr,
                      "wide condition object differs: text=%u fingerprint=%08x "
                      "symbols=%u relocations=%u\n",
                      text == NULL ? 0u : text->contents.size, fingerprint, object->symbol_count,
                      object->relocation_count);
        return 0;
    }
    for (vector = 0u; vector < 4u; vector++) {
        for (operation = 0u; operation < 6u; operation++) {
            if (!wide_condition_result_matches(job, object, text, signed_names[operation],
                                               signed_arguments[vector], 4u,
                                               signed_expected[vector][operation]) ||
                !wide_condition_result_matches(job, object, text, unsigned_names[operation],
                                               unsigned_arguments[vector], 4u,
                                               unsigned_expected[vector][operation])) {
                return 0;
            }
        }
    }
    if (!wide_condition_result_matches(job, object, text, "mixed_less", mixed_negative, 4u, 0u) ||
        !wide_condition_result_matches(job, object, text, "mixed_less", mixed_positive, 4u, 1u)) {
        return 0;
    }
    for (operation = 0u; operation < 8u; operation++) {
        if (!wide_condition_result_matches(job, object, text, condition_names[operation],
                                           zero_argument, 2u, zero_expected[operation]) ||
            !wide_condition_result_matches(job, object, text, condition_names[operation],
                                           high_argument, 2u, high_expected[operation])) {
            return 0;
        }
    }
    return wide_condition_result_matches(job, object, text, "pp_if_value_truth", truth_zero, 3u,
                                         0u) &&
                   wide_condition_result_matches(job, object, text, "pp_if_value_truth", truth_high,
                                                 3u, 1u) &&
                   wide_condition_result_matches(job, object, text, "pp_if_is_negative",
                                                 negative_signed, 3u, 1u) &&
                   wide_condition_result_matches(job, object, text, "pp_if_is_negative",
                                                 negative_unsigned, 3u, 0u) &&
                   wide_condition_result_matches(job, object, text, "pp_if_signed_less",
                                                 signed_less_arguments, 4u, 1u)
               ? 1
               : 0;
}

static int validate_wide_switch_execution(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u32 signed_case_negative[] = {0xbaa99888u, 0xfeeddccbu};
    static const ctool_u32 signed_case_positive[] = {0x55667788u, 0x11223344u};
    static const ctool_u32 signed_same_low[] = {0x55667788u, 0x11223345u};
    static const ctool_u32 signed_same_high[] = {0x55667789u, 0x11223344u};
    static const ctool_u32 unsigned_case_positive[] = {0x55667788u, 0x11223344u};
    static const ctool_u32 unsigned_case_high_bit[] = {0x44332211u, 0x88776655u};
    static const ctool_u32 unsigned_same_low[] = {0x55667788u, 0x11223345u};
    static const ctool_u32 unsigned_same_high[] = {0x55667789u, 0x11223344u};
    static const ctool_u32 default_value[] = {0u, 0u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *signed_switch = obj_test_find_symbol(object, "signed_wide_switch");
    const ctool_elf32_symbol_t *unsigned_switch =
        obj_test_find_symbol(object, "unsigned_wide_switch");
    ctool_u32 fingerprint = text == NULL ? 0u : structure_text_fingerprint(text->contents);
    if (text == NULL || text->contents.data == NULL || text->contents.size != 504u ||
        fingerprint != 0xdbc82148u || object->symbol_count != 3u ||
        object->relocation_count != 0u ||
        !obj_test_symbol_matches(signed_switch, 1u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, 252u) ||
        !obj_test_symbol_matches(unsigned_switch, 2u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 252u, 252u)) {
        (void)fprintf(stderr,
                      "wide switch object differs: text=%u fingerprint=%08x "
                      "symbols=%u relocations=%u\n",
                      text == NULL ? 0u : text->contents.size, fingerprint, object->symbol_count,
                      object->relocation_count);
        return 0;
    }
    return wide_condition_result_matches(job, object, text, "signed_wide_switch",
                                         signed_case_negative, 2u, 11u) &&
                   wide_condition_result_matches(job, object, text, "signed_wide_switch",
                                                 signed_case_positive, 2u, 13u) &&
                   wide_condition_result_matches(job, object, text, "signed_wide_switch",
                                                 signed_same_low, 2u, 17u) &&
                   wide_condition_result_matches(job, object, text, "signed_wide_switch",
                                                 signed_same_high, 2u, 17u) &&
                   wide_condition_result_matches(job, object, text, "signed_wide_switch",
                                                 default_value, 2u, 17u) &&
                   wide_condition_result_matches(job, object, text, "unsigned_wide_switch",
                                                 unsigned_case_positive, 2u, 19u) &&
                   wide_condition_result_matches(job, object, text, "unsigned_wide_switch",
                                                 unsigned_case_high_bit, 2u, 23u) &&
                   wide_condition_result_matches(job, object, text, "unsigned_wide_switch",
                                                 unsigned_same_low, 2u, 29u) &&
                   wide_condition_result_matches(job, object, text, "unsigned_wide_switch",
                                                 unsigned_same_high, 2u, 29u) &&
                   wide_condition_result_matches(job, object, text, "unsigned_wide_switch",
                                                 default_value, 2u, 29u)
               ? 1
               : 0;
}

int run_wide_condition_object(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *failure = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_buffer_t *switch_first = (ctool_buffer_t *)0;
    ctool_buffer_t *switch_second = (ctool_buffer_t *)0;
    ctool_buffer_t *switch_limited = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t switch_unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_expression_t *invalid_expressions = NULL;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_bytes_t switch_first_bytes;
    ctool_bytes_t switch_second_bytes;
    ctool_u32 comparison_expression = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&switch_unit, 0, sizeof(switch_unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_source_contains(job, "/toolchain/cupidc_pp_condition.cc",
                                         "load active preprocessor condition source",
                                         "the active preprocessor truth helper changed",
                                         active_pp_if_value_truth_object, NULL) ||
        !obj_test_active_source_contains(
            job, "/toolchain/cupidc_pp_condition.cc", "load active preprocessor condition source",
            "the active preprocessor sign helper changed", active_pp_if_is_negative_object, NULL) ||
        !obj_test_active_source_contains(job, "/toolchain/cupidc_pp_condition.cc",
                                         "load active preprocessor condition source",
                                         "the active preprocessor comparison helper changed",
                                         active_pp_if_signed_less_object, NULL) ||
        !obj_test_parse_source(job, "/wide-condition-object.c", wide_condition_object_source,
                               &unit) ||
        !obj_test_parse_source(job, "/wide-switch.c", wide_switch_object_source, &switch_unit)) {
        goto cleanup;
    }
    for (index = 0u; index < unit.expression_count; index++) {
        const ctool_c_expression_t *expression = &unit.expressions[index];
        if (expression->kind == CTOOL_C_EXPRESSION_BINARY &&
            expression->operation == CTOOL_C_EXPRESSION_OPERATOR_LESS &&
            expression->child_count == 2u &&
            expression->first_child < unit.expression_child_count) {
            ctool_u32 child = unit.expression_children[expression->first_child];
            if (child < unit.expression_count &&
                unit.expressions[child].type < unit.layout.type_count &&
                unit.layout.types[unit.expressions[child].type].is_integer == CTOOL_TRUE &&
                unit.layout.types[unit.expressions[child].type].size == 8u) {
                comparison_expression = index;
                break;
            }
        }
    }
    if (comparison_expression == CTOOL_C_AST_NONE || unit.expression_count == 0u ||
        sizeof(*invalid_expressions) > SIZE_MAX / (size_t)unit.expression_count) {
        goto cleanup;
    }
    invalid_expressions = (ctool_c_expression_t *)malloc((size_t)unit.expression_count *
                                                         sizeof(*invalid_expressions));
    if (invalid_expressions == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_unit = unit;
    invalid_unit.expressions = invalid_expressions;
    invalid_expressions[comparison_expression].type =
        invalid_expressions
            [unit.expression_children[invalid_expressions[comparison_expression].first_child]]
                .type;
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &switch_first);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &switch_second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &switch_limited);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "wide condition object buffer") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "wide comparison and condition object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, second, "repeat wide comparison and condition object") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "wide comparison object with a wide result") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &unit, limited, CTOOL_ERR_LIMIT, CTOOL_C_EMIT_DIAG_LIMIT, NULL,
            "limited wide comparison and condition object") ||
        !obj_test_expect_object_success_preserves_unit(job, &switch_unit, switch_first,
                                                       "wide switch object") ||
        !obj_test_expect_object_success_preserves_unit(job, &switch_unit, switch_second,
                                                       "repeat wide switch object") ||
        !obj_test_expect_object_failure_preserves_unit(job, &switch_unit, switch_limited,
                                                       CTOOL_ERR_LIMIT, CTOOL_C_EMIT_DIAG_LIMIT,
                                                       NULL, "limited wide switch object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        ctool_buffer_rewind(first, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, first, "recovered wide comparison and condition object")) {
        (void)fprintf(stderr, "wide comparison and condition objects are not deterministic\n");
        goto cleanup;
    }
    switch_first_bytes = ctool_buffer_view(switch_first);
    switch_second_bytes = ctool_buffer_view(switch_second);
    if (switch_first_bytes.size != switch_second_bytes.size ||
        memcmp(switch_first_bytes.data, switch_second_bytes.data,
               (size_t)switch_first_bytes.size) != 0 ||
        ctool_buffer_rewind(switch_first, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &switch_unit, switch_first,
                                                       "recovered wide switch object")) {
        (void)fprintf(stderr, "wide switch objects are not deterministic\n");
        goto cleanup;
    }
    switch_first_bytes = ctool_buffer_view(switch_first);
    if (switch_first_bytes.size != switch_second_bytes.size ||
        memcmp(switch_first_bytes.data, switch_second_bytes.data,
               (size_t)switch_first_bytes.size) != 0) {
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        goto cleanup;
    }
    object_source.path.text = ctool_string("/wide-condition-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read wide condition object") ||
        !validate_wide_condition_execution(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/wide-switch.o");
    object_source.contents = switch_second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read wide switch object") ||
        !validate_wide_switch_execution(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_expressions);
    if (switch_limited != (ctool_buffer_t *)0) {
        ctool_buffer_close(switch_limited);
    }
    if (switch_second != (ctool_buffer_t *)0) {
        ctool_buffer_close(switch_second);
    }
    if (switch_first != (ctool_buffer_t *)0) {
        ctool_buffer_close(switch_first);
    }
    if (limited != (ctool_buffer_t *)0) {
        ctool_buffer_close(limited);
    }
    if (failure != (ctool_buffer_t *)0) {
        ctool_buffer_close(failure);
    }
    if (second != (ctool_buffer_t *)0) {
        ctool_buffer_close(second);
    }
    if (first != (ctool_buffer_t *)0) {
        ctool_buffer_close(first);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("wide-conditions: ok");
        return 0;
    }
    return 1;
}

int run_wide_multiplication_object(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_source_contains(
            job, "/kernel/crypto/x25519.cc", "load active X25519 multiplication source",
            "the active X25519 wide multiplication helper changed",
            active_x25519_wide_multiply_body, active_x25519_wide_multiply_body_crlf) ||
        !obj_test_parse_source(job, "/wide-multiplication-object.c",
                               wide_multiplication_object_source, &unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "wide multiplication object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "wide multiplication object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat wide multiplication object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        !obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                                       "limited wide multiplication object") ||
        ctool_buffer_rewind(first, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "recovered wide multiplication object")) {
        (void)fprintf(stderr, "wide multiplication object transaction differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "wide multiplication objects are not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/wide-multiplication-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read wide multiplication object") ||
        !validate_wide_multiplication_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    if (limited != (ctool_buffer_t *)0) {
        ctool_buffer_close(limited);
    }
    if (second != (ctool_buffer_t *)0) {
        ctool_buffer_close(second);
    }
    if (first != (ctool_buffer_t *)0) {
        ctool_buffer_close(first);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    return passed != 0 ? 0 : 1;
}

int run_wide_division_object(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_source_contains_joined(
            job, "/toolchain/cupidc_frontend_constant_expression.cc", "load active CupidC constant arithmetic source",
            "the active CupidC wide divide/remainder body changed",
            active_cfront_wide_divide_remainder_body_first,
            active_cfront_wide_divide_remainder_body_second) ||
        !obj_test_parse_source(job, "/wide-division-object.c", wide_division_object_source,
                               &unit) ||
        unit.function_definition_count != 11u) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "wide division object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first, "wide division object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat wide division object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size || first_bytes.size != 5444u ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        !obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                                       "limited wide division object") ||
        ctool_buffer_rewind(first, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "recovered wide division object")) {
        (void)fprintf(stderr, "wide division object transaction differs: bytes=%u\n",
                      (unsigned int)first_bytes.size);
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "wide division objects are not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/wide-division-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read wide division object") ||
        !validate_wide_division_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    if (limited != (ctool_buffer_t *)0) {
        ctool_buffer_close(limited);
    }
    if (second != (ctool_buffer_t *)0) {
        ctool_buffer_close(second);
    }
    if (first != (ctool_buffer_t *)0) {
        ctool_buffer_close(first);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    return passed != 0 ? 0 : 1;
}
