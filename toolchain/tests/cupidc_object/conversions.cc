/**
 * @file conversions.cc
 * @brief Verify floating conversions and constant arithmetic.
 *
 * Compare decoded conversions and folded results with the numeric fixtures.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "floating.h"
#include "symbolic.h"
#include "tests/cupidc_static_long_double_arithmetic_fixture.h"

int validate_float_promotion_function(ctool_job_t *job, const ctool_elf32_object_t *object,
                                      const ctool_elf32_section_t *text, const char *name) {
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, name);
    ctool_u32 cursor = 0u;
    ctool_u32 fld_m32_count = 0u;
    ctool_u32 fstp_m64_count = 0u;
    ctool_u32 call_count = 0u;
    if (!wide_function_symbol_is_valid(object, text, function)) {
        (void)fprintf(stderr, "%s: function symbol differs\n", name);
        return 0;
    }
    while (cursor < function->size) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + function->value + cursor, function->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "%s: decode failed at %u\n", name, (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_FLD) {
            if (instruction->operand_count != 1u ||
                instruction->operands[0].kind != CTOOL_X86_OPERAND_MEMORY ||
                instruction->operands[0].width_bits != 32u) {
                (void)fprintf(stderr, "%s: FLD operand differs\n", name);
                return 0;
            }
            fld_m32_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FSTP) {
            if (instruction->operand_count != 1u ||
                instruction->operands[0].kind != CTOOL_X86_OPERAND_MEMORY ||
                instruction->operands[0].width_bits != 64u) {
                (void)fprintf(stderr, "%s: FSTP operand differs\n", name);
                return 0;
            }
            fstp_m64_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_CALL) {
            call_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != function->size || fld_m32_count != 1u || fstp_m64_count != 1u ||
        call_count != 1u ||
        !validate_call_alignment_function(job, text, function, 1u, 0u, 0u, 0u, 0u, name)) {
        (void)fprintf(stderr,
                      "%s: promotion inventory differs: fld-m32=%u "
                      "fstp-m64=%u calls=%u\n",
                      name, (unsigned int)fld_m32_count, (unsigned int)fstp_m64_count,
                      (unsigned int)call_count);
        return 0;
    }
    return 1;
}

static int validate_floating_conversion_x87_inventory(ctool_job_t *job,
                                                      const ctool_elf32_section_t *text) {
    ctool_u32 cursor = 0u;
    ctool_u32 fld32 = 0u;
    ctool_u32 fld64 = 0u;
    ctool_u32 fld_register = 0u;
    ctool_u32 fild64 = 0u;
    ctool_u32 fstp32 = 0u;
    ctool_u32 fstp64 = 0u;
    ctool_u32 fnstcw = 0u;
    ctool_u32 fldcw = 0u;
    ctool_u32 jns = 0u;
    ctool_u32 faddp = 0u;
    ctool_u32 fsubp = 0u;
    ctool_u32 fmulp = 0u;
    ctool_u32 fdivp = 0u;
    if (job == NULL || text == NULL || text->contents.data == NULL) {
        return 0;
    }
    while (cursor < text->contents.size) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(
            job, CTOOL_X86_MODE_32,
            ctool_bytes(text->contents.data + cursor, text->contents.size - cursor), 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "floating conversion decode stopped at %u\n",
                          (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_FILD && instruction->operand_count == 1u &&
            instruction->operands[0].kind == CTOOL_X86_OPERAND_MEMORY &&
            instruction->operands[0].width_bits == 64u) {
            fild64++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FLD && instruction->operand_count == 1u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_X87) {
            fld_register++;
        } else if ((instruction->mnemonic == CTOOL_X86_MN_FLD ||
                    instruction->mnemonic == CTOOL_X86_MN_FSTP) &&
                   instruction->operand_count == 1u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_MEMORY) {
            if (instruction->mnemonic == CTOOL_X86_MN_FLD &&
                instruction->operands[0].width_bits == 32u) {
                fld32++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FLD &&
                       instruction->operands[0].width_bits == 64u) {
                fld64++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FSTP &&
                       instruction->operands[0].width_bits == 32u) {
                fstp32++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FSTP &&
                       instruction->operands[0].width_bits == 64u) {
                fstp64++;
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_FADDP) {
            faddp++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FSUBP) {
            fsubp++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FMULP) {
            fmulp++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FDIVP) {
            fdivp++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FNSTCW) {
            fnstcw++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FLDCW) {
            fldcw++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_JNS) {
            jns++;
        }
        cursor += decoded.consumed;
    }
    if (fld32 != 42u || fld64 != 44u || fld_register != 22u || fild64 != 35u || fstp32 != 70u ||
        fstp64 != 84u || fnstcw != 23u || fldcw != 24u || jns != 11u || faddp != 43u ||
        fsubp != 6u || fmulp != 6u || fdivp != 6u) {
        (void)fprintf(stderr,
                      "floating conversion x87 inventory: loads=%u/%u register=%u "
                      "integer=%u stores=%u/%u controls=%u/%u jns=%u "
                      "arithmetic=%u/%u/%u/%u\n",
                      (unsigned int)fld32, (unsigned int)fld64, (unsigned int)fld_register,
                      (unsigned int)fild64, (unsigned int)fstp32, (unsigned int)fstp64,
                      (unsigned int)fnstcw, (unsigned int)fldcw, (unsigned int)jns,
                      (unsigned int)faddp, (unsigned int)fsubp, (unsigned int)fmulp,
                      (unsigned int)fdivp);
        return 0;
    }
    return 1;
}

static int validate_floating_conversion_object(ctool_job_t *job,
                                               const ctool_elf32_object_t *object) {
    static const char *const function_names[] = {"float_from_bits",
                                                 "double_from_words",
                                                 "float_bits",
                                                 "double_low",
                                                 "double_high",
                                                 "same_float_cast_bits",
                                                 "same_double_cast_low",
                                                 "widen_cast_low",
                                                 "widen_cast_high",
                                                 "narrow_cast_bits",
                                                 "narrow_cast_is_nan",
                                                 "widen_assign_high",
                                                 "narrow_assign_bits",
                                                 "widen_initialize_high",
                                                 "narrow_initialize_bits",
                                                 "widen_return",
                                                 "narrow_return",
                                                 "widen_return_high",
                                                 "narrow_return_bits",
                                                 "take_double",
                                                 "take_float",
                                                 "fixed_widen_high",
                                                 "fixed_narrow_bits",
                                                 "mixed_add_high",
                                                 "mixed_subtract_high",
                                                 "mixed_multiply_high",
                                                 "mixed_divide_high",
                                                 "choose_high",
                                                 "choose_low",
                                                 "choose_float_bits",
                                                 "choose_double_high",
                                                 "choose_pointer_high",
                                                 "same_add_bits",
                                                 "same_subtract_high",
                                                 "same_multiply_bits",
                                                 "same_divide_high",
                                                 "mixed_add_assign_bits",
                                                 "mixed_subtract_assign_high",
                                                 "mixed_multiply_assign_bits",
                                                 "mixed_divide_assign_high",
                                                 "choose_int_float_bits",
                                                 "choose_float_short_bits",
                                                 "choose_uint_double_high",
                                                 "choose_double_uchar_high",
                                                 "side_effect_compound",
                                                 "mixed_integer_add_float_bits",
                                                 "mixed_wide_subtract_double_high",
                                                 "mixed_integer_multiply_long_high",
                                                 "mixed_integer_divide_float_bits",
                                                 "mixed_float_add_int",
                                                 "mixed_double_subtract_uwide",
                                                 "mixed_long_multiply_schar",
                                                 "mixed_double_divide_uint",
                                                 "mixed_side_effect_float_integer",
                                                 "mixed_side_effect_integer_float",
                                                 "mixed_bit_field_float_add",
                                                 "wide_cast_signed_float",
                                                 "wide_initialize_unsigned_float",
                                                 "wide_cast_signed_double_high",
                                                 "wide_assign_unsigned_double_high",
                                                 "wide_add_signed_float",
                                                 "wide_subtract_float_unsigned",
                                                 "wide_multiply_unsigned_double",
                                                 "wide_divide_double_signed",
                                                 "wide_equal_signed_float",
                                                 "wide_not_equal_float_unsigned",
                                                 "wide_less_unsigned_float",
                                                 "wide_less_equal_double_signed",
                                                 "wide_greater_unsigned_double",
                                                 "wide_greater_equal_double_signed",
                                                 "wide_choose_signed_float",
                                                 "wide_choose_float_unsigned",
                                                 "wide_choose_unsigned_double",
                                                 "wide_choose_double_signed"};
    static const floating_arithmetic_case_t cases[] = {
        {"same_float_cast_bits",
         {0x80000000u},
         1u,
         0x80000000u,
         "same-width float cast preserves its bits"},
        {"same_double_cast_low",
         {0x12345678u, 0x3ff00000u},
         2u,
         0x12345678u,
         "same-width double cast preserves its low bits"},
        {"widen_cast_low",
         {0x3f800001u},
         1u,
         0x20000000u,
         "explicit float to double keeps low mantissa bits"},
        {"widen_cast_high", {0u}, 1u, 0u, "explicit float to double keeps positive zero"},
        {"widen_cast_high",
         {0x80000000u},
         1u,
         0x80000000u,
         "explicit float to double keeps negative zero"},
        {"widen_cast_high",
         {0x3f800001u},
         1u,
         0x3ff00000u,
         "explicit float to double widens a normal value"},
        {"widen_cast_high",
         {1u},
         1u,
         0x36a00000u,
         "explicit float to double widens the smallest subnormal"},
        {"widen_cast_high",
         {0x7f800000u},
         1u,
         0x7ff00000u,
         "explicit float to double keeps infinity"},
        {"narrow_cast_bits", {0u, 0u}, 2u, 0u, "explicit double to float keeps positive zero"},
        {"narrow_cast_bits",
         {0u, 0x80000000u},
         2u,
         0x80000000u,
         "explicit double to float keeps negative zero"},
        {"narrow_cast_bits",
         {0u, 0x3ff00000u},
         2u,
         0x3f800000u,
         "explicit double to float narrows a normal value"},
        {"narrow_cast_bits",
         {0x10000000u, 0x3ff00000u},
         2u,
         0x3f800000u,
         "double to float midpoint rounds to even"},
        {"narrow_cast_bits",
         {0x10000001u, 0x3ff00000u},
         2u,
         0x3f800001u,
         "double to float rounds above the midpoint"},
        {"narrow_cast_bits",
         {0u, 0x36a00000u},
         2u,
         1u,
         "double to float reaches the smallest subnormal"},
        {"narrow_cast_bits", {0u, 0x7ff00000u}, 2u, 0x7f800000u, "double to float keeps infinity"},
        {"narrow_cast_is_nan", {0u, 0x7ff80000u}, 2u, 1u, "double to float keeps the NaN class"},
        {"widen_assign_high",
         {0x3f800001u},
         1u,
         0x3ff00000u,
         "float to double assignment conversion"},
        {"narrow_assign_bits",
         {0x10000001u, 0x3ff00000u},
         2u,
         0x3f800001u,
         "double to float assignment conversion"},
        {"widen_initialize_high",
         {0x3f800001u},
         1u,
         0x3ff00000u,
         "float to double initialization conversion"},
        {"narrow_initialize_bits",
         {0x10000001u, 0x3ff00000u},
         2u,
         0x3f800001u,
         "double to float initialization conversion"},
        {"widen_return_high", {0x3fc00000u}, 1u, 0x3ff80000u, "float to double return conversion"},
        {"narrow_return_bits",
         {0u, 0x40040000u},
         2u,
         0x40200000u,
         "double to float return conversion"},
        {"fixed_widen_high",
         {0x3fc00000u},
         1u,
         0x3ff80000u,
         "float to fixed double argument conversion"},
        {"fixed_narrow_bits",
         {0u, 0x40040000u},
         2u,
         0x40200000u,
         "double to fixed float argument conversion"},
        {"mixed_add_high",
         {0x3f800000u, 0u, 0x40000000u},
         3u,
         0x40080000u,
         "mixed floating addition"},
        {"mixed_subtract_high",
         {0u, 0x40140000u, 0x40000000u},
         3u,
         0x40080000u,
         "mixed floating subtraction"},
        {"mixed_multiply_high",
         {0x40400000u, 0u, 0x40000000u},
         3u,
         0x40180000u,
         "mixed floating multiplication"},
        {"mixed_divide_high",
         {0u, 0x40180000u, 0x40000000u},
         3u,
         0x40080000u,
         "mixed floating division"},
        {"choose_high",
         {1u, 0x3fc00000u, 0u, 0x40040000u},
         4u,
         0x3ff80000u,
         "floating conditional chooses the float arm"},
        {"choose_high",
         {0u, 0x3fc00000u, 0u, 0x40040000u},
         4u,
         0x40040000u,
         "floating conditional chooses the double arm"},
        {"choose_low",
         {1u, 0x3f800001u, 0u, 0x40040000u},
         4u,
         0x20000000u,
         "floating conditional widens the float arm"},
        {"choose_float_bits",
         {1u, 0x3f800001u, 0x40000000u},
         3u,
         0x3f800001u,
         "same-width float conditional chooses the first arm"},
        {"choose_float_bits",
         {0u, 0x3f800001u, 0x40000000u},
         3u,
         0x40000000u,
         "same-width float conditional chooses the second arm"},
        {"choose_double_high",
         {1u, 0u, 0x3ff80000u, 0u, 0x40040000u},
         5u,
         0x3ff80000u,
         "same-width double conditional chooses the first arm"},
        {"choose_double_high",
         {0u, 0u, 0x3ff80000u, 0u, 0x40040000u},
         5u,
         0x40040000u,
         "same-width double conditional chooses the second arm"},
        {"choose_pointer_high",
         {1u, 0x3fc00000u, 0u, 0x40040000u},
         4u,
         0x3ff80000u,
         "pointer-controlled conditional chooses the float arm"},
        {"choose_pointer_high",
         {0u, 0x3fc00000u, 0u, 0x40040000u},
         4u,
         0x40040000u,
         "pointer-controlled conditional chooses the double arm"},
        {"choose_int_float_bits",
         {1u, 0xfffffffdu, 0x3f800001u},
         3u,
         0xc0400000u,
         "integer and float conditional converts the integer arm"},
        {"choose_int_float_bits",
         {0u, 0xfffffffdu, 0x3f800001u},
         3u,
         0x3f800001u,
         "integer and float conditional keeps the float arm"},
        {"choose_float_short_bits",
         {1u, 0x3f800001u, 0xfffffffeu},
         3u,
         0x3f800001u,
         "float and short conditional keeps the float arm"},
        {"choose_float_short_bits",
         {0u, 0x3f800001u, 0xfffffffeu},
         3u,
         0xc0000000u,
         "float and short conditional converts the short arm"},
        {"choose_uint_double_high",
         {1u, 0xffffffffu, 0u, 0x40040000u},
         4u,
         0x41efffffu,
         "unsigned integer and double conditional converts UINT_MAX"},
        {"choose_uint_double_high",
         {0u, 0xffffffffu, 0u, 0x40040000u},
         4u,
         0x40040000u,
         "unsigned integer and double conditional keeps the double arm"},
        {"choose_double_uchar_high",
         {1u, 0u, 0x40040000u, 0xffu},
         4u,
         0x40040000u,
         "double and unsigned char conditional keeps the double arm"},
        {"choose_double_uchar_high",
         {0u, 0u, 0x40040000u, 0xffu},
         4u,
         0x406fe000u,
         "double and unsigned char conditional converts the narrow arm"},
        {"same_add_bits",
         {0x3f800000u, 0x40000000u},
         2u,
         0x40400000u,
         "same-width float addition assignment"},
        {"same_subtract_high",
         {0u, 0x40140000u, 0u, 0x40000000u},
         4u,
         0x40080000u,
         "same-width double subtraction assignment"},
        {"same_multiply_bits",
         {0x40400000u, 0x40000000u},
         2u,
         0x40c00000u,
         "same-width float multiplication assignment"},
        {"same_divide_high",
         {0u, 0x40180000u, 0u, 0x40000000u},
         4u,
         0x40080000u,
         "same-width double division assignment"},
        {"mixed_add_assign_bits",
         {0x3f800000u, 0u, 0x40000000u},
         3u,
         0x40400000u,
         "mixed float addition assignment"},
        {"mixed_subtract_assign_high",
         {0u, 0x40140000u, 0x40000000u},
         3u,
         0x40080000u,
         "mixed double subtraction assignment"},
        {"mixed_multiply_assign_bits",
         {0x40400000u, 0u, 0x40000000u},
         3u,
         0x40c00000u,
         "mixed float multiplication assignment"},
        {"mixed_divide_assign_high",
         {0u, 0x40180000u, 0x40000000u},
         3u,
         0x40080000u,
         "mixed double division assignment"},
        {"side_effect_compound",
         {0x3f800000u, 0x40800000u, 0u, 0x40000000u},
         4u,
         0x00c00000u,
         "compound assignment evaluates its designator once"},
        {"mixed_integer_add_float_bits",
         {0x3fc00000u, 2u},
         2u,
         0x40600000u,
         "float addition assignment converts its integer right operand"},
        {"mixed_wide_subtract_double_high",
         {0u, 0x40160000u, 2u, 0u},
         4u,
         0x400c0000u,
         "double subtraction assignment converts its wide integer right operand"},
        {"mixed_integer_multiply_long_high",
         {3u, 0xfffffffeu, 0xffffffffu},
         3u,
         0xc0180000u,
         "long double multiplication assignment converts and stores its integer operand"},
        {"mixed_integer_divide_float_bits",
         {0x41400000u, 3u},
         2u,
         0x40800000u,
         "float division assignment converts its unsigned operand"},
        {"mixed_float_add_int",
         {7u, 0x3fc00000u},
         2u,
         8u,
         "integer addition assignment truncates its floating result"},
        {"mixed_double_subtract_uwide",
         {10u, 0u, 0u, 0x40040000u},
         4u,
         7u,
         "wide integer subtraction assignment converts back after arithmetic"},
        {"mixed_long_multiply_schar",
         {0xfffffffdu, 2u},
         2u,
         0xfffffffau,
         "narrow integer multiplication assignment converts back from long double"},
        {"mixed_double_divide_uint",
         {10u, 0u, 0x40000000u},
         3u,
         5u,
         "unsigned integer division assignment converts back from double"},
        {"mixed_side_effect_float_integer",
         {0x3f800000u, 0x40800000u, 2u},
         3u,
         0x40800000u,
         "mixed floating compound assignment evaluates its designator once"},
        {"mixed_side_effect_integer_float",
         {7u, 19u, 0x3fc00000u},
         3u,
         0u,
         "mixed integer compound assignment evaluates its designator once"},
        {"mixed_bit_field_float_add",
         {7u, 0x3fc00000u},
         2u,
         8u,
         "bit-field compound assignment converts back after floating arithmetic"},
        {"wide_cast_signed_float",
         {0u, 0x80000000u},
         2u,
         0xdf000000u,
         "signed 64-bit minimum converts to float"},
        {"wide_initialize_unsigned_float",
         {0xffffffffu, 0xffffffffu},
         2u,
         0x5f800000u,
         "unsigned 64-bit maximum initializes float"},
        {"wide_cast_signed_double_high",
         {0u, 0x80000000u},
         2u,
         0xc3e00000u,
         "signed 64-bit minimum converts to double"},
        {"wide_assign_unsigned_double_high",
         {0xffffffffu, 0xffffffffu},
         2u,
         0x43f00000u,
         "unsigned 64-bit maximum assigns to double"},
        {"wide_add_signed_float",
         {0xfffffffdu, 0xffffffffu, 0x3fc00000u},
         3u,
         0xbfc00000u,
         "signed 64-bit and float addition"},
        {"wide_subtract_float_unsigned",
         {0x40b00000u, 2u, 0u},
         3u,
         0x40600000u,
         "float and unsigned 64-bit subtraction"},
        {"wide_multiply_unsigned_double",
         {3u, 0u, 0u, 0x40040000u},
         4u,
         0x401e0000u,
         "unsigned 64-bit and double multiplication"},
        {"wide_divide_double_signed",
         {0u, 0x40220000u, 0xfffffffeu, 0xffffffffu},
         4u,
         0xc0120000u,
         "double and signed 64-bit division"},
        {"wide_equal_signed_float",
         {0x01000001u, 0u, 0x4b800000u},
         3u,
         1u,
         "signed 64-bit equality follows float rounding"},
        {"wide_not_equal_float_unsigned",
         {0x4b800000u, 0x01000001u, 0u},
         3u,
         0u,
         "unsigned 64-bit inequality follows float rounding"},
        {"wide_less_unsigned_float",
         {0xffffffffu, 0xffffffffu, 0x7f800000u},
         3u,
         1u,
         "unsigned 64-bit value compares below float infinity"},
        {"wide_less_equal_double_signed",
         {0u, 0xc0000000u, 0xffffffffu, 0xffffffffu},
         4u,
         1u,
         "double compares below a signed 64-bit value"},
        {"wide_greater_unsigned_double",
         {1u, 0x00200000u, 0u, 0x43400000u},
         4u,
         0u,
         "unsigned 64-bit comparison follows double rounding"},
        {"wide_greater_equal_double_signed",
         {0u, 0xc0000000u, 0xfffffffdu, 0xffffffffu},
         4u,
         1u,
         "double compares above a signed 64-bit value"},
        {"wide_choose_signed_float",
         {1u, 0xfffffffdu, 0xffffffffu, 0x3fc00000u},
         4u,
         0xc0400000u,
         "conditional converts its signed 64-bit float arm"},
        {"wide_choose_signed_float",
         {0u, 0xfffffffdu, 0xffffffffu, 0x3fc00000u},
         4u,
         0x3fc00000u,
         "conditional keeps its float arm"},
        {"wide_choose_float_unsigned",
         {1u, 0x3fc00000u, 0xffffffffu, 0xffffffffu},
         4u,
         0x3fc00000u,
         "conditional keeps its leading float arm"},
        {"wide_choose_float_unsigned",
         {0u, 0x3fc00000u, 0xffffffffu, 0xffffffffu},
         4u,
         0x5f800000u,
         "conditional converts its unsigned 64-bit float arm"},
        {"wide_choose_unsigned_double",
         {1u, 0xffffffffu, 0xffffffffu, 0u, 0x40040000u},
         5u,
         0x43f00000u,
         "conditional converts its unsigned 64-bit double arm"},
        {"wide_choose_unsigned_double",
         {0u, 0xffffffffu, 0xffffffffu, 0u, 0x40040000u},
         5u,
         0x40040000u,
         "conditional keeps its double arm"},
        {"wide_choose_double_signed",
         {1u, 0u, 0x40040000u, 0u, 0x80000000u},
         5u,
         0x40040000u,
         "conditional keeps its leading double arm"},
        {"wide_choose_double_signed",
         {0u, 0u, 0x40040000u, 0u, 0x80000000u},
         5u,
         0xc3e00000u,
         "conditional converts its signed 64-bit double arm"}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    ctool_u32 function_count = (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
    ctool_u32 case_count = (ctool_u32)(sizeof(cases) / sizeof(cases[0]));
    ctool_u32 index;
    if (job == NULL || object == NULL || text == NULL || text->contents.data == NULL ||
        text->contents.size != 11859u ||
        structure_text_fingerprint(text->contents) != 0x7227d579u ||
        (bss != NULL && bss->size != 0u) || object->symbol_count != 75u ||
        object->relocation_count != 135u) {
        (void)fprintf(stderr,
                      "floating conversion inventory: text=%u fingerprint=%08x "
                      "bss=%u symbols=%u relocations=%u\n",
                      text == NULL ? 0u : (unsigned int)text->contents.size,
                      text == NULL ? 0u : (unsigned int)structure_text_fingerprint(text->contents),
                      bss == NULL ? 0u : (unsigned int)bss->size,
                      object == NULL ? 0u : (unsigned int)object->symbol_count,
                      object == NULL ? 0u : (unsigned int)object->relocation_count);
        return 0;
    }
    for (index = 0u; index < function_count; index++) {
        if (!wide_function_symbol_is_valid(object, text,
                                           obj_test_find_symbol(object, function_names[index]))) {
            (void)fprintf(stderr, "missing floating conversion symbol %s\n", function_names[index]);
            return 0;
        }
    }
    if (!validate_floating_conversion_x87_inventory(job, text) ||
        !validate_call_alignment_function(job, text,
                                          obj_test_find_symbol(object, "widen_return_high"), 3u, 0u,
                                          0u, 0u, 0u, "widen_return_high") ||
        !validate_call_alignment_function(job, text,
                                          obj_test_find_symbol(object, "fixed_widen_high"), 3u, 0u,
                                          0u, 0u, 0u, "fixed_widen_high") ||
        !validate_call_alignment_function(job, text,
                                          obj_test_find_symbol(object, "side_effect_compound"), 5u,
                                          0u, 0u, 0u, 0u, "side_effect_compound")) {
        return 0;
    }
    for (index = 0u; index < case_count; index++) {
        if (!expect_wide_oracle_low_result(job, object, text, cases[index].symbol_name,
                                           cases[index].arguments, cases[index].argument_count,
                                           cases[index].expected, cases[index].context)) {
            return 0;
        }
    }
    return 1;
}

int run_floating_conversion_object(const char *host_root) {
    static const char source_prefix[] =
        "typedef unsigned int u32;\n"
        "typedef union { float value; u32 bits; } float_box;\n"
        "typedef union { double value; struct { u32 low; u32 high; } words; } double_box;\n"
        "float float_from_bits(u32 bits) { float_box box; box.bits = bits; return box.value; }\n"
        "double double_from_words(u32 low, u32 high) { double_box box; box.words.low = low; "
        "box.words.high = high; return box.value; }\n"
        "u32 float_bits(float value) { float_box box; box.value = value; return box.bits; }\n"
        "u32 double_low(double value) { double_box box; box.value = value; return box.words.low; "
        "}\n"
        "u32 double_high(double value) { double_box box; box.value = value; return box.words.high; "
        "}\n"
        "u32 same_float_cast_bits(u32 bits) { return float_bits((float)float_from_bits(bits)); }\n"
        "u32 same_double_cast_low(u32 low, u32 high) { return "
        "double_low((double)double_from_words(low, high)); }\n"
        "u32 widen_cast_low(u32 bits) { return double_low((double)float_from_bits(bits)); }\n"
        "u32 widen_cast_high(u32 bits) { return double_high((double)float_from_bits(bits)); }\n"
        "u32 narrow_cast_bits(u32 low, u32 high) { return float_bits((float)double_from_words(low, "
        "high)); }\n"
        "u32 narrow_cast_is_nan(u32 low, u32 high) { u32 bits = narrow_cast_bits(low, high); "
        "return (bits & 0x7f800000u) == 0x7f800000u && (bits & 0x007fffffu) != 0u; }\n"
        "u32 widen_assign_high(u32 bits) { double value = float_from_bits(bits); value = "
        "float_from_bits(bits); return double_high(value); }\n"
        "u32 narrow_assign_bits(u32 low, u32 high) { float value = double_from_words(low, high); "
        "value = double_from_words(low, high); return float_bits(value); }\n"
        "u32 widen_initialize_high(u32 bits) { double value = float_from_bits(bits); return "
        "double_high(value); }\n"
        "u32 narrow_initialize_bits(u32 low, u32 high) { float value = double_from_words(low, "
        "high); return float_bits(value); }\n"
        "double widen_return(float value) { return value; }\n"
        "float narrow_return(double value) { return value; }\n"
        "u32 widen_return_high(u32 bits) { return "
        "double_high(widen_return(float_from_bits(bits))); }\n"
        "u32 narrow_return_bits(u32 low, u32 high) { return "
        "float_bits(narrow_return(double_from_words(low, high))); }\n"
        "double take_double(double value) { return value; }\n"
        "float take_float(float value) { return value; }\n"
        "u32 fixed_widen_high(u32 bits) { return double_high(take_double(float_from_bits(bits))); "
        "}\n"
        "u32 fixed_narrow_bits(u32 low, u32 high) { return "
        "float_bits(take_float(double_from_words(low, high))); }\n"
        "u32 choose_float_bits(u32 condition, u32 left, u32 right) { return float_bits(condition ? "
        "float_from_bits(left) : float_from_bits(right)); }\n"
        "u32 choose_double_high(u32 condition, u32 left_low, u32 left_high, u32 right_low, u32 "
        "right_high) { return double_high(condition ? double_from_words(left_low, left_high) : "
        "double_from_words(right_low, right_high)); }\n"
        "u32 choose_pointer_high(u32 *condition, u32 bits, u32 low, u32 high) { return "
        "double_high(condition ? float_from_bits(bits) : double_from_words(low, high)); }\n";
    static const char source_suffix[] =
        "u32 mixed_add_high(u32 bits, u32 low, u32 high) { return "
        "double_high(float_from_bits(bits) + double_from_words(low, high)); }\n"
        "u32 mixed_subtract_high(u32 low, u32 high, u32 bits) { return "
        "double_high(double_from_words(low, high) - float_from_bits(bits)); }\n"
        "u32 mixed_multiply_high(u32 bits, u32 low, u32 high) { return "
        "double_high(float_from_bits(bits) * double_from_words(low, high)); }\n"
        "u32 mixed_divide_high(u32 low, u32 high, u32 bits) { return "
        "double_high(double_from_words(low, high) / float_from_bits(bits)); }\n"
        "u32 choose_high(u32 condition, u32 bits, u32 low, u32 high) { return "
        "double_high(condition ? float_from_bits(bits) : double_from_words(low, high)); }\n"
        "u32 choose_low(u32 condition, u32 bits, u32 low, u32 high) { return double_low(condition "
        "? float_from_bits(bits) : double_from_words(low, high)); }\n"
        "u32 same_add_bits(u32 left_bits, u32 right_bits) { float left = "
        "float_from_bits(left_bits); left += float_from_bits(right_bits); return float_bits(left); "
        "}\n"
        "u32 same_subtract_high(u32 left_low, u32 left_high, u32 right_low, u32 right_high) { "
        "double left = double_from_words(left_low, left_high); left -= "
        "double_from_words(right_low, right_high); return double_high(left); }\n"
        "u32 same_multiply_bits(u32 left_bits, u32 right_bits) { float left = "
        "float_from_bits(left_bits); left *= float_from_bits(right_bits); return float_bits(left); "
        "}\n"
        "u32 same_divide_high(u32 left_low, u32 left_high, u32 right_low, u32 right_high) { double "
        "left = double_from_words(left_low, left_high); left /= double_from_words(right_low, "
        "right_high); return double_high(left); }\n"
        "u32 mixed_add_assign_bits(u32 bits, u32 low, u32 high) { float left = "
        "float_from_bits(bits); left += double_from_words(low, high); return float_bits(left); }\n"
        "u32 mixed_subtract_assign_high(u32 low, u32 high, u32 bits) { double left = "
        "double_from_words(low, high); left -= float_from_bits(bits); return double_high(left); }\n"
        "u32 mixed_multiply_assign_bits(u32 bits, u32 low, u32 high) { float left = "
        "float_from_bits(bits); left *= double_from_words(low, high); return float_bits(left); }\n"
        "u32 mixed_divide_assign_high(u32 low, u32 high, u32 bits) { double left = "
        "double_from_words(low, high); left /= float_from_bits(bits); return double_high(left); }\n"
        "u32 choose_int_float_bits(u32 c,int l,u32 r){return float_bits(c?l:float_from_bits(r));}\n"
        "u32 choose_float_short_bits(u32 c,u32 l,short r){return "
        "float_bits(c?float_from_bits(l):r);}\n"
        "u32 choose_uint_double_high(u32 c,u32 l,u32 lo,u32 hi){return "
        "double_high(c?l:double_from_words(lo,hi));}\n"
        "u32 choose_double_uchar_high(u32 c,u32 lo,u32 hi,unsigned char r){return "
        "double_high(c?double_from_words(lo,hi):r);}\n"
        "u32 side_effect_compound(u32 first, u32 second, u32 low, u32 high) { float values[2]; "
        "float *cursor = values; values[0] = float_from_bits(first); values[1] = "
        "float_from_bits(second); *cursor++ += double_from_words(low, high); return "
        "float_bits(values[0]) ^ float_bits(values[1]) ^ (cursor != &values[1]); }\n";
    static const char source_mixed_compounds[] =
        "u32 mixed_integer_add_float_bits(u32 bits, int right) { float left = "
        "float_from_bits(bits); return float_bits(left += right); }\n"
        "u32 mixed_wide_subtract_double_high(u32 low, u32 high, unsigned long long right) { double "
        "left = double_from_words(low, high); return double_high(left -= right); }\n"
        "u32 mixed_integer_multiply_long_high(int left_value, long long right) { long double left "
        "= left_value; left *= right; return double_high((double)left); }\n"
        "u32 mixed_integer_divide_float_bits(u32 bits, unsigned int right) { float left = "
        "float_from_bits(bits); return float_bits(left /= right); }\n"
        "u32 mixed_float_add_int(int left, u32 bits) { float_box box; int value = left; box.bits = "
        "bits; return value += box.value; }\n"
        "u32 mixed_double_subtract_uwide(unsigned long long left, u32 low, u32 high) { double_box "
        "box; unsigned long long value = left; box.words.low = low; box.words.high = high; return "
        "value -= box.value; }\n"
        "u32 mixed_long_multiply_schar(signed char left, int right) { signed char result = left; "
        "long double value = right; return result *= value; }\n"
        "u32 mixed_double_divide_uint(unsigned int left, u32 low, u32 high) { double_box box; "
        "unsigned int value = left; box.words.low = low; box.words.high = high; return value /= "
        "box.value; }\n"
        "u32 mixed_side_effect_float_integer(u32 first, u32 second, int right) { float values[2]; "
        "float *cursor = values; float result; values[0] = float_from_bits(first); values[1] = "
        "float_from_bits(second); result = *cursor++ += right; return float_bits(result) ^ "
        "float_bits(values[0]) ^ float_bits(values[1]) ^ (cursor != &values[1]); }\n"
        "u32 mixed_side_effect_integer_float(int first, int second, u32 bits) { float_box box; int "
        "values[2]; int *cursor = values; int result; box.bits = bits; values[0] = first; "
        "values[1] = second; result = *cursor++ += box.value; return (u32)result ^ (u32)values[0] "
        "^ (u32)(values[1] - second) ^ (cursor != &values[1]); }\n"
        "struct mixed_runtime_bits { signed int value : 5; };\n"
        "u32 mixed_bit_field_float_add(int left, u32 bits) { float_box box; struct "
        "mixed_runtime_bits value; box.bits = bits; value.value = left; return value.value += "
        "box.value; }\n";
    static const char source_wide[] =
        "u32 wide_cast_signed_float(long long value) { return float_bits((float)value); }\n"
        "u32 wide_initialize_unsigned_float(unsigned long long value) { float result = value; "
        "return float_bits(result); }\n"
        "u32 wide_cast_signed_double_high(long long value) { return double_high((double)value); }\n"
        "u32 wide_assign_unsigned_double_high(unsigned long long value) { double result; result = "
        "value; return double_high(result); }\n"
        "u32 wide_add_signed_float(long long left, u32 right) { return float_bits(left + "
        "float_from_bits(right)); }\n"
        "u32 wide_subtract_float_unsigned(u32 left, unsigned long long right) { return "
        "float_bits(float_from_bits(left) - right); }\n"
        "u32 wide_multiply_unsigned_double(unsigned long long left, u32 low, u32 high) { return "
        "double_high(left * double_from_words(low, high)); }\n"
        "u32 wide_divide_double_signed(u32 low, u32 high, long long right) { return "
        "double_high(double_from_words(low, high) / right); }\n"
        "u32 wide_equal_signed_float(long long left, u32 right) { return left == "
        "float_from_bits(right); }\n"
        "u32 wide_not_equal_float_unsigned(u32 left, unsigned long long right) { return "
        "float_from_bits(left) != right; }\n"
        "u32 wide_less_unsigned_float(unsigned long long left, u32 right) { return left < "
        "float_from_bits(right); }\n"
        "u32 wide_less_equal_double_signed(u32 low, u32 high, long long right) { return "
        "double_from_words(low, high) <= right; }\n"
        "u32 wide_greater_unsigned_double(unsigned long long left, u32 low, u32 high) { return "
        "left > double_from_words(low, high); }\n"
        "u32 wide_greater_equal_double_signed(u32 low, u32 high, long long right) { return "
        "double_from_words(low, high) >= right; }\n"
        "u32 wide_choose_signed_float(u32 condition, long long left, u32 right) { return "
        "float_bits(condition ? left : float_from_bits(right)); }\n"
        "u32 wide_choose_float_unsigned(u32 condition, u32 left, unsigned long long right) { "
        "return float_bits(condition ? float_from_bits(left) : right); }\n"
        "u32 wide_choose_unsigned_double(u32 condition, unsigned long long left, u32 low, u32 "
        "high) { return double_high(condition ? left : double_from_words(low, high)); }\n"
        "u32 wide_choose_double_signed(u32 condition, u32 low, u32 high, long long right) { return "
        "double_high(condition ? double_from_words(low, high) : right); }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_buffer_t *limited = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_expression_t *invalid_expressions = NULL;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 float_type = CTOOL_C_TYPE_NONE;
    ctool_u32 double_type = CTOOL_C_TYPE_NONE;
    ctool_u32 int_type = CTOOL_C_TYPE_NONE;
    ctool_u32 reverse_assignment = CTOOL_C_AST_NONE;
    ctool_u32 narrowing_cast = CTOOL_C_AST_NONE;
    ctool_u32 wide_assignment = CTOOL_C_AST_NONE;
    ctool_u32 mixed_compound = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    char *source = NULL;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    source = (char *)malloc(sizeof(source_prefix) + sizeof(source_suffix) +
                            sizeof(source_mixed_compounds) + sizeof(source_wide) - 3u);
    if (source == NULL) {
        goto cleanup;
    }
    (void)memcpy(source, source_prefix, sizeof(source_prefix) - 1u);
    (void)memcpy(source + sizeof(source_prefix) - 1u, source_suffix, sizeof(source_suffix) - 1u);
    (void)memcpy(source + sizeof(source_prefix) + sizeof(source_suffix) - 2u,
                 source_mixed_compounds, sizeof(source_mixed_compounds) - 1u);
    (void)memcpy(source + sizeof(source_prefix) + sizeof(source_suffix) +
                     sizeof(source_mixed_compounds) - 3u,
                 source_wide, sizeof(source_wide));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_floating_conversion_active_source_is_unchanged(job) ||
        !obj_test_parse_source_mode(job, "/floating-conversions.c", source, CTOOL_TRUE, &unit) ||
        unit.function_definition_count != 74u) {
        (void)fprintf(stderr, "floating conversion object setup failed\n");
        goto cleanup;
    }
    for (index = 0u; index < unit.graph.type_count; index++) {
        if (unit.graph.types[index].kind == CTOOL_C_TYPE_FLOAT &&
            unit.graph.types[index].qualifiers == 0u) {
            float_type = index;
        } else if (unit.graph.types[index].kind == CTOOL_C_TYPE_DOUBLE &&
                   unit.graph.types[index].qualifiers == 0u) {
            double_type = index;
        } else if (unit.graph.types[index].kind == CTOOL_C_TYPE_SIGNED_INT &&
                   unit.graph.types[index].qualifiers == 0u) {
            int_type = index;
        }
    }
    if (float_type == CTOOL_C_TYPE_NONE || double_type == CTOOL_C_TYPE_NONE ||
        int_type == CTOOL_C_TYPE_NONE || unit.expression_count == 0u ||
        sizeof(*invalid_expressions) > SIZE_MAX / (size_t)unit.expression_count) {
        goto cleanup;
    }
    invalid_expressions = (ctool_c_expression_t *)malloc((size_t)unit.expression_count *
                                                         sizeof(*invalid_expressions));
    if (invalid_expressions == NULL) {
        goto cleanup;
    }
    for (index = 0u; index < unit.expression_count; index++) {
        const ctool_c_expression_t *expression = &unit.expressions[index];
        ctool_u32 child =
            expression->child_count == 1u && expression->first_child < unit.expression_child_count
                ? unit.expression_children[expression->first_child]
                : CTOOL_C_AST_NONE;
        ctool_u32 child_type =
            child < unit.expression_count ? unit.expressions[child].type : CTOOL_C_TYPE_NONE;
        if (expression->kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION &&
            expression->conversion == CTOOL_C_CONVERSION_ASSIGNMENT &&
            expression->type == float_type && child_type == double_type) {
            reverse_assignment = index;
        } else if (expression->kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION &&
                   expression->conversion == CTOOL_C_CONVERSION_ASSIGNMENT &&
                   (expression->type == float_type || expression->type == double_type) &&
                   child_type < unit.layout.type_count &&
                   unit.layout.types[child_type].is_integer == CTOOL_TRUE &&
                   unit.layout.types[child_type].size == 8u) {
            wide_assignment = index;
        } else if (expression->kind == CTOOL_C_EXPRESSION_CAST && expression->type == float_type &&
                   child_type == double_type) {
            narrowing_cast = index;
        } else if (expression->kind == CTOOL_C_EXPRESSION_ASSIGNMENT &&
                   expression->operation == CTOOL_C_EXPRESSION_OPERATOR_ADD_ASSIGN &&
                   expression->type == int_type && expression->computation_type == float_type) {
            mixed_compound = index;
        }
    }
    if (reverse_assignment == CTOOL_C_AST_NONE || wide_assignment == CTOOL_C_AST_NONE ||
        narrowing_cast == CTOOL_C_AST_NONE || mixed_compound == CTOOL_C_AST_NONE) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[reverse_assignment].conversion = CTOOL_C_CONVERSION_FLOAT_PROMOTION;
    invalid_unit = unit;
    invalid_unit.expressions = invalid_expressions;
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
    if (!obj_test_check_status(status, CTOOL_OK, "floating conversion buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "floating conversion object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat floating conversion object") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "reverse floating promotion at object boundary")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating conversion objects are not deterministic\n");
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[wide_assignment].conversion = CTOOL_C_CONVERSION_FLOAT_PROMOTION;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "wide integer floating promotion at object boundary")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[mixed_compound].computation_type = int_type;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "mixed floating compound computation at object boundary")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[narrowing_cast].conversion = CTOOL_C_CONVERSION_ASSIGNMENT;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "malformed floating cast at object boundary") ||
        !obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                                       "limited floating conversion object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "recovered floating conversion object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating conversion recovery changed the object\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/floating-conversions.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read floating conversion object") ||
        !validate_floating_conversion_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(source);
    free(invalid_expressions);
    if (limited != NULL) {
        ctool_buffer_close(limited);
    }
    if (failure != NULL) {
        ctool_buffer_close(failure);
    }
    if (second != NULL) {
        ctool_buffer_close(second);
    }
    if (first != NULL) {
        ctool_buffer_close(first);
    }
    if (job != NULL) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("floating-conversions: ok");
        return 0;
    }
    return 1;
}

typedef struct {
    const char *name;
    const cupidc_static_long_double_arithmetic_oracle_t *oracles;
    ctool_u32 count;
    const char *section_name;
    ctool_u32 offset;
} static_long_double_arithmetic_object_array_t;

static char *make_static_long_double_arithmetic_object_source(void) {
    size_t prefix_size = sizeof(cupidc_static_long_double_arithmetic_source_prefix) - 1u;
    size_t cases_size = sizeof(cupidc_static_long_double_arithmetic_source_cases);
    char *source = (char *)malloc(prefix_size + cases_size);
    if (source != NULL) {
        (void)memcpy(source, cupidc_static_long_double_arithmetic_source_prefix, prefix_size);
        (void)memcpy(source + prefix_size, cupidc_static_long_double_arithmetic_source_cases,
                     cases_size);
    }
    return source;
}

static int validate_static_long_double_arithmetic_object(const ctool_c_translation_unit_t *unit,
                                                         const ctool_elf32_object_t *object,
                                                         ctool_bytes_t image) {
    static const char *const section_names[] = {"",        ".rodata", ".data",
                                                ".symtab", ".strtab", ".shstrtab"};
    static const static_long_double_arithmetic_object_array_t arrays[] = {
        {"static_long_double_add_subtract", cupidc_static_long_double_add_subtract_oracles,
         (ctool_u32)(sizeof(cupidc_static_long_double_add_subtract_oracles) /
                     sizeof(cupidc_static_long_double_add_subtract_oracles[0])),
         ".rodata", 0u},
        {"static_long_double_multiply_divide", cupidc_static_long_double_multiply_divide_oracles,
         (ctool_u32)(sizeof(cupidc_static_long_double_multiply_divide_oracles) /
                     sizeof(cupidc_static_long_double_multiply_divide_oracles[0])),
         ".rodata", 192u},
        {"static_long_double_rounding", cupidc_static_long_double_rounding_oracles,
         (ctool_u32)(sizeof(cupidc_static_long_double_rounding_oracles) /
                     sizeof(cupidc_static_long_double_rounding_oracles[0])),
         ".rodata", 384u},
        {"static_long_double_edges", cupidc_static_long_double_edge_oracles,
         (ctool_u32)(sizeof(cupidc_static_long_double_edge_oracles) /
                     sizeof(cupidc_static_long_double_edge_oracles[0])),
         ".rodata", 576u},
        {"static_long_double_specials", cupidc_static_long_double_special_oracles,
         (ctool_u32)(sizeof(cupidc_static_long_double_special_oracles) /
                     sizeof(cupidc_static_long_double_special_oracles[0])),
         ".data", 0u}};
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    ctool_u32 image_fingerprint = structure_text_fingerprint(image);
    ctool_u32 rodata_fingerprint =
        rodata == NULL ? 0u : structure_text_fingerprint(rodata->contents);
    ctool_u32 data_fingerprint = data == NULL ? 0u : structure_text_fingerprint(data->contents);
    ctool_u32 array_index;
    ctool_u32 section_index;

    if (image.size != 1540u || image_fingerprint != 0x8bf3a10bu || rodata == NULL ||
        rodata->size != 768u || rodata_fingerprint != 0xca7e53bcu || data == NULL ||
        data->size != 192u || data_fingerprint != 0xb2cac65fu) {
        (void)fprintf(stderr,
                      "static long-double arithmetic object locks differ: "
                      "image=%u/%08x rodata=%u/%08x data=%u/%08x sections=%u "
                      "symbols=%u relocations=%u\n",
                      (unsigned int)image.size, (unsigned int)image_fingerprint,
                      rodata == NULL ? 0u : (unsigned int)rodata->size,
                      (unsigned int)rodata_fingerprint,
                      data == NULL ? 0u : (unsigned int)data->size, (unsigned int)data_fingerprint,
                      object == NULL ? 0u : (unsigned int)object->section_count,
                      object == NULL ? 0u : (unsigned int)object->symbol_count,
                      object == NULL ? 0u : (unsigned int)object->relocation_count);
        return 0;
    }
    if (unit == NULL || object == NULL || unit->object_definition_count != 5u ||
        unit->function_definition_count != 0u || unit->initializer_count != 85u ||
        unit->initializer_element_count != 80u || object->file_type != CTOOL_ELF32_ET_REL ||
        object->entry_point != 0u || object->flags != 0u || object->program_header_count != 0u ||
        object->program_headers != NULL || object->relocation_count != 0u ||
        object->section_count != (ctool_u32)(sizeof(section_names) / sizeof(section_names[0])) ||
        object->symbol_count != 6u || object->symbol_table_section_file_index != 3u ||
        obj_test_find_section(object, ".text") != NULL ||
        obj_test_find_section(object, ".bss") != NULL ||
        obj_test_find_section(object, ".rel.rodata") != NULL ||
        obj_test_find_section(object, ".rel.data") != NULL) {
        (void)fprintf(stderr, "static long-double arithmetic object inventory differs\n");
        return 0;
    }
    for (section_index = 0u; section_index < object->section_count; section_index++) {
        if (object->sections[section_index].file_index != section_index ||
            obj_test_string_equal(object->sections[section_index].name,
                                  section_names[section_index]) == 0) {
            (void)fprintf(stderr, "static long-double arithmetic section %u differs\n",
                          (unsigned int)section_index);
            return 0;
        }
    }
    if (object->sections[0].type != 0u || object->sections[0].flags != 0u ||
        object->sections[0].alignment != 0u || object->sections[0].size != 0u ||
        object->sections[0].contents.size != 0u || rodata->type != CTOOL_ELF32_SHT_PROGBITS ||
        rodata->flags != CTOOL_ELF32_SHF_ALLOC || rodata->alignment != 4u ||
        rodata->entry_size != 0u || rodata->contents.size != rodata->size ||
        rodata->relocation_count != 0u || data->type != CTOOL_ELF32_SHT_PROGBITS ||
        data->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE) || data->alignment != 4u ||
        data->entry_size != 0u || data->contents.size != data->size ||
        data->relocation_count != 0u || object->symbols[0].binding != CTOOL_ELF32_BIND_LOCAL ||
        object->symbols[0].type != CTOOL_ELF32_SYMBOL_NOTYPE ||
        object->symbols[0].placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        object->symbols[0].section_file_index != CTOOL_ELF32_NO_SECTION ||
        object->symbols[0].value != 0u || object->symbols[0].size != 0u) {
        (void)fprintf(stderr, "static long-double arithmetic ELF metadata differs\n");
        return 0;
    }
    for (array_index = 0u; array_index < (ctool_u32)(sizeof(arrays) / sizeof(arrays[0]));
         array_index++) {
        const static_long_double_arithmetic_object_array_t *expected = &arrays[array_index];
        const ctool_elf32_section_t *section =
            obj_test_string_equal(ctool_string(expected->section_name), ".rodata") != 0 ? rodata
                                                                                        : data;
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, expected->name);
        ctool_u32 element_index;
        ctool_u32 initializer = find_file_static_initializer(unit, expected->name);
        if (initializer >= unit->initializer_count ||
            unit->initializers[initializer].kind != CTOOL_C_INITIALIZER_LIST ||
            unit->initializers[initializer].element_count != expected->count ||
            !obj_test_symbol_matches(symbol, symbol == NULL ? 0u : symbol->file_index,
                                     CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                     CTOOL_ELF32_SYMBOL_DEFINED, section->file_index,
                                     expected->offset, expected->count * 12u)) {
            (void)fprintf(stderr, "static long-double arithmetic array %s differs\n",
                          expected->name);
            return 0;
        }
        for (element_index = 0u; element_index < expected->count; element_index++) {
            const cupidc_static_long_double_arithmetic_oracle_t *oracle =
                &expected->oracles[element_index];
            if (!long_double_payload_matches(section, symbol->value + element_index * 12u,
                                             oracle->significand, oracle->high_bits)) {
                (void)fprintf(stderr, "static long-double arithmetic payload %s[%u] differs\n",
                              expected->name, (unsigned int)element_index);
                return 0;
            }
        }
    }
    return 1;
}

int run_static_long_double_arithmetic_object(const char *host_root) {
    static const char runtime_source[] =
        "long double runtime_long_double_constant(void) { return 1.0L; }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_translation_unit_t runtime_unit;
    ctool_c_initializer_t *invalid_initializers = NULL;
    ctool_c_expression_t *invalid_expressions = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *scratch = NULL;
    ctool_buffer_t *runtime = NULL;
    ctool_buffer_t *limited = NULL;
    ctool_buffer_t *exact = NULL;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_bytes_t runtime_bytes;
    ctool_bytes_t recovered_bytes;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    char *source = NULL;
    ctool_u32 root;
    ctool_u32 leaf;
    ctool_u32 expression_index;
    ctool_u32 initial_bytes;
    ctool_status_t status;
    int passed = 0;

    source = make_static_long_double_arithmetic_object_source();
    if (source == NULL ||
        !obj_test_open_arena_job(host_root, 128u * 1024u * 1024u, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/static-long-double-arithmetic.c", source, &unit) ||
        !obj_test_parse_source(job, "/runtime-long-double-constant.c", runtime_source,
                               &runtime_unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &scratch);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &runtime);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "static long-double arithmetic object buffer") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "static long-double arithmetic object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, second, "repeat static long-double arithmetic object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size == 0u || first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "static long-double arithmetic objects are not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/static-long-double-arithmetic.o");
    object_source.contents = first_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read static long-double arithmetic object") ||
        !validate_static_long_double_arithmetic_object(&unit, &object, first_bytes)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    initial_bytes = first_bytes.size < 256u ? first_bytes.size : 256u;
    status = ctool_job_open_buffer(job, initial_bytes, first_bytes.size - 1u, &limited);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, initial_bytes, first_bytes.size, &exact);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "constrained static long-double object buffer") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &unit, limited, CTOOL_ERR_LIMIT, CTOOL_C_EMIT_DIAG_LIMIT, NULL,
            "one-byte-short static long-double arithmetic object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, exact, "exact-fit static long-double arithmetic object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(exact);
    if (recovered_bytes.size != first_bytes.size ||
        memcmp(recovered_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "exact-fit static long-double arithmetic object differs\n");
        goto cleanup;
    }

    root = find_file_static_initializer(&unit, "static_long_double_add_subtract");
    leaf = find_initializer_child_at(&unit, root, 0u);
    if (leaf >= unit.initializer_count || unit.initializer_count == 0u ||
        sizeof(*invalid_initializers) > SIZE_MAX / (size_t)unit.initializer_count) {
        goto cleanup;
    }
    invalid_initializers = (ctool_c_initializer_t *)malloc((size_t)unit.initializer_count *
                                                           sizeof(*invalid_initializers));
    if (invalid_initializers == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_initializers, unit.initializers,
                 (size_t)unit.initializer_count * sizeof(*invalid_initializers));
    invalid_initializers[leaf].integer_bits = 0ull;
    invalid_initializers[leaf].floating_high_bits = 0x7fffu;
    invalid_unit = unit;
    invalid_unit.initializers = invalid_initializers;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, scratch, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "static arithmetic pseudo-special initializer object") ||
        ctool_buffer_rewind(scratch, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, scratch, "static arithmetic initializer object recovery")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(scratch);
    if (recovered_bytes.size != first_bytes.size ||
        memcmp(recovered_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        ctool_buffer_rewind(scratch, 0u) != CTOOL_OK) {
        (void)fprintf(stderr, "static arithmetic initializer object recovery differs\n");
        goto cleanup;
    }

    if (!obj_test_expect_object_success_preserves_unit(job, &runtime_unit, runtime,
                                                       "runtime long-double constant object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    runtime_bytes = ctool_buffer_view(runtime);
    expression_index = find_single_return_expression(&runtime_unit, "runtime_long_double_constant");
    if (expression_index >= runtime_unit.expression_count ||
        runtime_unit.expressions[expression_index].kind != CTOOL_C_EXPRESSION_FLOATING_CONSTANT ||
        runtime_unit.expression_count == 0u ||
        sizeof(*invalid_expressions) > SIZE_MAX / (size_t)runtime_unit.expression_count) {
        (void)fprintf(stderr, "runtime long-double instruction seam setup differs\n");
        goto cleanup;
    }
    invalid_expressions = (ctool_c_expression_t *)malloc((size_t)runtime_unit.expression_count *
                                                         sizeof(*invalid_expressions));
    if (invalid_expressions == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, runtime_unit.expressions,
                 (size_t)runtime_unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[expression_index].integer_bits = 0ull;
    invalid_expressions[expression_index].floating_high_bits = 0x7fffu;
    invalid_unit = runtime_unit;
    invalid_unit.expressions = invalid_expressions;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, scratch, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "runtime x87 pseudo-special instruction object") ||
        ctool_buffer_rewind(scratch, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &runtime_unit, scratch,
                                                       "runtime x87 instruction object recovery")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(scratch);
    if (recovered_bytes.size != runtime_bytes.size ||
        memcmp(recovered_bytes.data, runtime_bytes.data, (size_t)runtime_bytes.size) != 0) {
        (void)fprintf(stderr, "runtime x87 instruction object recovery differs\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_expressions);
    free(invalid_initializers);
    free(source);
    if (exact != NULL) {
        ctool_buffer_close(exact);
    }
    if (limited != NULL) {
        ctool_buffer_close(limited);
    }
    if (runtime != NULL) {
        ctool_buffer_close(runtime);
    }
    if (scratch != NULL) {
        ctool_buffer_close(scratch);
    }
    if (second != NULL) {
        ctool_buffer_close(second);
    }
    if (first != NULL) {
        ctool_buffer_close(first);
    }
    if (job != NULL) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("static-long-double-arithmetic: ok");
        return 0;
    }
    return 1;
}
