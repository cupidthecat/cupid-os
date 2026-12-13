/**
 * @file control.cc
 * @brief Check weak symbols, branches, switch tables and integer updates.
 *
 * Inspect branch targets and relocations in small control-flow fixtures.
 */

#include "contract.h"
#include "modes.h"

static const char switch_object_source[] = "typedef enum {\n"
                                           "  CTOOL_C_STORAGE_NONE = 0,\n"
                                           "  CTOOL_C_STORAGE_TYPEDEF,\n"
                                           "  CTOOL_C_STORAGE_EXTERN,\n"
                                           "  CTOOL_C_STORAGE_STATIC,\n"
                                           "  CTOOL_C_STORAGE_AUTO,\n"
                                           "  CTOOL_C_STORAGE_REGISTER\n"
                                           "} ctool_c_storage_class_t;\n"
                                           "typedef enum {\n"
                                           "  CFRONT_STORAGE_NONE = 0,\n"
                                           "  CFRONT_STORAGE_TYPEDEF,\n"
                                           "  CFRONT_STORAGE_EXTERN,\n"
                                           "  CFRONT_STORAGE_STATIC,\n"
                                           "  CFRONT_STORAGE_AUTO,\n"
                                           "  CFRONT_STORAGE_REGISTER\n"
                                           "} cfront_storage_t;\n"
                                           "static ctool_c_storage_class_t cfront_public_storage(\n"
                                           "    cfront_storage_t storage) {\n"
                                           "  switch (storage) {\n"
                                           "  case CFRONT_STORAGE_TYPEDEF:\n"
                                           "    return CTOOL_C_STORAGE_TYPEDEF;\n"
                                           "  case CFRONT_STORAGE_EXTERN:\n"
                                           "    return CTOOL_C_STORAGE_EXTERN;\n"
                                           "  case CFRONT_STORAGE_STATIC:\n"
                                           "    return CTOOL_C_STORAGE_STATIC;\n"
                                           "  case CFRONT_STORAGE_AUTO:\n"
                                           "    return CTOOL_C_STORAGE_AUTO;\n"
                                           "  case CFRONT_STORAGE_REGISTER:\n"
                                           "    return CTOOL_C_STORAGE_REGISTER;\n"
                                           "  case CFRONT_STORAGE_NONE:\n"
                                           "  default:\n"
                                           "    return CTOOL_C_STORAGE_NONE;\n"
                                           "  }\n"
                                           "}\n";

static const char integer_mutation_object_source[] =
    "static unsigned int mutation_state;\n"
    "int prefix_update(int value) { return ++value; }\n"
    "unsigned int postfix_update(unsigned int value) { return value--; }\n"
    "unsigned int compound_update(unsigned int value) {\n"
    "  value *= 2u;\n"
    "  value >>= 1u;\n"
    "  return value;\n"
    "}\n"
    "unsigned int file_update(void) { return mutation_state++; }\n";

static int validate_direct_goto_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 forward_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x05u, 0x00u, 0x00u, 0x00u, 0xe9u,
        0x08u, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x58u,
        0xc9u, 0xc3u, 0x68u, 0x02u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u,
    };
    static const ctool_x86_mnemonic_t forward_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,    CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET,
    };
    static const ctool_u32 forward_targets[] = {24u, 32u};
    static const ctool_u8 backward_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u,
        0x0fu, 0x84u, 0x23u, 0x00u, 0x00u, 0x00u, 0x8du, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u,
        0x58u, 0x29u, 0xc8u, 0x89u, 0xc1u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0xe9u, 0xcdu, 0xffu,
        0xffu, 0xffu, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u,
    };
    static const ctool_x86_mnemonic_t backward_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,   CTOOL_X86_MN_LEA,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_SUB,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_JMP,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET,
    };
    static const ctool_u32 backward_targets[] = {54u, 3u};
    static const ctool_u8 terminal_if_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0xe9u, 0x0eu, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u,
        0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x08u, 0x00u, 0x00u, 0x00u, 0x68u, 0x03u, 0x00u, 0x00u,
        0x00u, 0x58u, 0xc9u, 0xc3u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 terminal_while_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0xe9u, 0x0eu, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u,
        0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x08u, 0x00u, 0x00u, 0x00u, 0x68u, 0x04u, 0x00u, 0x00u,
        0x00u, 0x58u, 0xc9u, 0xc3u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t terminal_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_JMP, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 terminal_targets[] = {22u, 30u};
    static const ctool_u8 declaration_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x04u, 0xe9u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x8du, 0x45u, 0xfcu, 0x50u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x89u,
        0xc1u, 0x58u, 0x89u, 0x08u, 0x8bu, 0x45u, 0xfcu, 0x89u, 0xc0u, 0xc9u, 0xc3u,
    };
    static const ctool_x86_mnemonic_t declaration_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_SUB,   CTOOL_X86_MN_JMP, CTOOL_X86_MN_LEA,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET,
    };
    static const ctool_u32 declaration_targets[] = {11u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *forward = obj_test_find_symbol(object, "object_goto");
    const ctool_elf32_symbol_t *backward = obj_test_find_symbol(object, "object_backward");
    const ctool_elf32_symbol_t *terminal_if = obj_test_find_symbol(object, "object_terminal_if");
    const ctool_elf32_symbol_t *terminal_while =
        obj_test_find_symbol(object, "object_terminal_while");
    const ctool_elf32_symbol_t *declaration =
        obj_test_find_symbol(object, "object_label_declaration");
    if (text == NULL || rel_text != NULL || forward == NULL || backward == NULL ||
        terminal_if == NULL || terminal_while == NULL || declaration == NULL ||
        text->contents.size !=
            (ctool_u32)(sizeof(forward_bytes) + sizeof(backward_bytes) + sizeof(terminal_if_bytes) +
                        sizeof(terminal_while_bytes) + sizeof(declaration_bytes)) ||
        text->relocation_count != 0u || object->symbol_count != 6u ||
        object->relocation_count != 0u ||
        !obj_test_symbol_matches(forward, 1u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(forward_bytes)) ||
        !obj_test_symbol_matches(backward, 2u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
                                 (ctool_u32)sizeof(forward_bytes),
                                 (ctool_u32)sizeof(backward_bytes)) ||
        !obj_test_symbol_matches(terminal_if, 3u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index,
                                 (ctool_u32)(sizeof(forward_bytes) + sizeof(backward_bytes)),
                                 (ctool_u32)sizeof(terminal_if_bytes)) ||
        !obj_test_symbol_matches(
            terminal_while, 4u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
            CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
            (ctool_u32)(sizeof(forward_bytes) + sizeof(backward_bytes) + sizeof(terminal_if_bytes)),
            (ctool_u32)sizeof(terminal_while_bytes)) ||
        !obj_test_symbol_matches(
            declaration, 5u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
            CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
            (ctool_u32)(sizeof(forward_bytes) + sizeof(backward_bytes) + sizeof(terminal_if_bytes) +
                        sizeof(terminal_while_bytes)),
            (ctool_u32)sizeof(declaration_bytes)) ||
        !obj_test_decode_function(
            job, text, forward, forward_instructions,
            (ctool_u32)(sizeof(forward_instructions) / sizeof(forward_instructions[0])),
            forward_bytes, (ctool_u32)sizeof(forward_bytes), forward_targets,
            (ctool_u32)(sizeof(forward_targets) / sizeof(forward_targets[0])), "object_goto") ||
        !obj_test_decode_function(
            job, text, backward, backward_instructions,
            (ctool_u32)(sizeof(backward_instructions) / sizeof(backward_instructions[0])),
            backward_bytes, (ctool_u32)sizeof(backward_bytes), backward_targets,
            (ctool_u32)(sizeof(backward_targets) / sizeof(backward_targets[0])),
            "object_backward") ||
        !obj_test_decode_function(
            job, text, terminal_if, terminal_instructions,
            (ctool_u32)(sizeof(terminal_instructions) / sizeof(terminal_instructions[0])),
            terminal_if_bytes, (ctool_u32)sizeof(terminal_if_bytes), terminal_targets,
            (ctool_u32)(sizeof(terminal_targets) / sizeof(terminal_targets[0])),
            "object_terminal_if") ||
        !obj_test_decode_function(
            job, text, terminal_while, terminal_instructions,
            (ctool_u32)(sizeof(terminal_instructions) / sizeof(terminal_instructions[0])),
            terminal_while_bytes, (ctool_u32)sizeof(terminal_while_bytes), terminal_targets,
            (ctool_u32)(sizeof(terminal_targets) / sizeof(terminal_targets[0])),
            "object_terminal_while") ||
        !obj_test_decode_function(
            job, text, declaration, declaration_instructions,
            (ctool_u32)(sizeof(declaration_instructions) / sizeof(declaration_instructions[0])),
            declaration_bytes, (ctool_u32)sizeof(declaration_bytes), declaration_targets,
            (ctool_u32)(sizeof(declaration_targets) / sizeof(declaration_targets[0])),
            "object_label_declaration")) {
        (void)fprintf(stderr, "direct goto object differs\n");
        return 0;
    }
    return 1;
}

static int validate_switch_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x50u, 0x50u,
        0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x94u, 0xc0u, 0x0fu,
        0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x06u, 0x00u, 0x00u, 0x00u, 0x58u,
        0xe9u, 0xb0u, 0x00u, 0x00u, 0x00u, 0x58u, 0x50u, 0x50u, 0x68u, 0x02u, 0x00u, 0x00u, 0x00u,
        0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u,
        0xc0u, 0x0fu, 0x84u, 0x06u, 0x00u, 0x00u, 0x00u, 0x58u, 0xe9u, 0x96u, 0x00u, 0x00u, 0x00u,
        0x58u, 0x50u, 0x50u, 0x68u, 0x03u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu,
        0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x06u, 0x00u,
        0x00u, 0x00u, 0x58u, 0xe9u, 0x7cu, 0x00u, 0x00u, 0x00u, 0x58u, 0x50u, 0x50u, 0x68u, 0x04u,
        0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u,
        0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x06u, 0x00u, 0x00u, 0x00u, 0x58u, 0xe9u, 0x62u,
        0x00u, 0x00u, 0x00u, 0x58u, 0x50u, 0x50u, 0x68u, 0x05u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u,
        0x39u, 0xc8u, 0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu,
        0x84u, 0x06u, 0x00u, 0x00u, 0x00u, 0x58u, 0xe9u, 0x48u, 0x00u, 0x00u, 0x00u, 0x58u, 0x50u,
        0x50u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x94u, 0xc0u,
        0x0fu, 0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x06u, 0x00u, 0x00u, 0x00u,
        0x58u, 0xe9u, 0x2eu, 0x00u, 0x00u, 0x00u, 0x58u, 0xe9u, 0x28u, 0x00u, 0x00u, 0x00u, 0x68u,
        0x01u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x68u, 0x02u, 0x00u, 0x00u, 0x00u, 0x58u,
        0xc9u, 0xc3u, 0x68u, 0x03u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x68u, 0x04u, 0x00u,
        0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x68u, 0x05u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u,
        0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "cfront_public_storage");
    ctool_u32 cursor = 0u;
    ctool_u32 comparison_count = 0u;
    ctool_u32 conditional_branch_count = 0u;
    ctool_u32 jump_count = 0u;
    ctool_u32 return_count = 0u;
    if (text == NULL || rel_text != NULL || function == NULL || object->symbol_count != 2u ||
        object->relocation_count != 0u || text->relocation_count != 0u || function->value != 0u ||
        function->size != (ctool_u32)sizeof(expected_text) ||
        function->size != text->contents.size ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        !obj_test_symbol_matches(function, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 function->size)) {
        (void)fprintf(stderr, "switch object inventory differs\n");
        return 0;
    }
    while (cursor < function->size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + function->value + cursor, function->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "switch object decode failed at %u\n", cursor);
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_CMP) {
            comparison_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_JE ||
                   decoded.instruction.mnemonic == CTOOL_X86_MN_JMP) {
            int64_t target;
            int32_t displacement;
            if (decoded.instruction.operand_count != 1u ||
                decoded.instruction.operands[0].kind != CTOOL_X86_OPERAND_RELATIVE ||
                decoded.instruction.operands[0].as.value.kind != CTOOL_X86_VALUE_CONSTANT) {
                (void)fprintf(stderr, "switch object branch shape differs\n");
                return 0;
            }
            displacement = (int32_t)decoded.instruction.operands[0].as.value.bits;
            target = (int64_t)cursor + (int64_t)decoded.consumed + (int64_t)displacement;
            if (target < 0 || target >= (int64_t)function->size) {
                (void)fprintf(stderr, "switch object branch target differs\n");
                return 0;
            }
            if (decoded.instruction.mnemonic == CTOOL_X86_MN_JE) {
                conditional_branch_count++;
            } else {
                jump_count++;
            }
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != function->size || comparison_count != 6u || conditional_branch_count != 6u ||
        jump_count != 7u || return_count != 6u) {
        (void)fprintf(stderr,
                      "switch object operations differ: cmp=%u je=%u jmp=%u "
                      "ret=%u size=%u\n",
                      comparison_count, conditional_branch_count, jump_count, return_count,
                      function->size);
        return 0;
    }
    return 1;
}

static int validate_integer_mutation_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0x55u, 0x89u, 0xe5u, 0x8du, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x50u, 0x50u,
        0x58u, 0x8bu, 0x00u, 0x50u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x01u, 0xc8u,
        0x89u, 0xc1u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8du,
        0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x50u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u,
        0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x29u, 0xc8u, 0x89u, 0xc1u, 0x58u, 0x89u,
        0x08u, 0x51u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x01u, 0xc8u, 0x89u, 0xc0u,
        0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8du, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u,
        0x50u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u, 0x68u, 0x02u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u,
        0x0fu, 0xafu, 0xc1u, 0x89u, 0xc1u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0x8du, 0x85u, 0x08u,
        0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x50u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u, 0x68u, 0x01u,
        0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0xd3u, 0xe8u, 0x89u, 0xc1u, 0x58u, 0x89u, 0x08u, 0x51u,
        0x58u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u, 0x55u, 0x89u,
        0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0x50u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u,
        0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x01u, 0xc8u, 0x89u, 0xc1u, 0x58u, 0x89u,
        0x08u, 0x51u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x29u, 0xc8u, 0x89u, 0xc0u,
        0xc9u, 0xc3u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *state = obj_test_find_symbol(object, "mutation_state");
    const ctool_elf32_symbol_t *prefix = obj_test_find_symbol(object, "prefix_update");
    const ctool_elf32_symbol_t *postfix = obj_test_find_symbol(object, "postfix_update");
    const ctool_elf32_symbol_t *compound = obj_test_find_symbol(object, "compound_update");
    const ctool_elf32_symbol_t *file = obj_test_find_symbol(object, "file_update");
    ctool_u32 cursor = 0u;
    ctool_u32 add_count = 0u;
    ctool_u32 subtract_count = 0u;
    ctool_u32 multiply_count = 0u;
    ctool_u32 shift_count = 0u;
    ctool_u32 return_count = 0u;
    if (text == NULL || bss == NULL || rel_text == NULL || state == NULL || prefix == NULL ||
        postfix == NULL || compound == NULL || file == NULL || text->contents.data == NULL ||
        text->contents.size != (ctool_u32)sizeof(expected_text) ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        text->relocation_first != 0u || text->relocation_count != 1u ||
        bss->type != CTOOL_ELF32_SHT_NOBITS || bss->alignment != 4u || bss->size != 4u ||
        bss->contents.size != 0u || object->symbol_count != 6u || object->relocation_count != 1u ||
        object->relocations == NULL ||
        !obj_test_symbol_matches(state, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(prefix, 2u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u, 35u) ||
        !obj_test_symbol_matches(postfix, 3u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 35u, 45u) ||
        !obj_test_symbol_matches(compound, 4u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 80u, 74u) ||
        !obj_test_symbol_matches(file, 5u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 154u, 43u) ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].offset != 158u ||
        object->relocations[0].symbol_file_index != state->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != 0) {
        (void)fprintf(stderr, "integer mutation object inventory differs\n");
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
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "integer mutation object decode failed at %u\n", cursor);
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_ADD) {
            add_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_SUB) {
            subtract_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_IMUL) {
            multiply_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_SHR) {
            shift_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size || add_count != 3u || subtract_count != 2u ||
        multiply_count != 1u || shift_count != 1u || return_count != 4u) {
        (void)fprintf(stderr, "integer mutation object operations differ\n");
        return 0;
    }
    return 1;
}

int run_weak_symbols(const char *host_root) {
    static const char source[] = "extern int weak_import __attribute__((weak));\n"
                                 "extern int unused_weak __attribute__((weak));\n"
                                 "int weak_data __attribute__((weak)) = 7;\n"
                                 "int weak_function(void) __attribute__((weak));\n"
                                 "int weak_function(void) { return weak_data + weak_import; }\n"
                                 "int ordinary_data = 1;\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_binding_t *invalid_bindings = (ctool_c_binding_t *)0;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    const ctool_elf32_symbol_t *weak_import;
    const ctool_elf32_symbol_t *weak_data;
    const ctool_elf32_symbol_t *weak_function;
    const ctool_elf32_symbol_t *ordinary_data;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 weak_binding = CTOOL_C_AST_NONE;
    ctool_u32 unused_weak_binding = CTOOL_C_AST_NONE;
    ctool_u32 binding_index;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/weak-symbols.c", source, CTOOL_TRUE, &unit) ||
        unit.binding_count != 5u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "weak symbols object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "weak symbols object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first weak symbols object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat weak symbols object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "weak symbols object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/weak-symbols.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    weak_import = status == CTOOL_OK ? obj_test_find_symbol(&object, "weak_import")
                                     : (const ctool_elf32_symbol_t *)0;
    weak_data = status == CTOOL_OK ? obj_test_find_symbol(&object, "weak_data")
                                   : (const ctool_elf32_symbol_t *)0;
    weak_function = status == CTOOL_OK ? obj_test_find_symbol(&object, "weak_function")
                                       : (const ctool_elf32_symbol_t *)0;
    ordinary_data = status == CTOOL_OK ? obj_test_find_symbol(&object, "ordinary_data")
                                       : (const ctool_elf32_symbol_t *)0;
    if (!obj_test_check_status(status, CTOOL_OK, "read weak symbols object") ||
        weak_import == (const ctool_elf32_symbol_t *)0 ||
        weak_import->binding != CTOOL_ELF32_BIND_WEAK ||
        weak_import->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        weak_import->placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        weak_data == (const ctool_elf32_symbol_t *)0 ||
        weak_data->binding != CTOOL_ELF32_BIND_WEAK ||
        weak_data->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        weak_data->placement != CTOOL_ELF32_SYMBOL_DEFINED || weak_data->size != 4u ||
        weak_function == (const ctool_elf32_symbol_t *)0 ||
        weak_function->binding != CTOOL_ELF32_BIND_WEAK ||
        weak_function->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        weak_function->placement != CTOOL_ELF32_SYMBOL_DEFINED || weak_function->size == 0u ||
        ordinary_data == (const ctool_elf32_symbol_t *)0 ||
        ordinary_data->binding != CTOOL_ELF32_BIND_GLOBAL ||
        ordinary_data->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        ordinary_data->placement != CTOOL_ELF32_SYMBOL_DEFINED || ordinary_data->size != 4u) {
        (void)fprintf(stderr, "weak ELF symbol metadata differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (obj_test_copy_array(unit.bindings, unit.binding_count, sizeof(*unit.bindings),
                            (void **)&invalid_bindings) == 0) {
        (void)fprintf(stderr, "weak invalid binding copy failed\n");
        goto cleanup;
    }
    for (binding_index = 0u; binding_index < unit.binding_count; binding_index++) {
        if (obj_test_string_equal(unit.bindings[binding_index].name, "weak_data") != 0) {
            weak_binding = binding_index;
        }
        if (obj_test_string_equal(unit.bindings[binding_index].name, "unused_weak") != 0) {
            unused_weak_binding = binding_index;
        }
    }
    if (weak_binding == CTOOL_C_AST_NONE || unused_weak_binding == CTOOL_C_AST_NONE ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        (void)fprintf(stderr, "weak invalid object setup failed\n");
        goto cleanup;
    }
    invalid_bindings[weak_binding].linkage = CTOOL_C_LINKAGE_INTERNAL;
    invalid_unit = unit;
    invalid_unit.bindings = invalid_bindings;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "internal weak symbol object") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    (void)memcpy(invalid_bindings, unit.bindings,
                 (size_t)unit.binding_count * sizeof(*invalid_bindings));
    invalid_bindings[unused_weak_binding].linkage = CTOOL_C_LINKAGE_INTERNAL;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "unused internal weak declaration")) {
        goto cleanup;
    }
    (void)memcpy(invalid_bindings, unit.bindings,
                 (size_t)unit.binding_count * sizeof(*invalid_bindings));
    invalid_bindings[unused_weak_binding].kind = CTOOL_C_BINDING_TYPEDEF;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "weak public typedef object")) {
        goto cleanup;
    }
    if (!obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "weak symbol object recovery")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "weak symbol object recovery differs\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_bindings);
    obj_test_dispose_unit_snapshot(&snapshot);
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
        (void)puts("weak-symbols: ok");
        return 0;
    }
    return 1;
}

int run_static_typed_null(const char *host_root) {
    static const char source[] = "static char *strtok_state = (char *)0;\n"
                                 "char *strtok_current(void) { return strtok_state; }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    const ctool_elf32_section_t *bss;
    const ctool_elf32_symbol_t *state;
    const ctool_elf32_symbol_t *current;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/static-typed-null.c", source, &unit) ||
        unit.binding_count != 2u || unit.object_definition_count != 1u ||
        unit.function_definition_count != 1u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "static typed null object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "static typed null buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first static typed null object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat static typed null object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "static typed null object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/static-typed-null.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    bss = status == CTOOL_OK ? obj_test_find_section(&object, ".bss")
                             : (const ctool_elf32_section_t *)0;
    state = status == CTOOL_OK ? obj_test_find_symbol(&object, "strtok_state")
                               : (const ctool_elf32_symbol_t *)0;
    current = status == CTOOL_OK ? obj_test_find_symbol(&object, "strtok_current")
                                 : (const ctool_elf32_symbol_t *)0;
    if (!obj_test_check_status(status, CTOOL_OK, "read static typed null object") ||
        bss == (const ctool_elf32_section_t *)0 || bss->size < 4u ||
        state == (const ctool_elf32_symbol_t *)0 || state->binding != CTOOL_ELF32_BIND_LOCAL ||
        state->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        state->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        state->section_file_index != bss->file_index || state->size != 4u ||
        current == (const ctool_elf32_symbol_t *)0 || current->binding != CTOOL_ELF32_BIND_GLOBAL ||
        current->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        current->placement != CTOOL_ELF32_SYMBOL_DEFINED || current->size == 0u) {
        (void)fprintf(stderr, "static typed null ELF storage differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    obj_test_dispose_unit_snapshot(&snapshot);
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
        (void)puts("static-typed-null: ok");
        return 0;
    }
    return 1;
}

int run_direct_goto(const char *host_root) {
    static const char source_text[] = "int object_goto(int value) {\n"
                                      "  if (value) goto done;\n"
                                      "  return 1;\n"
                                      "done:\n"
                                      "  return 2;\n"
                                      "}\n"
                                      "int object_backward(int value) {\n"
                                      "again:\n"
                                      "  if (value) {\n"
                                      "    value = value - 1;\n"
                                      "    goto again;\n"
                                      "  }\n"
                                      "  return value;\n"
                                      "}\n"
                                      "int object_terminal_if(void) {\n"
                                      "  goto inside_if;\n"
                                      "  if (1) {\n"
                                      "inside_if:\n"
                                      "    return 3;\n"
                                      "  }\n"
                                      "}\n"
                                      "int object_terminal_while(void) {\n"
                                      "  goto inside_while;\n"
                                      "  while (1) {\n"
                                      "inside_while:\n"
                                      "    return 4;\n"
                                      "  }\n"
                                      "}\n"
                                      "int object_label_declaration(int value) {\n"
                                      "  goto with_local;\n"
                                      "  return 9;\n"
                                      "with_local: {\n"
                                      "    int copy = value;\n"
                                      "    return copy;\n"
                                      "  }\n"
                                      "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_statement_t *invalid_statements = NULL;
    void *invalid_statement_copy = NULL;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_arena_mark_t mark;
    ctool_bytes_t bytes;
    ctool_u8 *expected_object = NULL;
    ctool_u32 expected_object_size = 0u;
    ctool_u32 diagnostic_count;
    ctool_u32 goto_statement = CTOOL_C_AST_NONE;
    ctool_u32 statement_index;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_object_sources_are_unchanged(job) ||
        !obj_test_parse_source(job, "/direct-goto.c", source_text, &unit) ||
        unit.function_definition_count != 5u || unit.label_count != 5u ||
        unit.block_binding_count != 1u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "direct goto object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "direct goto object buffers")) {
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first direct goto object") || bytes.size == 0u ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "first direct goto emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object_size = bytes.size;
    expected_object = (ctool_u8 *)malloc((size_t)expected_object_size);
    if (expected_object == NULL) {
        (void)fprintf(stderr, "direct goto object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expected_object, bytes.data, (size_t)bytes.size);

    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat direct goto object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "direct goto emission is not deterministic\n");
        goto cleanup;
    }

    object_source.path.text = ctool_string("/direct-goto.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read direct goto object") ||
        !validate_direct_goto_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    if (unit.statement_count == 0u || unit.function_definitions[0].body >= unit.statement_count ||
        obj_test_copy_array(unit.statements, unit.statement_count, sizeof(*unit.statements),
                            &invalid_statement_copy) == 0) {
        (void)fprintf(stderr, "direct goto invalid fixture copy failed\n");
        goto cleanup;
    }
    invalid_statements = (ctool_c_statement_t *)invalid_statement_copy;
    for (statement_index = 0u; statement_index <= unit.function_definitions[0].body;
         statement_index++) {
        if (invalid_statements[statement_index].kind == CTOOL_C_STATEMENT_GOTO) {
            goto_statement = statement_index;
            break;
        }
    }
    if (goto_statement == CTOOL_C_AST_NONE || ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        (void)fprintf(stderr, "direct goto invalid fixture setup failed\n");
        goto cleanup;
    }
    invalid_statements[goto_statement].label = unit.function_definitions[1].first_label;
    invalid_unit = unit;
    invalid_unit.statements = invalid_statements;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "cross-function goto object") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_statements);
    free(expected_object);
    obj_test_dispose_unit_snapshot(&snapshot);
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
        (void)puts("direct-goto: ok");
        return 0;
    }
    return 1;
}

int run_switch_object(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_statement_t *invalid_statements = NULL;
    void *invalid_statement_copy = NULL;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_arena_mark_t mark;
    ctool_bytes_t bytes;
    ctool_u8 *expected_object = NULL;
    ctool_u32 expected_object_size = 0u;
    ctool_u32 diagnostic_count;
    ctool_u32 case_statement = CTOOL_C_AST_NONE;
    ctool_u32 statement_index;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_object_sources_are_unchanged(job) ||
        !obj_test_parse_source(job, "/switch-object.c", switch_object_source, &unit) ||
        unit.function_definition_count != 1u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "switch object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 512u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 512u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "switch object buffers")) {
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first switch object") || bytes.size == 0u ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "first switch object emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object_size = bytes.size;
    expected_object = (ctool_u8 *)malloc((size_t)expected_object_size);
    if (expected_object == NULL) {
        (void)fprintf(stderr, "switch object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expected_object, bytes.data, (size_t)bytes.size);

    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat switch object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "switch object emission is not deterministic\n");
        goto cleanup;
    }

    object_source.path.text = ctool_string("/switch-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read switch object") ||
        !validate_switch_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    if (obj_test_copy_array(unit.statements, unit.statement_count, sizeof(*unit.statements),
                            &invalid_statement_copy) == 0) {
        (void)fprintf(stderr, "switch invalid fixture copy failed\n");
        goto cleanup;
    }
    invalid_statements = (ctool_c_statement_t *)invalid_statement_copy;
    for (statement_index = 0u; statement_index < unit.statement_count; statement_index++) {
        if (invalid_statements[statement_index].kind == CTOOL_C_STATEMENT_CASE) {
            case_statement = statement_index;
            break;
        }
    }
    if (case_statement == CTOOL_C_AST_NONE || ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        (void)fprintf(stderr, "switch invalid fixture setup failed\n");
        goto cleanup;
    }
    invalid_statements[case_statement].expression = unit.expression_count;
    invalid_unit = unit;
    invalid_unit.statements = invalid_statements;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit", "malformed case object") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_statements);
    free(expected_object);
    obj_test_dispose_unit_snapshot(&snapshot);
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
        (void)puts("switch-object: ok");
        return 0;
    }
    return 1;
}

int run_integer_mutation_object(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_arena_mark_t mark;
    ctool_bytes_t bytes;
    ctool_u8 *expected_object = NULL;
    ctool_u32 expected_object_size = 0u;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/integer-mutation-object.c", integer_mutation_object_source,
                               &unit) ||
        unit.function_definition_count != 4u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "integer mutation object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 512u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 512u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "integer mutation object buffers")) {
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first integer mutation object") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "first integer mutation emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object_size = bytes.size;
    expected_object = (ctool_u8 *)malloc((size_t)expected_object_size);
    if (expected_object == NULL) {
        (void)fprintf(stderr, "integer mutation object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expected_object, bytes.data, (size_t)bytes.size);

    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat integer mutation object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "integer mutation emission is not deterministic\n");
        goto cleanup;
    }

    object_source.path.text = ctool_string("/integer-mutation-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read integer mutation object") ||
        !validate_integer_mutation_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(expected_object);
    obj_test_dispose_unit_snapshot(&snapshot);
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
        (void)puts("integer-mutation: ok");
        return 0;
    }
    return 1;
}
