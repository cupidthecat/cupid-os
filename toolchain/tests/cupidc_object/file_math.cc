/**
 * @file file_math.cc
 * @brief Verify rounding and remainder wrappers in file-scope assembly.
 *
 * Check the immediate fields and stack layout of each emitted wrapper.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "validation.h"

int file_scope_rounding_imm8_matches(const ctool_x86_operand_t *operand, ctool_u32 bits) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_IMMEDIATE &&
                   operand->width_bits == 32u && operand->encoding_bits == 8u &&
                   operand->as.value.kind == CTOOL_X86_VALUE_CONSTANT &&
                   operand->as.value.bits == bits && operand->as.value.addend == 0
               ? 1
               : 0;
}

static int file_scope_rounding_instruction_matches(const ctool_x86_instruction_t *instruction,
                                                   ctool_u32 step, ctool_u16 scalar_width,
                                                   ctool_i32 result_displacement,
                                                   ctool_u16 control_bits) {
    ctool_x86_mnemonic_t move = scalar_width == 32u ? CTOOL_X86_MN_MOVSS : CTOOL_X86_MN_MOVSD;
    if (instruction == NULL) {
        return 0;
    }
    switch (step) {
        case 0u:
            return instruction->mnemonic == CTOOL_X86_MN_FLD && instruction->operand_count == 1u &&
                           validate_x87_round_down_memory_operand(
                               &instruction->operands[0], scalar_width, NARROW_ORACLE_ESP, 4)
                       ? 1
                       : 0;
        case 1u:
            return instruction->mnemonic == CTOOL_X86_MN_SUB && instruction->operand_bits == 32u &&
                           instruction->operand_count == 2u &&
                           validate_x87_round_down_register_operand(
                               &instruction->operands[0], CTOOL_X86_REG_GPR32, NARROW_ORACLE_ESP) &&
                           file_scope_rounding_imm8_matches(&instruction->operands[1], 8u)
                       ? 1
                       : 0;
        case 2u:
            return instruction->mnemonic == CTOOL_X86_MN_FNSTCW &&
                           instruction->operand_count == 1u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 16u,
                                                                  NARROW_ORACLE_ESP, 0)
                       ? 1
                       : 0;
        case 3u:
            return instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_bits == 16u &&
                           instruction->operand_count == 2u &&
                           validate_x87_round_down_register_operand(
                               &instruction->operands[0], CTOOL_X86_REG_GPR16, NARROW_ORACLE_EAX) &&
                           validate_x87_round_down_memory_operand(&instruction->operands[1], 16u,
                                                                  NARROW_ORACLE_ESP, 0)
                       ? 1
                       : 0;
        case 4u:
            return instruction->mnemonic == CTOOL_X86_MN_AND && instruction->operand_bits == 16u &&
                           instruction->operand_count == 2u &&
                           validate_x87_round_down_register_operand(
                               &instruction->operands[0], CTOOL_X86_REG_GPR16, NARROW_ORACLE_EAX) &&
                           validate_x87_round_down_immediate_operand(&instruction->operands[1], 16u,
                                                                     0xf3ffu)
                       ? 1
                       : 0;
        case 5u:
            return control_bits != 0u && instruction->mnemonic == CTOOL_X86_MN_OR &&
                           instruction->operand_bits == 16u && instruction->operand_count == 2u &&
                           validate_x87_round_down_register_operand(
                               &instruction->operands[0], CTOOL_X86_REG_GPR16, NARROW_ORACLE_EAX) &&
                           validate_x87_round_down_immediate_operand(&instruction->operands[1], 16u,
                                                                     control_bits)
                       ? 1
                       : 0;
        case 6u:
            return instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_bits == 16u &&
                           instruction->operand_count == 2u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 16u,
                                                                  NARROW_ORACLE_ESP, 2) &&
                           validate_x87_round_down_register_operand(
                               &instruction->operands[1], CTOOL_X86_REG_GPR16, NARROW_ORACLE_EAX)
                       ? 1
                       : 0;
        case 7u:
            return instruction->mnemonic == CTOOL_X86_MN_FLDCW &&
                           instruction->operand_count == 1u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 16u,
                                                                  NARROW_ORACLE_ESP, 2)
                       ? 1
                       : 0;
        case 8u:
            return instruction->mnemonic == CTOOL_X86_MN_FRNDINT && instruction->operand_count == 0u
                       ? 1
                       : 0;
        case 9u:
            return instruction->mnemonic == CTOOL_X86_MN_FLDCW &&
                           instruction->operand_count == 1u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 16u,
                                                                  NARROW_ORACLE_ESP, 0)
                       ? 1
                       : 0;
        case 10u:
            return instruction->mnemonic == CTOOL_X86_MN_FSTP && instruction->operand_count == 1u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0],
                                                                  scalar_width, NARROW_ORACLE_ESP,
                                                                  result_displacement)
                       ? 1
                       : 0;
        case 11u:
            return instruction->mnemonic == move && instruction->operand_bits == 32u &&
                           instruction->operand_count == 2u &&
                           validate_x87_round_down_register_operand(&instruction->operands[0],
                                                                    CTOOL_X86_REG_XMM, 0u) &&
                           validate_x87_round_down_memory_operand(&instruction->operands[1],
                                                                  scalar_width, NARROW_ORACLE_ESP,
                                                                  result_displacement)
                       ? 1
                       : 0;
        case 12u:
            return instruction->mnemonic == CTOOL_X86_MN_ADD && instruction->operand_bits == 32u &&
                           instruction->operand_count == 2u &&
                           validate_x87_round_down_register_operand(
                               &instruction->operands[0], CTOOL_X86_REG_GPR32, NARROW_ORACLE_ESP) &&
                           file_scope_rounding_imm8_matches(&instruction->operands[1], 8u)
                       ? 1
                       : 0;
        case 13u:
            return instruction->mnemonic == CTOOL_X86_MN_RET && instruction->operand_count == 0u
                       ? 1
                       : 0;
        default:
            return 0;
    }
}

static int validate_file_scope_rounding_wrapper_decode(ctool_job_t *job,
                                                       const ctool_elf32_section_t *text,
                                                       const ctool_elf32_symbol_t *symbol,
                                                       ctool_bool single_precision,
                                                       ctool_u16 control_bits) {
    static const ctool_u8 double_control[] = {
        0xddu, 0x44u, 0x24u, 0x04u, 0x83u, 0xecu, 0x08u, 0xd9u, 0x3cu, 0x24u, 0x66u, 0x8bu,
        0x04u, 0x24u, 0x66u, 0x25u, 0xffu, 0xf3u, 0x66u, 0x0du, 0x00u, 0x00u, 0x66u, 0x89u,
        0x44u, 0x24u, 0x02u, 0xd9u, 0x6cu, 0x24u, 0x02u, 0xd9u, 0xfcu, 0xd9u, 0x2cu, 0x24u,
        0xddu, 0x1cu, 0x24u, 0xf2u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x08u, 0xc3u};
    static const ctool_u8 single_control[] = {
        0xd9u, 0x44u, 0x24u, 0x04u, 0x83u, 0xecu, 0x08u, 0xd9u, 0x3cu, 0x24u, 0x66u, 0x8bu, 0x04u,
        0x24u, 0x66u, 0x25u, 0xffu, 0xf3u, 0x66u, 0x0du, 0x00u, 0x00u, 0x66u, 0x89u, 0x44u, 0x24u,
        0x02u, 0xd9u, 0x6cu, 0x24u, 0x02u, 0xd9u, 0xfcu, 0xd9u, 0x2cu, 0x24u, 0xd9u, 0x5cu, 0x24u,
        0x04u, 0xf3u, 0x0fu, 0x10u, 0x44u, 0x24u, 0x04u, 0x83u, 0xc4u, 0x08u, 0xc3u};
    static const ctool_u8 double_nearest[] = {
        0xddu, 0x44u, 0x24u, 0x04u, 0x83u, 0xecu, 0x08u, 0xd9u, 0x3cu, 0x24u, 0x66u,
        0x8bu, 0x04u, 0x24u, 0x66u, 0x25u, 0xffu, 0xf3u, 0x66u, 0x89u, 0x44u, 0x24u,
        0x02u, 0xd9u, 0x6cu, 0x24u, 0x02u, 0xd9u, 0xfcu, 0xd9u, 0x2cu, 0x24u, 0xddu,
        0x1cu, 0x24u, 0xf2u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x08u, 0xc3u};
    static const ctool_u8 single_nearest[] = {
        0xd9u, 0x44u, 0x24u, 0x04u, 0x83u, 0xecu, 0x08u, 0xd9u, 0x3cu, 0x24u, 0x66u, 0x8bu,
        0x04u, 0x24u, 0x66u, 0x25u, 0xffu, 0xf3u, 0x66u, 0x89u, 0x44u, 0x24u, 0x02u, 0xd9u,
        0x6cu, 0x24u, 0x02u, 0xd9u, 0xfcu, 0xd9u, 0x2cu, 0x24u, 0xd9u, 0x5cu, 0x24u, 0x04u,
        0xf3u, 0x0fu, 0x10u, 0x44u, 0x24u, 0x04u, 0x83u, 0xc4u, 0x08u, 0xc3u};
    static const ctool_u32 double_control_sizes[] = {4u, 3u, 3u, 4u, 4u, 4u, 5u,
                                                     4u, 2u, 3u, 3u, 5u, 3u, 1u};
    static const ctool_u32 single_control_sizes[] = {4u, 3u, 3u, 4u, 4u, 4u, 5u,
                                                     4u, 2u, 3u, 4u, 6u, 3u, 1u};
    static const ctool_u32 double_nearest_sizes[] = {4u, 3u, 3u, 4u, 4u, 5u, 4u,
                                                     2u, 3u, 3u, 5u, 3u, 1u};
    static const ctool_u32 single_nearest_sizes[] = {4u, 3u, 3u, 4u, 4u, 5u, 4u,
                                                     2u, 3u, 4u, 6u, 3u, 1u};
    const ctool_u8 *template_bytes;
    const ctool_u32 *instruction_sizes;
    ctool_u32 expected_size;
    ctool_u32 instruction_count;
    ctool_u16 scalar_width = single_precision == CTOOL_TRUE ? 32u : 64u;
    ctool_i32 result_displacement = single_precision == CTOOL_TRUE ? 4 : 0;
    ctool_u8 expected[50];
    ctool_u32 cursor = 0u;
    ctool_u32 index;
    if (control_bits == 0u) {
        template_bytes = single_precision == CTOOL_TRUE ? single_nearest : double_nearest;
        instruction_sizes =
            single_precision == CTOOL_TRUE ? single_nearest_sizes : double_nearest_sizes;
        expected_size = single_precision == CTOOL_TRUE ? (ctool_u32)sizeof(single_nearest)
                                                       : (ctool_u32)sizeof(double_nearest);
        instruction_count = 13u;
    } else {
        template_bytes = single_precision == CTOOL_TRUE ? single_control : double_control;
        instruction_sizes =
            single_precision == CTOOL_TRUE ? single_control_sizes : double_control_sizes;
        expected_size = single_precision == CTOOL_TRUE ? (ctool_u32)sizeof(single_control)
                                                       : (ctool_u32)sizeof(double_control);
        instruction_count = 14u;
    }
    if (job == NULL || text == NULL || symbol == NULL ||
        expected_size > (ctool_u32)sizeof(expected) || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value || symbol->size != expected_size) {
        return 0;
    }
    (void)memcpy(expected, template_bytes, (size_t)expected_size);
    if (control_bits != 0u) {
        expected[20] = (ctool_u8)(control_bits & 0xffu);
        expected[21] = (ctool_u8)(control_bits >> 8u);
    }
    if (memcmp(text->contents.data + symbol->value, expected, (size_t)expected_size) != 0) {
        return 0;
    }
    for (index = 0u; index < instruction_count; index++) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_u32 step = control_bits == 0u && index >= 5u ? index + 1u : index;
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed != instruction_sizes[index] ||
            decoded.encoding.size != instruction_sizes[index] ||
            memcmp(decoded.encoding.bytes, expected + cursor, (size_t)instruction_sizes[index]) !=
                0 ||
            !file_scope_rounding_instruction_matches(&decoded.instruction, step, scalar_width,
                                                     result_displacement, control_bits)) {
            return 0;
        }
        cursor += decoded.consumed;
    }
    return cursor == expected_size ? 1 : 0;
}

static int validate_file_scope_fmod_wrapper_decode(ctool_job_t *job,
                                                   const ctool_elf32_section_t *text,
                                                   const ctool_elf32_symbol_t *symbol,
                                                   ctool_bool single_precision) {
    static const ctool_u8 double_bytes[] = {
        0xddu, 0x44u, 0x24u, 0x0cu, 0xddu, 0x44u, 0x24u, 0x04u, 0xd9u, 0xf8u, 0xdfu, 0xe0u,
        0x66u, 0xa9u, 0x00u, 0x04u, 0x75u, 0xf6u, 0xddu, 0xd9u, 0x83u, 0xecu, 0x08u, 0xddu,
        0x1cu, 0x24u, 0xf2u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x08u, 0xc3u};
    static const ctool_u8 single_bytes[] = {
        0xd9u, 0x44u, 0x24u, 0x08u, 0xd9u, 0x44u, 0x24u, 0x04u, 0xd9u, 0xf8u, 0xdfu, 0xe0u,
        0x66u, 0xa9u, 0x00u, 0x04u, 0x75u, 0xf6u, 0xddu, 0xd9u, 0x83u, 0xecu, 0x04u, 0xd9u,
        0x1cu, 0x24u, 0xf3u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x04u, 0xc3u};
    static const ctool_u32 instruction_sizes[] = {4u, 4u, 2u, 2u, 4u, 2u, 2u, 3u, 3u, 5u, 3u, 1u};
    static const ctool_x86_mnemonic_t mnemonics[] = {
        CTOOL_X86_MN_FLD,  CTOOL_X86_MN_FLD,   CTOOL_X86_MN_FPREM, CTOOL_X86_MN_FNSTSW,
        CTOOL_X86_MN_TEST, CTOOL_X86_MN_JNE,   CTOOL_X86_MN_FSTP,  CTOOL_X86_MN_SUB,
        CTOOL_X86_MN_FSTP, CTOOL_X86_MN_MOVSD, CTOOL_X86_MN_ADD,   CTOOL_X86_MN_RET};
    const ctool_u8 *expected = single_precision == CTOOL_TRUE ? single_bytes : double_bytes;
    ctool_u16 scalar_width = single_precision == CTOOL_TRUE ? 32u : 64u;
    ctool_i32 divisor_displacement = single_precision == CTOOL_TRUE ? 8 : 12;
    ctool_x86_mnemonic_t move =
        single_precision == CTOOL_TRUE ? CTOOL_X86_MN_MOVSS : CTOOL_X86_MN_MOVSD;
    ctool_u32 result_bytes = single_precision == CTOOL_TRUE ? 4u : 8u;
    ctool_u32 cursor = 0u;
    ctool_u32 index;
    if (job == NULL || text == NULL || symbol == NULL || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value ||
        symbol->size != (ctool_u32)sizeof(double_bytes) ||
        sizeof(double_bytes) != sizeof(single_bytes) ||
        memcmp(text->contents.data + symbol->value, expected, sizeof(double_bytes)) != 0) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(instruction_sizes) / sizeof(instruction_sizes[0]));
         index++) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed != instruction_sizes[index] ||
            decoded.encoding.size != instruction_sizes[index] ||
            memcmp(decoded.encoding.bytes, expected + cursor, (size_t)instruction_sizes[index]) !=
                0) {
            return 0;
        }
        instruction = &decoded.instruction;
        if ((index != 9u && instruction->mnemonic != mnemonics[index]) ||
            (index == 9u && instruction->mnemonic != move)) {
            return 0;
        }
        if (index == 0u || index == 1u) {
            ctool_i32 displacement = index == 0u ? divisor_displacement : 4;
            if (instruction->operand_count != 1u ||
                !validate_x87_round_down_memory_operand(&instruction->operands[0], scalar_width,
                                                        NARROW_ORACLE_ESP, displacement)) {
                return 0;
            }
        } else if (index == 2u || index == 11u) {
            if (instruction->operand_count != 0u) {
                return 0;
            }
        } else if (index == 3u) {
            if (instruction->operand_count != 1u ||
                !validate_x87_round_down_register_operand(&instruction->operands[0],
                                                          CTOOL_X86_REG_GPR16, NARROW_ORACLE_EAX)) {
                return 0;
            }
        } else if (index == 4u) {
            if (instruction->operand_bits != 16u || instruction->operand_count != 2u ||
                !validate_x87_round_down_register_operand(&instruction->operands[0],
                                                          CTOOL_X86_REG_GPR16, NARROW_ORACLE_EAX) ||
                !validate_x87_round_down_immediate_operand(&instruction->operands[1], 16u,
                                                           0x0400u)) {
                return 0;
            }
        } else if (index == 5u) {
            const ctool_x86_operand_t *operand = &instruction->operands[0];
            int8_t displacement;
            if (instruction->operand_count != 1u || operand->kind != CTOOL_X86_OPERAND_RELATIVE ||
                operand->width_bits != 8u || operand->encoding_bits != 8u ||
                operand->as.value.kind != CTOOL_X86_VALUE_CONSTANT ||
                decoded.encoding.field_count != 1u ||
                decoded.encoding.fields[0].kind != CTOOL_X86_FIELD_RELATIVE ||
                decoded.encoding.fields[0].byte_width != 1u) {
                return 0;
            }
            displacement = (int8_t)(ctool_u8)operand->as.value.bits;
            if (displacement != -10 || decoded.encoding.fields[0].encoded_addend != -10 ||
                (ctool_i32)cursor + (ctool_i32)decoded.consumed + (ctool_i32)displacement != 8) {
                return 0;
            }
        } else if (index == 6u) {
            if (instruction->operand_count != 1u ||
                !validate_x87_round_down_register_operand(&instruction->operands[0],
                                                          CTOOL_X86_REG_X87, 1u)) {
                return 0;
            }
        } else if (index == 7u || index == 10u) {
            if (instruction->operand_bits != 32u || instruction->operand_count != 2u ||
                !validate_x87_round_down_register_operand(&instruction->operands[0],
                                                          CTOOL_X86_REG_GPR32, NARROW_ORACLE_ESP) ||
                !file_scope_rounding_imm8_matches(&instruction->operands[1], result_bytes)) {
                return 0;
            }
        } else if (index == 8u) {
            if (instruction->operand_count != 1u ||
                !validate_x87_round_down_memory_operand(&instruction->operands[0], scalar_width,
                                                        NARROW_ORACLE_ESP, 0)) {
                return 0;
            }
        } else if (index == 9u) {
            if (instruction->operand_count != 2u ||
                !validate_x87_round_down_register_operand(&instruction->operands[0],
                                                          CTOOL_X86_REG_XMM, 0u) ||
                !validate_x87_round_down_memory_operand(&instruction->operands[1], scalar_width,
                                                        NARROW_ORACLE_ESP, 0)) {
                return 0;
            }
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size ? 1 : 0;
}

static int validate_file_scope_math_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0xf2u, 0x0fu, 0x10u, 0x44u, 0x24u, 0x04u, 0xf2u, 0x0fu, 0x51u, 0xc0u, 0xc3u, 0xf3u, 0x0fu,
        0x10u, 0x44u, 0x24u, 0x04u, 0xf3u, 0x0fu, 0x51u, 0xc0u, 0xc3u, 0xddu, 0x44u, 0x24u, 0x04u,
        0xd9u, 0xfeu, 0x83u, 0xecu, 0x08u, 0xddu, 0x1cu, 0x24u, 0xf2u, 0x0fu, 0x10u, 0x04u, 0x24u,
        0x83u, 0xc4u, 0x08u, 0xc3u, 0xd9u, 0x44u, 0x24u, 0x04u, 0xd9u, 0xfeu, 0x83u, 0xecu, 0x04u,
        0xd9u, 0x1cu, 0x24u, 0xf3u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x04u, 0xc3u, 0xddu,
        0x44u, 0x24u, 0x04u, 0xd9u, 0xffu, 0x83u, 0xecu, 0x08u, 0xddu, 0x1cu, 0x24u, 0xf2u, 0x0fu,
        0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x08u, 0xc3u, 0xd9u, 0x44u, 0x24u, 0x04u, 0xd9u, 0xffu,
        0x83u, 0xecu, 0x04u, 0xd9u, 0x1cu, 0x24u, 0xf3u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u, 0xc4u,
        0x04u, 0xc3u, 0xddu, 0x44u, 0x24u, 0x04u, 0xd9u, 0xf2u, 0xddu, 0xd8u, 0x83u, 0xecu, 0x08u,
        0xddu, 0x1cu, 0x24u, 0xf2u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x08u, 0xc3u, 0xd9u,
        0x44u, 0x24u, 0x04u, 0xd9u, 0xf2u, 0xddu, 0xd8u, 0x83u, 0xecu, 0x04u, 0xd9u, 0x1cu, 0x24u,
        0xf3u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x04u, 0xc3u, 0xddu, 0x44u, 0x24u, 0x04u,
        0xd9u, 0xe8u, 0xd9u, 0xf3u, 0x83u, 0xecu, 0x08u, 0xddu, 0x1cu, 0x24u, 0xf2u, 0x0fu, 0x10u,
        0x04u, 0x24u, 0x83u, 0xc4u, 0x08u, 0xc3u, 0xd9u, 0x44u, 0x24u, 0x04u, 0xd9u, 0xe8u, 0xd9u,
        0xf3u, 0x83u, 0xecu, 0x04u, 0xd9u, 0x1cu, 0x24u, 0xf3u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u,
        0xc4u, 0x04u, 0xc3u, 0xddu, 0x44u, 0x24u, 0x04u, 0xddu, 0x44u, 0x24u, 0x0cu, 0xd9u, 0xf3u,
        0x83u, 0xecu, 0x08u, 0xddu, 0x1cu, 0x24u, 0xf2u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u, 0xc4u,
        0x08u, 0xc3u, 0xd9u, 0x44u, 0x24u, 0x04u, 0xd9u, 0x44u, 0x24u, 0x08u, 0xd9u, 0xf3u, 0x83u,
        0xecu, 0x04u, 0xd9u, 0x1cu, 0x24u, 0xf3u, 0x0fu, 0x10u, 0x04u, 0x24u, 0x83u, 0xc4u, 0x04u,
        0xc3u};
    static const char *const names[] = {"sqrt",  "sqrtf",  "sin",  "sinf",  "cos",   "cosf",
                                        "tan",   "tanf",   "atan", "atanf", "atan2", "atan2f",
                                        "floor", "floorf", "ceil", "ceilf", "round", "roundf",
                                        "trunc", "truncf", "fmod", "fmodf"};
    static const ctool_u32 offsets[] = {0u,   11u,  22u,  43u,  64u,  85u,  106u, 129u,
                                        152u, 175u, 198u, 223u, 248u, 296u, 346u, 394u,
                                        444u, 488u, 534u, 582u, 632u, 667u};
    static const ctool_u32 sizes[] = {11u, 11u, 21u, 21u, 21u, 21u, 23u, 23u, 23u, 23u, 25u,
                                      25u, 48u, 50u, 48u, 50u, 44u, 46u, 48u, 50u, 35u, 35u};
    static const ctool_u16 control_bits[] = {0x0400u, 0x0400u, 0x0800u, 0x0800u,
                                             0u,      0u,      0x0c00u, 0x0c00u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 index;
    if (text == NULL || text->contents.data == NULL ||
        text->contents.size != (ctool_u32)sizeof(expected_text) + 384u + 70u ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        object->relocation_count != 0u) {
        (void)fprintf(stderr, "file-scope math text differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(names) / sizeof(names[0])); index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, names[index]);
        if (symbol == NULL || symbol->binding != CTOOL_ELF32_BIND_GLOBAL ||
            symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            symbol->visibility != CTOOL_ELF32_VIS_DEFAULT ||
            symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            symbol->section_file_index != text->file_index || symbol->value != offsets[index] ||
            symbol->size != sizes[index]) {
            (void)fprintf(stderr, "file-scope math symbol %s differs\n", names[index]);
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(control_bits) / sizeof(control_bits[0])); index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, names[12u + index]);
        if (!validate_file_scope_rounding_wrapper_decode(
                job, text, symbol, (index & 1u) != 0u ? CTOOL_TRUE : CTOOL_FALSE,
                control_bits[index])) {
            (void)fprintf(stderr, "file-scope rounding wrapper %s differs\n", names[12u + index]);
            return 0;
        }
    }
    if (!validate_file_scope_fmod_wrapper_decode(job, text, obj_test_find_symbol(object, "fmod"),
                                                 CTOOL_FALSE) ||
        !validate_file_scope_fmod_wrapper_decode(job, text, obj_test_find_symbol(object, "fmodf"),
                                                 CTOOL_TRUE)) {
        (void)fprintf(stderr, "file-scope fmod wrappers differ\n");
        return 0;
    }
    return 1;
}

int run_file_scope_assembly_object(const char *host_root) {
    static const char opening_source[] =
        "double sqrt(double); float sqrtf(float);\n"
        "double sin(double); float sinf(float);\n"
        "double cos(double); float cosf(float);\n"
        "double tan(double); float tanf(float);\n"
        "double atan(double); float atanf(float);\n"
        "double atan2(double, double); float atan2f(float, float);\n"
        "__asm__(\".text\\n\\t.globl sqrt\\n\\t.type  sqrt, @function\\n\"\n"
        "\"sqrt:\\n\\tmovsd  4(%esp), %xmm0\\n\\t\"\n"
        "\"sqrtsd %xmm0, %xmm0\\n\\tret\\n\\t.size  sqrt, .-sqrt\\n\");\n"
        "__asm__(\".text\\n\\t.globl sqrtf\\n\\t.type  sqrtf, @function\\n\"\n"
        "\"sqrtf:\\n\\tmovss  4(%esp), %xmm0\\n\\t\"\n"
        "\"sqrtss %xmm0, %xmm0\\n\\tret\\n\\t.size  sqrtf, .-sqrtf\\n\");\n"
        "__asm__(\".text\\n\\t.globl sin\\n\\t.type  sin, @function\\n\"\n"
        "\"sin:\\n\\tfldl   4(%esp)\\n\\tfsin\\n\\tsub    $8, %esp\\n\\t\"\n"
        "\"fstpl  (%esp)\\n\\tmovsd  (%esp), %xmm0\\n\\t\"\n"
        "\"add    $8, %esp\\n\\tret\\n\\t.size  sin, .-sin\\n\");\n"
        "__asm__(\".text\\n\\t.globl sinf\\n\\t.type  sinf, @function\\n\"\n"
        "\"sinf:\\n\\tflds   4(%esp)\\n\\tfsin\\n\\tsub    $4, %esp\\n\\t\"\n"
        "\"fstps  (%esp)\\n\\tmovss  (%esp), %xmm0\\n\\t\"\n"
        "\"add    $4, %esp\\n\\tret\\n\\t.size  sinf, .-sinf\\n\");\n"
        "__asm__(\".text\\n\\t.globl cos\\n\\t.type  cos, @function\\n\"\n"
        "\"cos:\\n\\tfldl   4(%esp)\\n\\tfcos\\n\\tsub    $8, %esp\\n\\t\"\n"
        "\"fstpl  (%esp)\\n\\tmovsd  (%esp), %xmm0\\n\\t\"\n"
        "\"add    $8, %esp\\n\\tret\\n\\t.size  cos, .-cos\\n\");\n"
        "__asm__(\".text\\n\\t.globl cosf\\n\\t.type  cosf, @function\\n\"\n"
        "\"cosf:\\n\\tflds   4(%esp)\\n\\tfcos\\n\\tsub    $4, %esp\\n\\t\"\n"
        "\"fstps  (%esp)\\n\\tmovss  (%esp), %xmm0\\n\\t\"\n"
        "\"add    $4, %esp\\n\\tret\\n\\t.size  cosf, .-cosf\\n\");\n"
        "__asm__(\".text\\n\\t.globl tan\\n\\t.type  tan, @function\\n\"\n"
        "\"tan:\\n\\tfldl   4(%esp)\\n\\tfptan\\n\\tfstp   %st(0)\\n\\t\"\n"
        "\"sub    $8, %esp\\n\\tfstpl  (%esp)\\n\\t\"\n"
        "\"movsd  (%esp), %xmm0\\n\\tadd    $8, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  tan, .-tan\\n\");\n"
        "__asm__(\".text\\n\\t.globl tanf\\n\\t.type  tanf, @function\\n\"\n"
        "\"tanf:\\n\\tflds   4(%esp)\\n\\tfptan\\n\\tfstp   %st(0)\\n\\t\"\n"
        "\"sub    $4, %esp\\n\\tfstps  (%esp)\\n\\t\"\n"
        "\"movss  (%esp), %xmm0\\n\\tadd    $4, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  tanf, .-tanf\\n\");\n"
        "__asm__(\".text\\n\\t.globl atan\\n\\t.type  atan, @function\\n\"\n"
        "\"atan:\\n\\tfldl   4(%esp)\\n\\tfld1\\n\\tfpatan\\n\\t\"\n"
        "\"sub    $8, %esp\\n\\tfstpl  (%esp)\\n\\t\"\n"
        "\"movsd  (%esp), %xmm0\\n\\tadd    $8, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  atan, .-atan\\n\");\n"
        "__asm__(\".text\\n\\t.globl atanf\\n\\t.type  atanf, @function\\n\"\n"
        "\"atanf:\\n\\tflds   4(%esp)\\n\\tfld1\\n\\tfpatan\\n\\t\"\n"
        "\"sub    $4, %esp\\n\\tfstps  (%esp)\\n\\t\"\n"
        "\"movss  (%esp), %xmm0\\n\\tadd    $4, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  atanf, .-atanf\\n\");\n"
        "__asm__(\".text\\n\\t.globl atan2\\n\\t.type  atan2, @function\\n\"\n"
        "\"atan2:\\n\\tfldl    4(%esp)\\n\\tfldl   12(%esp)\\n\\t\"\n"
        "\"fpatan\\n\\tsub    $8, %esp\\n\\tfstpl  (%esp)\\n\\t\"\n"
        "\"movsd  (%esp), %xmm0\\n\\tadd    $8, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  atan2, .-atan2\\n\");\n"
        "__asm__(\".text\\n\\t.globl atan2f\\n\\t.type  atan2f, @function\\n\"\n"
        "\"atan2f:\\n\\tflds    4(%esp)\\n\\tflds    8(%esp)\\n\\t\"\n"
        "\"fpatan\\n\\tsub    $4, %esp\\n\\tfstps  (%esp)\\n\\t\"\n"
        "\"movss  (%esp), %xmm0\\n\\tadd    $4, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  atan2f, .-atan2f\\n\");\n";
    static const char rounding_source[] =
        "double floor(double); float floorf(float);\n"
        "double ceil(double); float ceilf(float);\n"
        "double round(double); float roundf(float);\n"
        "double trunc(double); float truncf(float);\n"
        "__asm__(\".text\\n\\t.globl floor\\n\\t.type  floor, @function\\n\"\n"
        "\"floor:\\n\\tfldl   4(%esp)\\n\\tsub    $8, %esp\\n\\t\"\n"
        "\"fnstcw (%esp)\\n\\tmovw   (%esp), %ax\\n\\t\"\n"
        "\"andw   $0xF3FF, %ax\\n\\torw    $0x0400, %ax\\n\\t\"\n"
        "\"movw   %ax, 2(%esp)\\n\\tfldcw  2(%esp)\\n\\t\"\n"
        "\"frndint\\n\\tfldcw  (%esp)\\n\\tfstpl  (%esp)\\n\\t\"\n"
        "\"movsd  (%esp), %xmm0\\n\\tadd    $8, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  floor, .-floor\\n\");\n"
        "__asm__(\".text\\n\\t.globl floorf\\n\\t.type  floorf, @function\\n\"\n"
        "\"floorf:\\n\\tflds   4(%esp)\\n\\tsub    $8, %esp\\n\\t\"\n"
        "\"fnstcw (%esp)\\n\\tmovw   (%esp), %ax\\n\\t\"\n"
        "\"andw   $0xF3FF, %ax\\n\\torw    $0x0400, %ax\\n\\t\"\n"
        "\"movw   %ax, 2(%esp)\\n\\tfldcw  2(%esp)\\n\\t\"\n"
        "\"frndint\\n\\tfldcw  (%esp)\\n\\tfstps  4(%esp)\\n\\t\"\n"
        "\"movss  4(%esp), %xmm0\\n\\tadd    $8, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  floorf, .-floorf\\n\");\n"
        "__asm__(\".text\\n\\t.globl ceil\\n\\t.type  ceil, @function\\n\"\n"
        "\"ceil:\\n\\tfldl   4(%esp)\\n\\tsub    $8, %esp\\n\\t\"\n"
        "\"fnstcw (%esp)\\n\\tmovw   (%esp), %ax\\n\\t\"\n"
        "\"andw   $0xF3FF, %ax\\n\\torw    $0x0800, %ax\\n\\t\"\n"
        "\"movw   %ax, 2(%esp)\\n\\tfldcw  2(%esp)\\n\\t\"\n"
        "\"frndint\\n\\tfldcw  (%esp)\\n\\tfstpl  (%esp)\\n\\t\"\n"
        "\"movsd  (%esp), %xmm0\\n\\tadd    $8, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  ceil, .-ceil\\n\");\n"
        "__asm__(\".text\\n\\t.globl ceilf\\n\\t.type  ceilf, @function\\n\"\n"
        "\"ceilf:\\n\\tflds   4(%esp)\\n\\tsub    $8, %esp\\n\\t\"\n"
        "\"fnstcw (%esp)\\n\\tmovw   (%esp), %ax\\n\\t\"\n"
        "\"andw   $0xF3FF, %ax\\n\\torw    $0x0800, %ax\\n\\t\"\n"
        "\"movw   %ax, 2(%esp)\\n\\tfldcw  2(%esp)\\n\\t\"\n"
        "\"frndint\\n\\tfldcw  (%esp)\\n\\tfstps  4(%esp)\\n\\t\"\n"
        "\"movss  4(%esp), %xmm0\\n\\tadd    $8, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  ceilf, .-ceilf\\n\");\n"
        "__asm__(\".text\\n\\t.globl round\\n\\t.type  round, @function\\n\"\n"
        "\"round:\\n\\tfldl   4(%esp)\\n\\tsub    $8, %esp\\n\\t\"\n"
        "\"fnstcw (%esp)\\n\\tmovw   (%esp), %ax\\n\\t\"\n"
        "\"andw   $0xF3FF, %ax\\n\\tmovw   %ax, 2(%esp)\\n\\t\"\n"
        "\"fldcw  2(%esp)\\n\\tfrndint\\n\\tfldcw  (%esp)\\n\\t\"\n"
        "\"fstpl  (%esp)\\n\\tmovsd  (%esp), %xmm0\\n\\t\"\n"
        "\"add    $8, %esp\\n\\tret\\n\\t.size  round, .-round\\n\");\n"
        "__asm__(\".text\\n\\t.globl roundf\\n\\t.type  roundf, @function\\n\"\n"
        "\"roundf:\\n\\tflds   4(%esp)\\n\\tsub    $8, %esp\\n\\t\"\n"
        "\"fnstcw (%esp)\\n\\tmovw   (%esp), %ax\\n\\t\"\n"
        "\"andw   $0xF3FF, %ax\\n\\tmovw   %ax, 2(%esp)\\n\\t\"\n"
        "\"fldcw  2(%esp)\\n\\tfrndint\\n\\tfldcw  (%esp)\\n\\t\"\n"
        "\"fstps  4(%esp)\\n\\tmovss  4(%esp), %xmm0\\n\\t\"\n"
        "\"add    $8, %esp\\n\\tret\\n\\t.size  roundf, .-roundf\\n\");\n"
        "__asm__(\".text\\n\\t.globl trunc\\n\\t.type  trunc, @function\\n\"\n"
        "\"trunc:\\n\\tfldl   4(%esp)\\n\\tsub    $8, %esp\\n\\t\"\n"
        "\"fnstcw (%esp)\\n\\tmovw   (%esp), %ax\\n\\t\"\n"
        "\"andw   $0xF3FF, %ax\\n\\torw    $0x0C00, %ax\\n\\t\"\n"
        "\"movw   %ax, 2(%esp)\\n\\tfldcw  2(%esp)\\n\\t\"\n"
        "\"frndint\\n\\tfldcw  (%esp)\\n\\tfstpl  (%esp)\\n\\t\"\n"
        "\"movsd  (%esp), %xmm0\\n\\tadd    $8, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  trunc, .-trunc\\n\");\n"
        "__asm__(\".text\\n\\t.globl truncf\\n\\t.type  truncf, @function\\n\"\n"
        "\"truncf:\\n\\tflds   4(%esp)\\n\\tsub    $8, %esp\\n\\t\"\n"
        "\"fnstcw (%esp)\\n\\tmovw   (%esp), %ax\\n\\t\"\n"
        "\"andw   $0xF3FF, %ax\\n\\torw    $0x0C00, %ax\\n\\t\"\n"
        "\"movw   %ax, 2(%esp)\\n\\tfldcw  2(%esp)\\n\\t\"\n"
        "\"frndint\\n\\tfldcw  (%esp)\\n\\tfstps  4(%esp)\\n\\t\"\n"
        "\"movss  4(%esp), %xmm0\\n\\tadd    $8, %esp\\n\\t\"\n"
        "\"ret\\n\\t.size  truncf, .-truncf\\n\");\n";
    static const char remainder_source[] =
        "double fmod(double, double); float fmodf(float, float);\n"
        "__asm__(\".text\\n\\t.globl fmod\\n\\t.type  fmod, @function\\n\"\n"
        "\"fmod:\\n\\tfldl   12(%esp)\\n\\tfldl    4(%esp)\\n\\t\"\n"
        "\"1:\\n\\tfprem\\n\\tfnstsw %ax\\n\\t\"\n"
        "\"testw  $0x0400, %ax\\n\\tjnz    1b\\n\\t\"\n"
        "\"fstp   %st(1)\\n\\tsub    $8, %esp\\n\\t\"\n"
        "\"fstpl  (%esp)\\n\\tmovsd  (%esp), %xmm0\\n\\t\"\n"
        "\"add    $8, %esp\\n\\tret\\n\\t.size  fmod, .-fmod\\n\");\n"
        "__asm__(\".text\\n\\t.globl fmodf\\n\\t.type  fmodf, @function\\n\"\n"
        "\"fmodf:\\n\\tflds   8(%esp)\\n\\tflds   4(%esp)\\n\\t\"\n"
        "\"1:\\n\\tfprem\\n\\tfnstsw %ax\\n\\t\"\n"
        "\"testw  $0x0400, %ax\\n\\tjnz    1b\\n\\t\"\n"
        "\"fstp   %st(1)\\n\\tsub    $4, %esp\\n\\t\"\n"
        "\"fstps  (%esp)\\n\\tmovss  (%esp), %xmm0\\n\\t\"\n"
        "\"add    $4, %esp\\n\\tret\\n\\t.size  fmodf, .-fmodf\\n\");\n";
    char source[sizeof(opening_source) + sizeof(rounding_source) + sizeof(remainder_source) - 2u];
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assemblies[22];
    ctool_c_binding_t mutant_bindings[22];
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 floor_binding = CTOOL_C_AST_NONE;
    ctool_u32 floorf_binding = CTOOL_C_AST_NONE;
    ctool_u32 fmod_binding = CTOOL_C_AST_NONE;
    ctool_u32 fmodf_binding = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    (void)memcpy(source, opening_source, sizeof(opening_source) - 1u);
    (void)memcpy(source + sizeof(opening_source) - 1u, rounding_source,
                 sizeof(rounding_source) - 1u);
    (void)memcpy(source + sizeof(opening_source) + sizeof(rounding_source) - 2u, remainder_source,
                 sizeof(remainder_source));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/file-scope-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.binding_count != (ctool_u32)(sizeof(mutant_bindings) / sizeof(mutant_bindings[0])) ||
        unit.function_definition_count != 0u ||
        unit.file_assembly_count !=
            (ctool_u32)(sizeof(mutant_assemblies) / sizeof(mutant_assemblies[0])) ||
        unit.file_assemblies == NULL || unit.assembly_count != 0u || unit.assemblies != NULL ||
        unit.assembly_operand_count != 0u || unit.assembly_operands != NULL ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "file-scope assembly object setup failed\n");
        if (job != NULL) {
            (void)ctool_job_render_diagnostics(job);
        }
        goto cleanup;
    }
    for (index = 0u; index < unit.binding_count; index++) {
        if (obj_test_string_equal(unit.bindings[index].name, "floor") != 0) {
            floor_binding = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "floorf") != 0) {
            floorf_binding = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "fmod") != 0) {
            fmod_binding = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "fmodf") != 0) {
            fmodf_binding = index;
        }
    }
    if (floor_binding == CTOOL_C_AST_NONE || floorf_binding == CTOOL_C_AST_NONE ||
        fmod_binding == CTOOL_C_AST_NONE || fmodf_binding == CTOOL_C_AST_NONE) {
        (void)fprintf(stderr, "file-scope rounding bindings differ\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "file-scope assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first file-scope assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat file-scope assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "file-scope assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/file-scope-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read file-scope assembly object") ||
        !validate_file_scope_math_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.file_assemblies, sizeof(mutant_assemblies));
    mutant_assemblies[0].template_text = ctool_string(".section .rodata\n.long 1\n.text\n");
    mutant = unit;
    mutant.file_assemblies = mutant_assemblies;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_UNSUPPORTED,
                                        CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                                        "GNU file-scope assembly template is outside this i386 "
                                        "emission slice",
                                        "unsupported file-scope assembly template") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    mutant_assemblies[0] = unit.file_assemblies[0];
    mutant_assemblies[12].template_text =
        ctool_string(".text\n\t.globl floor\n\t.type  floor, @function\n"
                     "floor:\n\tfldl   4(%esp)\n\tsub    $8, %esp\n\t"
                     "fnstcw (%esp)\n\tmovw   (%esp), %ax\n\t"
                     "andw   $0xF7FF, %ax\n\torw    $0x0400, %ax\n\t"
                     "movw   %ax, 2(%esp)\n\tfldcw  2(%esp)\n\t"
                     "frndint\n\tfldcw  (%esp)\n\tfstpl  (%esp)\n\t"
                     "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
                     "ret\n\t.size  floor, .-floor\n");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_UNSUPPORTED,
                                        CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                                        "GNU file-scope assembly template is outside this i386 "
                                        "emission slice",
                                        "altered file-scope rounding control mask") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[12] = unit.file_assemblies[12];

    mutant_assemblies[20].template_text =
        ctool_string(".text\n\t.globl fmod\n\t.type  fmod, @function\n"
                     "fmod:\n\tfldl   12(%esp)\n\tfldl    4(%esp)\n\t"
                     "1:\n\tfprem\n\tfnstsw %ax\n\t"
                     "testw  $0x0200, %ax\n\tjnz    1b\n\t"
                     "fstp   %st(1)\n\tsub    $8, %esp\n\t"
                     "fstpl  (%esp)\n\tmovsd  (%esp), %xmm0\n\t"
                     "add    $8, %esp\n\tret\n\t.size  fmod, .-fmod\n");
    mutant = unit;
    mutant.file_assemblies = mutant_assemblies;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_UNSUPPORTED,
                                        CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                                        "GNU file-scope assembly template is outside this i386 "
                                        "emission slice",
                                        "altered file-scope fmod status mask") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[20] = unit.file_assemblies[20];

    (void)memcpy(mutant_bindings, unit.bindings, sizeof(mutant_bindings));
    mutant_bindings[floor_binding].type = unit.bindings[floorf_binding].type;
    mutant = unit;
    mutant.bindings = mutant_bindings;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_EMIT_DIAG_SYMBOL,
                                        "GNU file-scope assembly does not match its external "
                                        "function declaration",
                                        "floor wrapper with float prototype") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_bindings[floor_binding] = unit.bindings[floor_binding];
    mutant_bindings[fmod_binding].type = unit.bindings[fmodf_binding].type;
    mutant = unit;
    mutant.bindings = mutant_bindings;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_EMIT_DIAG_SYMBOL,
                                        "GNU file-scope assembly does not match its external "
                                        "function declaration",
                                        "fmod wrapper with float prototype") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "file-scope assembly recovery")) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    obj_test_dispose_unit_snapshot(&snapshot);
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
        (void)puts("file-scope-assembly: ok");
        return 0;
    }
    return 1;
}
