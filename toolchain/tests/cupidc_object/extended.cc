/**
 * @file extended.cc
 * @brief Check long double calls, initializer payloads and static layout.
 *
 * Read symbol bytes and initializer records to check precision and padding.
 */

#include "contract.h"
#include "machine.h"
#include "floating.h"
#include "symbolic.h"
#include "tests/cupidc_static_long_double_control_fixture.h"
#include "tests/cupidc_static_long_double_integer_fixture.h"

int validate_long_double_local_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "long_double_local");
    ctool_u32 cursor = 0u;
    ctool_u32 fld32 = 0u;
    ctool_u32 fld64 = 0u;
    ctool_u32 fld80 = 0u;
    ctool_u32 fstp64 = 0u;
    ctool_u32 fstp80 = 0u;
    ctool_u32 fchs = 0u;
    ctool_u32 faddp = 0u;
    ctool_u32 fsubp = 0u;
    ctool_u32 fmulp = 0u;
    ctool_u32 fdivp = 0u;
    ctool_u32 fingerprint;
    if (job == NULL || object == NULL || !wide_function_symbol_is_valid(object, text, function)) {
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
            (void)fprintf(stderr, "long-double-locals: decode failed at %u\n",
                          (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if ((instruction->mnemonic == CTOOL_X86_MN_FLD ||
             instruction->mnemonic == CTOOL_X86_MN_FSTP) &&
            instruction->operand_count == 1u &&
            instruction->operands[0].kind == CTOOL_X86_OPERAND_MEMORY) {
            ctool_u16 width = instruction->operands[0].width_bits;
            if (instruction->mnemonic == CTOOL_X86_MN_FLD && width == 32u) {
                fld32++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FLD && width == 64u) {
                fld64++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FLD && width == 80u) {
                fld80++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FSTP && width == 64u) {
                fstp64++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_FSTP && width == 80u) {
                fstp80++;
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_FCHS) {
            fchs++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FADDP) {
            faddp++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FSUBP) {
            fsubp++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FMULP) {
            fmulp++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FDIVP) {
            fdivp++;
        }
        cursor += decoded.consumed;
    }
    fingerprint = structure_text_fingerprint(
        ctool_bytes(text->contents.data + function->value, function->size));
    if (cursor != function->size || function->size != 826u || fingerprint != 0xce22fc33u ||
        fld32 != 1u || fld64 != 2u || fld80 != 10u || fstp64 != 1u || fstp80 != 7u || fchs != 1u ||
        faddp != 1u || fsubp != 1u || fmulp != 1u || fdivp != 1u) {
        (void)fprintf(stderr,
                      "long-double-locals: x87 inventory differs: "
                      "loads=%u/%u/%u stores=%u/%u unary=%u "
                      "binary=%u/%u/%u/%u "
                      "size=%u fingerprint=%08x\n",
                      (unsigned int)fld32, (unsigned int)fld64, (unsigned int)fld80,
                      (unsigned int)fstp64, (unsigned int)fstp80, (unsigned int)fchs,
                      (unsigned int)faddp, (unsigned int)fsubp, (unsigned int)fmulp,
                      (unsigned int)fdivp, (unsigned int)function->size, (unsigned int)fingerprint);
        return 0;
    }
    return 1;
}

typedef enum {
    INTEGER_LONG_DOUBLE_USUAL_ARITHMETIC = 0,
    INTEGER_LONG_DOUBLE_USUAL_COMPARISON,
    INTEGER_LONG_DOUBLE_USUAL_CONDITIONAL
} integer_long_double_usual_object_kind_t;

typedef struct {
    const char *name;
    integer_long_double_usual_object_kind_t kind;
    ctool_x86_mnemonic_t operation;
    ctool_u32 size;
    ctool_u32 fingerprint;
} integer_long_double_usual_object_case_t;

int validate_integer_long_double_usual_object(ctool_job_t *job,
                                              const ctool_elf32_object_t *object) {
    static const integer_long_double_usual_object_case_t cases[] = {
        {"usual_schar_add", INTEGER_LONG_DOUBLE_USUAL_ARITHMETIC, CTOOL_X86_MN_FADDP, 124u,
         0xa3a83763u},
        {"usual_ushort_sub", INTEGER_LONG_DOUBLE_USUAL_ARITHMETIC, CTOOL_X86_MN_FSUBP, 123u,
         0x3d98ba5bu},
        {"usual_int_mul", INTEGER_LONG_DOUBLE_USUAL_ARITHMETIC, CTOOL_X86_MN_FMULP, 119u,
         0x1636b260u},
        {"usual_uwide_div", INTEGER_LONG_DOUBLE_USUAL_ARITHMETIC, CTOOL_X86_MN_FDIVP, 215u,
         0xaa097c47u},
        {"usual_uchar_equal", INTEGER_LONG_DOUBLE_USUAL_COMPARISON, CTOOL_X86_MN_FUCOMIP, 128u,
         0x64c50fcbu},
        {"usual_long_short_less", INTEGER_LONG_DOUBLE_USUAL_COMPARISON, CTOOL_X86_MN_FUCOMIP, 129u,
         0x4c5d99f7u},
        {"usual_uint_greater", INTEGER_LONG_DOUBLE_USUAL_COMPARISON, CTOOL_X86_MN_FUCOMIP, 107u,
         0x3da1db43u},
        {"usual_long_wide_not_equal", INTEGER_LONG_DOUBLE_USUAL_COMPARISON, CTOOL_X86_MN_FUCOMIP,
         152u, 0x2784952eu},
        {"usual_choose_schar", INTEGER_LONG_DOUBLE_USUAL_CONDITIONAL, CTOOL_X86_MN_INVALID, 104u,
         0x3a935954u},
        {"usual_choose_uint", INTEGER_LONG_DOUBLE_USUAL_CONDITIONAL, CTOOL_X86_MN_INVALID, 98u,
         0xa37f235cu},
        {"usual_choose_wide", INTEGER_LONG_DOUBLE_USUAL_CONDITIONAL, CTOOL_X86_MN_INVALID, 127u,
         0x85047ff3u},
        {"usual_choose_uwide", INTEGER_LONG_DOUBLE_USUAL_CONDITIONAL, CTOOL_X86_MN_INVALID, 195u,
         0x3844c0f1u},
        {"usual_bool_add", INTEGER_LONG_DOUBLE_USUAL_ARITHMETIC, CTOOL_X86_MN_FADDP, 123u,
         0x9de56a2cu},
        {"usual_char_sub", INTEGER_LONG_DOUBLE_USUAL_ARITHMETIC, CTOOL_X86_MN_FSUBP, 124u,
         0xb4e2fea7u},
        {"usual_long_mul", INTEGER_LONG_DOUBLE_USUAL_ARITHMETIC, CTOOL_X86_MN_FMULP, 119u,
         0x1636b260u},
        {"usual_ulong_div", INTEGER_LONG_DOUBLE_USUAL_ARITHMETIC, CTOOL_X86_MN_FDIVP, 118u,
         0xbba5f1f5u},
        {"usual_enum_equal", INTEGER_LONG_DOUBLE_USUAL_COMPARISON, CTOOL_X86_MN_FUCOMIP, 124u,
         0x7efbdbb3u}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 index;
    int valid = 1;
    if (job == NULL || object == NULL || text == NULL || text->contents.data == NULL) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cases) / sizeof(cases[0])); index++) {
        const integer_long_double_usual_object_case_t *test_case = &cases[index];
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, test_case->name);
        ctool_u32 cursor = 0u;
        ctool_u32 fild64 = 0u;
        ctool_u32 fld80 = 0u;
        ctool_u32 fstp80 = 0u;
        ctool_u32 operations = 0u;
        ctool_u32 branches = 0u;
        ctool_u32 fingerprint;
        if (!wide_function_symbol_is_valid(object, text, function)) {
            (void)fprintf(stderr, "%s: function symbol differs\n", test_case->name);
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
                (void)fprintf(stderr, "%s: decode failed at %u\n", test_case->name,
                              (unsigned int)cursor);
                return 0;
            }
            instruction = &decoded.instruction;
            if (instruction->mnemonic == CTOOL_X86_MN_FILD) {
                if (instruction->operand_count != 1u ||
                    instruction->operands[0].kind != CTOOL_X86_OPERAND_MEMORY ||
                    instruction->operands[0].width_bits != 64u) {
                    (void)fprintf(stderr, "%s: FILD operand differs\n", test_case->name);
                    return 0;
                }
                fild64++;
            } else if ((instruction->mnemonic == CTOOL_X86_MN_FLD ||
                        instruction->mnemonic == CTOOL_X86_MN_FSTP) &&
                       instruction->operand_count == 1u &&
                       instruction->operands[0].kind == CTOOL_X86_OPERAND_MEMORY &&
                       instruction->operands[0].width_bits == 80u) {
                if (instruction->mnemonic == CTOOL_X86_MN_FLD) {
                    fld80++;
                } else {
                    fstp80++;
                }
            }
            if (instruction->mnemonic == test_case->operation) {
                operations++;
            }
            if (instruction->mnemonic >= CTOOL_X86_MN_JA &&
                instruction->mnemonic <= CTOOL_X86_MN_JS) {
                branches++;
            }
            cursor += decoded.consumed;
        }
        fingerprint = structure_text_fingerprint(
            ctool_bytes(text->contents.data + function->value, function->size));
        if (cursor != function->size || fild64 == 0u || fld80 == 0u ||
            (test_case->kind != INTEGER_LONG_DOUBLE_USUAL_COMPARISON && fstp80 == 0u) ||
            (test_case->kind != INTEGER_LONG_DOUBLE_USUAL_CONDITIONAL && operations != 1u) ||
            (test_case->kind == INTEGER_LONG_DOUBLE_USUAL_CONDITIONAL && branches < 2u)) {
            (void)fprintf(stderr,
                          "%s: x87 inventory differs: fild64=%u fld80=%u fstp80=%u "
                          "operations=%u branches=%u\n",
                          test_case->name, (unsigned int)fild64, (unsigned int)fld80,
                          (unsigned int)fstp80, (unsigned int)operations, (unsigned int)branches);
            return 0;
        }
        if (function->size != test_case->size || fingerprint != test_case->fingerprint) {
            (void)fprintf(stderr, "%s: size=%u fingerprint=%08x\n", test_case->name,
                          (unsigned int)function->size, (unsigned int)fingerprint);
            valid = 0;
        }
    }
    return valid;
}

int validate_long_double_literal_function(ctool_job_t *job, const ctool_elf32_object_t *object,
                                          const char *name, ctool_u32 low_word, ctool_u32 high_word,
                                          ctool_u32 biased_exponent,
                                          ctool_u32 expected_fingerprint) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, name);
    const ctool_u32 expected_constants[3] = {low_word, high_word, biased_exponent};
    ctool_u32 constant_count = 0u;
    ctool_u32 fld80 = 0u;
    ctool_u32 cursor = 0u;
    ctool_u32 fingerprint;
    if (job == NULL || name == NULL || !wide_function_symbol_is_valid(object, text, function)) {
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
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
            instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
            instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
            instruction->operands[0].as.reg.index == 0u &&
            instruction->operands[1].kind == CTOOL_X86_OPERAND_IMMEDIATE &&
            instruction->operands[1].as.value.kind == CTOOL_X86_VALUE_CONSTANT) {
            if (constant_count >= 3u ||
                instruction->operands[1].as.value.bits != expected_constants[constant_count]) {
                return 0;
            }
            constant_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FLD && instruction->operand_count == 1u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_MEMORY &&
                   instruction->operands[0].width_bits == 80u) {
            fld80++;
        }
        cursor += decoded.consumed;
    }
    fingerprint = structure_text_fingerprint(
        ctool_bytes(text->contents.data + function->value, function->size));
    if (cursor != function->size || function->size != 48u ||
        (expected_fingerprint != 0u && fingerprint != expected_fingerprint) ||
        constant_count != 3u || fld80 != 1u) {
        (void)fprintf(stderr,
                      "%s: literal object differs: size=%u fingerprint=%08x "
                      "constants=%u fld80=%u\n",
                      name, (unsigned int)function->size, (unsigned int)fingerprint,
                      (unsigned int)constant_count, (unsigned int)fld80);
        return 0;
    }
    return 1;
}

typedef struct {
    const char *name;
    ctool_u32 size;
    ctool_u32 fingerprint;
    ctool_u32 calls;
    ctool_u32 direct_calls;
    ctool_u32 indirect_calls;
    ctool_u32 moves;
    ctool_u32 zeroes;
    ctool_u32 size_twelve_constants;
} long_double_call_expectation_t;

static int validate_long_double_call_function(ctool_job_t *job, const ctool_elf32_object_t *object,
                                              const ctool_elf32_section_t *text,
                                              const ctool_elf32_symbol_t *function,
                                              const long_double_call_expectation_t *expected) {
    ctool_u32 cursor = 0u;
    ctool_u32 direct_calls = 0u;
    ctool_u32 indirect_calls = 0u;
    ctool_u32 moves = 0u;
    ctool_u32 zeroes = 0u;
    ctool_u32 size_twelve_constants = 0u;
    ctool_u32 fingerprint;
    if (job == NULL || text == NULL || expected == NULL ||
        !wide_function_symbol_is_valid(object, text, function)) {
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
            (void)fprintf(stderr, "%s: decode failed at %u\n", expected->name,
                          (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_CALL && instruction->operand_count == 1u) {
            if (instruction->operands[0].kind == CTOOL_X86_OPERAND_RELATIVE) {
                direct_calls++;
            } else if (instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                       instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                       instruction->operands[0].as.reg.index == 0u) {
                indirect_calls++;
            } else {
                return 0;
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOVSB) {
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP) {
                return 0;
            }
            moves++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_STOSB) {
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP) {
                return 0;
            }
            zeroes++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                   instruction->operands[0].as.reg.index == 1u &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_IMMEDIATE &&
                   instruction->operands[1].as.value.kind == CTOOL_X86_VALUE_CONSTANT &&
                   instruction->operands[1].as.value.bits == 12u) {
            size_twelve_constants++;
        }
        cursor += decoded.consumed;
    }
    fingerprint = structure_text_fingerprint(
        ctool_bytes(text->contents.data + function->value, function->size));
    if (cursor != function->size || function->size != expected->size ||
        fingerprint != expected->fingerprint || direct_calls + indirect_calls != expected->calls ||
        direct_calls != expected->direct_calls || indirect_calls != expected->indirect_calls ||
        moves != expected->moves || zeroes != expected->zeroes ||
        size_twelve_constants != expected->size_twelve_constants ||
        !validate_call_alignment_function(job, text, function, expected->calls, 0u, 0u, 0u, 0u,
                                          expected->name)) {
        (void)fprintf(stderr,
                      "%s: call transport differs: size=%u fingerprint=%08x "
                      "calls=%u/%u moves=%u zeroes=%u twelve=%u\n",
                      expected->name, (unsigned int)function->size, (unsigned int)fingerprint,
                      (unsigned int)direct_calls, (unsigned int)indirect_calls, (unsigned int)moves,
                      (unsigned int)zeroes, (unsigned int)size_twelve_constants);
        return 0;
    }
    return 1;
}

int validate_long_double_call_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const long_double_call_expectation_t functions[] = {
        {"long_double_fixed_calls", 216u, 0xde04958au, 2u, 1u, 1u, 6u, 2u, 8u},
        {"long_double_variadic_call", 99u, 0x1fed7ca7u, 1u, 1u, 0u, 2u, 1u, 2u},
        {"long_double_variadic_read", 176u, 0x6296ce84u, 1u, 1u, 0u, 4u, 1u, 5u},
        {"long_double_identity", 39u, 0x46bafe97u, 0u, 0u, 0u, 1u, 0u, 1u},
        {"long_double_open_calls", 172u, 0x3ad85358u, 2u, 1u, 1u, 4u, 2u, 6u},
        {"long_double_call_results", 296u, 0xc0d8a8c9u, 2u, 1u, 1u, 7u, 2u, 9u}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *sink = obj_test_find_symbol(object, "long_double_sink");
    const ctool_elf32_symbol_t *variadic_sink =
        obj_test_find_symbol(object, "long_double_variadic_sink");
    const ctool_elf32_symbol_t *open_sink = obj_test_find_symbol(object, "long_double_open_sink");
    const ctool_elf32_symbol_t *identity = obj_test_find_symbol(object, "long_double_identity");
    ctool_u32 index;
    int all_matched = 1;
    if (job == NULL || object == NULL || text == NULL || rel_text == NULL || sink == NULL ||
        variadic_sink == NULL || open_sink == NULL || identity == NULL ||
        text->contents.size != 4422u || structure_text_fingerprint(text->contents) != 0xaede0fb8u ||
        text->relocation_count != 11u || object->relocation_count != 11u ||
        object->relocations == NULL || object->symbol_count != 42u) {
        (void)fprintf(stderr,
                      "long-double-calls: object inventory differs: text=%u "
                      "fingerprint=%08x relocations=%u symbols=%u\n",
                      text == NULL ? 0u : (unsigned int)text->contents.size,
                      text == NULL ? 0u : (unsigned int)structure_text_fingerprint(text->contents),
                      object == NULL ? 0u : (unsigned int)object->relocation_count,
                      object == NULL ? 0u : (unsigned int)object->symbol_count);
        return 0;
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        if (relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->addend_known != CTOOL_TRUE ||
            !((relocation->type == CTOOL_ELF32_R_386_PC32 && relocation->addend == -4 &&
               (relocation->symbol_file_index == sink->file_index ||
                relocation->symbol_file_index == variadic_sink->file_index ||
                relocation->symbol_file_index == open_sink->file_index ||
                relocation->symbol_file_index == identity->file_index)) ||
              (relocation->type == CTOOL_ELF32_R_386_32 && relocation->addend == 0))) {
            (void)fprintf(stderr, "long-double-calls: relocation %u differs\n",
                          (unsigned int)index);
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(functions) / sizeof(functions[0])); index++) {
        if (!validate_long_double_call_function(job, object, text,
                                                obj_test_find_symbol(object, functions[index].name),
                                                &functions[index])) {
            all_matched = 0;
        }
    }
    return all_matched;
}

int long_double_payload_matches(const ctool_elf32_section_t *section, ctool_u32 offset,
                                ctool_u64 significand, ctool_u32 high_bits) {
    ctool_u32 index;
    if (section == NULL || (offset & 3u) != 0u || offset > section->contents.size ||
        12u > section->contents.size - offset) {
        return 0;
    }
    for (index = 0u; index < 8u; index++) {
        if (section->contents.data[offset + index] != (ctool_u8)(significand >> (index * 8u))) {
            return 0;
        }
    }
    return section->contents.data[offset + 8u] == (ctool_u8)high_bits &&
                   section->contents.data[offset + 9u] == (ctool_u8)(high_bits >> 8u) &&
                   section->contents.data[offset + 10u] == 0u &&
                   section->contents.data[offset + 11u] == 0u
               ? 1
               : 0;
}

int long_double_symbol_payload_matches(const ctool_elf32_section_t *section,
                                       const ctool_elf32_symbol_t *symbol, ctool_u64 significand,
                                       ctool_u32 high_bits) {
    return section != NULL && symbol != NULL && symbol->placement == CTOOL_ELF32_SYMBOL_DEFINED &&
                   symbol->section_file_index == section->file_index && symbol->size == 12u &&
                   long_double_payload_matches(section, symbol->value, significand, high_bits)
               ? 1
               : 0;
}

int little_u32_payload_matches(const ctool_elf32_section_t *section, ctool_u32 offset,
                               ctool_u32 expected) {
    ctool_u32 index;
    if (section == NULL || offset > section->contents.size ||
        4u > section->contents.size - offset) {
        return 0;
    }
    for (index = 0u; index < 4u; index++) {
        if (section->contents.data[offset + index] != (ctool_u8)(expected >> (index * 8u))) {
            return 0;
        }
    }
    return 1;
}

static const ctool_elf32_symbol_t *find_block_static_symbol(const ctool_c_translation_unit_t *unit,
                                                            const ctool_elf32_object_t *object,
                                                            const char *name, char *rendered,
                                                            size_t rendered_size) {
    ctool_u32 binding = CTOOL_C_AST_NONE;
    ctool_u32 index;
    int rendered_length;
    for (index = 0u; index < unit->block_binding_count; index++) {
        if (obj_test_string_equal(unit->block_bindings[index].name, name) != 0) {
            binding = index;
            break;
        }
    }
    if (binding == CTOOL_C_AST_NONE) {
        return NULL;
    }
    rendered_length = snprintf(rendered, rendered_size, ".LBS%u.%s", (unsigned int)binding, name);
    if (rendered_length < 0 || (size_t)rendered_length >= rendered_size) {
        return NULL;
    }
    return obj_test_find_symbol(object, rendered);
}

ctool_u32 find_file_static_initializer(const ctool_c_translation_unit_t *unit, const char *name) {
    ctool_u32 index;
    for (index = 0u; index < unit->object_definition_count; index++) {
        ctool_u32 binding = unit->object_definitions[index].binding;
        if (binding < unit->binding_count &&
            obj_test_string_equal(unit->bindings[binding].name, name) != 0) {
            return unit->object_definitions[index].initializer;
        }
    }
    return CTOOL_C_AST_NONE;
}

ctool_u32 find_single_return_expression(const ctool_c_translation_unit_t *unit, const char *name) {
    ctool_u32 binding = CTOOL_C_AST_NONE;
    ctool_u32 definition = CTOOL_C_AST_NONE;
    ctool_u32 body;
    ctool_u32 statement;
    ctool_u32 index;
    if (unit == NULL || name == NULL) {
        return CTOOL_C_AST_NONE;
    }
    for (index = 0u; index < unit->binding_count; index++) {
        if (unit->bindings[index].kind == CTOOL_C_BINDING_FUNCTION &&
            obj_test_string_equal(unit->bindings[index].name, name) != 0) {
            binding = index;
            break;
        }
    }
    for (index = 0u; binding != CTOOL_C_AST_NONE && index < unit->function_definition_count;
         index++) {
        if (unit->function_definitions[index].binding == binding) {
            definition = index;
            break;
        }
    }
    if (definition == CTOOL_C_AST_NONE) {
        return CTOOL_C_AST_NONE;
    }
    body = unit->function_definitions[definition].body;
    if (body >= unit->statement_count ||
        unit->statements[body].kind != CTOOL_C_STATEMENT_COMPOUND ||
        unit->statements[body].child_count != 1u ||
        unit->statements[body].first_child >= unit->statement_child_count) {
        return CTOOL_C_AST_NONE;
    }
    statement = unit->statement_children[unit->statements[body].first_child];
    if (statement >= unit->statement_count ||
        unit->statements[statement].kind != CTOOL_C_STATEMENT_RETURN ||
        unit->statements[statement].expression >= unit->expression_count) {
        return CTOOL_C_AST_NONE;
    }
    return unit->statements[statement].expression;
}

ctool_u32 find_initializer_child_at(const ctool_c_translation_unit_t *unit, ctool_u32 initializer,
                                    ctool_u32 child_offset) {
    const ctool_c_initializer_t *parent;
    ctool_u32 edge;
    ctool_u32 child;
    if (unit == NULL || initializer >= unit->initializer_count) {
        return CTOOL_C_AST_NONE;
    }
    parent = &unit->initializers[initializer];
    if (parent->kind != CTOOL_C_INITIALIZER_LIST || child_offset >= parent->element_count ||
        parent->first_element > unit->initializer_element_count ||
        parent->element_count > unit->initializer_element_count - parent->first_element) {
        return CTOOL_C_AST_NONE;
    }
    edge = parent->first_element + child_offset;
    child = unit->initializer_elements[edge].initializer;
    return child < unit->initializer_count ? child : CTOOL_C_AST_NONE;
}

static const ctool_c_object_definition_t *
find_file_static_definition(const ctool_c_translation_unit_t *unit, const char *name) {
    ctool_u32 index;
    if (unit == NULL || name == NULL) {
        return NULL;
    }
    for (index = 0u; index < unit->object_definition_count; index++) {
        const ctool_c_object_definition_t *definition = &unit->object_definitions[index];
        if (definition->binding < unit->binding_count &&
            obj_test_string_equal(unit->bindings[definition->binding].name, name) != 0) {
            return definition;
        }
    }
    return NULL;
}

static const ctool_c_block_binding_t *
find_static_block_binding(const ctool_c_translation_unit_t *unit, const char *name) {
    ctool_u32 index;
    if (unit == NULL || name == NULL) {
        return NULL;
    }
    for (index = 0u; index < unit->block_binding_count; index++) {
        const ctool_c_block_binding_t *binding = &unit->block_bindings[index];
        if (binding->storage == CTOOL_C_STORAGE_STATIC &&
            obj_test_string_equal(binding->name, name) != 0) {
            return binding;
        }
    }
    return NULL;
}

const ctool_c_type_node_t *object_unwrapped_type(const ctool_c_translation_unit_t *unit,
                                                 ctool_u32 type, ctool_u32 *base_out,
                                                 ctool_u32 *qualifiers_out) {
    ctool_u32 qualifiers = 0u;
    ctool_u32 depth;
    if (unit == NULL) {
        return NULL;
    }
    for (depth = 0u; depth < unit->graph.type_count; depth++) {
        const ctool_c_type_node_t *node;
        if (type >= unit->graph.type_count) {
            return NULL;
        }
        node = &unit->graph.types[type];
        qualifiers |= node->qualifiers;
        if (node->kind != CTOOL_C_TYPE_ALIGNED && node->kind != CTOOL_C_TYPE_QUALIFIED) {
            if (base_out != NULL) {
                *base_out = type;
            }
            if (qualifiers_out != NULL) {
                *qualifiers_out = qualifiers;
            }
            return node;
        }
        type = node->referenced_type;
    }
    return NULL;
}

static ctool_u32 object_aligned_offset(ctool_u32 offset, ctool_u32 alignment) {
    return (offset + alignment - 1u) & ~(alignment - 1u);
}

static int little_integer_payload_matches(const ctool_elf32_section_t *section, ctool_u32 offset,
                                          ctool_u32 size, ctool_u64 expected) {
    ctool_u32 index;
    if (section == NULL || size == 0u || size > 8u || offset > section->contents.size ||
        size > section->contents.size - offset) {
        return 0;
    }
    for (index = 0u; index < size; index++) {
        if (section->contents.data[offset + index] != (ctool_u8)(expected >> (index * 8u))) {
            return 0;
        }
    }
    return 1;
}

int validate_static_long_double_integer_object(const ctool_c_translation_unit_t *unit,
                                               const ctool_elf32_object_t *object,
                                               ctool_bytes_t image) {
    static const char *const section_names[] = {"",        ".text",   ".rodata",
                                                ".symtab", ".strtab", ".shstrtab"};
    static const char *const symbol_names[] = {"",
                                               "cupidc_static_integer_to_long_double_file",
                                               "cupidc_static_long_double_to_integer_file",
                                               ".LBS0.cupidc_static_integer_to_long_double_block",
                                               ".LBS1.cupidc_static_long_double_to_integer_block",
                                               "cupidc_static_long_double_integer_block_probe"};
    const ctool_c_object_definition_t *from_integer_definition =
        find_file_static_definition(unit, "cupidc_static_integer_to_long_double_file");
    const ctool_c_object_definition_t *to_integer_definition =
        find_file_static_definition(unit, "cupidc_static_long_double_to_integer_file");
    const ctool_c_block_binding_t *block_from_integer =
        find_static_block_binding(unit, "cupidc_static_integer_to_long_double_block");
    const ctool_c_block_binding_t *block_to_integer =
        find_static_block_binding(unit, "cupidc_static_long_double_to_integer_block");
    const ctool_c_type_node_t *array;
    const ctool_c_type_node_t *record;
    const ctool_c_type_layout_t *array_layout;
    const ctool_c_type_layout_t *record_layout;
    const ctool_c_type_layout_t *long_double_layout;
    const ctool_c_type_layout_t *block_to_layout;
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_symbol_t *from_integer_symbol =
        obj_test_find_symbol(object, "cupidc_static_integer_to_long_double_file");
    const ctool_elf32_symbol_t *to_integer_symbol =
        obj_test_find_symbol(object, "cupidc_static_long_double_to_integer_file");
    const ctool_elf32_symbol_t *function_symbol =
        obj_test_find_symbol(object, "cupidc_static_long_double_integer_block_probe");
    const ctool_elf32_symbol_t *block_from_symbol;
    const ctool_elf32_symbol_t *block_to_symbol;
    ctool_u32 array_base = CTOOL_C_TYPE_NONE;
    ctool_u32 record_base = CTOOL_C_TYPE_NONE;
    ctool_u32 long_double_base = CTOOL_C_TYPE_NONE;
    ctool_u32 block_to_base = CTOOL_C_TYPE_NONE;
    ctool_u32 qualifiers = 0u;
    ctool_u32 expected_record_offset;
    ctool_u32 expected_block_from_offset;
    ctool_u32 expected_block_to_offset;
    ctool_u32 expected_rodata_size;
    ctool_u32 image_fingerprint = structure_text_fingerprint(image);
    ctool_u32 text_fingerprint = text == NULL ? 0u : structure_text_fingerprint(text->contents);
    ctool_u32 rodata_fingerprint =
        rodata == NULL ? 0u : structure_text_fingerprint(rodata->contents);
    ctool_u32 index;
    char block_from_name[96];
    char block_to_name[96];

    block_from_symbol =
        find_block_static_symbol(unit, object, "cupidc_static_integer_to_long_double_block",
                                 block_from_name, sizeof(block_from_name));
    block_to_symbol =
        find_block_static_symbol(unit, object, "cupidc_static_long_double_to_integer_block",
                                 block_to_name, sizeof(block_to_name));
    if (image.size != 940u || image_fingerprint != 0x15af8562u || text == NULL ||
        text->size != 5u || text_fingerprint != 0x0821c03eu || rodata == NULL ||
        rodata->size != 272u || rodata_fingerprint != 0x0b1e11f1u) {
        (void)fprintf(stderr,
                      "static integer conversion object locks differ: "
                      "image=%u/%08x text=%u/%08x rodata=%u/%08x "
                      "sections=%u symbols=%u relocations=%u\n",
                      (unsigned int)image.size, (unsigned int)image_fingerprint,
                      text == NULL ? 0u : (unsigned int)text->size, (unsigned int)text_fingerprint,
                      rodata == NULL ? 0u : (unsigned int)rodata->size,
                      (unsigned int)rodata_fingerprint,
                      object == NULL ? 0u : (unsigned int)object->section_count,
                      object == NULL ? 0u : (unsigned int)object->symbol_count,
                      object == NULL ? 0u : (unsigned int)object->relocation_count);
        if (object != NULL) {
            for (index = 0u; index < object->section_count; index++) {
                const ctool_elf32_section_t *section = &object->sections[index];
                (void)fprintf(stderr,
                              "static integer conversion section %u: %.*s "
                              "type=%u flags=%08x align=%u size=%u contents=%u\n",
                              (unsigned int)index, (int)section->name.size, section->name.data,
                              (unsigned int)section->type, (unsigned int)section->flags,
                              (unsigned int)section->alignment, (unsigned int)section->size,
                              (unsigned int)section->contents.size);
            }
            for (index = 0u; index < object->symbol_count; index++) {
                const ctool_elf32_symbol_t *symbol = &object->symbols[index];
                (void)fprintf(stderr,
                              "static integer conversion symbol %u: %.*s "
                              "binding=%u type=%u section=%u value=%u size=%u\n",
                              (unsigned int)index, (int)symbol->name.size, symbol->name.data,
                              (unsigned int)symbol->binding, (unsigned int)symbol->type,
                              (unsigned int)symbol->section_file_index, (unsigned int)symbol->value,
                              (unsigned int)symbol->size);
            }
        }
        return 0;
    }
    if (unit == NULL || object == NULL || from_integer_definition == NULL ||
        to_integer_definition == NULL || block_from_integer == NULL || block_to_integer == NULL ||
        from_integer_symbol == NULL || to_integer_symbol == NULL || block_from_symbol == NULL ||
        block_to_symbol == NULL || function_symbol == NULL ||
        from_integer_definition->declared_type >= unit->layout.type_count ||
        to_integer_definition->declared_type >= unit->layout.type_count ||
        block_from_integer->type >= unit->layout.type_count ||
        block_to_integer->type >= unit->layout.type_count) {
        return 0;
    }
    if (object->entry_point != 0u || object->flags != 0u ||
        object->program_headers != (const ctool_elf32_program_header_t *)0 ||
        object->section_count != (ctool_u32)(sizeof(section_names) / sizeof(section_names[0])) ||
        object->symbol_count != (ctool_u32)(sizeof(symbol_names) / sizeof(symbol_names[0])) ||
        object->symbol_table_section_file_index != 3u) {
        return 0;
    }
    for (index = 0u; index < object->section_count; index++) {
        if (object->sections[index].file_index != index ||
            obj_test_string_equal(object->sections[index].name, section_names[index]) == 0) {
            return 0;
        }
    }
    for (index = 0u; index < object->symbol_count; index++) {
        if (object->symbols[index].file_index != index ||
            obj_test_string_equal(object->symbols[index].name, symbol_names[index]) == 0) {
            return 0;
        }
    }
    array = object_unwrapped_type(unit, from_integer_definition->declared_type, &array_base,
                                  &qualifiers);
    if (array == NULL || array->kind != CTOOL_C_TYPE_ARRAY ||
        array->element_count !=
            (ctool_u32)(sizeof(cupidc_static_integer_to_long_double_oracles) /
                        sizeof(cupidc_static_integer_to_long_double_oracles[0])) ||
        array->referenced_type >= unit->layout.type_count) {
        return 0;
    }
    record = object_unwrapped_type(unit, to_integer_definition->declared_type, &record_base,
                                   &qualifiers);
    if (record == NULL || record->kind != CTOOL_C_TYPE_RECORD ||
        record->member_count !=
            (ctool_u32)(sizeof(cupidc_static_long_double_to_integer_oracles) /
                        sizeof(cupidc_static_long_double_to_integer_oracles[0])) ||
        record->first_member > unit->graph.member_count ||
        record->member_count > unit->graph.member_count - record->first_member ||
        record->first_member > unit->layout.member_count ||
        record->member_count > unit->layout.member_count - record->first_member) {
        return 0;
    }
    if (object_unwrapped_type(unit, array->referenced_type, &long_double_base, &qualifiers) ==
            NULL ||
        unit->graph.types[long_double_base].kind != CTOOL_C_TYPE_LONG_DOUBLE ||
        object_unwrapped_type(unit, block_to_integer->type, &block_to_base, &qualifiers) == NULL ||
        unit->graph.types[block_to_base].kind != CTOOL_C_TYPE_UNSIGNED_LONG_LONG) {
        return 0;
    }
    array_layout = &unit->layout.types[from_integer_definition->declared_type];
    record_layout = &unit->layout.types[to_integer_definition->declared_type];
    long_double_layout = &unit->layout.types[array->referenced_type];
    block_to_layout = &unit->layout.types[block_to_integer->type];
    if (array_layout->size != 15u * 12u || long_double_layout->size != 12u ||
        long_double_layout->alignment == 0u || record_layout->alignment == 0u ||
        block_to_layout->alignment == 0u) {
        return 0;
    }
    expected_record_offset = object_aligned_offset(array_layout->size, record_layout->alignment);
    expected_block_from_offset = object_aligned_offset(expected_record_offset + record_layout->size,
                                                       long_double_layout->alignment);
    expected_block_to_offset = object_aligned_offset(
        expected_block_from_offset + long_double_layout->size, block_to_layout->alignment);
    expected_rodata_size = expected_block_to_offset + block_to_layout->size;
    if (object->file_type != CTOOL_ELF32_ET_REL || object->program_header_count != 0u ||
        object->relocation_count != 0u || obj_test_find_section(object, ".data") != NULL ||
        obj_test_find_section(object, ".bss") != NULL ||
        obj_test_find_section(object, ".rel.text") != NULL ||
        obj_test_find_section(object, ".rel.rodata") != NULL ||
        text->type != CTOOL_ELF32_SHT_PROGBITS ||
        text->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR) ||
        text->alignment != 1u || text->entry_size != 0u || text->contents.size != 5u ||
        text->relocation_count != 0u || rodata->type != CTOOL_ELF32_SHT_PROGBITS ||
        rodata->flags != CTOOL_ELF32_SHF_ALLOC || rodata->alignment != 4u ||
        rodata->entry_size != 0u || rodata->size != expected_rodata_size ||
        rodata->contents.size != expected_rodata_size || rodata->relocation_count != 0u ||
        object->sections[0].type != 0u || object->sections[0].flags != 0u ||
        object->sections[0].alignment != 0u || object->sections[0].size != 0u ||
        object->sections[0].contents.size != 0u || object->sections[3].type != 2u ||
        object->sections[3].flags != 0u || object->sections[3].alignment != 4u ||
        object->sections[3].entry_size != 16u || object->sections[3].size != 96u ||
        object->sections[3].contents.size != 96u || object->sections[4].type != 3u ||
        object->sections[4].flags != 0u || object->sections[4].alignment != 1u ||
        object->sections[4].entry_size != 0u || object->sections[4].size != 229u ||
        object->sections[4].contents.size != 229u || object->sections[5].type != 3u ||
        object->sections[5].flags != 0u || object->sections[5].alignment != 1u ||
        object->sections[5].entry_size != 0u || object->sections[5].size != 41u ||
        object->sections[5].contents.size != 41u ||
        object->symbols[0].binding != CTOOL_ELF32_BIND_LOCAL ||
        object->symbols[0].type != CTOOL_ELF32_SYMBOL_NOTYPE ||
        object->symbols[0].placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        object->symbols[0].section_file_index != CTOOL_ELF32_NO_SECTION ||
        object->symbols[0].value != 0u || object->symbols[0].size != 0u) {
        return 0;
    }
    if (from_integer_symbol->binding != CTOOL_ELF32_BIND_LOCAL ||
        from_integer_symbol->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        from_integer_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        from_integer_symbol->section_file_index != rodata->file_index ||
        from_integer_symbol->value != 0u || from_integer_symbol->size != array_layout->size ||
        to_integer_symbol->binding != CTOOL_ELF32_BIND_LOCAL ||
        to_integer_symbol->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        to_integer_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        to_integer_symbol->section_file_index != rodata->file_index ||
        to_integer_symbol->value != expected_record_offset ||
        to_integer_symbol->size != record_layout->size ||
        block_from_symbol->binding != CTOOL_ELF32_BIND_LOCAL ||
        block_from_symbol->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        block_from_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        block_from_symbol->section_file_index != rodata->file_index ||
        block_from_symbol->value != expected_block_from_offset ||
        block_from_symbol->size != long_double_layout->size ||
        block_to_symbol->binding != CTOOL_ELF32_BIND_LOCAL ||
        block_to_symbol->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        block_to_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        block_to_symbol->section_file_index != rodata->file_index ||
        block_to_symbol->value != expected_block_to_offset ||
        block_to_symbol->size != block_to_layout->size ||
        function_symbol->binding != CTOOL_ELF32_BIND_GLOBAL ||
        function_symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        function_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        function_symbol->section_file_index != text->file_index || function_symbol->value != 0u ||
        function_symbol->size != text->size) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cupidc_static_integer_to_long_double_oracles) /
                                         sizeof(cupidc_static_integer_to_long_double_oracles[0]));
         index++) {
        const cupidc_static_integer_to_long_double_oracle_t *oracle =
            &cupidc_static_integer_to_long_double_oracles[index];
        if (!long_double_payload_matches(
                rodata, from_integer_symbol->value + index * long_double_layout->size,
                oracle->significand, oracle->high_bits)) {
            (void)fprintf(stderr, "static integer-to-long-double payload %u differs\n",
                          (unsigned int)index);
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cupidc_static_long_double_to_integer_oracles) /
                                         sizeof(cupidc_static_long_double_to_integer_oracles[0]));
         index++) {
        const cupidc_static_long_double_to_integer_oracle_t *oracle =
            &cupidc_static_long_double_to_integer_oracles[index];
        const ctool_c_record_member_t *member = &unit->graph.members[record->first_member + index];
        const ctool_c_member_layout_t *member_layout =
            &unit->layout.members[record->first_member + index];
        const ctool_c_type_node_t *member_type;
        ctool_u32 member_base = CTOOL_C_TYPE_NONE;
        ctool_u32 member_qualifiers = 0u;
        ctool_u32 enum_base = CTOOL_C_TYPE_NONE;
        member_type = object_unwrapped_type(unit, member->type, &member_base, &member_qualifiers);
        if (member_type == NULL || member_type->kind != oracle->type_kind ||
            member_qualifiers != oracle->qualifiers || member->type >= unit->layout.type_count ||
            member_layout->size != unit->layout.types[member->type].size ||
            member_layout->byte_offset > record_layout->size ||
            member_layout->size > record_layout->size - member_layout->byte_offset ||
            !little_integer_payload_matches(rodata,
                                            to_integer_symbol->value + member_layout->byte_offset,
                                            member_layout->size, oracle->bits)) {
            (void)fprintf(stderr, "static long-double-to-integer payload %u differs\n",
                          (unsigned int)index);
            return 0;
        }
        if (oracle->enum_compatible_kind != (ctool_c_type_kind_t)0) {
            const ctool_c_type_node_t *compatible;
            if (member_type->kind != CTOOL_C_TYPE_ENUM) {
                return 0;
            }
            compatible =
                object_unwrapped_type(unit, member_type->referenced_type, &enum_base, &qualifiers);
            if (compatible == NULL || compatible->kind != oracle->enum_compatible_kind) {
                return 0;
            }
        }
    }
    if (!long_double_symbol_payload_matches(rodata, block_from_symbol, 0xfffffffffffffffeull,
                                            0x403du) ||
        !little_integer_payload_matches(rodata, block_to_symbol->value, block_to_symbol->size,
                                        0x8000000000000000ull)) {
        return 0;
    }
    return 1;
}

int static_control_symbol_payloads_match(const ctool_elf32_object_t *actual,
                                         const ctool_elf32_object_t *canonical) {
    static const char *const symbol_names[] = {
        "static_long_double_truth", "static_long_double_comparisons", "static_long_double_logic",
        "static_long_double_choices"};
    const ctool_elf32_section_t *actual_rodata = obj_test_find_section(actual, ".rodata");
    const ctool_elf32_section_t *canonical_rodata = obj_test_find_section(canonical, ".rodata");
    ctool_u32 index;
    if (actual_rodata == NULL || canonical_rodata == NULL || canonical->relocation_count != 0u) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(symbol_names) / sizeof(symbol_names[0])); index++) {
        const ctool_elf32_symbol_t *actual_symbol =
            obj_test_find_symbol(actual, symbol_names[index]);
        const ctool_elf32_symbol_t *canonical_symbol =
            obj_test_find_symbol(canonical, symbol_names[index]);
        if (actual_symbol == NULL || canonical_symbol == NULL ||
            actual_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            canonical_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            actual_symbol->section_file_index != actual_rodata->file_index ||
            canonical_symbol->section_file_index != canonical_rodata->file_index ||
            actual_symbol->size != canonical_symbol->size ||
            actual_symbol->value > actual_rodata->contents.size ||
            actual_symbol->size > actual_rodata->contents.size - actual_symbol->value ||
            canonical_symbol->value > canonical_rodata->contents.size ||
            canonical_symbol->size > canonical_rodata->contents.size - canonical_symbol->value ||
            memcmp(actual_rodata->contents.data + actual_symbol->value,
                   canonical_rodata->contents.data + canonical_symbol->value,
                   (size_t)actual_symbol->size) != 0) {
            (void)fprintf(stderr,
                          "static long double control canonical payload %u "
                          "differs\n",
                          (unsigned int)index);
            return 0;
        }
    }
    return 1;
}

int validate_static_long_double_control_object(const ctool_c_translation_unit_t *unit,
                                               const ctool_elf32_object_t *object,
                                               ctool_bytes_t image) {
    static const char *const section_names[] = {"",        ".rodata", ".data",    ".bss",
                                                ".symtab", ".strtab", ".shstrtab"};
    static const char *const symbol_names[] = {"",
                                               "static_float_to_long_double",
                                               "static_long_double_to_float",
                                               "static_long_double_to_double",
                                               "static_long_double_truth",
                                               "static_long_double_comparisons",
                                               "static_long_double_logic",
                                               "static_long_double_choices",
                                               "static_long_double_positive_zero_choice",
                                               "static_long_double_negative_zero_choice"};
    static const ctool_u32 symbol_offsets[] = {0u, 120u, 148u, 204u, 232u, 356u, 380u};
    static const ctool_u32 symbol_sizes[] = {120u, 28u, 56u, 28u, 124u, 24u, 84u};
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_symbol_t *positive_zero =
        obj_test_find_symbol(object, "static_long_double_positive_zero_choice");
    const ctool_elf32_symbol_t *negative_zero =
        obj_test_find_symbol(object, "static_long_double_negative_zero_choice");
    ctool_u32 image_fingerprint = structure_text_fingerprint(image);
    ctool_u32 rodata_fingerprint =
        rodata == NULL ? 0u : structure_text_fingerprint(rodata->contents);
    ctool_u32 index;
    if (image.size != 1288u || image_fingerprint != 0x13d510bbu || rodata == NULL ||
        rodata->size != 464u || rodata_fingerprint != 0xbfa4c04eu) {
        (void)fprintf(stderr,
                      "static long double control object locks differ: "
                      "image=%u/%08x rodata=%u/%08x data=%u bss=%u sections=%u "
                      "symbols=%u relocations=%u\n",
                      (unsigned int)image.size, (unsigned int)image_fingerprint,
                      rodata == NULL ? 0u : (unsigned int)rodata->size,
                      (unsigned int)rodata_fingerprint,
                      data == NULL ? 0u : (unsigned int)data->size,
                      bss == NULL ? 0u : (unsigned int)bss->size,
                      object == NULL ? 0u : (unsigned int)object->section_count,
                      object == NULL ? 0u : (unsigned int)object->symbol_count,
                      object == NULL ? 0u : (unsigned int)object->relocation_count);
        if (object != NULL) {
            for (index = 0u; index < object->section_count; index++) {
                const ctool_elf32_section_t *section = &object->sections[index];
                (void)fprintf(stderr,
                              "static long double control section %u: %.*s "
                              "type=%u flags=%08x align=%u size=%u contents=%u\n",
                              (unsigned int)index, (int)section->name.size, section->name.data,
                              (unsigned int)section->type, (unsigned int)section->flags,
                              (unsigned int)section->alignment, (unsigned int)section->size,
                              (unsigned int)section->contents.size);
            }
            for (index = 0u; index < object->symbol_count; index++) {
                const ctool_elf32_symbol_t *symbol = &object->symbols[index];
                (void)fprintf(stderr,
                              "static long double control symbol %u: %.*s "
                              "binding=%u type=%u section=%u value=%u size=%u\n",
                              (unsigned int)index, (int)symbol->name.size, symbol->name.data,
                              (unsigned int)symbol->binding, (unsigned int)symbol->type,
                              (unsigned int)symbol->section_file_index, (unsigned int)symbol->value,
                              (unsigned int)symbol->size);
            }
        }
        return 0;
    }
    if (unit == NULL || object == NULL || unit->object_definition_count != 9u ||
        unit->function_definition_count != 0u || object->file_type != CTOOL_ELF32_ET_REL ||
        object->entry_point != 0u || object->flags != 0u || object->program_header_count != 0u ||
        object->program_headers != (const ctool_elf32_program_header_t *)0 ||
        object->section_count != (ctool_u32)(sizeof(section_names) / sizeof(section_names[0])) ||
        object->symbol_count != (ctool_u32)(sizeof(symbol_names) / sizeof(symbol_names[0])) ||
        object->relocation_count != 0u || object->symbol_table_section_file_index != 4u ||
        obj_test_find_section(object, ".text") != NULL ||
        obj_test_find_section(object, ".rel.rodata") != NULL ||
        obj_test_find_section(object, ".rel.data") != NULL) {
        return 0;
    }
    for (index = 0u; index < object->section_count; index++) {
        if (object->sections[index].file_index != index ||
            obj_test_string_equal(object->sections[index].name, section_names[index]) == 0) {
            (void)fprintf(stderr,
                          "static long double control section order differs at "
                          "%u\n",
                          (unsigned int)index);
            return 0;
        }
    }
    for (index = 0u; index < object->symbol_count; index++) {
        if (object->symbols[index].file_index != index ||
            obj_test_string_equal(object->symbols[index].name, symbol_names[index]) == 0) {
            (void)fprintf(stderr,
                          "static long double control symbol order differs at "
                          "%u\n",
                          (unsigned int)index);
            return 0;
        }
    }
    if (object->sections[0].type != 0u || object->sections[0].flags != 0u ||
        object->sections[0].alignment != 0u || object->sections[0].size != 0u ||
        object->sections[0].contents.size != 0u || rodata->type != CTOOL_ELF32_SHT_PROGBITS ||
        rodata->flags != CTOOL_ELF32_SHF_ALLOC || rodata->alignment != 4u ||
        rodata->entry_size != 0u || rodata->size != 464u || rodata->contents.size != 464u ||
        rodata->relocation_count != 0u || data == NULL || data->type != CTOOL_ELF32_SHT_PROGBITS ||
        data->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE) || data->alignment != 4u ||
        data->entry_size != 0u || data->size != 12u || data->contents.size != 12u ||
        data->relocation_count != 0u || bss == NULL || bss->type != CTOOL_ELF32_SHT_NOBITS ||
        bss->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE) || bss->alignment != 4u ||
        bss->entry_size != 0u || bss->size != 12u || bss->contents.size != 0u ||
        bss->relocation_count != 0u || object->sections[4].type != 2u ||
        object->sections[4].flags != 0u || object->sections[4].alignment != 4u ||
        object->sections[4].entry_size != 16u || object->sections[4].size != 160u ||
        object->sections[4].contents.size != 160u || object->sections[5].type != 3u ||
        object->sections[5].flags != 0u || object->sections[5].alignment != 1u ||
        object->sections[5].entry_size != 0u || object->sections[5].size != 274u ||
        object->sections[5].contents.size != 274u || object->sections[6].type != 3u ||
        object->sections[6].flags != 0u || object->sections[6].alignment != 1u ||
        object->sections[6].entry_size != 0u || object->sections[6].size != 46u ||
        object->sections[6].contents.size != 46u ||
        object->symbols[0].binding != CTOOL_ELF32_BIND_LOCAL ||
        object->symbols[0].type != CTOOL_ELF32_SYMBOL_NOTYPE ||
        object->symbols[0].placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        object->symbols[0].section_file_index != CTOOL_ELF32_NO_SECTION ||
        object->symbols[0].value != 0u || object->symbols[0].size != 0u) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(symbol_offsets) / sizeof(symbol_offsets[0]));
         index++) {
        if (!obj_test_symbol_matches(&object->symbols[index + 1u], index + 1u,
                                     CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                     CTOOL_ELF32_SYMBOL_DEFINED, rodata->file_index,
                                     symbol_offsets[index], symbol_sizes[index])) {
            (void)fprintf(stderr,
                          "static long double control symbol layout differs at "
                          "%u\n",
                          (unsigned int)index);
            return 0;
        }
    }
    if (!obj_test_symbol_matches(positive_zero, 8u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 bss->file_index, 0u, 12u) ||
        !obj_test_symbol_matches(negative_zero, 9u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 data->file_index, 0u, 12u) ||
        !long_double_symbol_payload_matches(data, negative_zero, 0ull, 0x8000u)) {
        (void)fprintf(stderr, "static long double signed-zero placement differs\n");
        return 0;
    }
    for (index = 0u;
         index < (ctool_u32)(sizeof(cupidc_static_long_double_control_widening_oracles) /
                             sizeof(cupidc_static_long_double_control_widening_oracles[0]));
         index++) {
        const cupidc_static_long_double_control_floating_oracle_t *oracle =
            &cupidc_static_long_double_control_widening_oracles[index];
        if (!long_double_payload_matches(rodata, symbol_offsets[0] + index * 12u, oracle->bits,
                                         oracle->high_bits)) {
            (void)fprintf(stderr, "static floating-to-long-double payload %u differs\n",
                          (unsigned int)index);
            return 0;
        }
    }
    for (index = 0u;
         index < (ctool_u32)(sizeof(cupidc_static_long_double_control_float_narrowing_oracles) /
                             sizeof(cupidc_static_long_double_control_float_narrowing_oracles[0]));
         index++) {
        if (!little_integer_payload_matches(
                rodata, symbol_offsets[1] + index * 4u, 4u,
                cupidc_static_long_double_control_float_narrowing_oracles[index])) {
            (void)fprintf(stderr, "static long-double-to-float payload %u differs\n",
                          (unsigned int)index);
            return 0;
        }
    }
    for (index = 0u;
         index < (ctool_u32)(sizeof(cupidc_static_long_double_control_double_narrowing_oracles) /
                             sizeof(cupidc_static_long_double_control_double_narrowing_oracles[0]));
         index++) {
        if (!little_integer_payload_matches(
                rodata, symbol_offsets[2] + index * 8u, 8u,
                cupidc_static_long_double_control_double_narrowing_oracles[index])) {
            (void)fprintf(stderr, "static long-double-to-double payload %u differs\n",
                          (unsigned int)index);
            return 0;
        }
    }
    for (index = 0u;
         index < (ctool_u32)(sizeof(cupidc_static_long_double_control_truth_oracles) /
                             sizeof(cupidc_static_long_double_control_truth_oracles[0]));
         index++) {
        if (!little_integer_payload_matches(
                rodata, symbol_offsets[3] + index * 4u, 4u,
                cupidc_static_long_double_control_truth_oracles[index])) {
            return 0;
        }
    }
    for (index = 0u;
         index < (ctool_u32)(sizeof(cupidc_static_long_double_control_comparison_oracles) /
                             sizeof(cupidc_static_long_double_control_comparison_oracles[0]));
         index++) {
        if (!little_integer_payload_matches(
                rodata, symbol_offsets[4] + index * 4u, 4u,
                cupidc_static_long_double_control_comparison_oracles[index])) {
            return 0;
        }
    }
    for (index = 0u;
         index < (ctool_u32)(sizeof(cupidc_static_long_double_control_logic_oracles) /
                             sizeof(cupidc_static_long_double_control_logic_oracles[0]));
         index++) {
        if (!little_integer_payload_matches(
                rodata, symbol_offsets[5] + index * 4u, 4u,
                cupidc_static_long_double_control_logic_oracles[index])) {
            return 0;
        }
    }
    for (index = 0u;
         index < (ctool_u32)(sizeof(cupidc_static_long_double_control_choice_oracles) /
                             sizeof(cupidc_static_long_double_control_choice_oracles[0]));
         index++) {
        const cupidc_static_long_double_control_floating_oracle_t *oracle =
            &cupidc_static_long_double_control_choice_oracles[index];
        if (!long_double_payload_matches(rodata, symbol_offsets[6] + index * 12u, oracle->bits,
                                         oracle->high_bits)) {
            (void)fprintf(stderr, "static long double conditional payload %u differs\n",
                          (unsigned int)index);
            return 0;
        }
    }
    return 1;
}

int validate_long_double_static_object(const ctool_c_translation_unit_t *unit,
                                       const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_section_t *rel_data = obj_test_find_section(object, ".rel.data");
    const ctool_elf32_symbol_t *file_zero = obj_test_find_symbol(object, "long_double_file_zero");
    const ctool_elf32_symbol_t *explicit_zero =
        obj_test_find_symbol(object, "long_double_explicit_zero");
    const ctool_elf32_symbol_t *file_one = obj_test_find_symbol(object, "long_double_file_one");
    const ctool_elf32_symbol_t *file_precise =
        obj_test_find_symbol(object, "long_double_file_precise");
    const ctool_elf32_symbol_t *file_negative_zero =
        obj_test_find_symbol(object, "long_double_file_negative_zero");
    const ctool_elf32_symbol_t *file_positive_zero =
        obj_test_find_symbol(object, "long_double_file_positive_zero");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "long_double_static_zero");
    const ctool_elf32_symbol_t *block_zero;
    const ctool_elf32_symbol_t *block_explicit_zero;
    const ctool_elf32_symbol_t *block_maximum;
    const ctool_elf32_symbol_t *block_negative_one;
    ctool_u32 block_zero_binding = CTOOL_C_AST_NONE;
    ctool_u32 block_explicit_zero_binding = CTOOL_C_AST_NONE;
    ctool_u32 file_zero_relocations = 0u;
    ctool_u32 explicit_zero_relocations = 0u;
    ctool_u32 block_zero_relocations = 0u;
    ctool_u32 block_explicit_zero_relocations = 0u;
    ctool_u32 fingerprint;
    char block_zero_name[64];
    char block_explicit_zero_name[72];
    char block_maximum_name[72];
    char block_negative_one_name[76];
    int block_zero_name_size;
    int block_explicit_zero_name_size;
    ctool_u32 index;
    if (unit == NULL || object == NULL) {
        return 0;
    }
    for (index = 0u; index < unit->block_binding_count; index++) {
        const ctool_c_block_binding_t *binding = &unit->block_bindings[index];
        if (obj_test_string_equal(binding->name, "long_double_block_zero") != 0) {
            block_zero_binding = index;
        } else if (obj_test_string_equal(binding->name, "long_double_block_explicit_zero") != 0) {
            block_explicit_zero_binding = index;
        }
    }
    block_zero_name_size =
        snprintf(block_zero_name, sizeof(block_zero_name), ".LBS%u.long_double_block_zero",
                 (unsigned int)block_zero_binding);
    block_explicit_zero_name_size = snprintf(
        block_explicit_zero_name, sizeof(block_explicit_zero_name),
        ".LBS%u.long_double_block_explicit_zero", (unsigned int)block_explicit_zero_binding);
    if (block_zero_binding == CTOOL_C_AST_NONE || block_explicit_zero_binding == CTOOL_C_AST_NONE ||
        block_zero_name_size < 0 || (size_t)block_zero_name_size >= sizeof(block_zero_name) ||
        block_explicit_zero_name_size < 0 ||
        (size_t)block_explicit_zero_name_size >= sizeof(block_explicit_zero_name)) {
        return 0;
    }
    block_zero = obj_test_find_symbol(object, block_zero_name);
    block_explicit_zero = obj_test_find_symbol(object, block_explicit_zero_name);
    block_maximum = find_block_static_symbol(unit, object, "long_double_block_maximum",
                                             block_maximum_name, sizeof(block_maximum_name));
    block_negative_one =
        find_block_static_symbol(unit, object, "long_double_block_negative_one",
                                 block_negative_one_name, sizeof(block_negative_one_name));
    if (text == NULL || bss == NULL || data == NULL || rodata == NULL || rel_data != NULL ||
        file_zero == NULL || explicit_zero == NULL || block_zero == NULL ||
        block_explicit_zero == NULL || file_one == NULL || file_precise == NULL ||
        file_negative_zero == NULL || file_positive_zero == NULL || block_maximum == NULL ||
        block_negative_one == NULL || function == NULL || bss->type != CTOOL_ELF32_SHT_NOBITS ||
        bss->alignment != 4u || bss->size != 60u || data->type != CTOOL_ELF32_SHT_PROGBITS ||
        data->alignment != 4u || data->size != 48u || data->contents.size != 48u ||
        rodata->type != CTOOL_ELF32_SHT_PROGBITS || rodata->alignment != 4u ||
        rodata->size != 12u || rodata->contents.size != 12u ||
        file_zero->binding != CTOOL_ELF32_BIND_GLOBAL ||
        file_zero->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        file_zero->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        file_zero->section_file_index != bss->file_index || file_zero->value != 0u ||
        file_zero->size != 12u || explicit_zero->binding != CTOOL_ELF32_BIND_LOCAL ||
        explicit_zero->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        explicit_zero->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        explicit_zero->section_file_index != bss->file_index || explicit_zero->value != 12u ||
        explicit_zero->size != 12u || file_one->binding != CTOOL_ELF32_BIND_LOCAL ||
        file_one->type != CTOOL_ELF32_SYMBOL_OBJECT || file_one->value != 0u ||
        !long_double_symbol_payload_matches(rodata, file_one, 0x8000000000000000ull, 0x3fffu) ||
        file_precise->binding != CTOOL_ELF32_BIND_LOCAL ||
        file_precise->type != CTOOL_ELF32_SYMBOL_OBJECT || file_precise->value != 0u ||
        !long_double_symbol_payload_matches(data, file_precise, 0x8000000000000001ull, 0x3fffu) ||
        file_negative_zero->binding != CTOOL_ELF32_BIND_LOCAL ||
        file_negative_zero->type != CTOOL_ELF32_SYMBOL_OBJECT || file_negative_zero->value != 12u ||
        !long_double_symbol_payload_matches(data, file_negative_zero, 0ull, 0x8000u) ||
        file_positive_zero->binding != CTOOL_ELF32_BIND_LOCAL ||
        file_positive_zero->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        file_positive_zero->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        file_positive_zero->section_file_index != bss->file_index ||
        file_positive_zero->value != 24u || file_positive_zero->size != 12u ||
        block_zero->binding != CTOOL_ELF32_BIND_LOCAL ||
        block_zero->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        block_zero->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        block_zero->section_file_index != bss->file_index || block_zero->value != 36u ||
        block_zero->size != 12u || block_explicit_zero->binding != CTOOL_ELF32_BIND_LOCAL ||
        block_explicit_zero->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        block_explicit_zero->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        block_explicit_zero->section_file_index != bss->file_index ||
        block_explicit_zero->value != 48u || block_explicit_zero->size != 12u ||
        block_maximum->binding != CTOOL_ELF32_BIND_LOCAL ||
        block_maximum->type != CTOOL_ELF32_SYMBOL_OBJECT || block_maximum->value != 24u ||
        !long_double_symbol_payload_matches(data, block_maximum, 0xffffffffffffffffull, 0x403eu) ||
        block_negative_one->binding != CTOOL_ELF32_BIND_LOCAL ||
        block_negative_one->type != CTOOL_ELF32_SYMBOL_OBJECT || block_negative_one->value != 36u ||
        !long_double_symbol_payload_matches(data, block_negative_one, 0x8000000000000000ull,
                                            0xbfffu) ||
        !wide_function_symbol_is_valid(object, text, function)) {
        (void)fprintf(stderr,
                      "long-double-statics: storage inventory differs: bss=%u "
                      "function=%u\n",
                      bss == NULL ? 0u : (unsigned int)bss->size,
                      function == NULL ? 0u : (unsigned int)function->size);
        return 0;
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        if (relocation->offset < function->value ||
            relocation->offset >= function->value + function->size) {
            continue;
        }
        if (relocation->type != CTOOL_ELF32_R_386_32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != 0) {
            return 0;
        }
        if (relocation->symbol_file_index == file_zero->file_index) {
            file_zero_relocations++;
        } else if (relocation->symbol_file_index == explicit_zero->file_index) {
            explicit_zero_relocations++;
        } else if (relocation->symbol_file_index == block_zero->file_index) {
            block_zero_relocations++;
        } else if (relocation->symbol_file_index == block_explicit_zero->file_index) {
            block_explicit_zero_relocations++;
        } else {
            return 0;
        }
    }
    fingerprint = structure_text_fingerprint(
        ctool_bytes(text->contents.data + function->value, function->size));
    if (function->size != 225u || fingerprint != 0xb308850au || file_zero_relocations != 1u ||
        explicit_zero_relocations != 1u || block_zero_relocations != 2u ||
        block_explicit_zero_relocations != 2u) {
        (void)fprintf(stderr,
                      "long-double-statics: function inventory differs: "
                      "size=%u fingerprint=%08x relocations=%u/%u/%u/%u\n",
                      (unsigned int)function->size, (unsigned int)fingerprint,
                      (unsigned int)file_zero_relocations, (unsigned int)explicit_zero_relocations,
                      (unsigned int)block_zero_relocations,
                      (unsigned int)block_explicit_zero_relocations);
        return 0;
    }
    return 1;
}

int validate_long_double_static_aggregate_object(const ctool_c_translation_unit_t *unit,
                                                 const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *rel_data = obj_test_find_section(object, ".rel.data");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *file_array = obj_test_find_symbol(object, "long_double_file_array");
    const ctool_elf32_symbol_t *file_record =
        obj_test_find_symbol(object, "long_double_file_record");
    const ctool_elf32_symbol_t *file_initialized_array =
        obj_test_find_symbol(object, "long_double_file_initialized_array");
    const ctool_elf32_symbol_t *file_initialized_record =
        obj_test_find_symbol(object, "long_double_file_initialized_record");
    const ctool_elf32_symbol_t *function =
        obj_test_find_symbol(object, "long_double_static_aggregate_zero");
    const ctool_elf32_symbol_t *block_array;
    const ctool_elf32_symbol_t *block_record;
    const ctool_elf32_symbol_t *block_initialized_array;
    const ctool_elf32_symbol_t *block_initialized_record;
    ctool_u32 block_array_binding = CTOOL_C_AST_NONE;
    ctool_u32 block_record_binding = CTOOL_C_AST_NONE;
    ctool_u32 file_array_relocations = 0u;
    ctool_u32 file_record_relocations = 0u;
    ctool_u32 block_array_relocations = 0u;
    ctool_u32 block_record_relocations = 0u;
    ctool_u32 fingerprint;
    char block_array_name[72];
    char block_record_name[76];
    char block_initialized_array_name[96];
    char block_initialized_record_name[100];
    int block_array_name_size;
    int block_record_name_size;
    ctool_u32 index;

    if (unit == NULL || object == NULL) {
        return 0;
    }
    for (index = 0u; index < unit->block_binding_count; index++) {
        const ctool_c_block_binding_t *binding = &unit->block_bindings[index];
        if (obj_test_string_equal(binding->name, "long_double_block_array") != 0) {
            block_array_binding = index;
        } else if (obj_test_string_equal(binding->name, "long_double_block_record") != 0) {
            block_record_binding = index;
        }
    }
    block_array_name_size =
        snprintf(block_array_name, sizeof(block_array_name), ".LBS%u.long_double_block_array",
                 (unsigned int)block_array_binding);
    block_record_name_size =
        snprintf(block_record_name, sizeof(block_record_name), ".LBS%u.long_double_block_record",
                 (unsigned int)block_record_binding);
    if (block_array_binding == CTOOL_C_AST_NONE || block_record_binding == CTOOL_C_AST_NONE ||
        block_array_name_size < 0 || (size_t)block_array_name_size >= sizeof(block_array_name) ||
        block_record_name_size < 0 || (size_t)block_record_name_size >= sizeof(block_record_name)) {
        return 0;
    }
    block_array = obj_test_find_symbol(object, block_array_name);
    block_record = obj_test_find_symbol(object, block_record_name);
    block_initialized_array = find_block_static_symbol(
        unit, object, "long_double_block_initialized_array", block_initialized_array_name,
        sizeof(block_initialized_array_name));
    block_initialized_record = find_block_static_symbol(
        unit, object, "long_double_block_initialized_record", block_initialized_record_name,
        sizeof(block_initialized_record_name));
    if (text == NULL || bss == NULL || data == NULL || rel_text == NULL || rel_data != NULL ||
        file_array == NULL || file_record == NULL || file_initialized_array == NULL ||
        file_initialized_record == NULL || block_array == NULL || block_record == NULL ||
        block_initialized_array == NULL || block_initialized_record == NULL || function == NULL ||
        bss->type != CTOOL_ELF32_SHT_NOBITS || bss->alignment != 4u || bss->size != 104u ||
        data->type != CTOOL_ELF32_SHT_PROGBITS || data->alignment != 4u || data->size != 104u ||
        data->contents.size != 104u || file_array->binding != CTOOL_ELF32_BIND_GLOBAL ||
        file_array->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        file_array->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        file_array->section_file_index != bss->file_index || file_array->value != 0u ||
        file_array->size != 24u || file_record->binding != CTOOL_ELF32_BIND_LOCAL ||
        file_record->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        file_record->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        file_record->section_file_index != bss->file_index || file_record->value != 24u ||
        file_record->size != 28u || file_initialized_array->binding != CTOOL_ELF32_BIND_LOCAL ||
        file_initialized_array->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        file_initialized_array->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        file_initialized_array->section_file_index != data->file_index ||
        file_initialized_array->value != 0u || file_initialized_array->size != 24u ||
        !long_double_payload_matches(data, file_initialized_array->value, 0x8000000000000000ull,
                                     0x3fffu) ||
        !long_double_payload_matches(data, file_initialized_array->value + 12u, 0ull, 0x8000u) ||
        file_initialized_record->binding != CTOOL_ELF32_BIND_LOCAL ||
        file_initialized_record->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        file_initialized_record->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        file_initialized_record->section_file_index != data->file_index ||
        file_initialized_record->value != 24u || file_initialized_record->size != 28u ||
        !long_double_payload_matches(data, file_initialized_record->value, 0x8000000000000001ull,
                                     0x3fffu) ||
        !little_u32_payload_matches(data, file_initialized_record->value + 12u, 7u) ||
        !long_double_payload_matches(data, file_initialized_record->value + 16u,
                                     0x8000000000000000ull, 0xbfffu) ||
        block_array->binding != CTOOL_ELF32_BIND_LOCAL ||
        block_array->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        block_array->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        block_array->section_file_index != bss->file_index || block_array->value != 52u ||
        block_array->size != 24u || block_record->binding != CTOOL_ELF32_BIND_LOCAL ||
        block_record->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        block_record->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        block_record->section_file_index != bss->file_index || block_record->value != 76u ||
        block_record->size != 28u || block_initialized_array->binding != CTOOL_ELF32_BIND_LOCAL ||
        block_initialized_array->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        block_initialized_array->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        block_initialized_array->section_file_index != data->file_index ||
        block_initialized_array->value != 52u || block_initialized_array->size != 24u ||
        !long_double_payload_matches(data, block_initialized_array->value, 0xffffffffffffffffull,
                                     0x403eu) ||
        !long_double_payload_matches(data, block_initialized_array->value + 12u, 0ull, 0u) ||
        block_initialized_record->binding != CTOOL_ELF32_BIND_LOCAL ||
        block_initialized_record->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        block_initialized_record->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        block_initialized_record->section_file_index != data->file_index ||
        block_initialized_record->value != 76u || block_initialized_record->size != 28u ||
        !long_double_payload_matches(data, block_initialized_record->value, 0ull, 0x8000u) ||
        !little_u32_payload_matches(data, block_initialized_record->value + 12u, 9u) ||
        !long_double_payload_matches(data, block_initialized_record->value + 16u,
                                     0x8000000000000000ull, 0x3fffu) ||
        !wide_function_symbol_is_valid(object, text, function)) {
        (void)fprintf(stderr,
                      "long-double-static-aggregates: storage differs: "
                      "bss=%u array=%u/%u record=%u/%u "
                      "block-array=%u/%u block-record=%u/%u function=%u\n",
                      bss == NULL ? 0u : (unsigned int)bss->size,
                      file_array == NULL ? 0u : (unsigned int)file_array->value,
                      file_array == NULL ? 0u : (unsigned int)file_array->size,
                      file_record == NULL ? 0u : (unsigned int)file_record->value,
                      file_record == NULL ? 0u : (unsigned int)file_record->size,
                      block_array == NULL ? 0u : (unsigned int)block_array->value,
                      block_array == NULL ? 0u : (unsigned int)block_array->size,
                      block_record == NULL ? 0u : (unsigned int)block_record->value,
                      block_record == NULL ? 0u : (unsigned int)block_record->size,
                      function == NULL ? 0u : (unsigned int)function->size);
        return 0;
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        if (relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->offset < function->value ||
            relocation->offset >= function->value + function->size ||
            relocation->type != CTOOL_ELF32_R_386_32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != 0) {
            return 0;
        }
        if (relocation->symbol_file_index == file_array->file_index) {
            file_array_relocations++;
        } else if (relocation->symbol_file_index == file_record->file_index) {
            file_record_relocations++;
        } else if (relocation->symbol_file_index == block_array->file_index) {
            block_array_relocations++;
        } else if (relocation->symbol_file_index == block_record->file_index) {
            block_record_relocations++;
        } else {
            return 0;
        }
    }
    fingerprint = structure_text_fingerprint(
        ctool_bytes(text->contents.data + function->value, function->size));
    if (text->contents.size != function->size || function->size != 448u ||
        fingerprint != 0x058200a6u || text->relocation_count != 8u ||
        object->relocation_count != 8u || object->symbol_count != 10u ||
        file_array_relocations != 2u || file_record_relocations != 2u ||
        block_array_relocations != 2u || block_record_relocations != 2u) {
        (void)fprintf(stderr,
                      "long-double-static-aggregates: function differs: "
                      "text=%u size=%u fingerprint=%08x relocations=%u/%u "
                      "symbols=%u references=%u/%u/%u/%u\n",
                      (unsigned int)text->contents.size, (unsigned int)function->size,
                      (unsigned int)fingerprint, (unsigned int)text->relocation_count,
                      (unsigned int)object->relocation_count, (unsigned int)object->symbol_count,
                      (unsigned int)file_array_relocations, (unsigned int)file_record_relocations,
                      (unsigned int)block_array_relocations,
                      (unsigned int)block_record_relocations);
        return 0;
    }
    return 1;
}
