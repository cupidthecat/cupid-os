/**
 * @file floating_math.cc
 * @brief Check floating comparisons, arithmetic and updates.
 *
 * Compare decoded instructions and their results for ordered and unordered
 * inputs.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "floating.h"
#include "symbolic.h"

static int floating_result_stack_reserve(const ctool_x86_instruction_t *instruction) {
    return instruction != NULL && instruction->mnemonic == CTOOL_X86_MN_SUB &&
                   instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                   instruction->operands[0].as.reg.index == NARROW_ORACLE_ESP &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_IMMEDIATE &&
                   instruction->operands[1].as.value.kind == CTOOL_X86_VALUE_CONSTANT &&
                   instruction->operands[1].as.value.bits == 4u
               ? 1
               : 0;
}

static ctool_bool floating_object_is_comparison_operation(ctool_c_expression_operator_t operation) {
    return operation == CTOOL_C_EXPRESSION_OPERATOR_EQUAL ||
                   operation == CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL ||
                   operation == CTOOL_C_EXPRESSION_OPERATOR_LESS ||
                   operation == CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL ||
                   operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER ||
                   operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static int validate_floating_comparison_x86_inventory(ctool_job_t *job,
                                                      const ctool_elf32_section_t *text) {
    ctool_u32 cursor = 0u;
    ctool_u32 movss = 0u;
    ctool_u32 movsd = 0u;
    ctool_u32 fld32 = 0u;
    ctool_u32 fld64 = 0u;
    ctool_u32 fld80 = 0u;
    ctool_u32 fstp32 = 0u;
    ctool_u32 fstp64 = 0u;
    ctool_u32 fstp80 = 0u;
    ctool_u32 fstp_register = 0u;
    ctool_u32 fucomip = 0u;
    ctool_u32 ucomiss = 0u;
    ctool_u32 ucomisd = 0u;
    ctool_u32 sete = 0u;
    ctool_u32 setne = 0u;
    ctool_u32 setb = 0u;
    ctool_u32 setbe = 0u;
    ctool_u32 seta = 0u;
    ctool_u32 setae = 0u;
    ctool_u32 jp = 0u;
    ctool_u32 jmp = 0u;
    ctool_u32 ret = 0u;
    if (job == NULL || text == NULL || text->contents.data == NULL) {
        return 0;
    }
    while (cursor < text->contents.size) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + cursor, text->contents.size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_MOVSS) {
            movss++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOVSD) {
            movsd++;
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
            } else if (instruction->mnemonic == CTOOL_X86_MN_FLD &&
                       instruction->operands[0].width_bits == 80u) {
                fld80++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FSTP &&
                       instruction->operands[0].width_bits == 32u) {
                fstp32++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FSTP &&
                       instruction->operands[0].width_bits == 64u) {
                fstp64++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FSTP &&
                       instruction->operands[0].width_bits == 80u) {
                fstp80++;
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_FUCOMIP) {
            if (instruction->operand_count != 2u ||
                instruction->operands[0].kind != CTOOL_X86_OPERAND_REGISTER ||
                instruction->operands[0].as.reg.class_id != CTOOL_X86_REG_X87 ||
                instruction->operands[0].as.reg.index != 0u ||
                instruction->operands[1].kind != CTOOL_X86_OPERAND_REGISTER ||
                instruction->operands[1].as.reg.class_id != CTOOL_X86_REG_X87 ||
                instruction->operands[1].as.reg.index != 1u) {
                return 0;
            }
            fucomip++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FSTP && instruction->operand_count == 1u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_X87 &&
                   instruction->operands[0].as.reg.index == 0u) {
            fstp_register++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_UCOMISS ||
                   instruction->mnemonic == CTOOL_X86_MN_UCOMISD) {
            if (instruction->operand_count != 2u ||
                instruction->operands[0].kind != CTOOL_X86_OPERAND_REGISTER ||
                instruction->operands[0].as.reg.class_id != CTOOL_X86_REG_XMM ||
                instruction->operands[0].as.reg.index != 0u ||
                instruction->operands[1].kind != CTOOL_X86_OPERAND_REGISTER ||
                instruction->operands[1].as.reg.class_id != CTOOL_X86_REG_XMM ||
                instruction->operands[1].as.reg.index != 1u) {
                return 0;
            }
            if (instruction->mnemonic == CTOOL_X86_MN_UCOMISS) {
                ucomiss++;
            } else {
                ucomisd++;
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETE) {
            sete++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETNE) {
            setne++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETB) {
            setb++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETBE) {
            setbe++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETA) {
            seta++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETAE) {
            setae++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_JP) {
            jp++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_JMP) {
            jmp++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_RET) {
            ret++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size || movss != 12u || movsd != 24u || fld32 != 9u ||
        fld64 != 3u || fld80 != 24u || fstp32 != 0u || fstp64 != 6u || fstp80 != 6u ||
        fstp_register != 12u || fucomip != 12u || ucomiss != 6u || ucomisd != 12u || sete != 5u ||
        setne != 5u || setb != 5u || setbe != 5u || seta != 5u || setae != 5u || jp != 20u ||
        jmp != 20u || ret != 30u) {
        (void)fprintf(stderr,
                      "floating comparison x86 inventory differs: "
                      "movss=%u movsd=%u fld32=%u fld64=%u fld80=%u "
                      "fstp32=%u fstp64=%u fstp80=%u fstp-register=%u fucomip=%u "
                      "ucomiss=%u ucomisd=%u "
                      "sete=%u setne=%u setb=%u setbe=%u seta=%u setae=%u "
                      "jp=%u jmp=%u ret=%u cursor=%u/%u\n",
                      (unsigned int)movss, (unsigned int)movsd, (unsigned int)fld32,
                      (unsigned int)fld64, (unsigned int)fld80, (unsigned int)fstp32,
                      (unsigned int)fstp64, (unsigned int)fstp80, (unsigned int)fstp_register,
                      (unsigned int)fucomip, (unsigned int)ucomiss, (unsigned int)ucomisd,
                      (unsigned int)sete, (unsigned int)setne, (unsigned int)setb,
                      (unsigned int)setbe, (unsigned int)seta, (unsigned int)setae,
                      (unsigned int)jp, (unsigned int)jmp, (unsigned int)ret, (unsigned int)cursor,
                      (unsigned int)text->contents.size);
        return 0;
    }
    return 1;
}

static int validate_floating_comparison_semantics(ctool_job_t *job,
                                                  const ctool_elf32_object_t *object,
                                                  const ctool_elf32_section_t *text) {
    static const char *const float_names[] = {"float_equal",   "float_not_equal",
                                              "float_less",    "float_less_equal",
                                              "float_greater", "float_greater_equal"};
    static const char *const double_names[] = {"double_equal",   "double_not_equal",
                                               "double_less",    "double_less_equal",
                                               "double_greater", "double_greater_equal"};
    static const char *const mixed_names[] = {"mixed_equal",   "mixed_not_equal",
                                              "mixed_less",    "mixed_less_equal",
                                              "mixed_greater", "mixed_greater_equal"};

    static const struct {
        ctool_u32 left;
        ctool_u32 right;
        ctool_u32 expected[6];
    } float_cases[] = {{0x3f800000u, 0x40000000u, {0u, 1u, 1u, 1u, 0u, 0u}},
                       {0x40000000u, 0x3f800000u, {0u, 1u, 0u, 0u, 1u, 1u}},
                       {0x3f800000u, 0x3f800000u, {1u, 0u, 0u, 1u, 0u, 1u}},
                       {0x7fc00001u, 0x3f800000u, {0u, 1u, 0u, 0u, 0u, 0u}},
                       {0x3f800000u, 0x7fc00001u, {0u, 1u, 0u, 0u, 0u, 0u}},
                       {0x7f800001u, 0x3f800000u, {0u, 1u, 0u, 0u, 0u, 0u}},
                       {0x3f800000u, 0x7f800001u, {0u, 1u, 0u, 0u, 0u, 0u}},
                       {0x00000000u, 0x80000000u, {1u, 0u, 0u, 1u, 0u, 1u}},
                       {0x7f800000u, 0x3f800000u, {0u, 1u, 0u, 0u, 1u, 1u}},
                       {0xff800000u, 0x3f800000u, {0u, 1u, 1u, 1u, 0u, 0u}}};

    static const struct {
        ctool_u32 left_low;
        ctool_u32 left_high;
        ctool_u32 right_low;
        ctool_u32 right_high;
        ctool_u32 expected[6];
    } double_cases[] = {{0u, 0x3ff00000u, 0u, 0x40000000u, {0u, 1u, 1u, 1u, 0u, 0u}},
                        {0u, 0x40000000u, 0u, 0x3ff00000u, {0u, 1u, 0u, 0u, 1u, 1u}},
                        {0u, 0x3ff00000u, 0u, 0x3ff00000u, {1u, 0u, 0u, 1u, 0u, 1u}},
                        {1u, 0x7ff80000u, 0u, 0x3ff00000u, {0u, 1u, 0u, 0u, 0u, 0u}},
                        {0u, 0x3ff00000u, 1u, 0x7ff00000u, {0u, 1u, 0u, 0u, 0u, 0u}},
                        {1u, 0x7ff00000u, 0u, 0x3ff00000u, {0u, 1u, 0u, 0u, 0u, 0u}},
                        {0u, 0x3ff00000u, 1u, 0x7ff00000u, {0u, 1u, 0u, 0u, 0u, 0u}},
                        {0u, 0x00000000u, 0u, 0x80000000u, {1u, 0u, 0u, 1u, 0u, 1u}},
                        {0u, 0x7ff00000u, 0u, 0x3ff00000u, {0u, 1u, 0u, 0u, 1u, 1u}},
                        {0u, 0xfff00000u, 0u, 0x3ff00000u, {0u, 1u, 1u, 1u, 0u, 0u}}};

    static const struct {
        ctool_u32 left_float;
        ctool_u32 left_double_low;
        ctool_u32 left_double_high;
        ctool_u32 right_float;
        ctool_u32 right_double_low;
        ctool_u32 right_double_high;
        ctool_u32 expected[6];
    } mixed_cases[] = {
        {0x3f800000u, 0u, 0x3ff00000u, 0x40000000u, 0u, 0x40000000u, {0u, 1u, 1u, 1u, 0u, 0u}},
        {0x40000000u, 0u, 0x40000000u, 0x3f800000u, 0u, 0x3ff00000u, {0u, 1u, 0u, 0u, 1u, 1u}},
        {0x3f800000u, 0u, 0x3ff00000u, 0x3f800000u, 0u, 0x3ff00000u, {1u, 0u, 0u, 1u, 0u, 1u}},
        {0x7fc00001u, 1u, 0x7ff80000u, 0x3f800000u, 0u, 0x3ff00000u, {0u, 1u, 0u, 0u, 0u, 0u}},
        {0x3f800000u, 0u, 0x3ff00000u, 0x7fc00001u, 1u, 0x7ff80000u, {0u, 1u, 0u, 0u, 0u, 0u}},
        {0x7f800001u, 1u, 0x7ff00000u, 0x3f800000u, 0u, 0x3ff00000u, {0u, 1u, 0u, 0u, 0u, 0u}},
        {0x3f800000u, 0u, 0x3ff00000u, 0x7f800001u, 1u, 0x7ff00000u, {0u, 1u, 0u, 0u, 0u, 0u}},
        {0x00000000u, 0u, 0x00000000u, 0x80000000u, 0u, 0x80000000u, {1u, 0u, 0u, 1u, 0u, 1u}},
        {0x7f800000u, 0u, 0x7ff00000u, 0x3f800000u, 0u, 0x3ff00000u, {0u, 1u, 0u, 0u, 1u, 1u}},
        {0xff800000u, 0u, 0xfff00000u, 0x3f800000u, 0u, 0x3ff00000u, {0u, 1u, 1u, 1u, 0u, 0u}}};

    ctool_u32 case_index;
    ctool_u32 operation_index;
    for (case_index = 0u; case_index < (ctool_u32)(sizeof(float_cases) / sizeof(float_cases[0]));
         case_index++) {
        ctool_u32 arguments[2];
        arguments[0] = float_cases[case_index].left;
        arguments[1] = float_cases[case_index].right;
        for (operation_index = 0u; operation_index < 6u; operation_index++) {
            if (!expect_wide_oracle_low_result(job, object, text, float_names[operation_index],
                                               arguments, 2u,
                                               float_cases[case_index].expected[operation_index],
                                               float_names[operation_index])) {
                (void)fprintf(stderr, "float comparison scenario %u failed\n",
                              (unsigned int)case_index);
                return 0;
            }
        }
    }
    for (case_index = 0u; case_index < (ctool_u32)(sizeof(double_cases) / sizeof(double_cases[0]));
         case_index++) {
        ctool_u32 arguments[4];
        arguments[0] = double_cases[case_index].left_low;
        arguments[1] = double_cases[case_index].left_high;
        arguments[2] = double_cases[case_index].right_low;
        arguments[3] = double_cases[case_index].right_high;
        for (operation_index = 0u; operation_index < 6u; operation_index++) {
            if (!expect_wide_oracle_low_result(job, object, text, double_names[operation_index],
                                               arguments, 4u,
                                               double_cases[case_index].expected[operation_index],
                                               double_names[operation_index])) {
                (void)fprintf(stderr, "double comparison scenario %u failed\n",
                              (unsigned int)case_index);
                return 0;
            }
        }
    }
    for (case_index = 0u; case_index < (ctool_u32)(sizeof(mixed_cases) / sizeof(mixed_cases[0]));
         case_index++) {
        for (operation_index = 0u; operation_index < 6u; operation_index++) {
            ctool_u32 arguments[3];
            if ((operation_index & 1u) == 0u) {
                arguments[0] = mixed_cases[case_index].left_float;
                arguments[1] = mixed_cases[case_index].right_double_low;
                arguments[2] = mixed_cases[case_index].right_double_high;
            } else {
                arguments[0] = mixed_cases[case_index].left_double_low;
                arguments[1] = mixed_cases[case_index].left_double_high;
                arguments[2] = mixed_cases[case_index].right_float;
            }
            if (!expect_wide_oracle_low_result(job, object, text, mixed_names[operation_index],
                                               arguments, 3u,
                                               mixed_cases[case_index].expected[operation_index],
                                               mixed_names[operation_index])) {
                (void)fprintf(stderr, "mixed comparison scenario %u failed\n",
                              (unsigned int)case_index);
                return 0;
            }
        }
    }
    return 1;
}

static int validate_floating_comparison_object(ctool_job_t *job,
                                               const ctool_elf32_object_t *object) {
    static const char *const function_names[] = {"float_equal",         "float_not_equal",
                                                 "float_less",          "float_less_equal",
                                                 "float_greater",       "float_greater_equal",
                                                 "double_equal",        "double_not_equal",
                                                 "double_less",         "double_less_equal",
                                                 "double_greater",      "double_greater_equal",
                                                 "mixed_equal",         "mixed_not_equal",
                                                 "mixed_less",          "mixed_less_equal",
                                                 "mixed_greater",       "mixed_greater_equal",
                                                 "long_double_equal",   "long_double_not_equal",
                                                 "long_double_less",    "long_double_less_equal",
                                                 "long_double_greater", "long_double_greater_equal",
                                                 "mixed_long_equal",    "mixed_long_not_equal",
                                                 "mixed_long_less",     "mixed_long_less_equal",
                                                 "mixed_long_greater",  "mixed_long_greater_equal"};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    ctool_u32 index;
    if (job == NULL || object == NULL || text == NULL || text->contents.data == NULL ||
        text->contents.size != 2843u || structure_text_fingerprint(text->contents) != 0x9c8621f5u ||
        (bss != NULL && bss->size != 0u) || object->symbol_count != 31u ||
        object->relocation_count != 0u) {
        (void)fprintf(stderr,
                      "floating comparison object inventory differs: "
                      "text=%u fingerprint=%08x bss=%u symbols=%u relocations=%u\n",
                      text == NULL ? 0u : (unsigned int)text->contents.size,
                      text == NULL ? 0u : (unsigned int)structure_text_fingerprint(text->contents),
                      bss == NULL ? 0u : (unsigned int)bss->size,
                      object == NULL ? 0u : (unsigned int)object->symbol_count,
                      object == NULL ? 0u : (unsigned int)object->relocation_count);
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
         index++) {
        if (!wide_function_symbol_is_valid(object, text,
                                           obj_test_find_symbol(object, function_names[index]))) {
            (void)fprintf(stderr, "missing floating comparison symbol %s\n", function_names[index]);
            return 0;
        }
    }
    return validate_floating_comparison_x86_inventory(job, text) &&
                   validate_floating_comparison_semantics(job, object, text)
               ? 1
               : 0;
}

int run_floating_comparison_object(const char *host_root) {
    static const char source[] =
        "int float_equal(float left, float right) { return left == right; }\n"
        "int float_not_equal(float left, float right) { return left != right; }\n"
        "int float_less(float left, float right) { return left < right; }\n"
        "int float_less_equal(float left, float right) { return left <= right; }\n"
        "int float_greater(float left, float right) { return left > right; }\n"
        "int float_greater_equal(float left, float right) { return left >= right; }\n"
        "int double_equal(double left, double right) { return left == right; }\n"
        "int double_not_equal(double left, double right) { return left != right; }\n"
        "int double_less(double left, double right) { return left < right; }\n"
        "int double_less_equal(double left, double right) { return left <= right; }\n"
        "int double_greater(double left, double right) { return left > right; }\n"
        "int double_greater_equal(double left, double right) { return left >= right; }\n"
        "int mixed_equal(float left, double right) { return left == right; }\n"
        "int mixed_not_equal(double left, float right) { return left != right; }\n"
        "int mixed_less(float left, double right) { return left < right; }\n"
        "int mixed_less_equal(double left, float right) { return left <= right; }\n"
        "int mixed_greater(float left, double right) { return left > right; }\n"
        "int mixed_greater_equal(double left, float right) { return left >= right; }\n"
        "int long_double_equal(long double left, long double right) { return left == right; }\n"
        "int long_double_not_equal(long double left, long double right) { return left != right; }\n"
        "int long_double_less(long double left, long double right) { return left < right; }\n"
        "int long_double_less_equal(long double left, long double right) { return left <= right; "
        "}\n"
        "int long_double_greater(long double left, long double right) { return left > right; }\n"
        "int long_double_greater_equal(long double left, long double right) { return left >= "
        "right; }\n"
        "int mixed_long_equal(long double left, double right) { return left == right; }\n"
        "int mixed_long_not_equal(float left, long double right) { return left != right; }\n"
        "int mixed_long_less(long double left, double right) { return left < right; }\n"
        "int mixed_long_less_equal(float left, long double right) { return left <= right; }\n"
        "int mixed_long_greater(long double left, float right) { return left > right; }\n"
        "int mixed_long_greater_equal(double left, long double right) { return left >= right; }\n";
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
    ctool_u32 comparison = CTOOL_C_AST_NONE;
    ctool_u32 comparison_input_type = CTOOL_C_TYPE_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/floating-comparisons.c", source, CTOOL_TRUE, &unit) ||
        unit.function_definition_count != 30u || unit.expression_count == 0u ||
        sizeof(*invalid_expressions) > SIZE_MAX / (size_t)unit.expression_count) {
        (void)fprintf(stderr, "floating comparison object setup failed\n");
        goto cleanup;
    }
    invalid_expressions = (ctool_c_expression_t *)malloc((size_t)unit.expression_count *
                                                         sizeof(*invalid_expressions));
    if (invalid_expressions == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    for (index = 0u; index < unit.expression_count; index++) {
        const ctool_c_expression_t *expression = &unit.expressions[index];
        ctool_u32 left;
        if (expression->kind != CTOOL_C_EXPRESSION_BINARY ||
            floating_object_is_comparison_operation(expression->operation) == CTOOL_FALSE ||
            expression->child_count != 2u ||
            expression->first_child >= unit.expression_child_count ||
            2u > unit.expression_child_count - expression->first_child) {
            continue;
        }
        left = unit.expression_children[expression->first_child];
        if (left < unit.expression_count && unit.expressions[left].type < unit.graph.type_count &&
            unit.graph.types[unit.expressions[left].type].kind == CTOOL_C_TYPE_FLOAT) {
            comparison = index;
            comparison_input_type = unit.expressions[left].type;
            break;
        }
    }
    if (comparison == CTOOL_C_AST_NONE || comparison_input_type == CTOOL_C_TYPE_NONE) {
        (void)fprintf(stderr, "floating comparison mutation fixture differs\n");
        goto cleanup;
    }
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
    invalid_expressions[comparison].type = comparison_input_type;
    if (!obj_test_check_status(status, CTOOL_OK, "floating comparison buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "floating comparison object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat floating comparison object") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "floating comparison with a floating result")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[comparison].operation = CTOOL_C_EXPRESSION_OPERATOR_BITWISE_AND;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_IR_DIAG_UNSUPPORTED_EXPRESSION,
            "CupidC IR lowering does not yet support this expression",
            "floating comparison changed to a bitwise operation")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating comparison objects are not deterministic\n");
        goto cleanup;
    }
    if (!obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                                       "limited floating comparison object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "recovered floating comparison object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating comparison recovery changed the object\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/floating-comparisons.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read floating comparison object") ||
        !validate_floating_comparison_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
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
        (void)puts("floating-comparisons: ok");
        return 0;
    }
    return 1;
}

static int validate_floating_truth_x86(ctool_job_t *job, const ctool_elf32_section_t *text) {
    ctool_u32 counts[CTOOL_X86_MN_COUNT];
    ctool_u32 cursor = 0u;
    (void)memset(counts, 0, sizeof(counts));
    if (job == NULL || text == NULL || text->contents.data == NULL) {
        return 0;
    }
    while (cursor < text->contents.size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + cursor, text->contents.size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u || decoded.instruction.mnemonic >= CTOOL_X86_MN_COUNT) {
            return 0;
        }
        counts[decoded.instruction.mnemonic]++;
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size || counts[CTOOL_X86_MN_PXOR] != 8u ||
        counts[CTOOL_X86_MN_UCOMISS] != 4u || counts[CTOOL_X86_MN_UCOMISD] != 4u ||
        counts[CTOOL_X86_MN_FLDZ] != 3u || counts[CTOOL_X86_MN_FUCOMIP] != 3u ||
        counts[CTOOL_X86_MN_FSTP] != 3u || counts[CTOOL_X86_MN_JP] != 11u ||
        counts[CTOOL_X86_MN_SETE] != 8u || counts[CTOOL_X86_MN_SETNE] != 3u) {
        (void)fprintf(
            stderr,
            "floating truth x86 inventory differs: pxor=%u ucomi=%u/%u "
            "fldz=%u fucomip=%u fstp=%u jp=%u sete=%u setne=%u\n",
            (unsigned int)counts[CTOOL_X86_MN_PXOR], (unsigned int)counts[CTOOL_X86_MN_UCOMISS],
            (unsigned int)counts[CTOOL_X86_MN_UCOMISD], (unsigned int)counts[CTOOL_X86_MN_FLDZ],
            (unsigned int)counts[CTOOL_X86_MN_FUCOMIP], (unsigned int)counts[CTOOL_X86_MN_FSTP],
            (unsigned int)counts[CTOOL_X86_MN_JP], (unsigned int)counts[CTOOL_X86_MN_SETE],
            (unsigned int)counts[CTOOL_X86_MN_SETNE]);
        return 0;
    }
    return 1;
}

static int validate_floating_truth_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const char *const function_names[] = {"float_not",  "double_not",  "long_not",
                                                 "float_and",  "double_or",   "long_choose",
                                                 "float_bool", "double_bool", "long_bool"};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    ctool_u32 index;
    if (job == NULL || object == NULL || text == NULL || text->contents.data == NULL ||
        text->contents.size != 827u || structure_text_fingerprint(text->contents) != 0x698b0aeau ||
        (bss != NULL && bss->size != 0u) || object->symbol_count != 10u ||
        object->relocation_count != 0u) {
        (void)fprintf(stderr,
                      "floating truth object inventory differs: text=%u fingerprint=%08x "
                      "bss=%u symbols=%u relocations=%u\n",
                      text == NULL ? 0u : (unsigned int)text->contents.size,
                      text == NULL ? 0u : (unsigned int)structure_text_fingerprint(text->contents),
                      bss == NULL ? 0u : (unsigned int)bss->size,
                      object == NULL ? 0u : (unsigned int)object->symbol_count,
                      object == NULL ? 0u : (unsigned int)object->relocation_count);
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
         index++) {
        if (!wide_function_symbol_is_valid(object, text,
                                           obj_test_find_symbol(object, function_names[index]))) {
            (void)fprintf(stderr, "missing floating truth symbol %s\n", function_names[index]);
            return 0;
        }
    }
    return validate_floating_truth_x86(job, text);
}

int run_floating_truth_object(const char *host_root) {
    static const char source[] =
        "int float_not(float value) { return !value; }\n"
        "int double_not(double value) { return !value; }\n"
        "int long_not(long double value) { return !value; }\n"
        "int float_and(float left, float right) { return left && right; }\n"
        "int double_or(double left, double right) { return left || right; }\n"
        "int long_choose(long double value, int yes, int no) { return value ? yes : no; }\n"
        "_Bool float_bool(float value) { return (_Bool)value; }\n"
        "_Bool double_bool(double value) { return value; }\n"
        "void long_bool(_Bool *result, long double value) { *result = value; }\n";
    static const char atomic_source[] = "extern _Atomic float atomic_float_probe;\n"
                                        "int constant_truth(void) { return !1.0f; }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_buffer_t *limited = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_translation_unit_t atomic_unit;
    ctool_c_translation_unit_t atomic_invalid_unit;
    ctool_c_expression_t *invalid_expressions = NULL;
    ctool_c_expression_t *atomic_expressions = NULL;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 float_type = CTOOL_C_TYPE_NONE;
    ctool_u32 floating_not = CTOOL_C_AST_NONE;
    ctool_u32 atomic_float_type = CTOOL_C_TYPE_NONE;
    ctool_u32 floating_constant = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&atomic_unit, 0, sizeof(atomic_unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/floating-truth.c", source, CTOOL_TRUE, &unit) ||
        !obj_test_parse_source_mode(job, "/floating-truth-atomic.c", atomic_source, CTOOL_TRUE,
                                    &atomic_unit) ||
        unit.function_definition_count != 9u || unit.expression_count == 0u ||
        sizeof(*invalid_expressions) > SIZE_MAX / (size_t)unit.expression_count) {
        (void)fprintf(stderr, "floating truth object setup failed\n");
        goto cleanup;
    }
    for (index = 0u; index < unit.graph.type_count; index++) {
        if (unit.graph.types[index].qualifiers == 0u &&
            unit.graph.types[index].kind == CTOOL_C_TYPE_FLOAT) {
            float_type = index;
            break;
        }
    }
    for (index = 0u; index < unit.expression_count; index++) {
        const ctool_c_expression_t *expression = &unit.expressions[index];
        if (expression->kind == CTOOL_C_EXPRESSION_UNARY &&
            expression->operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_NOT &&
            expression->child_count == 1u &&
            expression->first_child < unit.expression_child_count &&
            unit.expression_children[expression->first_child] < unit.expression_count &&
            unit.expressions[unit.expression_children[expression->first_child]].type ==
                float_type) {
            floating_not = index;
            break;
        }
    }
    if (float_type == CTOOL_C_TYPE_NONE || floating_not == CTOOL_C_AST_NONE) {
        (void)fprintf(stderr, "floating truth mutation fixture differs\n");
        goto cleanup;
    }
    invalid_expressions = (ctool_c_expression_t *)malloc((size_t)unit.expression_count *
                                                         sizeof(*invalid_expressions));
    if (invalid_expressions == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[floating_not].type = float_type;
    invalid_unit = unit;
    invalid_unit.expressions = invalid_expressions;
    for (index = 0u; index < atomic_unit.binding_count; index++) {
        if (obj_test_string_equal(atomic_unit.bindings[index].name, "atomic_float_probe") != 0) {
            atomic_float_type = atomic_unit.bindings[index].type;
            break;
        }
    }
    for (index = 0u; index < atomic_unit.expression_count; index++) {
        if (atomic_unit.expressions[index].kind == CTOOL_C_EXPRESSION_FLOATING_CONSTANT) {
            floating_constant = index;
            break;
        }
    }
    if (atomic_float_type == CTOOL_C_TYPE_NONE || floating_constant == CTOOL_C_AST_NONE ||
        atomic_unit.expression_count == 0u ||
        sizeof(*atomic_expressions) > SIZE_MAX / (size_t)atomic_unit.expression_count) {
        goto cleanup;
    }
    atomic_expressions = (ctool_c_expression_t *)malloc((size_t)atomic_unit.expression_count *
                                                        sizeof(*atomic_expressions));
    if (atomic_expressions == NULL) {
        goto cleanup;
    }
    (void)memcpy(atomic_expressions, atomic_unit.expressions,
                 (size_t)atomic_unit.expression_count * sizeof(*atomic_expressions));
    atomic_expressions[floating_constant].type = atomic_float_type;
    atomic_invalid_unit = atomic_unit;
    atomic_invalid_unit.expressions = atomic_expressions;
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
    if (!obj_test_check_status(status, CTOOL_OK, "floating truth buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "floating truth object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat floating truth object") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "floating logical-not result metadata at object boundary") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &atomic_invalid_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "atomic floating truth operand at object boundary")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating truth objects are not deterministic\n");
        goto cleanup;
    }
    if (!obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                                       "limited floating truth object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "recovered floating truth object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating truth recovery changed the object\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/floating-truth.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read floating truth object") ||
        !validate_floating_truth_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(atomic_expressions);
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
        (void)puts("floating-truth: ok");
        return 0;
    }
    return 1;
}

static int validate_floating_arithmetic_x87_inventory(ctool_job_t *job,
                                                      const ctool_elf32_section_t *text) {
    ctool_u32 cursor = 0u;
    ctool_u32 fchs_count = 0u;
    ctool_u32 faddp_count = 0u;
    ctool_u32 fsubp_count = 0u;
    ctool_u32 fmulp_count = 0u;
    ctool_u32 fdivp_count = 0u;
    ctool_u32 float_result_spills = 0u;
    ctool_u32 double_result_spills = 0u;
    ctool_bool result_pending = CTOOL_FALSE;
    ctool_bool reserve_seen = CTOOL_FALSE;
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
            (void)fprintf(stderr, "floating arithmetic decode stopped at %u\n",
                          (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (result_pending == CTOOL_TRUE) {
            if (instruction->mnemonic == CTOOL_X86_MN_FSTP && instruction->operand_count == 1u &&
                instruction->operands[0].kind == CTOOL_X86_OPERAND_MEMORY &&
                ((reserve_seen == CTOOL_TRUE && instruction->operands[0].width_bits == 32u) ||
                 (reserve_seen == CTOOL_FALSE && instruction->operands[0].width_bits == 64u))) {
                if (reserve_seen == CTOOL_TRUE) {
                    float_result_spills++;
                } else {
                    double_result_spills++;
                }
                result_pending = CTOOL_FALSE;
                reserve_seen = CTOOL_FALSE;
                cursor += decoded.consumed;
                continue;
            }
            if (reserve_seen == CTOOL_FALSE && floating_result_stack_reserve(instruction)) {
                reserve_seen = CTOOL_TRUE;
                cursor += decoded.consumed;
                continue;
            }
            (void)fprintf(stderr, "floating result was not spilled immediately at %u\n",
                          (unsigned int)cursor);
            return 0;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_FCHS) {
            if (instruction->operand_count != 0u) {
                return 0;
            }
            fchs_count++;
            result_pending = CTOOL_TRUE;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FADDP ||
                   instruction->mnemonic == CTOOL_X86_MN_FSUBP ||
                   instruction->mnemonic == CTOOL_X86_MN_FMULP ||
                   instruction->mnemonic == CTOOL_X86_MN_FDIVP) {
            if (instruction->operand_count != 1u ||
                instruction->operands[0].kind != CTOOL_X86_OPERAND_REGISTER ||
                instruction->operands[0].as.reg.class_id != CTOOL_X86_REG_X87 ||
                instruction->operands[0].as.reg.index != 1u) {
                (void)fprintf(stderr, "floating pop arithmetic does not target ST1\n");
                return 0;
            }
            if (instruction->mnemonic == CTOOL_X86_MN_FADDP) {
                faddp_count++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FSUBP) {
                fsubp_count++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FMULP) {
                fmulp_count++;
            } else {
                fdivp_count++;
            }
            result_pending = CTOOL_TRUE;
        }
        cursor += decoded.consumed;
    }
    if (result_pending == CTOOL_TRUE || fchs_count != 2u || faddp_count != 6u ||
        fsubp_count != 4u || fmulp_count != 4u || fdivp_count != 3u || float_result_spills != 9u ||
        double_result_spills != 10u) {
        (void)fprintf(stderr,
                      "floating arithmetic x87 inventory: chs=%u add=%u sub=%u "
                      "mul=%u div=%u spills=%u/%u\n",
                      (unsigned int)fchs_count, (unsigned int)faddp_count,
                      (unsigned int)fsubp_count, (unsigned int)fmulp_count,
                      (unsigned int)fdivp_count, (unsigned int)float_result_spills,
                      (unsigned int)double_result_spills);
        return 0;
    }
    return 1;
}

static int validate_double_snapshot_offsets(ctool_job_t *job, const ctool_elf32_object_t *object,
                                            const ctool_elf32_section_t *text,
                                            const char *symbol_name, ctool_u32 expected_count) {
    const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, symbol_name);
    ctool_i32 offsets[8];
    ctool_u32 offset_count = 0u;
    ctool_u32 cursor = 0u;
    if (!wide_function_symbol_is_valid(object, text, symbol) ||
        expected_count > (ctool_u32)(sizeof(offsets) / sizeof(offsets[0]))) {
        return 0;
    }
    while (cursor < symbol->size) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_status_t status;
        ctool_u32 previous;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(
            job, CTOOL_X86_MODE_32,
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor), 0u,
            &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_FSTP && instruction->operand_count == 1u &&
            instruction->operands[0].kind == CTOOL_X86_OPERAND_MEMORY &&
            instruction->operands[0].width_bits == 64u &&
            instruction->operands[0].as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
            instruction->operands[0].as.memory.base.index == NARROW_ORACLE_EBP &&
            instruction->operands[0].as.memory.displacement.kind == CTOOL_X86_VALUE_CONSTANT &&
            (ctool_i32)instruction->operands[0].as.memory.displacement.bits < 0) {
            ctool_i32 offset = (ctool_i32)instruction->operands[0].as.memory.displacement.bits;
            if (offset_count >= (ctool_u32)(sizeof(offsets) / sizeof(offsets[0]))) {
                return 0;
            }
            for (previous = 0u; previous < offset_count; previous++) {
                if (offsets[previous] == offset) {
                    (void)fprintf(stderr, "%s reuses a double snapshot offset\n", symbol_name);
                    return 0;
                }
            }
            offsets[offset_count++] = offset;
        }
        cursor += decoded.consumed;
    }
    if (offset_count != expected_count) {
        (void)fprintf(stderr, "%s has %u double snapshots, expected %u\n", symbol_name,
                      (unsigned int)offset_count, (unsigned int)expected_count);
        return 0;
    }
    return 1;
}

static int validate_floating_arithmetic_object(ctool_job_t *job,
                                               const ctool_elf32_object_t *object) {
    static const char *function_names[] = {"float_bits",
                                           "double_bits",
                                           "float_identity",
                                           "double_identity",
                                           "float_positive_bits",
                                           "float_negative_bits",
                                           "float_add_bits",
                                           "float_subtract_bits",
                                           "float_multiply_bits",
                                           "float_divide_bits",
                                           "float_nested_bits",
                                           "float_call_add_bits",
                                           "float_positive_call_bits",
                                           "float_divide_is_nan",
                                           "double_positive_bits",
                                           "double_negative_bits",
                                           "double_add_bits",
                                           "double_subtract_bits",
                                           "double_multiply_bits",
                                           "double_divide_bits",
                                           "double_nested_bits",
                                           "double_call_add_bits",
                                           "double_positive_call_bits",
                                           "double_divide_is_nan"};
    static const floating_arithmetic_case_t float_cases[] = {
        {"float_positive_bits",
         {0x80000000u},
         1u,
         0x80000000u,
         "float unary plus preserves negative zero"},
        {"float_negative_bits",
         {0x00000000u},
         1u,
         0x80000000u,
         "float unary minus produces negative zero"},
        {"float_negative_bits",
         {0x80000000u},
         1u,
         0x00000000u,
         "float unary minus flips negative zero"},
        {"float_positive_call_bits",
         {0x80000000u},
         1u,
         0x80000000u,
         "float unary plus preserves a call result"},
        {"float_add_bits", {0x3f800000u, 0x40000000u}, 2u, 0x40400000u, "float addition"},
        {"float_add_bits",
         {0x80000000u, 0x80000000u},
         2u,
         0x80000000u,
         "float signed-zero addition"},
        {"float_add_bits", {0x3f800000u, 0x7f800000u}, 2u, 0x7f800000u, "float infinity addition"},
        {"float_subtract_bits",
         {0x40a00000u, 0x40000000u},
         2u,
         0x40400000u,
         "float left-minus-right order"},
        {"float_subtract_bits",
         {0x3f800000u, 0x7f800000u},
         2u,
         0xff800000u,
         "float infinity subtraction"},
        {"float_subtract_bits",
         {0x80000000u, 0x00000000u},
         2u,
         0x80000000u,
         "float signed-zero subtraction"},
        {"float_multiply_bits",
         {0x40400000u, 0x40000000u},
         2u,
         0x40c00000u,
         "float multiplication"},
        {"float_multiply_bits",
         {0xc0000000u, 0x7f800000u},
         2u,
         0xff800000u,
         "float infinity multiplication"},
        {"float_multiply_bits",
         {0x80000000u, 0xc0000000u},
         2u,
         0x00000000u,
         "float signed-zero multiplication"},
        {"float_divide_bits",
         {0x40c00000u, 0x40000000u},
         2u,
         0x40400000u,
         "float left-divided-by-right order"},
        {"float_divide_bits",
         {0x7f800000u, 0xc0000000u},
         2u,
         0xff800000u,
         "float infinity division"},
        {"float_divide_bits",
         {0x80000000u, 0xc0000000u},
         2u,
         0x00000000u,
         "float signed-zero division"},
        {"float_divide_bits",
         {0x3f800000u, 0x00000000u},
         2u,
         0x7f800000u,
         "float division by zero"},
        {"float_divide_is_nan",
         {0x7f800000u, 0x7f800000u},
         2u,
         1u,
         "float invalid division produces NaN"},
        {"float_nested_bits",
         {0x40800000u, 0x40000000u, 0x3f800000u},
         3u,
         0x41900000u,
         "float nested operands stay intact"},
        {"float_call_add_bits",
         {0x3fc00000u, 0x40200000u},
         2u,
         0x40800000u,
         "float call-produced operands stay intact"}};
    static const floating_arithmetic_case_t double_cases[] = {
        {"double_positive_bits",
         {0u, 0x80000000u},
         2u,
         0x80000000u,
         "double unary plus preserves negative zero"},
        {"double_negative_bits",
         {0u, 0u},
         2u,
         0x80000000u,
         "double unary minus produces negative zero"},
        {"double_negative_bits",
         {0u, 0x80000000u},
         2u,
         0u,
         "double unary minus flips negative zero"},
        {"double_positive_call_bits",
         {0u, 0x80000000u},
         2u,
         0x80000000u,
         "double unary plus preserves a call result"},
        {"double_add_bits",
         {1u, 0x3ff00000u, 0u, 0u},
         4u,
         0x3ff00001u,
         "double addition preserves low mantissa bits"},
        {"double_add_bits",
         {0u, 0x80000000u, 0u, 0x80000000u},
         4u,
         0x80000000u,
         "double signed-zero addition"},
        {"double_add_bits",
         {0u, 0x3ff00000u, 0u, 0x7ff00000u},
         4u,
         0x7ff00000u,
         "double infinity addition"},
        {"double_subtract_bits",
         {0u, 0x40140000u, 0u, 0x40000000u},
         4u,
         0x40080000u,
         "double left-minus-right order"},
        {"double_subtract_bits",
         {0u, 0x3ff00000u, 0u, 0x7ff00000u},
         4u,
         0xfff00000u,
         "double infinity subtraction"},
        {"double_subtract_bits",
         {0u, 0x80000000u, 0u, 0u},
         4u,
         0x80000000u,
         "double signed-zero subtraction"},
        {"double_multiply_bits",
         {0u, 0x40080000u, 0u, 0x40000000u},
         4u,
         0x40180000u,
         "double multiplication"},
        {"double_multiply_bits",
         {0u, 0xc0000000u, 0u, 0x7ff00000u},
         4u,
         0xfff00000u,
         "double infinity multiplication"},
        {"double_multiply_bits",
         {0u, 0x80000000u, 0u, 0xc0000000u},
         4u,
         0u,
         "double signed-zero multiplication"},
        {"double_divide_bits",
         {0u, 0x40180000u, 0u, 0x40000000u},
         4u,
         0x40080000u,
         "double left-divided-by-right order"},
        {"double_divide_bits",
         {0u, 0x7ff00000u, 0u, 0xc0000000u},
         4u,
         0xfff00000u,
         "double infinity division"},
        {"double_divide_bits",
         {0u, 0x80000000u, 0u, 0xc0000000u},
         4u,
         0u,
         "double signed-zero division"},
        {"double_divide_bits",
         {0u, 0x3ff00000u, 0u, 0u},
         4u,
         0x7ff00000u,
         "double division by zero"},
        {"double_divide_is_nan",
         {0u, 0x7ff00000u, 0u, 0x7ff00000u},
         4u,
         1u,
         "double invalid division produces NaN"},
        {"double_nested_bits",
         {0u, 0x40100000u, 0u, 0x40000000u, 0u, 0x3ff00000u},
         6u,
         0x40320000u,
         "double nested operands stay intact"},
        {"double_call_add_bits",
         {0u, 0x3ff80000u, 0u, 0x40040000u},
         4u,
         0x40100000u,
         "double call-produced operands stay intact"}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    ctool_u32 index;
    if (job == NULL || object == NULL || text == NULL || text->contents.data == NULL ||
        text->contents.size != 2594u || structure_text_fingerprint(text->contents) != 0x3e2333b3u ||
        (bss != NULL && bss->size != 0u) || object->symbol_count != 25u ||
        object->relocation_count != 25u) {
        (void)fprintf(stderr,
                      "floating arithmetic inventory: text=%u fingerprint=%08x "
                      "bss=%u symbols=%u relocations=%u\n",
                      text == NULL ? 0u : (unsigned int)text->contents.size,
                      text == NULL ? 0u : (unsigned int)structure_text_fingerprint(text->contents),
                      bss == NULL ? 0u : (unsigned int)bss->size,
                      object == NULL ? 0u : (unsigned int)object->symbol_count,
                      object == NULL ? 0u : (unsigned int)object->relocation_count);
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
         index++) {
        if (!wide_function_symbol_is_valid(object, text,
                                           obj_test_find_symbol(object, function_names[index]))) {
            (void)fprintf(stderr, "missing floating arithmetic symbol %s\n", function_names[index]);
            return 0;
        }
    }
    if (!validate_floating_arithmetic_x87_inventory(job, text) ||
        !validate_double_snapshot_offsets(job, object, text, "double_nested_bits", 3u) ||
        !validate_double_snapshot_offsets(job, object, text, "double_call_add_bits", 3u) ||
        !validate_double_snapshot_offsets(job, object, text, "double_positive_call_bits", 1u)) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(float_cases) / sizeof(float_cases[0])); index++) {
        if (!expect_wide_oracle_low_result(
                job, object, text, float_cases[index].symbol_name, float_cases[index].arguments,
                float_cases[index].argument_count, float_cases[index].expected,
                float_cases[index].context)) {
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(double_cases) / sizeof(double_cases[0])); index++) {
        if (!expect_wide_oracle_low_result(
                job, object, text, double_cases[index].symbol_name, double_cases[index].arguments,
                double_cases[index].argument_count, double_cases[index].expected,
                double_cases[index].context)) {
            return 0;
        }
    }
    return 1;
}

int run_floating_arithmetic_object(const char *host_root) {
    static const char source[] =
        "typedef unsigned int u32;\n"
        "typedef union { float value; u32 bits; } float_box;\n"
        "typedef union {\n"
        "  double value;\n"
        "  struct { u32 low; u32 high; } words;\n"
        "} double_box;\n"
        "u32 float_bits(float value) {\n"
        "  float_box box;\n"
        "  box.value = value;\n"
        "  return box.bits;\n"
        "}\n"
        "u32 double_bits(double value) {\n"
        "  double_box box;\n"
        "  box.value = value;\n"
        "  return box.words.low ^ box.words.high;\n"
        "}\n"
        "float float_identity(float value) { return value; }\n"
        "double double_identity(double value) { return value; }\n"
        "u32 float_positive_bits(float value) { return float_bits(+value); }\n"
        "u32 float_negative_bits(float value) { return float_bits(-value); }\n"
        "u32 float_add_bits(float left, float right) {\n"
        "  return float_bits(left + right);\n"
        "}\n"
        "u32 float_subtract_bits(float left, float right) {\n"
        "  return float_bits(left - right);\n"
        "}\n"
        "u32 float_multiply_bits(float left, float right) {\n"
        "  return float_bits(left * right);\n"
        "}\n"
        "u32 float_divide_bits(float left, float right) {\n"
        "  return float_bits(left / right);\n"
        "}\n"
        "u32 float_nested_bits(float left, float right, float third) {\n"
        "  return float_bits((left + right) * (left - third));\n"
        "}\n"
        "u32 float_call_add_bits(float left, float right) {\n"
        "  return float_bits(float_identity(left) + float_identity(right));\n"
        "}\n"
        "u32 float_positive_call_bits(float value) {\n"
        "  return float_bits(+float_identity(value));\n"
        "}\n"
        "u32 float_divide_is_nan(float left, float right) {\n"
        "  u32 bits = float_divide_bits(left, right);\n"
        "  return (bits & 0x7f800000u) == 0x7f800000u &&\n"
        "         (bits & 0x007fffffu) != 0u;\n"
        "}\n"
        "u32 double_positive_bits(double value) { return double_bits(+value); }\n"
        "u32 double_negative_bits(double value) { return double_bits(-value); }\n"
        "u32 double_add_bits(double left, double right) {\n"
        "  return double_bits(left + right);\n"
        "}\n"
        "u32 double_subtract_bits(double left, double right) {\n"
        "  return double_bits(left - right);\n"
        "}\n"
        "u32 double_multiply_bits(double left, double right) {\n"
        "  return double_bits(left * right);\n"
        "}\n"
        "u32 double_divide_bits(double left, double right) {\n"
        "  return double_bits(left / right);\n"
        "}\n"
        "u32 double_nested_bits(double left, double right, double third) {\n"
        "  return double_bits((left + right) * (left - third));\n"
        "}\n"
        "u32 double_call_add_bits(double left, double right) {\n"
        "  return double_bits(double_identity(left) + double_identity(right));\n"
        "}\n"
        "u32 double_positive_call_bits(double value) {\n"
        "  return double_bits(+double_identity(value));\n"
        "}\n"
        "u32 double_divide_is_nan(double left, double right) {\n"
        "  double_box box;\n"
        "  box.value = left / right;\n"
        "  return (box.words.high & 0x7ff00000u) == 0x7ff00000u &&\n"
        "         ((box.words.high & 0x000fffffu) != 0u ||\n"
        "          box.words.low != 0u);\n"
        "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *failure = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_expression_t *invalid_expressions = NULL;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 floating_binary = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_floating_arithmetic_active_source_is_unchanged(job) ||
        !obj_test_parse_source_mode(job, "/floating-arithmetic.c", source, CTOOL_TRUE, &unit) ||
        unit.function_definition_count != 24u) {
        (void)fprintf(stderr, "floating arithmetic object setup failed\n");
        goto cleanup;
    }
    if (unit.expression_count == 0u ||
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
    for (index = 0u; index < unit.expression_count; index++) {
        const ctool_c_expression_t *expression = &unit.expressions[index];
        if (expression->kind == CTOOL_C_EXPRESSION_BINARY &&
            expression->operation == CTOOL_C_EXPRESSION_OPERATOR_ADD &&
            expression->type < unit.graph.type_count &&
            unit.graph.types[expression->type].kind == CTOOL_C_TYPE_FLOAT) {
            floating_binary = index;
            break;
        }
    }
    if (floating_binary == CTOOL_C_AST_NONE) {
        (void)fprintf(stderr, "floating arithmetic mutation fixture differs\n");
        goto cleanup;
    }
    invalid_unit = unit;
    invalid_unit.expressions = invalid_expressions;
    invalid_expressions[floating_binary].operation = CTOOL_C_EXPRESSION_OPERATOR_REMAINDER;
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
    if (!obj_test_check_status(status, CTOOL_OK, "floating arithmetic buffer") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "floating arithmetic object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat floating arithmetic object") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_IR_DIAG_UNSUPPORTED_EXPRESSION,
            "CupidC IR lowering does not yet support this expression",
            "floating remainder mutation at object boundary")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating arithmetic objects are not deterministic\n");
        goto cleanup;
    }
    if (!obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                                       "limited floating arithmetic object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "recovered floating arithmetic object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating arithmetic recovery changed the object\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/floating-arithmetic.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read floating arithmetic object") ||
        !validate_floating_arithmetic_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_expressions);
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
        (void)puts("floating-arithmetic: ok");
        return 0;
    }
    return 1;
}

int run_floating_update_object(const char *host_root) {
    static const char source[] =
        "typedef unsigned int u32;\n"
        "typedef union { float value; u32 bits; } float_box;\n"
        "typedef union { double value; struct { u32 low; u32 high; } words; } double_box;\n"
        "typedef struct { float member; double values[2]; } update_record;\n"
        "static float file_float;\n"
        "static double file_double;\n"
        "static update_record file_record;\n"
        "static u32 designator_calls;\n"
        "float float_from_bits(u32 bits) { float_box box; box.bits = bits; return box.value; }\n"
        "u32 float_bits(float value) { float_box box; box.value = value; return box.bits; }\n"
        "double double_from_words(u32 low, u32 high) { double_box box; box.words.low = low; "
        "box.words.high = high; return box.value; }\n"
        "u32 double_low(double value) { double_box box; box.value = value; return box.words.low; "
        "}\n"
        "u32 double_high(double value) { double_box box; box.value = value; return box.words.high; "
        "}\n"
        "static float *next_member(void) { designator_calls++; return &file_record.member; }\n"
        "u32 prefix_float(u32 bits) { float value = float_from_bits(bits); return "
        "float_bits(++value); }\n"
        "u32 postfix_float(u32 bits) { float value = float_from_bits(bits); return "
        "float_bits(value--); }\n"
        "u32 postfix_float_stored(u32 bits) { float value = float_from_bits(bits); value--; return "
        "float_bits(value); }\n"
        "u32 prefix_double_high(u32 low, u32 high) { double value = double_from_words(low, high); "
        "return double_high(--value); }\n"
        "u32 postfix_double_low(u32 low, u32 high) { double value = double_from_words(low, high); "
        "return double_low(value++); }\n"
        "u32 postfix_double_high(u32 low, u32 high) { double value = double_from_words(low, high); "
        "return double_high(value++); }\n"
        "u32 file_float_stored(u32 bits) { file_float = float_from_bits(bits); file_float++; "
        "return float_bits(file_float); }\n"
        "u32 file_double_high(u32 low, u32 high) { file_double = double_from_words(low, high); "
        "return double_high(--file_double); }\n"
        "u32 member_float(u32 bits) { file_record.member = float_from_bits(bits); return "
        "float_bits(++file_record.member); }\n"
        "u32 indexed_double_high(u32 low, u32 high) { file_record.values[1] = "
        "double_from_words(low, high); file_record.values[1]--; return "
        "double_high(file_record.values[1]); }\n"
        "u32 update_once(u32 bits) { u32 old; file_record.member = float_from_bits(bits); "
        "designator_calls = 0; old = float_bits((*next_member())++); return old ^ "
        "float_bits(file_record.member) ^ designator_calls; }\n";
    static const ctool_u32 prefix_arguments[] = {0x3fa00000u};
    static const ctool_u32 negative_zero_arguments[] = {0x80000000u};
    static const ctool_u32 narrow_nan_arguments[] = {0x7fc12345u};
    static const ctool_u32 postfix_arguments[] = {0u, 0x40120000u};
    static const ctool_u32 wide_nan_arguments[] = {0x89abcdefu, 0x7ff81234u};
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_c_translation_unit_t unit;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    const ctool_elf32_section_t *text;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/floating-updates.c", source, CTOOL_TRUE, &unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "floating update buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "floating update object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat floating update object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating update objects differ\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/floating-updates.o");
    object_source.contents = first_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    text = status == CTOOL_OK ? obj_test_find_section(&object, ".text") : NULL;
    if (!obj_test_check_status(status, CTOOL_OK, "read floating update object") || text == NULL ||
        text->contents.data == NULL ||
        !wide_function_symbol_is_valid(&object, text,
                                       obj_test_find_symbol(&object, "prefix_float")) ||
        !wide_function_symbol_is_valid(&object, text,
                                       obj_test_find_symbol(&object, "postfix_double_high")) ||
        !expect_wide_oracle_low_result(job, &object, text, "prefix_float", prefix_arguments, 1u,
                                       0x40100000u, "float prefix increment") ||
        !expect_wide_oracle_low_result(job, &object, text, "postfix_float", prefix_arguments, 1u,
                                       0x3fa00000u, "float postfix decrement result") ||
        !expect_wide_oracle_low_result(job, &object, text, "postfix_float_stored", prefix_arguments,
                                       1u, 0x3e800000u, "float postfix decrement store") ||
        !expect_wide_oracle_low_result(job, &object, text, "postfix_float", negative_zero_arguments,
                                       1u, 0x80000000u, "float postfix keeps negative zero") ||
        !expect_wide_oracle_low_result(job, &object, text, "postfix_float", narrow_nan_arguments,
                                       1u, 0x7fc12345u, "float postfix keeps the NaN payload") ||
        !expect_wide_oracle_low_result(job, &object, text, "prefix_double_high", postfix_arguments,
                                       2u, 0x400c0000u, "double prefix decrement") ||
        !expect_wide_oracle_low_result(job, &object, text, "postfix_double_high", postfix_arguments,
                                       2u, 0x40120000u, "double postfix increment result") ||
        !expect_wide_oracle_low_result(job, &object, text, "postfix_double_low", wide_nan_arguments,
                                       2u, 0x89abcdefu,
                                       "double postfix keeps the low NaN payload") ||
        !expect_wide_oracle_low_result(job, &object, text, "postfix_double_high",
                                       wide_nan_arguments, 2u, 0x7ff81234u,
                                       "double postfix keeps the high NaN payload") ||
        !expect_wide_oracle_low_result(job, &object, text, "file_float_stored", prefix_arguments,
                                       1u, 0x40100000u, "file float update") ||
        !expect_wide_oracle_low_result(job, &object, text, "file_double_high", postfix_arguments,
                                       2u, 0x400c0000u, "file double update") ||
        !expect_wide_oracle_low_result(job, &object, text, "member_float", prefix_arguments, 1u,
                                       0x40100000u, "floating member update") ||
        !expect_wide_oracle_low_result(job, &object, text, "indexed_double_high", postfix_arguments,
                                       2u, 0x400c0000u, "floating indexed update") ||
        !expect_wide_oracle_low_result(job, &object, text, "update_once", prefix_arguments, 1u,
                                       0x7fb00001u, "floating update evaluates its lvalue once")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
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
        (void)puts("floating-updates: ok");
        return 0;
    }
    return 1;
}
