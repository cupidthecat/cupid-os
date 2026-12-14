/**
 * @file bridges.cc
 * @brief Verify file-scope C calls and nonlocal jumps.
 *
 * Match the calling convention used by math wrappers and the Doom C library.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "validation.h"

typedef struct {
    const char *wrapper;
    const char *callee;
    ctool_u32 offset;
    ctool_u32 size;
    ctool_u32 relocation_offset;
    ctool_u32 argument_words;
    ctool_bool single_precision;
} file_scope_cdecl_bridge_expectation_t;

static int
validate_file_scope_cdecl_bridge_decode(ctool_job_t *job, const ctool_elf32_section_t *text,
                                        const ctool_elf32_symbol_t *symbol,
                                        const file_scope_cdecl_bridge_expectation_t *expected) {
    static const ctool_u8 unary_double[] = {0xffu, 0x74u, 0x24u, 0x08u, 0xffu, 0x74u, 0x24u, 0x08u,
                                            0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x08u,
                                            0x83u, 0xecu, 0x08u, 0xddu, 0x1cu, 0x24u, 0xf2u, 0x0fu,
                                            0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x08u, 0xc3u};
    static const ctool_u8 unary_single[] = {0xffu, 0x74u, 0x24u, 0x04u, 0xe8u, 0xfcu, 0xffu,
                                            0xffu, 0xffu, 0x83u, 0xc4u, 0x04u, 0x83u, 0xecu,
                                            0x04u, 0xd9u, 0x1cu, 0x24u, 0xf3u, 0x0fu, 0x10u,
                                            0x04u, 0x24u, 0x83u, 0xc4u, 0x04u, 0xc3u};
    static const ctool_u8 binary_double[] = {
        0xffu, 0x74u, 0x24u, 0x10u, 0xffu, 0x74u, 0x24u, 0x10u, 0xffu, 0x74u, 0x24u, 0x10u, 0xffu,
        0x74u, 0x24u, 0x10u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x10u, 0x83u, 0xecu,
        0x08u, 0xddu, 0x1cu, 0x24u, 0xf2u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x08u, 0xc3u};
    static const ctool_u8 binary_single[] = {0xffu, 0x74u, 0x24u, 0x08u, 0xffu, 0x74u, 0x24u, 0x08u,
                                             0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x08u,
                                             0x83u, 0xecu, 0x04u, 0xd9u, 0x1cu, 0x24u, 0xf3u, 0x0fu,
                                             0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x04u, 0xc3u};
    const ctool_u8 *expected_bytes;
    ctool_u32 expected_size;
    ctool_u32 argument_bytes;
    ctool_u32 result_bytes;
    ctool_u32 push_displacement;
    ctool_u32 push_count;
    ctool_u32 cursor = 0u;
    ctool_u32 instruction_index = 0u;
    ctool_u32 stack_bytes = 0u;
    ctool_u32 x87_depth = 0u;
    ctool_u32 call_count = 0u;
    ctool_u32 return_count = 0u;
    if (job == NULL || text == NULL || symbol == NULL || expected == NULL ||
        text->contents.data == NULL ||
        (expected->argument_words != 1u && expected->argument_words != 2u &&
         expected->argument_words != 4u)) {
        return 0;
    }
    argument_bytes = expected->argument_words * 4u;
    result_bytes = expected->single_precision == CTOOL_TRUE ? 4u : 8u;
    push_count = expected->argument_words;
    push_displacement = argument_bytes;
    if (expected->argument_words == 1u) {
        expected_bytes = unary_single;
        expected_size = (ctool_u32)sizeof(unary_single);
    } else if (expected->argument_words == 2u && expected->single_precision == CTOOL_TRUE) {
        expected_bytes = binary_single;
        expected_size = (ctool_u32)sizeof(binary_single);
    } else if (expected->argument_words == 2u) {
        expected_bytes = unary_double;
        expected_size = (ctool_u32)sizeof(unary_double);
    } else {
        expected_bytes = binary_double;
        expected_size = (ctool_u32)sizeof(binary_double);
    }
    if (symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value ||
        symbol->size != expected_size ||
        memcmp(text->contents.data + symbol->value, expected_bytes, (size_t)expected_size) != 0) {
        return 0;
    }
    while (cursor < symbol->size) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u || decoded.encoding.size != decoded.consumed ||
            memcmp(decoded.encoding.bytes, expected_bytes + cursor, (size_t)decoded.consumed) !=
                0) {
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction_index < push_count) {
            ctool_u32 original_offset = push_displacement - instruction_index * 4u;
            if (instruction->mnemonic != CTOOL_X86_MN_PUSH || instruction->operand_bits != 32u ||
                instruction->operand_count != 1u ||
                file_scope_fabs_memory_matches(&instruction->operands[0], 32u, CTOOL_X86_REG_GPR32,
                                               NARROW_ORACLE_ESP, 8u, push_displacement) == 0 ||
                original_offset != argument_bytes - instruction_index * 4u) {
                return 0;
            }
            stack_bytes += 4u;
        } else if (instruction_index == push_count) {
            const ctool_x86_operand_t *operand = &instruction->operands[0];
            if (instruction->mnemonic != CTOOL_X86_MN_CALL || instruction->operand_count != 1u ||
                operand->kind != CTOOL_X86_OPERAND_RELATIVE || operand->width_bits != 32u ||
                operand->encoding_bits != 32u ||
                operand->as.value.kind != CTOOL_X86_VALUE_CONSTANT ||
                operand->as.value.bits != 0xfffffffcu || decoded.encoding.field_count != 1u ||
                decoded.encoding.fields[0].kind != CTOOL_X86_FIELD_RELATIVE ||
                decoded.encoding.fields[0].byte_offset != 1u ||
                decoded.encoding.fields[0].byte_width != 4u ||
                decoded.encoding.fields[0].encoded_addend != -4 || stack_bytes != argument_bytes ||
                x87_depth != 0u) {
                return 0;
            }
            x87_depth = 1u;
            call_count++;
        } else if (instruction_index == push_count + 1u) {
            if (instruction->mnemonic != CTOOL_X86_MN_ADD || instruction->operand_count != 2u ||
                !validate_x87_round_down_register_operand(&instruction->operands[0],
                                                          CTOOL_X86_REG_GPR32, NARROW_ORACLE_ESP) ||
                !file_scope_rounding_imm8_matches(&instruction->operands[1], argument_bytes) ||
                stack_bytes != argument_bytes) {
                return 0;
            }
            stack_bytes -= argument_bytes;
        } else if (instruction_index == push_count + 2u) {
            if (instruction->mnemonic != CTOOL_X86_MN_SUB || instruction->operand_count != 2u ||
                !validate_x87_round_down_register_operand(&instruction->operands[0],
                                                          CTOOL_X86_REG_GPR32, NARROW_ORACLE_ESP) ||
                !file_scope_rounding_imm8_matches(&instruction->operands[1], result_bytes) ||
                stack_bytes != 0u || x87_depth != 1u) {
                return 0;
            }
            stack_bytes += result_bytes;
        } else if (instruction_index == push_count + 3u) {
            ctool_u16 width = expected->single_precision == CTOOL_TRUE ? 32u : 64u;
            if (instruction->mnemonic != CTOOL_X86_MN_FSTP || instruction->operand_count != 1u ||
                file_scope_fabs_memory_matches(&instruction->operands[0], width,
                                               CTOOL_X86_REG_GPR32, NARROW_ORACLE_ESP, 0u,
                                               0u) == 0 ||
                x87_depth != 1u) {
                return 0;
            }
            x87_depth--;
        } else if (instruction_index == push_count + 4u) {
            ctool_u16 width = expected->single_precision == CTOOL_TRUE ? 32u : 64u;
            ctool_x86_mnemonic_t move =
                expected->single_precision == CTOOL_TRUE ? CTOOL_X86_MN_MOVSS : CTOOL_X86_MN_MOVSD;
            if (instruction->mnemonic != move || instruction->operand_count != 2u ||
                file_scope_fabs_register_matches(&instruction->operands[0]) == 0 ||
                file_scope_fabs_memory_matches(&instruction->operands[1], width,
                                               CTOOL_X86_REG_GPR32, NARROW_ORACLE_ESP, 0u,
                                               0u) == 0) {
                return 0;
            }
        } else if (instruction_index == push_count + 5u) {
            if (instruction->mnemonic != CTOOL_X86_MN_ADD || instruction->operand_count != 2u ||
                !validate_x87_round_down_register_operand(&instruction->operands[0],
                                                          CTOOL_X86_REG_GPR32, NARROW_ORACLE_ESP) ||
                !file_scope_rounding_imm8_matches(&instruction->operands[1], result_bytes) ||
                stack_bytes != result_bytes || x87_depth != 0u) {
                return 0;
            }
            stack_bytes -= result_bytes;
        } else if (instruction_index == push_count + 6u) {
            if (instruction->mnemonic != CTOOL_X86_MN_RET || instruction->operand_count != 0u ||
                stack_bytes != 0u || x87_depth != 0u) {
                return 0;
            }
            return_count++;
        } else {
            return 0;
        }
        cursor += decoded.consumed;
        instruction_index++;
    }
    return cursor == symbol->size && instruction_index == push_count + 7u && call_count == 1u &&
                   return_count == 1u && stack_bytes == 0u && x87_depth == 0u
               ? 1
               : 0;
}

static int validate_file_scope_cdecl_bridge_object(ctool_job_t *job,
                                                   const ctool_elf32_object_t *object) {
    static const file_scope_cdecl_bridge_expectation_t expected[] = {
        {"pow", "libm_pow_impl", 0u, 39u, 17u, 4u, CTOOL_FALSE},
        {"powf", "libm_powf_impl", 39u, 31u, 48u, 2u, CTOOL_TRUE},
        {"asin", "libm_asin_impl", 70u, 31u, 79u, 2u, CTOOL_FALSE},
        {"asinf", "libm_asinf_impl", 101u, 27u, 106u, 1u, CTOOL_TRUE},
        {"acos", "libm_acos_impl", 128u, 31u, 137u, 2u, CTOOL_FALSE},
        {"acosf", "libm_acosf_impl", 159u, 27u, 164u, 1u, CTOOL_TRUE},
        {"sinh", "libm_sinh_impl", 186u, 31u, 195u, 2u, CTOOL_FALSE},
        {"sinhf", "libm_sinhf_impl", 217u, 27u, 222u, 1u, CTOOL_TRUE},
        {"cosh", "libm_cosh_impl", 244u, 31u, 253u, 2u, CTOOL_FALSE},
        {"coshf", "libm_coshf_impl", 275u, 27u, 280u, 1u, CTOOL_TRUE},
        {"tanh", "libm_tanh_impl", 302u, 31u, 311u, 2u, CTOOL_FALSE},
        {"tanhf", "libm_tanhf_impl", 333u, 27u, 338u, 1u, CTOOL_TRUE},
        {"cbrt", "libm_cbrt_impl", 360u, 31u, 369u, 2u, CTOOL_FALSE},
        {"cbrtf", "libm_cbrtf_impl", 391u, 27u, 396u, 1u, CTOOL_TRUE},
        {"hypot", "libm_hypot_impl", 418u, 39u, 435u, 4u, CTOOL_FALSE},
        {"hypotf", "libm_hypotf_impl", 457u, 31u, 466u, 2u, CTOOL_TRUE},
        {"nextafter", "libm_nextafter_impl", 488u, 39u, 505u, 4u, CTOOL_FALSE},
        {"nextafterf", "libm_nextafterf_impl", 527u, 31u, 536u, 2u, CTOOL_TRUE}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    ctool_u32 index;
    if (job == NULL || object == NULL || text == NULL || rel_text == NULL ||
        object->file_type != CTOOL_ELF32_ET_REL || object->program_header_count != 0u ||
        object->symbol_count != 37u || object->relocation_count != 18u ||
        object->relocations == NULL || text->type != CTOOL_ELF32_SHT_PROGBITS ||
        text->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR) ||
        text->alignment != 1u || text->contents.size != 558u || text->relocation_first != 0u ||
        text->relocation_count != 18u || rel_text->type != 9u || rel_text->flags != 0u ||
        rel_text->alignment != 4u || rel_text->entry_size != 8u || rel_text->size != 144u ||
        rel_text->info != text->file_index) {
        (void)fprintf(stderr, "cdecl bridge object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(expected) / sizeof(expected[0])); index++) {
        const ctool_elf32_symbol_t *wrapper = obj_test_find_symbol(object, expected[index].wrapper);
        const ctool_elf32_symbol_t *callee = obj_test_find_symbol(object, expected[index].callee);
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        if (wrapper == NULL || callee == NULL || wrapper->binding != CTOOL_ELF32_BIND_GLOBAL ||
            wrapper->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            wrapper->visibility != CTOOL_ELF32_VIS_DEFAULT ||
            wrapper->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            wrapper->section_file_index != text->file_index ||
            wrapper->value != expected[index].offset || wrapper->size != expected[index].size ||
            wrapper->alignment != 0u || callee->binding != CTOOL_ELF32_BIND_GLOBAL ||
            callee->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            callee->visibility != CTOOL_ELF32_VIS_DEFAULT ||
            callee->placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
            callee->section_file_index != CTOOL_ELF32_NO_SECTION || callee->value != 0u ||
            callee->size != 0u ||
            relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->entry_index != index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->offset != expected[index].relocation_offset ||
            relocation->offset - wrapper->value !=
                (expected[index].argument_words == 4u ? 17u
                 : expected[index].argument_words == 2u &&
                         expected[index].single_precision == CTOOL_TRUE
                     ? 9u
                 : expected[index].argument_words == 2u ? 9u
                                                        : 5u) ||
            relocation->symbol_file_index != callee->file_index ||
            relocation->type != CTOOL_ELF32_R_386_PC32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != -4 ||
            !validate_file_scope_cdecl_bridge_decode(job, text, wrapper, &expected[index])) {
            (void)fprintf(stderr, "cdecl bridge %s differs\n", expected[index].wrapper);
            return 0;
        }
    }
    return 1;
}

int run_file_scope_cdecl_bridge_assembly_object(const char *host_root) {
    static const char declarations_source[] =
        "double pow(double, double); float powf(float, float);\n"
        "double asin(double); float asinf(float);\n"
        "double acos(double); float acosf(float);\n"
        "double sinh(double); float sinhf(float);\n"
        "double cosh(double); float coshf(float);\n"
        "double tanh(double); float tanhf(float);\n"
        "double cbrt(double); float cbrtf(float);\n"
        "double hypot(double, double); float hypotf(float, float);\n"
        "double nextafter(double, double); "
        "float nextafterf(float, float);\n"
        "double libm_pow_impl(double, double); "
        "float libm_powf_impl(float, float);\n"
        "double libm_asin_impl(double); float libm_asinf_impl(float);\n"
        "double libm_acos_impl(double); float libm_acosf_impl(float);\n"
        "double libm_sinh_impl(double); float libm_sinhf_impl(float);\n"
        "double libm_cosh_impl(double); float libm_coshf_impl(float);\n"
        "double libm_tanh_impl(double); float libm_tanhf_impl(float);\n"
        "double libm_cbrt_impl(double); float libm_cbrtf_impl(float);\n"
        "double libm_hypot_impl(double, double); "
        "float libm_hypotf_impl(float, float);\n"
        "double libm_nextafter_impl(double, double); "
        "float libm_nextafterf_impl(float, float);\n"
        "__asm__(\n"
        "\".text\\n\\t\"\n"
        "\".globl pow\\n\\t\"\n"
        "\".type  pow, @function\\n\"\n"
        "\"pow:\\n\\t\"\n"
        "\"pushl  16(%esp)\\n\\t\"\n"
        "\"pushl  16(%esp)\\n\\t\"\n"
        "\"pushl  16(%esp)\\n\\t\"\n"
        "\"pushl  16(%esp)\\n\\t\"\n"
        "\"call   libm_pow_impl\\n\\t\"\n"
        "\"add    $16, %esp\\n\\t\"\n"
        "\"sub    $8, %esp\\n\\t\"\n"
        "\"fstpl  (%esp)\\n\\t\"\n"
        "\"movsd  (%esp), %xmm0\\n\\t\"\n"
        "\"add    $8, %esp\\n\\t\"\n"
        "\"ret\\n\\t\"\n"
        "\".size  pow, .-pow\\n\"\n"
        ");\n"
        "__asm__(\n"
        "\".text\\n\\t\"\n"
        "\".globl powf\\n\\t\"\n"
        "\".type  powf, @function\\n\"\n"
        "\"powf:\\n\\t\"\n"
        "\"pushl  8(%esp)\\n\\t\"\n"
        "\"pushl  8(%esp)\\n\\t\"\n"
        "\"call   libm_powf_impl\\n\\t\"\n"
        "\"add    $8, %esp\\n\\t\"\n"
        "\"sub    $4, %esp\\n\\t\"\n"
        "\"fstps  (%esp)\\n\\t\"\n"
        "\"movss  (%esp), %xmm0\\n\\t\"\n"
        "\"add    $4, %esp\\n\\t\"\n"
        "\"ret\\n\\t\"\n"
        "\".size  powf, .-powf\\n\"\n"
        ");\n";
    static const char unary_source[] = "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl asin\\n\\t\"\n"
                                       "\".type  asin, @function\\n\"\n"
                                       "\"asin:\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"call   libm_asin_impl\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"sub    $8, %esp\\n\\t\"\n"
                                       "\"fstpl  (%esp)\\n\\t\"\n"
                                       "\"movsd  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  asin, .-asin\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl asinf\\n\\t\"\n"
                                       "\".type  asinf, @function\\n\"\n"
                                       "\"asinf:\\n\\t\"\n"
                                       "\"pushl  4(%esp)\\n\\t\"\n"
                                       "\"call   libm_asinf_impl\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"sub    $4, %esp\\n\\t\"\n"
                                       "\"fstps  (%esp)\\n\\t\"\n"
                                       "\"movss  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  asinf, .-asinf\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl acos\\n\\t\"\n"
                                       "\".type  acos, @function\\n\"\n"
                                       "\"acos:\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"call   libm_acos_impl\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"sub    $8, %esp\\n\\t\"\n"
                                       "\"fstpl  (%esp)\\n\\t\"\n"
                                       "\"movsd  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  acos, .-acos\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl acosf\\n\\t\"\n"
                                       "\".type  acosf, @function\\n\"\n"
                                       "\"acosf:\\n\\t\"\n"
                                       "\"pushl  4(%esp)\\n\\t\"\n"
                                       "\"call   libm_acosf_impl\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"sub    $4, %esp\\n\\t\"\n"
                                       "\"fstps  (%esp)\\n\\t\"\n"
                                       "\"movss  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  acosf, .-acosf\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl sinh\\n\\t\"\n"
                                       "\".type  sinh, @function\\n\"\n"
                                       "\"sinh:\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"call   libm_sinh_impl\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"sub    $8, %esp\\n\\t\"\n"
                                       "\"fstpl  (%esp)\\n\\t\"\n"
                                       "\"movsd  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  sinh, .-sinh\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl sinhf\\n\\t\"\n"
                                       "\".type  sinhf, @function\\n\"\n"
                                       "\"sinhf:\\n\\t\"\n"
                                       "\"pushl  4(%esp)\\n\\t\"\n"
                                       "\"call   libm_sinhf_impl\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"sub    $4, %esp\\n\\t\"\n"
                                       "\"fstps  (%esp)\\n\\t\"\n"
                                       "\"movss  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  sinhf, .-sinhf\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl cosh\\n\\t\"\n"
                                       "\".type  cosh, @function\\n\"\n"
                                       "\"cosh:\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"call   libm_cosh_impl\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"sub    $8, %esp\\n\\t\"\n"
                                       "\"fstpl  (%esp)\\n\\t\"\n"
                                       "\"movsd  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  cosh, .-cosh\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl coshf\\n\\t\"\n"
                                       "\".type  coshf, @function\\n\"\n"
                                       "\"coshf:\\n\\t\"\n"
                                       "\"pushl  4(%esp)\\n\\t\"\n"
                                       "\"call   libm_coshf_impl\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"sub    $4, %esp\\n\\t\"\n"
                                       "\"fstps  (%esp)\\n\\t\"\n"
                                       "\"movss  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  coshf, .-coshf\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl tanh\\n\\t\"\n"
                                       "\".type  tanh, @function\\n\"\n"
                                       "\"tanh:\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"call   libm_tanh_impl\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"sub    $8, %esp\\n\\t\"\n"
                                       "\"fstpl  (%esp)\\n\\t\"\n"
                                       "\"movsd  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  tanh, .-tanh\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl tanhf\\n\\t\"\n"
                                       "\".type  tanhf, @function\\n\"\n"
                                       "\"tanhf:\\n\\t\"\n"
                                       "\"pushl  4(%esp)\\n\\t\"\n"
                                       "\"call   libm_tanhf_impl\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"sub    $4, %esp\\n\\t\"\n"
                                       "\"fstps  (%esp)\\n\\t\"\n"
                                       "\"movss  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  tanhf, .-tanhf\\n\"\n"
                                       ");\n";
    static const char final_source[] = "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl cbrt\\n\\t\"\n"
                                       "\".type  cbrt, @function\\n\"\n"
                                       "\"cbrt:\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"call   libm_cbrt_impl\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"sub    $8, %esp\\n\\t\"\n"
                                       "\"fstpl  (%esp)\\n\\t\"\n"
                                       "\"movsd  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  cbrt, .-cbrt\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl cbrtf\\n\\t\"\n"
                                       "\".type  cbrtf, @function\\n\"\n"
                                       "\"cbrtf:\\n\\t\"\n"
                                       "\"pushl  4(%esp)\\n\\t\"\n"
                                       "\"call   libm_cbrtf_impl\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"sub    $4, %esp\\n\\t\"\n"
                                       "\"fstps  (%esp)\\n\\t\"\n"
                                       "\"movss  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  cbrtf, .-cbrtf\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl hypot\\n\\t\"\n"
                                       "\".type  hypot, @function\\n\"\n"
                                       "\"hypot:\\n\\t\"\n"
                                       "\"pushl  16(%esp)\\n\\t\"\n"
                                       "\"pushl  16(%esp)\\n\\t\"\n"
                                       "\"pushl  16(%esp)\\n\\t\"\n"
                                       "\"pushl  16(%esp)\\n\\t\"\n"
                                       "\"call   libm_hypot_impl\\n\\t\"\n"
                                       "\"add    $16, %esp\\n\\t\"\n"
                                       "\"sub    $8, %esp\\n\\t\"\n"
                                       "\"fstpl  (%esp)\\n\\t\"\n"
                                       "\"movsd  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  hypot, .-hypot\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl hypotf\\n\\t\"\n"
                                       "\".type  hypotf, @function\\n\"\n"
                                       "\"hypotf:\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"call   libm_hypotf_impl\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"sub    $4, %esp\\n\\t\"\n"
                                       "\"fstps  (%esp)\\n\\t\"\n"
                                       "\"movss  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  hypotf, .-hypotf\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl nextafter\\n\\t\"\n"
                                       "\".type  nextafter, @function\\n\"\n"
                                       "\"nextafter:\\n\\t\"\n"
                                       "\"pushl  16(%esp)\\n\\t\"\n"
                                       "\"pushl  16(%esp)\\n\\t\"\n"
                                       "\"pushl  16(%esp)\\n\\t\"\n"
                                       "\"pushl  16(%esp)\\n\\t\"\n"
                                       "\"call   libm_nextafter_impl\\n\\t\"\n"
                                       "\"add    $16, %esp\\n\\t\"\n"
                                       "\"sub    $8, %esp\\n\\t\"\n"
                                       "\"fstpl  (%esp)\\n\\t\"\n"
                                       "\"movsd  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  nextafter, .-nextafter\\n\"\n"
                                       ");\n"
                                       "__asm__(\n"
                                       "\".text\\n\\t\"\n"
                                       "\".globl nextafterf\\n\\t\"\n"
                                       "\".type  nextafterf, @function\\n\"\n"
                                       "\"nextafterf:\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"pushl  8(%esp)\\n\\t\"\n"
                                       "\"call   libm_nextafterf_impl\\n\\t\"\n"
                                       "\"add    $8, %esp\\n\\t\"\n"
                                       "\"sub    $4, %esp\\n\\t\"\n"
                                       "\"fstps  (%esp)\\n\\t\"\n"
                                       "\"movss  (%esp), %xmm0\\n\\t\"\n"
                                       "\"add    $4, %esp\\n\\t\"\n"
                                       "\"ret\\n\\t\"\n"
                                       "\".size  nextafterf, .-nextafterf\\n\"\n"
                                       ");\n";
    static const char altered_pow[] = ".text\n\t.globl pow\n\t.type  pow, @function\n"
                                      "pow:\n\tpushl  12(%esp)\n\tpushl  16(%esp)\n\t"
                                      "pushl  16(%esp)\n\tpushl  16(%esp)\n\t"
                                      "call   libm_pow_impl\n\tadd    $16, %esp\n\t"
                                      "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
                                      "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
                                      "ret\n\t.size  pow, .-pow\n";
    static const char unsupported_message[] =
        "GNU file-scope assembly template is outside this i386 "
        "emission slice";
    char source[sizeof(declarations_source) + sizeof(unary_source) + sizeof(final_source) - 2u];
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_buffer_t *limited = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assemblies[18];
    ctool_c_binding_t mutant_bindings[36];
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 pow_binding = CTOOL_C_AST_NONE;
    ctool_u32 powf_binding = CTOOL_C_AST_NONE;
    ctool_u32 pow_impl_binding = CTOOL_C_AST_NONE;
    ctool_u32 powf_impl_binding = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    (void)memcpy(source, declarations_source, sizeof(declarations_source) - 1u);
    (void)memcpy(source + sizeof(declarations_source) - 1u, unary_source,
                 sizeof(unary_source) - 1u);
    (void)memcpy(source + sizeof(declarations_source) + sizeof(unary_source) - 2u, final_source,
                 sizeof(final_source));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/file-scope-cdecl-bridge-assembly-object.c", source,
                                    CTOOL_TRUE, &unit) ||
        unit.binding_count != 36u || unit.function_definition_count != 0u ||
        unit.file_assembly_count != 18u || unit.file_assemblies == NULL ||
        unit.assembly_count != 0u || unit.assemblies != NULL || unit.assembly_operand_count != 0u ||
        unit.assembly_operands != NULL || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "cdecl bridge file-scope assembly setup failed\n");
        if (job != NULL) {
            (void)ctool_job_render_diagnostics(job);
        }
        goto cleanup;
    }
    for (index = 0u; index < unit.binding_count; index++) {
        if (obj_test_string_equal(unit.bindings[index].name, "pow") != 0) {
            pow_binding = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "powf") != 0) {
            powf_binding = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "libm_pow_impl") != 0) {
            pow_impl_binding = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "libm_powf_impl") != 0) {
            powf_impl_binding = index;
        }
    }
    if (pow_binding == CTOOL_C_AST_NONE || powf_binding == CTOOL_C_AST_NONE ||
        pow_impl_binding == CTOOL_C_AST_NONE || powf_impl_binding == CTOOL_C_AST_NONE) {
        (void)fprintf(stderr, "cdecl bridge bindings differ\n");
        goto cleanup;
    }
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
    if (!obj_test_check_status(status, CTOOL_OK, "cdecl bridge file-scope buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first cdecl bridge object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat cdecl bridge object") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "cdecl bridge object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/file-scope-cdecl-bridge-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read cdecl bridge object") ||
        !validate_file_scope_cdecl_bridge_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.file_assemblies, sizeof(mutant_assemblies));
    mutant_assemblies[0].template_text = ctool_string(altered_pow);
    mutant = unit;
    mutant.file_assemblies = mutant_assemblies;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            unsupported_message, "cdecl bridge with changed stack displacement") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(mutant_bindings, unit.bindings, sizeof(mutant_bindings));
    mutant_bindings[pow_impl_binding].name = ctool_string("missing_pow_impl");
    mutant = unit;
    mutant.bindings = mutant_bindings;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
            "GNU cdecl bridge requires a matching external "
            "callee declaration",
            "cdecl bridge without callee declaration") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(mutant_bindings, unit.bindings, sizeof(mutant_bindings));
    mutant_bindings[pow_impl_binding].type = unit.bindings[powf_impl_binding].type;
    mutant = unit;
    mutant.bindings = mutant_bindings;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
            "GNU cdecl bridge does not match its external "
            "callee declaration",
            "cdecl bridge with wrong callee prototype") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(mutant_bindings, unit.bindings, sizeof(mutant_bindings));
    mutant_bindings[pow_binding].type = unit.bindings[powf_binding].type;
    mutant = unit;
    mutant.bindings = mutant_bindings;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
            "GNU file-scope assembly does not match its external "
            "function declaration",
            "cdecl bridge with wrong wrapper prototype") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.file_assemblies, sizeof(mutant_assemblies));
    mutant_assemblies[17].flags |= 0x80000000u;
    mutant = unit;
    mutant.file_assemblies = mutant_assemblies;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "cdecl bridge with forged flags") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    if (!obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                                       "limited cdecl bridge object") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "cdecl bridge recovery") ||
        ctool_buffer_view(failure).size != first_bytes.size ||
        memcmp(ctool_buffer_view(failure).data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "cdecl bridge recovery object differs\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    obj_test_dispose_unit_snapshot(&snapshot);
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
        (void)puts("file-scope-cdecl-bridges: ok");
        return 0;
    }
    return 1;
}

static int validate_dglibc_jump_symbol_decode(ctool_job_t *job, const ctool_elf32_section_t *text,
                                              const ctool_elf32_symbol_t *symbol,
                                              const ctool_u8 *expected, ctool_u32 expected_size,
                                              const ctool_u32 *instruction_sizes,
                                              const ctool_x86_mnemonic_t *mnemonics,
                                              ctool_u32 instruction_count) {
    ctool_u32 cursor = 0u;
    ctool_u32 index;
    if (job == NULL || text == NULL || symbol == NULL || expected == NULL ||
        instruction_sizes == NULL || mnemonics == NULL || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value || symbol->size != expected_size ||
        memcmp(text->contents.data + symbol->value, expected, (size_t)expected_size) != 0) {
        (void)fprintf(stderr, "dglibc jump function bytes differ: value=%u size=%u expected=%u\n",
                      symbol != NULL ? (unsigned int)symbol->value : 0u,
                      symbol != NULL ? (unsigned int)symbol->size : 0u,
                      (unsigned int)expected_size);
        return 0;
    }
    for (index = 0u; index < instruction_count; index++) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining;
        ctool_status_t status;
        if (cursor >= expected_size || instruction_sizes[index] > expected_size - cursor) {
            return 0;
        }
        remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed != instruction_sizes[index] ||
            decoded.encoding.size != instruction_sizes[index] ||
            decoded.instruction.mnemonic != mnemonics[index] ||
            memcmp(decoded.encoding.bytes, expected + cursor, (size_t)instruction_sizes[index]) !=
                0) {
            (void)fprintf(stderr, "dglibc jump decode differs at instruction %u and byte %u\n",
                          (unsigned int)index, (unsigned int)cursor);
            return 0;
        }
        cursor += decoded.consumed;
    }
    return cursor == expected_size ? 1 : 0;
}

static int validate_dglibc_jump_object(ctool_job_t *job, const ctool_elf32_object_t *object,
                                       ctool_bool corrected) {
    static const ctool_u8 corrected_setjmp_bytes[] = {
        0x8bu, 0x44u, 0x24u, 0x04u, 0x89u, 0x18u, 0x89u, 0x70u, 0x04u, 0x89u, 0x78u,
        0x08u, 0x89u, 0x68u, 0x0cu, 0x8du, 0x4cu, 0x24u, 0x04u, 0x89u, 0x48u, 0x10u,
        0x8bu, 0x0cu, 0x24u, 0x89u, 0x48u, 0x14u, 0x31u, 0xc0u, 0xc3u};
    static const ctool_u8 legacy_setjmp_bytes[] = {0x8bu, 0x44u, 0x24u, 0x04u, 0x89u, 0x18u, 0x89u,
                                                   0x70u, 0x04u, 0x89u, 0x78u, 0x08u, 0x89u, 0x68u,
                                                   0x0cu, 0x89u, 0x60u, 0x10u, 0x8bu, 0x0cu, 0x24u,
                                                   0x89u, 0x48u, 0x14u, 0x31u, 0xc0u, 0xc3u};
    static const ctool_u8 longjmp_bytes[] = {
        0x8bu, 0x44u, 0x24u, 0x04u, 0x8bu, 0x4cu, 0x24u, 0x08u, 0x85u, 0xc9u, 0x75u, 0x05u, 0xb9u,
        0x01u, 0x00u, 0x00u, 0x00u, 0x8bu, 0x18u, 0x8bu, 0x70u, 0x04u, 0x8bu, 0x78u, 0x08u, 0x8bu,
        0x68u, 0x0cu, 0x8bu, 0x60u, 0x10u, 0x8bu, 0x50u, 0x14u, 0x89u, 0xc8u, 0xffu, 0xe2u};
    static const ctool_u32 corrected_setjmp_sizes[] = {4u, 2u, 3u, 3u, 3u, 4u, 3u, 3u, 3u, 2u, 1u};
    static const ctool_u32 legacy_setjmp_sizes[] = {4u, 2u, 3u, 3u, 3u, 3u, 3u, 3u, 2u, 1u};
    static const ctool_u32 longjmp_sizes[] = {4u, 4u, 2u, 2u, 5u, 2u, 3u, 3u, 3u, 3u, 3u, 2u, 2u};
    static const ctool_x86_mnemonic_t corrected_setjmp_mnemonics[] = {
        CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEA, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV, CTOOL_X86_MN_XOR, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t legacy_setjmp_mnemonics[] = {
        CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_XOR, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t longjmp_mnemonics[] = {
        CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_TEST, CTOOL_X86_MN_JNE, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_JMP};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *setjmp_symbol = obj_test_find_symbol(object, "dg_setjmp");
    const ctool_elf32_symbol_t *longjmp_symbol = obj_test_find_symbol(object, "dg_longjmp");
    const ctool_u8 *setjmp_bytes =
        corrected == CTOOL_TRUE ? corrected_setjmp_bytes : legacy_setjmp_bytes;
    const ctool_u32 setjmp_size = corrected == CTOOL_TRUE
                                      ? (ctool_u32)sizeof(corrected_setjmp_bytes)
                                      : (ctool_u32)sizeof(legacy_setjmp_bytes);
    const ctool_u32 *setjmp_sizes =
        corrected == CTOOL_TRUE ? corrected_setjmp_sizes : legacy_setjmp_sizes;
    const ctool_x86_mnemonic_t *setjmp_mnemonics =
        corrected == CTOOL_TRUE ? corrected_setjmp_mnemonics : legacy_setjmp_mnemonics;
    const ctool_u32 setjmp_instruction_count =
        corrected == CTOOL_TRUE
            ? (ctool_u32)(sizeof(corrected_setjmp_sizes) / sizeof(corrected_setjmp_sizes[0]))
            : (ctool_u32)(sizeof(legacy_setjmp_sizes) / sizeof(legacy_setjmp_sizes[0]));
    if (text == NULL || text->contents.data == NULL ||
        text->contents.size != setjmp_size + (ctool_u32)sizeof(longjmp_bytes) ||
        object->relocation_count != 0u || setjmp_symbol == NULL || longjmp_symbol == NULL ||
        setjmp_symbol->binding != CTOOL_ELF32_BIND_GLOBAL ||
        longjmp_symbol->binding != CTOOL_ELF32_BIND_GLOBAL ||
        setjmp_symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        longjmp_symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        setjmp_symbol->visibility != CTOOL_ELF32_VIS_DEFAULT ||
        longjmp_symbol->visibility != CTOOL_ELF32_VIS_DEFAULT ||
        setjmp_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        longjmp_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        setjmp_symbol->section_file_index != text->file_index ||
        longjmp_symbol->section_file_index != text->file_index || setjmp_symbol->value != 0u ||
        setjmp_symbol->size != setjmp_size || longjmp_symbol->value != setjmp_size ||
        longjmp_symbol->size != (ctool_u32)sizeof(longjmp_bytes)) {
        (void)fprintf(stderr,
                      "dglibc jump object metadata differs: text=%u relocations=%u "
                      "setjmp=%u longjmp=%u\n",
                      text != NULL ? (unsigned int)text->contents.size : 0u,
                      (unsigned int)object->relocation_count, setjmp_symbol != NULL ? 1u : 0u,
                      longjmp_symbol != NULL ? 1u : 0u);
        if (setjmp_symbol != NULL) {
            (void)fprintf(stderr,
                          "dg_setjmp metadata: binding=%u type=%u visibility=%u "
                          "placement=%u section=%u value=%u size=%u\n",
                          (unsigned int)setjmp_symbol->binding, (unsigned int)setjmp_symbol->type,
                          (unsigned int)setjmp_symbol->visibility,
                          (unsigned int)setjmp_symbol->placement,
                          (unsigned int)setjmp_symbol->section_file_index,
                          (unsigned int)setjmp_symbol->value, (unsigned int)setjmp_symbol->size);
        }
        if (longjmp_symbol != NULL) {
            (void)fprintf(stderr,
                          "dg_longjmp metadata: binding=%u type=%u visibility=%u "
                          "placement=%u section=%u value=%u size=%u\n",
                          (unsigned int)longjmp_symbol->binding, (unsigned int)longjmp_symbol->type,
                          (unsigned int)longjmp_symbol->visibility,
                          (unsigned int)longjmp_symbol->placement,
                          (unsigned int)longjmp_symbol->section_file_index,
                          (unsigned int)longjmp_symbol->value, (unsigned int)longjmp_symbol->size);
        }
        if (text != NULL && text->contents.data != NULL) {
            ctool_u32 byte_index;
            (void)fputs("dglibc jump text:", stderr);
            for (byte_index = 0u; byte_index < text->contents.size; byte_index++) {
                (void)fprintf(stderr, " %02x", (unsigned int)text->contents.data[byte_index]);
            }
            (void)fputc('\n', stderr);
        }
        return 0;
    }
    return validate_dglibc_jump_symbol_decode(job, text, setjmp_symbol, setjmp_bytes, setjmp_size,
                                              setjmp_sizes, setjmp_mnemonics,
                                              setjmp_instruction_count) &&
                   validate_dglibc_jump_symbol_decode(
                       job, text, longjmp_symbol, longjmp_bytes, (ctool_u32)sizeof(longjmp_bytes),
                       longjmp_sizes, longjmp_mnemonics,
                       (ctool_u32)(sizeof(longjmp_sizes) / sizeof(longjmp_sizes[0])))
               ? 1
               : 0;
}

int run_dglibc_jump_assembly_object(const char *host_root) {
    static const char source[] = "int dg_setjmp(unsigned int env[6]) "
                                 "__attribute__((returns_twice));\n"
                                 "void dg_longjmp(unsigned int env[6], int value) "
                                 "__attribute__((noreturn));\n"
                                 "__asm__(\n"
                                 "  \".global dg_setjmp\\n\"\n"
                                 "  \"dg_setjmp:\\n\"\n"
                                 "  \"    movl  4(%esp), %eax\\n\"\n"
                                 "  \"    movl  %ebx,  0(%eax)\\n\"\n"
                                 "  \"    movl  %esi,  4(%eax)\\n\"\n"
                                 "  \"    movl  %edi,  8(%eax)\\n\"\n"
                                 "  \"    movl  %ebp, 12(%eax)\\n\"\n"
                                 "  \"    leal  4(%esp), %ecx\\n\"\n"
                                 "  \"    movl  %ecx, 16(%eax)\\n\"\n"
                                 "  \"    movl  (%esp), %ecx\\n\"\n"
                                 "  \"    movl  %ecx, 20(%eax)\\n\"\n"
                                 "  \"    xorl  %eax, %eax\\n\"\n"
                                 "  \"    ret\\n\"\n"
                                 "  \".global dg_longjmp\\n\"\n"
                                 "  \"dg_longjmp:\\n\"\n"
                                 "  \"    movl  4(%esp), %eax\\n\"\n"
                                 "  \"    movl  8(%esp), %ecx\\n\"\n"
                                 "  \"    testl %ecx, %ecx\\n\"\n"
                                 "  \"    jnz   1f\\n\"\n"
                                 "  \"    movl  $1, %ecx\\n\"\n"
                                 "  \"1:\\n\"\n"
                                 "  \"    movl  0(%eax), %ebx\\n\"\n"
                                 "  \"    movl  4(%eax), %esi\\n\"\n"
                                 "  \"    movl  8(%eax), %edi\\n\"\n"
                                 "  \"    movl 12(%eax), %ebp\\n\"\n"
                                 "  \"    movl 16(%eax), %esp\\n\"\n"
                                 "  \"    movl 20(%eax), %edx\\n\"\n"
                                 "  \"    movl  %ecx,  %eax\\n\"\n"
                                 "  \"    jmp  *%edx\\n\"\n"
                                 ");\n";
    static const char legacy_source[] = "int dg_setjmp(unsigned int env[6]);\n"
                                        "void dg_longjmp(unsigned int env[6], int value);\n"
                                        "__asm__(\n"
                                        "  \".global dg_setjmp\\n\"\n"
                                        "  \"dg_setjmp:\\n\"\n"
                                        "  \"    movl  4(%esp), %eax\\n\"\n"
                                        "  \"    movl  %ebx,  0(%eax)\\n\"\n"
                                        "  \"    movl  %esi,  4(%eax)\\n\"\n"
                                        "  \"    movl  %edi,  8(%eax)\\n\"\n"
                                        "  \"    movl  %ebp, 12(%eax)\\n\"\n"
                                        "  \"    movl  %esp, 16(%eax)\\n\"\n"
                                        "  \"    movl  (%esp), %ecx\\n\"\n"
                                        "  \"    movl  %ecx, 20(%eax)\\n\"\n"
                                        "  \"    xorl  %eax, %eax\\n\"\n"
                                        "  \"    ret\\n\"\n"
                                        "  \".global dg_longjmp\\n\"\n"
                                        "  \"dg_longjmp:\\n\"\n"
                                        "  \"    movl  4(%esp), %eax\\n\"\n"
                                        "  \"    movl  8(%esp), %ecx\\n\"\n"
                                        "  \"    testl %ecx, %ecx\\n\"\n"
                                        "  \"    jnz   1f\\n\"\n"
                                        "  \"    movl  $1, %ecx\\n\"\n"
                                        "  \"1:\\n\"\n"
                                        "  \"    movl  0(%eax), %ebx\\n\"\n"
                                        "  \"    movl  4(%eax), %esi\\n\"\n"
                                        "  \"    movl  8(%eax), %edi\\n\"\n"
                                        "  \"    movl 12(%eax), %ebp\\n\"\n"
                                        "  \"    movl 16(%eax), %esp\\n\"\n"
                                        "  \"    movl 20(%eax), %edx\\n\"\n"
                                        "  \"    movl  %ecx,  %eax\\n\"\n"
                                        "  \"    jmp  *%edx\\n\"\n"
                                        ");\n";
    static const char altered_template[] = ".global dg_setjmp\n"
                                           "dg_setjmp:\n"
                                           "    movl  4(%esp), %eax\n"
                                           "    movl  %ebx,  0(%eax)\n"
                                           "    movl  %esi,  4(%eax)\n"
                                           "    movl  %edi,  8(%eax)\n"
                                           "    movl  %ebp, 12(%eax)\n"
                                           "    leal  4(%esp), %ecx\n"
                                           "    movl  %ecx, 16(%eax)\n"
                                           "    movl  (%esp), %ecx\n"
                                           "    movl  %ecx, 20(%eax)\n"
                                           "    xorl  %eax, %eax\n"
                                           "    ret\n"
                                           ".global dg_longjmp\n"
                                           "dg_longjmp:\n"
                                           "    movl  4(%esp), %eax\n"
                                           "    movl  8(%esp), %ecx\n"
                                           "    testl %ecx, %ecx\n"
                                           "    jnz   1f\n"
                                           "    movl  $2, %ecx\n"
                                           "1:\n"
                                           "    movl  0(%eax), %ebx\n"
                                           "    movl  4(%eax), %esi\n"
                                           "    movl  8(%eax), %edi\n"
                                           "    movl 12(%eax), %ebp\n"
                                           "    movl 16(%eax), %esp\n"
                                           "    movl 20(%eax), %edx\n"
                                           "    movl  %ecx,  %eax\n"
                                           "    jmp  *%edx\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *legacy = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_buffer_t *limited = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t legacy_unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assembly;
    ctool_c_binding_t mutant_bindings[2];
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 setjmp_binding = CTOOL_C_AST_NONE;
    ctool_u32 longjmp_binding = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&legacy_unit, 0, sizeof(legacy_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/dglibc-jump-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        !obj_test_parse_source_mode(job, "/legacy-dglibc-jump-assembly-object.c", legacy_source,
                                    CTOOL_TRUE, &legacy_unit) ||
        unit.binding_count != (ctool_u32)(sizeof(mutant_bindings) / sizeof(mutant_bindings[0])) ||
        unit.file_assembly_count != 1u || unit.function_definition_count != 0u ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "dglibc jump assembly setup failed\n");
        if (job != NULL) {
            (void)ctool_job_render_diagnostics(job);
        }
        goto cleanup;
    }
    for (index = 0u; index < unit.binding_count; index++) {
        if (obj_test_string_equal(unit.bindings[index].name, "dg_setjmp") != 0) {
            setjmp_binding = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "dg_longjmp") != 0) {
            longjmp_binding = index;
        }
    }
    if (setjmp_binding == CTOOL_C_AST_NONE || longjmp_binding == CTOOL_C_AST_NONE) {
        (void)fprintf(stderr, "dglibc jump bindings differ\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &legacy);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "dglibc jump buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first dglibc jump object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat dglibc jump object") ||
        !obj_test_expect_object_success_preserves_unit(job, &legacy_unit, legacy,
                                                       "legacy dglibc jump object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "dglibc jump object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/dglibc-jump-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read dglibc jump object") ||
        !validate_dglibc_jump_object(job, &object, CTOOL_TRUE)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/legacy-dglibc-jump-assembly-object.o");
    object_source.contents = ctool_buffer_view(legacy);
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read legacy dglibc jump object") ||
        !validate_dglibc_jump_object(job, &object, CTOOL_FALSE)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    mutant_assembly = unit.file_assemblies[0];
    mutant_assembly.template_text = ctool_string(altered_template);
    mutant = unit;
    mutant.file_assemblies = &mutant_assembly;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU file-scope assembly template is outside this i386 "
            "emission slice",
            "dglibc jump with changed zero-value rule") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(mutant_bindings, unit.bindings, sizeof(mutant_bindings));
    mutant_bindings[longjmp_binding].name = ctool_string("missing_dg_longjmp");
    mutant = unit;
    mutant.bindings = mutant_bindings;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
            "GNU dglibc jump assembly requires matching external "
            "declarations",
            "dglibc jump without longjmp declaration") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(mutant_bindings, unit.bindings, sizeof(mutant_bindings));
    mutant_bindings[setjmp_binding].type = unit.bindings[longjmp_binding].type;
    mutant = unit;
    mutant.bindings = mutant_bindings;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
            "GNU dglibc jump assembly does not match its external "
            "function declarations",
            "dglibc jump with wrong setjmp prototype") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(mutant_bindings, unit.bindings, sizeof(mutant_bindings));
    mutant_bindings[setjmp_binding].attributes = 0u;
    mutant = unit;
    mutant.bindings = mutant_bindings;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
            "GNU dglibc jump assembly does not match its external "
            "function declarations",
            "corrected dglibc jump without returns_twice") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(mutant_bindings, unit.bindings, sizeof(mutant_bindings));
    mutant_bindings[longjmp_binding].attributes = 0u;
    mutant = unit;
    mutant.bindings = mutant_bindings;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
            "GNU dglibc jump assembly does not match its external "
            "function declarations",
            "corrected dglibc jump without noreturn") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    if (!obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                                       "limited dglibc jump object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "dglibc jump recovery") ||
        ctool_buffer_view(failure).size != first_bytes.size ||
        memcmp(ctool_buffer_view(failure).data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    obj_test_dispose_unit_snapshot(&snapshot);
    if (limited != NULL) {
        ctool_buffer_close(limited);
    }
    if (failure != NULL) {
        ctool_buffer_close(failure);
    }
    if (legacy != NULL) {
        ctool_buffer_close(legacy);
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
        (void)puts("dglibc-jump-assembly: ok");
        return 0;
    }
    return 1;
}
