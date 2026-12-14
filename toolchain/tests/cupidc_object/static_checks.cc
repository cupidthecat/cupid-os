/**
 * @file static_checks.cc
 * @brief Inspect emitted functions, loops and static storage.
 *
 * Validate symbol tables and decoded control flow for the static data suite.
 */

#include "contract.h"
#include "validation.h"

int validate_external_definition_inline_object(const ctool_c_translation_unit_t *unit,
                                               const ctool_elf32_object_t *object) {
    const ctool_c_function_definition_t *definition;
    const ctool_c_binding_t *binding;
    const ctool_elf32_section_t *text;
    const ctool_elf32_symbol_t *symbol;
    ctool_u32 declaration_only = CTOOL_C_AST_NONE;
    ctool_u32 index;
    if (unit == NULL || object == NULL || unit->function_definition_count != 1u) {
        return 0;
    }
    for (index = 0u; index < unit->binding_count; index++) {
        if (obj_test_string_equal(unit->bindings[index].name, "declaration_only") != 0) {
            declaration_only = index;
            break;
        }
    }
    text = obj_test_find_section(object, ".text");
    symbol = obj_test_find_symbol(object, "external_definition_inline");
    definition = &unit->function_definitions[0];
    if (definition->binding >= unit->binding_count) {
        return 0;
    }
    binding = &unit->bindings[definition->binding];
    return obj_test_string_equal(binding->name, "external_definition_inline") != 0 &&
                   binding->linkage == CTOOL_C_LINKAGE_EXTERNAL &&
                   binding->function_declaration_flags ==
                       (CTOOL_C_FUNCTION_DECL_INLINE | CTOOL_C_FUNCTION_DECL_EXTERNAL_DEFINITION) &&
                   definition->storage == CTOOL_C_STORAGE_NONE &&
                   definition->function_declaration_flags == CTOOL_C_FUNCTION_DECL_INLINE &&
                   declaration_only != CTOOL_C_AST_NONE &&
                   unit->bindings[declaration_only].linkage == CTOOL_C_LINKAGE_EXTERNAL &&
                   unit->bindings[declaration_only].function_declaration_flags == 0u &&
                   text != (const ctool_elf32_section_t *)0 &&
                   symbol != (const ctool_elf32_symbol_t *)0 &&
                   symbol->binding == CTOOL_ELF32_BIND_GLOBAL &&
                   symbol->type == CTOOL_ELF32_SYMBOL_FUNCTION &&
                   symbol->visibility == CTOOL_ELF32_VIS_DEFAULT &&
                   symbol->placement == CTOOL_ELF32_SYMBOL_DEFINED &&
                   symbol->section_file_index == text->file_index && symbol->size != 0u &&
                   symbol->value <= text->contents.size &&
                   symbol->size <= text->contents.size - symbol->value
               ? 1
               : 0;
}

int validate_external_object_load(const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u,
                                             0x58u, 0x8bu, 0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "read_external_clock");
    const ctool_elf32_symbol_t *external = obj_test_find_symbol(object, "external_clock");
    if (text == NULL || rel_text == NULL || function == NULL || external == NULL ||
        text->contents.size != (ctool_u32)sizeof(expected_text) || text->contents.data == NULL ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        text->relocation_first != 0u || text->relocation_count != 1u ||
        object->relocation_count != 1u || object->relocations == NULL ||
        !obj_test_symbol_matches(function, function->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, (ctool_u32)sizeof(expected_text)) ||
        !obj_test_symbol_matches(external, external->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].offset != 4u ||
        object->relocations[0].symbol_file_index != external->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != 0) {
        (void)fprintf(stderr, "isolated external object load differs\n");
        return 0;
    }
    return 1;
}

int validate_while_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x04u, 0x8du, 0x45u, 0xfcu, 0x50u, 0xe8u, 0xfcu, 0xffu,
        0xffu, 0xffu, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x83u, 0xecu, 0x04u, 0xe8u, 0xfcu, 0xffu,
        0xffu, 0xffu, 0x83u, 0xc4u, 0x04u, 0x50u, 0x8bu, 0x45u, 0xfcu, 0x89u, 0xc1u, 0x58u, 0x29u,
        0xc8u, 0x50u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x39u, 0xc8u,
        0x0fu, 0x92u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x10u,
        0x00u, 0x00u, 0x00u, 0x83u, 0xecu, 0x04u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u,
        0x04u, 0xe9u, 0xc0u, 0xffu, 0xffu, 0xffu, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_SUB,  CTOOL_X86_MN_LEA,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_CALL,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_SUB,  CTOOL_X86_MN_CALL,
        CTOOL_X86_MN_ADD,   CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_SUB,   CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,   CTOOL_X86_MN_CMP,  CTOOL_X86_MN_SETB,
        CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST,
        CTOOL_X86_MN_JE,    CTOOL_X86_MN_SUB,   CTOOL_X86_MN_CALL, CTOOL_X86_MN_ADD,
        CTOOL_X86_MN_JMP,   CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 branch_targets[] = {84u, 20u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "syscall_sleep_ms");
    const ctool_elf32_symbol_t *timer = obj_test_find_symbol(object, "timer_get_uptime_ms");
    const ctool_elf32_symbol_t *yield = obj_test_find_symbol(object, "process_yield");
    if (text == NULL || rel_text == NULL || function == NULL || timer == NULL || yield == NULL ||
        text->contents.size != (ctool_u32)sizeof(function_bytes) || text->relocation_count != 3u ||
        object->symbol_count != 4u || object->relocation_count != 3u ||
        !obj_test_symbol_matches(function, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        !obj_test_symbol_matches(timer, timer->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(yield, yield->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].offset != 11u ||
        object->relocations[0].symbol_file_index != timer->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != -4 ||
        object->relocations[1].relocation_section_file_index != rel_text->file_index ||
        object->relocations[1].entry_index != 1u ||
        object->relocations[1].target_section_file_index != text->file_index ||
        object->relocations[1].offset != 24u ||
        object->relocations[1].symbol_file_index != timer->file_index ||
        object->relocations[1].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[1].addend_known != CTOOL_TRUE || object->relocations[1].addend != -4 ||
        object->relocations[2].relocation_section_file_index != rel_text->file_index ||
        object->relocations[2].entry_index != 2u ||
        object->relocations[2].target_section_file_index != text->file_index ||
        object->relocations[2].offset != 72u ||
        object->relocations[2].symbol_file_index != yield->file_index ||
        object->relocations[2].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[2].addend_known != CTOOL_TRUE || object->relocations[2].addend != -4 ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), branch_targets,
                                  (ctool_u32)(sizeof(branch_targets) / sizeof(branch_targets[0])),
                                  "syscall_sleep_ms")) {
        (void)fprintf(stderr, "while object differs\n");
        return 0;
    }
    return 1;
}

int validate_do_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x08u, 0x8du, 0x45u, 0xfcu, 0x50u, 0x83u, 0xecu,
        0x0cu, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x0cu, 0x50u, 0x59u, 0x58u,
        0x89u, 0x08u, 0x51u, 0x58u, 0x8du, 0x45u, 0xf8u, 0x50u, 0x8bu, 0x45u, 0xfcu, 0x50u,
        0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x29u, 0xc8u, 0x89u,
        0xc1u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u,
        0x83u, 0xecu, 0x0cu, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x10u,
        0x8bu, 0x45u, 0xf8u, 0x50u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u,
        0xc8u, 0x0fu, 0x9eu, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu,
        0x84u, 0x05u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x9cu, 0xffu, 0xffu, 0xffu, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_SUB,   CTOOL_X86_MN_LEA,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_SUB,  CTOOL_X86_MN_CALL,  CTOOL_X86_MN_ADD,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEA,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_SUB,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_SUB,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_CALL,
        CTOOL_X86_MN_ADD,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,  CTOOL_X86_MN_CMP,   CTOOL_X86_MN_SETLE,
        CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_TEST,
        CTOOL_X86_MN_JE,    CTOOL_X86_MN_JMP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 branch_targets[] = {106u, 6u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "doom_wait_tick");
    const ctool_elf32_symbol_t *time = obj_test_find_symbol(object, "I_GetTime");
    const ctool_elf32_symbol_t *sleep = obj_test_find_symbol(object, "I_Sleep");
    if (text == NULL || rel_text == NULL || function == NULL || time == NULL || sleep == NULL ||
        text->contents.size != (ctool_u32)sizeof(function_bytes) || text->relocation_count != 2u ||
        object->symbol_count != 4u || object->relocation_count != 2u ||
        !obj_test_symbol_matches(function, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        !obj_test_symbol_matches(time, time->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(sleep, sleep->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].offset != 14u ||
        object->relocations[0].symbol_file_index != time->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != -4 ||
        object->relocations[1].relocation_section_file_index != rel_text->file_index ||
        object->relocations[1].entry_index != 1u ||
        object->relocations[1].target_section_file_index != text->file_index ||
        object->relocations[1].offset != 65u ||
        object->relocations[1].symbol_file_index != sleep->file_index ||
        object->relocations[1].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[1].addend_known != CTOOL_TRUE || object->relocations[1].addend != -4 ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), branch_targets,
                                  (ctool_u32)(sizeof(branch_targets) / sizeof(branch_targets[0])),
                                  "doom_wait_tick")) {
        (void)fprintf(stderr, "do object differs\n");
        return 0;
    }
    return 1;
}

int validate_for_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x04u, 0x8du, 0x45u, 0xfcu, 0x50u, 0x68u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x59u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0x8bu, 0x45u, 0xfcu, 0x50u, 0x68u,
        0x08u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x9cu, 0xc0u, 0x0fu, 0xb6u,
        0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x22u, 0x00u, 0x00u, 0x00u, 0x8bu, 0x45u,
        0xfcu, 0x50u, 0x58u, 0x8du, 0x45u, 0xfcu, 0x50u, 0x8bu, 0x45u, 0xfcu, 0x50u, 0x68u, 0x01u,
        0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x01u, 0xc8u, 0x89u, 0xc1u, 0x58u, 0x89u, 0x08u, 0x51u,
        0x58u, 0xe9u, 0xc1u, 0xffu, 0xffu, 0xffu, 0x8bu, 0x45u, 0xfcu, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_SUB,   CTOOL_X86_MN_LEA,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_CMP,  CTOOL_X86_MN_SETL, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,    CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEA,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_ADD,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 branch_targets[] = {84u, 21u};
    static const ctool_u8 break_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
                                           0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x05u,
                                           0x00u, 0x00u, 0x00u, 0xe9u, 0x05u, 0x00u, 0x00u, 0x00u,
                                           0xe9u, 0xe6u, 0xffu, 0xffu, 0xffu, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t break_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,  CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_JMP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 break_targets[] = {24u, 29u, 3u};
    static const ctool_u8 break_do_bytes[] = {0x55u, 0x89u, 0xe5u, 0xe9u, 0x00u,
                                              0x00u, 0x00u, 0x00u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t break_do_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_JMP, CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    static const ctool_u32 break_do_targets[] = {8u};
    static const ctool_u8 continue_while_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u,
        0x0fu, 0x84u, 0x05u, 0x00u, 0x00u, 0x00u, 0xe9u, 0xebu, 0xffu, 0xffu, 0xffu, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t continue_while_instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,  CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 continue_while_targets[] = {24u, 3u};
    static const ctool_u8 continue_do_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0xe9u, 0x00u, 0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x08u,
        0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x05u, 0x00u,
        0x00u, 0x00u, 0xe9u, 0xe6u, 0xffu, 0xffu, 0xffu, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t continue_do_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_JMP,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,
        CTOOL_X86_MN_JMP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 continue_do_targets[] = {8u, 29u, 3u};
    static const ctool_u8 continue_for_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u,
        0x0fu, 0x84u, 0x28u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x00u, 0x00u, 0x00u, 0x00u, 0x8du, 0x85u,
        0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u,
        0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x29u, 0xc8u, 0x89u, 0xc1u, 0x58u, 0x89u, 0x08u,
        0x51u, 0x58u, 0xe9u, 0xc8u, 0xffu, 0xffu, 0xffu, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t continue_for_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,    CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_LEA,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_SUB,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_JMP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 continue_for_targets[] = {59u, 24u, 3u};
    static const ctool_u8 nested_continue_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u,
        0xc0u, 0x0fu, 0x84u, 0x1au, 0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u,
        0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x05u, 0x00u, 0x00u, 0x00u, 0xe9u,
        0xebu, 0xffu, 0xffu, 0xffu, 0xe9u, 0xd6u, 0xffu, 0xffu, 0xffu, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t nested_continue_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,    CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,
        CTOOL_X86_MN_JMP,  CTOOL_X86_MN_JMP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 nested_continue_targets[] = {45u, 40u, 19u, 3u};
    static const ctool_u8 nested_break_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u,
        0xc0u, 0x0fu, 0x84u, 0x1au, 0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u,
        0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x05u, 0x00u, 0x00u, 0x00u, 0xe9u,
        0x00u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x00u, 0x00u, 0x00u, 0x00u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t nested_break_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,    CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,
        CTOOL_X86_MN_JMP,  CTOOL_X86_MN_JMP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 nested_break_targets[] = {45u, 40u, 40u, 45u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "url_hash_loop");
    const ctool_elf32_symbol_t *break_function = obj_test_find_symbol(object, "break_loop");
    const ctool_elf32_symbol_t *break_do = obj_test_find_symbol(object, "break_do");
    const ctool_elf32_symbol_t *continue_while = obj_test_find_symbol(object, "continue_while");
    const ctool_elf32_symbol_t *continue_do = obj_test_find_symbol(object, "continue_do");
    const ctool_elf32_symbol_t *continue_for = obj_test_find_symbol(object, "continue_for");
    const ctool_elf32_symbol_t *continue_for_no_iteration =
        obj_test_find_symbol(object, "continue_for_no_iteration");
    const ctool_elf32_symbol_t *nested_continue = obj_test_find_symbol(object, "nested_continue");
    const ctool_elf32_symbol_t *nested_break = obj_test_find_symbol(object, "nested_break");
    if (text == NULL || rel_text != NULL || function == NULL || break_function == NULL ||
        break_do == NULL || continue_while == NULL || continue_do == NULL || continue_for == NULL ||
        continue_for_no_iteration == NULL || nested_continue == NULL || nested_break == NULL ||
        text->contents.size !=
            (ctool_u32)(sizeof(function_bytes) + sizeof(break_bytes) + sizeof(break_do_bytes) +
                        sizeof(continue_while_bytes) + sizeof(continue_do_bytes) +
                        sizeof(continue_for_bytes) + sizeof(continue_while_bytes) +
                        sizeof(nested_continue_bytes) + sizeof(nested_break_bytes)) ||
        text->relocation_count != 0u || object->symbol_count != 10u ||
        object->relocation_count != 0u ||
        !obj_test_symbol_matches(function, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        !obj_test_symbol_matches(break_function, 2u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, (ctool_u32)sizeof(function_bytes),
                                 (ctool_u32)sizeof(break_bytes)) ||
        !obj_test_symbol_matches(break_do, 3u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
                                 (ctool_u32)(sizeof(function_bytes) + sizeof(break_bytes)),
                                 (ctool_u32)sizeof(break_do_bytes)) ||
        !obj_test_symbol_matches(
            continue_while, 4u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
            CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
            (ctool_u32)(sizeof(function_bytes) + sizeof(break_bytes) + sizeof(break_do_bytes)),
            (ctool_u32)sizeof(continue_while_bytes)) ||
        !obj_test_symbol_matches(continue_do, 5u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index,
                                 (ctool_u32)(sizeof(function_bytes) + sizeof(break_bytes) +
                                             sizeof(break_do_bytes) + sizeof(continue_while_bytes)),
                                 (ctool_u32)sizeof(continue_do_bytes)) ||
        !obj_test_symbol_matches(
            continue_for, 6u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
            CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
            (ctool_u32)(sizeof(function_bytes) + sizeof(break_bytes) + sizeof(break_do_bytes) +
                        sizeof(continue_while_bytes) + sizeof(continue_do_bytes)),
            (ctool_u32)sizeof(continue_for_bytes)) ||
        !obj_test_symbol_matches(
            continue_for_no_iteration, 7u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
            CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
            (ctool_u32)(sizeof(function_bytes) + sizeof(break_bytes) + sizeof(break_do_bytes) +
                        sizeof(continue_while_bytes) + sizeof(continue_do_bytes) +
                        sizeof(continue_for_bytes)),
            (ctool_u32)sizeof(continue_while_bytes)) ||
        !obj_test_symbol_matches(
            nested_continue, 8u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
            CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
            (ctool_u32)(sizeof(function_bytes) + sizeof(break_bytes) + sizeof(break_do_bytes) +
                        sizeof(continue_while_bytes) + sizeof(continue_do_bytes) +
                        sizeof(continue_for_bytes) + sizeof(continue_while_bytes)),
            (ctool_u32)sizeof(nested_continue_bytes)) ||
        !obj_test_symbol_matches(
            nested_break, 9u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
            CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
            (ctool_u32)(sizeof(function_bytes) + sizeof(break_bytes) + sizeof(break_do_bytes) +
                        sizeof(continue_while_bytes) + sizeof(continue_do_bytes) +
                        sizeof(continue_for_bytes) + sizeof(continue_while_bytes) +
                        sizeof(nested_continue_bytes)),
            (ctool_u32)sizeof(nested_break_bytes)) ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), branch_targets,
                                  (ctool_u32)(sizeof(branch_targets) / sizeof(branch_targets[0])),
                                  "url_hash_loop") ||
        !obj_test_decode_function(
            job, text, break_function, break_instructions,
            (ctool_u32)(sizeof(break_instructions) / sizeof(break_instructions[0])), break_bytes,
            (ctool_u32)sizeof(break_bytes), break_targets,
            (ctool_u32)(sizeof(break_targets) / sizeof(break_targets[0])), "break_loop") ||
        !obj_test_decode_function(
            job, text, break_do, break_do_instructions,
            (ctool_u32)(sizeof(break_do_instructions) / sizeof(break_do_instructions[0])),
            break_do_bytes, (ctool_u32)sizeof(break_do_bytes), break_do_targets,
            (ctool_u32)(sizeof(break_do_targets) / sizeof(break_do_targets[0])), "break_do") ||
        !obj_test_decode_function(
            job, text, continue_while, continue_while_instructions,
            (ctool_u32)(sizeof(continue_while_instructions) /
                        sizeof(continue_while_instructions[0])),
            continue_while_bytes, (ctool_u32)sizeof(continue_while_bytes), continue_while_targets,
            (ctool_u32)(sizeof(continue_while_targets) / sizeof(continue_while_targets[0])),
            "continue_while") ||
        !obj_test_decode_function(
            job, text, continue_do, continue_do_instructions,
            (ctool_u32)(sizeof(continue_do_instructions) / sizeof(continue_do_instructions[0])),
            continue_do_bytes, (ctool_u32)sizeof(continue_do_bytes), continue_do_targets,
            (ctool_u32)(sizeof(continue_do_targets) / sizeof(continue_do_targets[0])),
            "continue_do") ||
        !obj_test_decode_function(
            job, text, continue_for, continue_for_instructions,
            (ctool_u32)(sizeof(continue_for_instructions) / sizeof(continue_for_instructions[0])),
            continue_for_bytes, (ctool_u32)sizeof(continue_for_bytes), continue_for_targets,
            (ctool_u32)(sizeof(continue_for_targets) / sizeof(continue_for_targets[0])),
            "continue_for") ||
        !obj_test_decode_function(
            job, text, continue_for_no_iteration, continue_while_instructions,
            (ctool_u32)(sizeof(continue_while_instructions) /
                        sizeof(continue_while_instructions[0])),
            continue_while_bytes, (ctool_u32)sizeof(continue_while_bytes), continue_while_targets,
            (ctool_u32)(sizeof(continue_while_targets) / sizeof(continue_while_targets[0])),
            "continue_for_no_iteration") ||
        !obj_test_decode_function(
            job, text, nested_continue, nested_continue_instructions,
            (ctool_u32)(sizeof(nested_continue_instructions) /
                        sizeof(nested_continue_instructions[0])),
            nested_continue_bytes, (ctool_u32)sizeof(nested_continue_bytes),
            nested_continue_targets,
            (ctool_u32)(sizeof(nested_continue_targets) / sizeof(nested_continue_targets[0])),
            "nested_continue") ||
        !obj_test_decode_function(
            job, text, nested_break, nested_break_instructions,
            (ctool_u32)(sizeof(nested_break_instructions) / sizeof(nested_break_instructions[0])),
            nested_break_bytes, (ctool_u32)sizeof(nested_break_bytes), nested_break_targets,
            (ctool_u32)(sizeof(nested_break_targets) / sizeof(nested_break_targets[0])),
            "nested_break")) {
        (void)fprintf(stderr, "for object shape differs\n");
        return 0;
    }
    return 1;
}

int validate_declaration_for_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x04u, 0x8du, 0x45u, 0xfcu, 0x50u, 0x68u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x89u, 0x08u, 0x8bu, 0x45u, 0xfcu, 0x50u, 0x68u,
        0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x9cu, 0xc0u, 0x0fu,
        0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x1du, 0x00u, 0x00u, 0x00u,
        0x8du, 0x45u, 0xfcu, 0x50u, 0x8bu, 0x45u, 0xfcu, 0x50u, 0x68u, 0x01u, 0x00u, 0x00u,
        0x00u, 0x59u, 0x58u, 0x01u, 0xc8u, 0x89u, 0xc1u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u,
        0xe9u, 0xc6u, 0xffu, 0xffu, 0xffu, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_SUB,  CTOOL_X86_MN_LEA,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,  CTOOL_X86_MN_CMP,  CTOOL_X86_MN_SETL,
        CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST,
        CTOOL_X86_MN_JE,    CTOOL_X86_MN_LEA,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_ADD,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_JMP,  CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    static const ctool_u32 branch_targets[] = {77u, 19u};
    static const ctool_u8 nested_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x08u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x16u, 0x00u, 0x00u, 0x00u, 0x8du, 0x45u, 0xfcu, 0x50u,
        0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x89u, 0x08u, 0x8bu, 0x45u,
        0xfcu, 0x89u, 0xc0u, 0xc9u, 0xc3u, 0x8du, 0x45u, 0xf8u, 0x50u, 0x68u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x59u, 0x58u, 0x89u, 0x08u, 0x8bu, 0x45u, 0xf8u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t nested_instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_SUB,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,
        CTOOL_X86_MN_LEA,   CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET,  CTOOL_X86_MN_LEA,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 nested_targets[] = {44u};
    static const ctool_u8 unreachable_bytes[] = {0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u,
                                                 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t unreachable_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u8 loop_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u,
        0x0fu, 0x84u, 0x05u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x00u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u,
        0x0fu, 0x84u, 0x05u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x00u, 0x00u, 0x00u, 0x00u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t loop_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,   CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_JMP,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,   CTOOL_X86_MN_JMP,  CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    static const ctool_u32 loop_targets[] = {24u, 24u, 29u, 50u, 50u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "declaration_for");
    const ctool_elf32_symbol_t *nested = obj_test_find_symbol(object, "nested_declaration");
    const ctool_elf32_symbol_t *unreachable =
        obj_test_find_symbol(object, "unreachable_declaration");
    const ctool_elf32_symbol_t *loop = obj_test_find_symbol(object, "loop_declarations");
    if (text == NULL || rel_text != NULL || function == NULL || nested == NULL ||
        unreachable == NULL || loop == NULL ||
        text->contents.size != (ctool_u32)(sizeof(function_bytes) + sizeof(nested_bytes) +
                                           sizeof(unreachable_bytes) + sizeof(loop_bytes)) ||
        text->relocation_count != 0u || object->symbol_count != 5u ||
        object->relocation_count != 0u ||
        !obj_test_symbol_matches(function, 1u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        !obj_test_symbol_matches(nested, 2u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
                                 (ctool_u32)sizeof(function_bytes),
                                 (ctool_u32)sizeof(nested_bytes)) ||
        !obj_test_symbol_matches(unreachable, 3u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index,
                                 (ctool_u32)(sizeof(function_bytes) + sizeof(nested_bytes)),
                                 (ctool_u32)sizeof(unreachable_bytes)) ||
        !obj_test_symbol_matches(
            loop, 4u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
            CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
            (ctool_u32)(sizeof(function_bytes) + sizeof(nested_bytes) + sizeof(unreachable_bytes)),
            (ctool_u32)sizeof(loop_bytes)) ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), branch_targets,
                                  (ctool_u32)(sizeof(branch_targets) / sizeof(branch_targets[0])),
                                  "declaration_for") ||
        !obj_test_decode_function(
            job, text, nested, nested_instructions,
            (ctool_u32)(sizeof(nested_instructions) / sizeof(nested_instructions[0])), nested_bytes,
            (ctool_u32)sizeof(nested_bytes), nested_targets,
            (ctool_u32)(sizeof(nested_targets) / sizeof(nested_targets[0])),
            "nested_declaration") ||
        !obj_test_decode_function(
            job, text, unreachable, unreachable_instructions,
            (ctool_u32)(sizeof(unreachable_instructions) / sizeof(unreachable_instructions[0])),
            unreachable_bytes, (ctool_u32)sizeof(unreachable_bytes), NULL, 0u,
            "unreachable_declaration") ||
        !obj_test_decode_function(
            job, text, loop, loop_instructions,
            (ctool_u32)(sizeof(loop_instructions) / sizeof(loop_instructions[0])), loop_bytes,
            (ctool_u32)sizeof(loop_bytes), loop_targets,
            (ctool_u32)(sizeof(loop_targets) / sizeof(loop_targets[0])), "loop_declarations")) {
        (void)fprintf(stderr, "declaration for object differs\n");
        return 0;
    }
    return 1;
}

int validate_selection_edge_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 unreachable_bytes[] = {0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u,
                                                 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t unreachable_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u8 void_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
                                          0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x02u,
                                          0x00u, 0x00u, 0x00u, 0xc9u, 0xc3u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t void_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,  CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 void_branch_targets[] = {21u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *unreachable = obj_test_find_symbol(object, "unreachable_tail");
    const ctool_elf32_symbol_t *void_function = obj_test_find_symbol(object, "maybe_return");
    if (text == NULL || rel_text != NULL || unreachable == NULL || void_function == NULL ||
        text->contents.size != (ctool_u32)(sizeof(unreachable_bytes) + sizeof(void_bytes)) ||
        text->relocation_count != 0u || object->symbol_count != 3u ||
        object->relocation_count != 0u ||
        !obj_test_symbol_matches(unreachable, 1u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, (ctool_u32)sizeof(unreachable_bytes)) ||
        !obj_test_symbol_matches(void_function, 2u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, (ctool_u32)sizeof(unreachable_bytes),
                                 (ctool_u32)sizeof(void_bytes)) ||
        !obj_test_decode_function(
            job, text, unreachable, unreachable_instructions,
            (ctool_u32)(sizeof(unreachable_instructions) / sizeof(unreachable_instructions[0])),
            unreachable_bytes, (ctool_u32)sizeof(unreachable_bytes), NULL, 0u,
            "unreachable_tail") ||
        !obj_test_decode_function(
            job, text, void_function, void_instructions,
            (ctool_u32)(sizeof(void_instructions) / sizeof(void_instructions[0])), void_bytes,
            (ctool_u32)sizeof(void_bytes), void_branch_targets,
            (ctool_u32)(sizeof(void_branch_targets) / sizeof(void_branch_targets[0])),
            "maybe_return")) {
        (void)fprintf(stderr, "selection edge object differs\n");
        return 0;
    }
    return 1;
}

int validate_function_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 implemented_bytes[] = {0x55u, 0x89u, 0xe5u, 0x68u, 0x2au, 0x00u,
                                                 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 helper_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0xffu, 0xffu,
        0xffu, 0xffu, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x29u, 0xc8u,
        0x89u, 0xc1u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x97u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x50u, 0x58u,
        0x85u, 0xc0u, 0x0fu, 0x84u, 0x0au, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u,
        0xe9u, 0x05u, 0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 signed_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
                                            0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u,
                                            0x89u, 0xc1u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x9fu, 0xc0u,
                                            0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 idle_bytes[] = {0x55u, 0x89u, 0xe5u, 0xc9u, 0xc3u};
    static const ctool_u8 local_target_bytes[] = {0x55u, 0x89u, 0xe5u, 0x68u, 0x09u, 0x00u,
                                                  0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 call_local_bytes[] = {0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x08u,
                                                0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u,
                                                0xc4u, 0x08u, 0x50u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 call_external_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu,
        0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x5au, 0x51u, 0x52u, 0xe8u,
        0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x08u, 0x50u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 call_nested_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x83u, 0xecu,
        0x04u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x04u, 0x50u, 0x8bu, 0x85u,
        0x10u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x4cu, 0x24u, 0x08u, 0x8bu, 0x14u, 0x24u,
        0x89u, 0x54u, 0x24u, 0x08u, 0x89u, 0x0cu, 0x24u, 0x83u, 0xecu, 0x0cu, 0x8bu, 0x4cu,
        0x24u, 0x0cu, 0x89u, 0x0cu, 0x24u, 0x8bu, 0x4cu, 0x24u, 0x10u, 0x89u, 0x4cu, 0x24u,
        0x04u, 0x8bu, 0x4cu, 0x24u, 0x14u, 0x89u, 0x4cu, 0x24u, 0x08u, 0xe8u, 0xfcu, 0xffu,
        0xffu, 0xffu, 0x83u, 0xc4u, 0x18u, 0x50u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 call_void_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x83u, 0xecu,
        0x04u, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x08u, 0xc9u, 0xc3u};
    static const ctool_u8 add2_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x01u, 0xc8u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 local_round_trip_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x08u, 0x8du, 0x45u, 0xfcu, 0x50u, 0x83u, 0xecu,
        0x0cu, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x0cu, 0x50u, 0x59u, 0x58u,
        0x89u, 0x08u, 0x8du, 0x45u, 0xf8u, 0x50u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u,
        0x89u, 0xc1u, 0x58u, 0x89u, 0x08u, 0x8bu, 0x45u, 0xfcu, 0x50u, 0x8bu, 0x45u, 0xf8u,
        0x89u, 0xc1u, 0x58u, 0x01u, 0xc8u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 local_call_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x04u, 0x8du, 0x45u, 0xfcu, 0x50u, 0x8bu, 0x85u, 0x08u,
        0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x02u, 0x00u, 0x00u, 0x00u, 0x59u, 0x5au, 0x83u, 0xecu,
        0x08u, 0x51u, 0x52u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x10u, 0x50u, 0x59u,
        0x58u, 0x89u, 0x08u, 0x8bu, 0x45u, 0xfcu, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 uninitialized_local_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x04u, 0x8bu, 0x45u, 0xfcu, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 vga_flip_ready_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x04u, 0x8du, 0x45u, 0xfcu, 0x50u, 0xe8u, 0xfcu,
        0xffu, 0xffu, 0xffu, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x8bu, 0x45u, 0xfcu, 0x50u,
        0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0x8bu, 0x00u, 0x89u, 0xc1u, 0x58u, 0x29u,
        0xc8u, 0x50u, 0x68u, 0x10u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu,
        0x93u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 external_clock_bytes[] = {0x55u, 0x89u, 0xe5u, 0x68u, 0x00u,
                                                    0x00u, 0x00u, 0x00u, 0x58u, 0x8bu,
                                                    0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 signed_greater_equal_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu,
        0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x39u, 0xc8u, 0x0fu,
        0x9du, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 power_of_two_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x95u, 0xc0u, 0x0fu, 0xb6u,
        0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x40u, 0x00u, 0x00u, 0x00u, 0x8bu,
        0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u,
        0x50u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x29u, 0xc8u, 0x89u, 0xc1u,
        0x58u, 0x21u, 0xc8u, 0x50u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u,
        0xc8u, 0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu,
        0x84u, 0x0au, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x05u,
        0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0x85u, 0xc0u, 0x0fu,
        0x84u, 0x0au, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x05u,
        0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 bool_valid_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u,
        0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x0au, 0x00u, 0x00u, 0x00u, 0x68u,
        0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x2fu, 0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x08u,
        0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u,
        0xc8u, 0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu,
        0x84u, 0x0au, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x05u,
        0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0x85u, 0xc0u, 0x0fu,
        0x84u, 0x0au, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x05u,
        0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u32 helper_branch_targets[] = {57u, 62u};
    static const ctool_u32 power_of_two_branch_targets[] = {99u, 99u, 104u, 123u, 128u};
    static const ctool_u32 bool_valid_branch_targets[] = {45u, 92u, 87u, 92u, 111u, 116u};
    static const ctool_x86_mnemonic_t implemented_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t helper_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_SUB,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,   CTOOL_X86_MN_CMP,
        CTOOL_X86_MN_SETA, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,    CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t idle_instructions[] = {CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,
                                                             CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t local_target_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t call_local_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_SUB,
        CTOOL_X86_MN_CALL, CTOOL_X86_MN_ADD,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t call_external_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_CALL,  CTOOL_X86_MN_ADD,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t call_nested_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_SUB,  CTOOL_X86_MN_CALL,  CTOOL_X86_MN_ADD, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_SUB, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_CALL,  CTOOL_X86_MN_ADD, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t call_void_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_SUB,   CTOOL_X86_MN_PUSH, CTOOL_X86_MN_CALL,
        CTOOL_X86_MN_ADD,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t add2_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP, CTOOL_X86_MN_ADD,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t local_round_trip_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_SUB,  CTOOL_X86_MN_LEA,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_SUB,   CTOOL_X86_MN_CALL, CTOOL_X86_MN_ADD,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_LEA,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,  CTOOL_X86_MN_ADD,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t local_call_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_SUB,  CTOOL_X86_MN_LEA,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_SUB,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_CALL,  CTOOL_X86_MN_ADD,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t uninitialized_local_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_SUB, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t vga_flip_ready_instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_SUB,   CTOOL_X86_MN_LEA,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_CALL, CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_SUB,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,  CTOOL_X86_MN_CMP,   CTOOL_X86_MN_SETAE,
        CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t external_clock_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t signed_greater_equal_instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP, CTOOL_X86_MN_CMP,
        CTOOL_X86_MN_SETGE, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t signed_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP, CTOOL_X86_MN_CMP,
        CTOOL_X86_MN_SETG, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t power_of_two_instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,   CTOOL_X86_MN_CMP,
        CTOOL_X86_MN_SETNE, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,    CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_SUB,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_AND,   CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_CMP,   CTOOL_X86_MN_SETE,  CTOOL_X86_MN_MOVZX,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_JMP,   CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,    CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t bool_valid_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,   CTOOL_X86_MN_CMP,
        CTOOL_X86_MN_SETE, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,    CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_CMP,   CTOOL_X86_MN_SETE,  CTOOL_X86_MN_MOVZX,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_JMP,   CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_TEST, CTOOL_X86_MN_JE,    CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *implemented = obj_test_find_symbol(object, "implemented");
    const ctool_elf32_symbol_t *helper = obj_test_find_symbol(object, "cemit_add_overflows");
    const ctool_elf32_symbol_t *signed_greater = obj_test_find_symbol(object, "signed_greater");
    const ctool_elf32_symbol_t *idle = obj_test_find_symbol(object, "idle");
    const ctool_elf32_symbol_t *local_target = obj_test_find_symbol(object, "local_target");
    const ctool_elf32_symbol_t *call_local = obj_test_find_symbol(object, "call_local");
    const ctool_elf32_symbol_t *call_external = obj_test_find_symbol(object, "call_external");
    const ctool_elf32_symbol_t *call_nested = obj_test_find_symbol(object, "call_nested");
    const ctool_elf32_symbol_t *call_void = obj_test_find_symbol(object, "call_void");
    const ctool_elf32_symbol_t *add2 = obj_test_find_symbol(object, "add2");
    const ctool_elf32_symbol_t *local_round_trip =
        obj_test_find_symbol(object, "vga_flip_time_probe");
    const ctool_elf32_symbol_t *local_call = obj_test_find_symbol(object, "local_call_probe");
    const ctool_elf32_symbol_t *uninitialized_local =
        obj_test_find_symbol(object, "uninitialized_local_probe");
    const ctool_elf32_symbol_t *vga_flip_ready = obj_test_find_symbol(object, "vga_flip_ready");
    const ctool_elf32_symbol_t *read_external_clock =
        obj_test_find_symbol(object, "read_external_clock");
    const ctool_elf32_symbol_t *signed_greater_equal =
        obj_test_find_symbol(object, "signed_greater_equal");
    const ctool_elf32_symbol_t *power_of_two = obj_test_find_symbol(object, "cemit_power_of_two");
    const ctool_elf32_symbol_t *bool_valid = obj_test_find_symbol(object, "cfront_bool_valid");
    const ctool_elf32_symbol_t *external_sum = obj_test_find_symbol(object, "external_sum");
    const ctool_elf32_symbol_t *external_three = obj_test_find_symbol(object, "external_three");
    const ctool_elf32_symbol_t *external_sink = obj_test_find_symbol(object, "external_sink");
    const ctool_elf32_symbol_t *timer_get_uptime_ms =
        obj_test_find_symbol(object, "timer_get_uptime_ms");
    const ctool_elf32_symbol_t *initializer_sum = obj_test_find_symbol(object, "initializer_sum");
    const ctool_elf32_symbol_t *function_data = obj_test_find_symbol(object, "function_data");
    const ctool_elf32_symbol_t *last_flip_ms = obj_test_find_symbol(object, "last_flip_ms");
    const ctool_elf32_symbol_t *external_clock = obj_test_find_symbol(object, "external_clock");
    const ctool_elf32_symbol_t *now = obj_test_find_symbol(object, "now");
    const ctool_elf32_symbol_t *prior = obj_test_find_symbol(object, "prior");
    const ctool_elf32_symbol_t *unused = obj_test_find_symbol(object, "unused");
    const ctool_elf32_symbol_t *value = obj_test_find_symbol(object, "value");
    if (text == NULL || text->type != CTOOL_ELF32_SHT_PROGBITS ||
        text->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR) ||
        text->alignment != 1u || text->contents.size == 0u || rel_text == NULL ||
        text->relocation_first != 0u || text->relocation_count != 10u ||
        object->relocation_count != 10u || object->symbol_count != 27u || data == NULL ||
        data->contents.size != 4u || bss == NULL || bss->type != CTOOL_ELF32_SHT_NOBITS ||
        bss->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE) || bss->size != 4u ||
        bss->contents.size != 0u || implemented == NULL || helper == NULL || idle == NULL ||
        signed_greater == NULL || local_target == NULL || call_local == NULL ||
        call_external == NULL || call_nested == NULL || call_void == NULL || add2 == NULL ||
        local_round_trip == NULL || local_call == NULL || uninitialized_local == NULL ||
        vga_flip_ready == NULL || read_external_clock == NULL || signed_greater_equal == NULL ||
        power_of_two == NULL || bool_valid == NULL || external_sum == NULL ||
        external_three == NULL || external_sink == NULL || timer_get_uptime_ms == NULL ||
        initializer_sum == NULL || function_data == NULL || last_flip_ms == NULL ||
        external_clock == NULL || now != NULL || prior != NULL || unused != NULL || value != NULL ||
        !obj_test_symbol_matches(implemented, implemented->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, implemented->size) ||
        !obj_test_symbol_matches(helper, helper->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, implemented->size, helper->size) ||
        !obj_test_symbol_matches(signed_greater, signed_greater->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
                                 implemented->size + helper->size, signed_greater->size) ||
        !obj_test_symbol_matches(
            idle, idle->file_index, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
            CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
            implemented->size + helper->size + signed_greater->size, idle->size) ||
        !obj_test_symbol_matches(local_target, local_target->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 112u, 11u) ||
        !obj_test_symbol_matches(call_local, call_local->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 123u, 18u) ||
        !obj_test_symbol_matches(call_external, call_external->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 141u, 33u) ||
        !obj_test_symbol_matches(call_nested, call_nested->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 174u, 81u) ||
        !obj_test_symbol_matches(call_void, call_void->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 255u, 25u) ||
        !obj_test_symbol_matches(add2, add2->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 280u, 25u) ||
        !obj_test_symbol_matches(local_round_trip, local_round_trip->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 305u, 57u) ||
        !obj_test_symbol_matches(local_call, local_call->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 362u, 49u) ||
        !obj_test_symbol_matches(uninitialized_local, uninitialized_local->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 411u, 13u) ||
        !obj_test_symbol_matches(vga_flip_ready, vga_flip_ready->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 424u, 57u) ||
        !obj_test_symbol_matches(read_external_clock, read_external_clock->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 481u, 15u) ||
        !obj_test_symbol_matches(signed_greater_equal, signed_greater_equal->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 496u, 31u) ||
        !obj_test_symbol_matches(power_of_two, power_of_two->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 527u, (ctool_u32)sizeof(power_of_two_bytes)) ||
        !obj_test_symbol_matches(bool_valid, bool_valid->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 658u, (ctool_u32)sizeof(bool_valid_bytes)) ||
        !obj_test_symbol_matches(external_sum, external_sum->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(external_three, external_three->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(external_sink, external_sink->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(timer_get_uptime_ms, timer_get_uptime_ms->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(initializer_sum, initializer_sum->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(function_data, function_data->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 data->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(last_flip_ms, last_flip_ms->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 bss->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(external_clock, external_clock->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        data->contents.data[0] != 7u || data->contents.data[1] != 0u ||
        data->contents.data[2] != 0u || data->contents.data[3] != 0u || implemented->size == 0u ||
        helper->size == 0u || signed_greater->size == 0u || idle->size == 0u ||
        bool_valid->size == 0u || text->contents.size != 777u ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].offset != 130u ||
        object->relocations[0].symbol_file_index != local_target->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != -4 ||
        object->relocations[1].relocation_section_file_index != rel_text->file_index ||
        object->relocations[1].entry_index != 1u ||
        object->relocations[1].target_section_file_index != text->file_index ||
        object->relocations[1].offset != 163u ||
        object->relocations[1].symbol_file_index != external_sum->file_index ||
        object->relocations[1].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[1].addend_known != CTOOL_TRUE || object->relocations[1].addend != -4 ||
        object->relocations[2].relocation_section_file_index != rel_text->file_index ||
        object->relocations[2].entry_index != 2u ||
        object->relocations[2].target_section_file_index != text->file_index ||
        object->relocations[2].offset != 188u ||
        object->relocations[2].symbol_file_index != call_local->file_index ||
        object->relocations[2].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[2].addend_known != CTOOL_TRUE || object->relocations[2].addend != -4 ||
        object->relocations[3].relocation_section_file_index != rel_text->file_index ||
        object->relocations[3].entry_index != 3u ||
        object->relocations[3].target_section_file_index != text->file_index ||
        object->relocations[3].offset != 244u ||
        object->relocations[3].symbol_file_index != external_three->file_index ||
        object->relocations[3].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[3].addend_known != CTOOL_TRUE || object->relocations[3].addend != -4 ||
        object->relocations[4].relocation_section_file_index != rel_text->file_index ||
        object->relocations[4].entry_index != 4u ||
        object->relocations[4].target_section_file_index != text->file_index ||
        object->relocations[4].offset != 271u ||
        object->relocations[4].symbol_file_index != external_sink->file_index ||
        object->relocations[4].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[4].addend_known != CTOOL_TRUE || object->relocations[4].addend != -4 ||
        object->relocations[5].relocation_section_file_index != rel_text->file_index ||
        object->relocations[5].entry_index != 5u ||
        object->relocations[5].target_section_file_index != text->file_index ||
        object->relocations[5].offset != 319u ||
        object->relocations[5].symbol_file_index != timer_get_uptime_ms->file_index ||
        object->relocations[5].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[5].addend_known != CTOOL_TRUE || object->relocations[5].addend != -4 ||
        object->relocations[6].relocation_section_file_index != rel_text->file_index ||
        object->relocations[6].entry_index != 6u ||
        object->relocations[6].target_section_file_index != text->file_index ||
        object->relocations[6].offset != 392u ||
        object->relocations[6].symbol_file_index != initializer_sum->file_index ||
        object->relocations[6].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[6].addend_known != CTOOL_TRUE || object->relocations[6].addend != -4 ||
        object->relocations[7].relocation_section_file_index != rel_text->file_index ||
        object->relocations[7].entry_index != 7u ||
        object->relocations[7].target_section_file_index != text->file_index ||
        object->relocations[7].offset != 435u ||
        object->relocations[7].symbol_file_index != timer_get_uptime_ms->file_index ||
        object->relocations[7].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[7].addend_known != CTOOL_TRUE || object->relocations[7].addend != -4 ||
        object->relocations[8].relocation_section_file_index != rel_text->file_index ||
        object->relocations[8].entry_index != 8u ||
        object->relocations[8].target_section_file_index != text->file_index ||
        object->relocations[8].offset != 449u ||
        object->relocations[8].symbol_file_index != last_flip_ms->file_index ||
        object->relocations[8].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[8].addend_known != CTOOL_TRUE || object->relocations[8].addend != 0 ||
        object->relocations[9].relocation_section_file_index != rel_text->file_index ||
        object->relocations[9].entry_index != 9u ||
        object->relocations[9].target_section_file_index != text->file_index ||
        object->relocations[9].offset != 485u ||
        object->relocations[9].symbol_file_index != external_clock->file_index ||
        object->relocations[9].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[9].addend_known != CTOOL_TRUE || object->relocations[9].addend != 0) {
        (void)fprintf(stderr, "function object structure differs\n");
        (void)fprintf(stderr,
                      "sections=%lu symbols=%lu relocations=%lu text=%lu "
                      "text-first=%lu text-count=%lu rel-text=%lu\n",
                      (unsigned long)object->section_count, (unsigned long)object->symbol_count,
                      (unsigned long)object->relocation_count,
                      text != NULL ? (unsigned long)text->contents.size : 0ul,
                      text != NULL ? (unsigned long)text->relocation_first : 0ul,
                      text != NULL ? (unsigned long)text->relocation_count : 0ul,
                      rel_text != NULL ? (unsigned long)rel_text->relocation_count : 0ul);
        if (local_target != NULL && call_local != NULL && call_external != NULL &&
            call_nested != NULL && call_void != NULL && external_sum != NULL) {
            (void)fprintf(stderr,
                          "local=%lu/%lu call-local=%lu/%lu "
                          "call-external=%lu/%lu call-nested=%lu/%lu "
                          "call-void=%lu/%lu "
                          "external=%lu/%lu\n",
                          (unsigned long)local_target->value, (unsigned long)local_target->size,
                          (unsigned long)call_local->value, (unsigned long)call_local->size,
                          (unsigned long)call_external->value, (unsigned long)call_external->size,
                          (unsigned long)call_nested->value, (unsigned long)call_nested->size,
                          (unsigned long)call_void->value, (unsigned long)call_void->size,
                          (unsigned long)external_sum->placement,
                          (unsigned long)external_sum->file_index);
        }
        if (object->relocation_count >= 5u) {
            (void)fprintf(
                stderr,
                "rel0=%lu/%lu/%ld/%lu rel1=%lu/%lu/%ld/%lu "
                "rel2=%lu/%lu/%ld/%lu rel3=%lu/%lu/%ld/%lu "
                "rel4=%lu/%lu/%ld/%lu\n",
                (unsigned long)object->relocations[0].offset,
                (unsigned long)object->relocations[0].type, (long)object->relocations[0].addend,
                (unsigned long)object->relocations[0].symbol_file_index,
                (unsigned long)object->relocations[1].offset,
                (unsigned long)object->relocations[1].type, (long)object->relocations[1].addend,
                (unsigned long)object->relocations[1].symbol_file_index,
                (unsigned long)object->relocations[2].offset,
                (unsigned long)object->relocations[2].type, (long)object->relocations[2].addend,
                (unsigned long)object->relocations[2].symbol_file_index,
                (unsigned long)object->relocations[3].offset,
                (unsigned long)object->relocations[3].type, (long)object->relocations[3].addend,
                (unsigned long)object->relocations[3].symbol_file_index,
                (unsigned long)object->relocations[4].offset,
                (unsigned long)object->relocations[4].type, (long)object->relocations[4].addend,
                (unsigned long)object->relocations[4].symbol_file_index);
        }
        return 0;
    }
    return obj_test_decode_function(
               job, text, implemented, implemented_instructions,
               (ctool_u32)(sizeof(implemented_instructions) / sizeof(implemented_instructions[0])),
               implemented_bytes, (ctool_u32)sizeof(implemented_bytes), (const ctool_u32 *)0, 0u,
               "implemented") &&
                   obj_test_decode_function(
                       job, text, helper, helper_instructions,
                       (ctool_u32)(sizeof(helper_instructions) / sizeof(helper_instructions[0])),
                       helper_bytes, (ctool_u32)sizeof(helper_bytes), helper_branch_targets,
                       (ctool_u32)(sizeof(helper_branch_targets) /
                                   sizeof(helper_branch_targets[0])),
                       "cemit_add_overflows") &&
                   obj_test_decode_function(
                       job, text, signed_greater, signed_instructions,
                       (ctool_u32)(sizeof(signed_instructions) / sizeof(signed_instructions[0])),
                       signed_bytes, (ctool_u32)sizeof(signed_bytes), (const ctool_u32 *)0, 0u,
                       "signed_greater") &&
                   obj_test_decode_function(
                       job, text, idle, idle_instructions,
                       (ctool_u32)(sizeof(idle_instructions) / sizeof(idle_instructions[0])),
                       idle_bytes, (ctool_u32)sizeof(idle_bytes), (const ctool_u32 *)0, 0u,
                       "idle") &&
                   obj_test_decode_function(job, text, local_target, local_target_instructions,
                                            (ctool_u32)(sizeof(local_target_instructions) /
                                                        sizeof(local_target_instructions[0])),
                                            local_target_bytes,
                                            (ctool_u32)sizeof(local_target_bytes),
                                            (const ctool_u32 *)0, 0u, "local_target") &&
                   obj_test_decode_function(job, text, call_local, call_local_instructions,
                                            (ctool_u32)(sizeof(call_local_instructions) /
                                                        sizeof(call_local_instructions[0])),
                                            call_local_bytes, (ctool_u32)sizeof(call_local_bytes),
                                            (const ctool_u32 *)0, 0u, "call_local") &&
                   obj_test_decode_function(job, text, call_external, call_external_instructions,
                                            (ctool_u32)(sizeof(call_external_instructions) /
                                                        sizeof(call_external_instructions[0])),
                                            call_external_bytes,
                                            (ctool_u32)sizeof(call_external_bytes),
                                            (const ctool_u32 *)0, 0u, "call_external") &&
                   obj_test_decode_function(job, text, call_nested, call_nested_instructions,
                                            (ctool_u32)(sizeof(call_nested_instructions) /
                                                        sizeof(call_nested_instructions[0])),
                                            call_nested_bytes, (ctool_u32)sizeof(call_nested_bytes),
                                            (const ctool_u32 *)0, 0u, "call_nested") &&
                   obj_test_decode_function(job, text, call_void, call_void_instructions,
                                            (ctool_u32)(sizeof(call_void_instructions) /
                                                        sizeof(call_void_instructions[0])),
                                            call_void_bytes, (ctool_u32)sizeof(call_void_bytes),
                                            (const ctool_u32 *)0, 0u, "call_void") &&
                   obj_test_decode_function(
                       job, text, add2, add2_instructions,
                       (ctool_u32)(sizeof(add2_instructions) / sizeof(add2_instructions[0])),
                       add2_bytes, (ctool_u32)sizeof(add2_bytes), (const ctool_u32 *)0, 0u,
                       "add2") &&
                   obj_test_decode_function(
                       job, text, local_round_trip, local_round_trip_instructions,
                       (ctool_u32)(sizeof(local_round_trip_instructions) /
                                   sizeof(local_round_trip_instructions[0])),
                       local_round_trip_bytes, (ctool_u32)sizeof(local_round_trip_bytes),
                       (const ctool_u32 *)0, 0u, "vga_flip_time_probe") &&
                   obj_test_decode_function(job, text, local_call, local_call_instructions,
                                            (ctool_u32)(sizeof(local_call_instructions) /
                                                        sizeof(local_call_instructions[0])),
                                            local_call_bytes, (ctool_u32)sizeof(local_call_bytes),
                                            (const ctool_u32 *)0, 0u, "local_call_probe") &&
                   obj_test_decode_function(
                       job, text, uninitialized_local, uninitialized_local_instructions,
                       (ctool_u32)(sizeof(uninitialized_local_instructions) /
                                   sizeof(uninitialized_local_instructions[0])),
                       uninitialized_local_bytes, (ctool_u32)sizeof(uninitialized_local_bytes),
                       (const ctool_u32 *)0, 0u, "uninitialized_local_probe") &&
                   obj_test_decode_function(job, text, vga_flip_ready, vga_flip_ready_instructions,
                                            (ctool_u32)(sizeof(vga_flip_ready_instructions) /
                                                        sizeof(vga_flip_ready_instructions[0])),
                                            vga_flip_ready_bytes,
                                            (ctool_u32)sizeof(vga_flip_ready_bytes),
                                            (const ctool_u32 *)0, 0u, "vga_flip_ready") &&
                   obj_test_decode_function(
                       job, text, read_external_clock, external_clock_instructions,
                       (ctool_u32)(sizeof(external_clock_instructions) /
                                   sizeof(external_clock_instructions[0])),
                       external_clock_bytes, (ctool_u32)sizeof(external_clock_bytes),
                       (const ctool_u32 *)0, 0u, "read_external_clock") &&
                   obj_test_decode_function(
                       job, text, signed_greater_equal, signed_greater_equal_instructions,
                       (ctool_u32)(sizeof(signed_greater_equal_instructions) /
                                   sizeof(signed_greater_equal_instructions[0])),
                       signed_greater_equal_bytes, (ctool_u32)sizeof(signed_greater_equal_bytes),
                       (const ctool_u32 *)0, 0u, "signed_greater_equal") &&
                   obj_test_decode_function(job, text, power_of_two, power_of_two_instructions,
                                            (ctool_u32)(sizeof(power_of_two_instructions) /
                                                        sizeof(power_of_two_instructions[0])),
                                            power_of_two_bytes,
                                            (ctool_u32)sizeof(power_of_two_bytes),
                                            power_of_two_branch_targets,
                                            (ctool_u32)(sizeof(power_of_two_branch_targets) /
                                                        sizeof(power_of_two_branch_targets[0])),
                                            "cemit_power_of_two") &&
                   obj_test_decode_function(job, text, bool_valid, bool_valid_instructions,
                                            (ctool_u32)(sizeof(bool_valid_instructions) /
                                                        sizeof(bool_valid_instructions[0])),
                                            bool_valid_bytes, (ctool_u32)sizeof(bool_valid_bytes),
                                            bool_valid_branch_targets,
                                            (ctool_u32)(sizeof(bool_valid_branch_targets) /
                                                        sizeof(bool_valid_branch_targets[0])),
                                            "cfront_bool_valid")
               ? 1
               : 0;
}

static int validate_nonzero_atomic_integer(const ctool_c_translation_unit_t *unit) {
    const ctool_c_binding_t *binding = NULL;
    const ctool_c_object_definition_t *definition = NULL;
    const ctool_c_initializer_t *initializer;
    const ctool_c_type_node_t *type = NULL;
    const ctool_c_type_layout_t *layout;
    ctool_u32 qualifiers = 0u;
    ctool_u32 type_index;
    ctool_u32 index;
    if (unit == NULL) {
        return 0;
    }
    for (index = 0u; index < unit->binding_count; index++) {
        if (obj_test_string_equal(unit->bindings[index].name, "atomic_word") != 0) {
            binding = &unit->bindings[index];
            break;
        }
    }
    if (binding == NULL) {
        return 0;
    }
    for (index = 0u; index < unit->object_definition_count; index++) {
        if (unit->object_definitions[index].binding == (ctool_u32)(binding - unit->bindings)) {
            definition = &unit->object_definitions[index];
            break;
        }
    }
    if (definition == NULL || definition->declared_type != binding->type ||
        definition->initializer >= unit->initializer_count ||
        definition->declared_type >= unit->layout.type_count) {
        return 0;
    }
    type_index = definition->declared_type;
    for (index = 0u; index < unit->graph.type_count; index++) {
        if (type_index >= unit->graph.type_count) {
            return 0;
        }
        type = &unit->graph.types[type_index];
        qualifiers |= type->qualifiers;
        if (type->kind != CTOOL_C_TYPE_ALIGNED && type->kind != CTOOL_C_TYPE_QUALIFIED) {
            break;
        }
        type_index = type->referenced_type;
    }
    if (type == NULL || type->kind != CTOOL_C_TYPE_UNSIGNED_INT ||
        qualifiers != CTOOL_C_QUAL_ATOMIC) {
        return 0;
    }
    layout = &unit->layout.types[definition->declared_type];
    initializer = &unit->initializers[definition->initializer];
    return layout->size == 4u && layout->alignment == 4u &&
                   layout->is_complete_object == CTOOL_TRUE && layout->is_object == CTOOL_TRUE &&
                   layout->is_integer == CTOOL_TRUE && layout->is_signed == CTOOL_FALSE &&
                   initializer->kind == CTOOL_C_INITIALIZER_INTEGER &&
                   initializer->type == definition->declared_type &&
                   initializer->expression == CTOOL_C_AST_NONE &&
                   initializer->integer_bits == 0x55667788ull &&
                   initializer->floating_high_bits == 0u &&
                   initializer->string_bytes.data == (const ctool_u8 *)0 &&
                   initializer->string_bytes.size == 0u &&
                   initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_NONE &&
                   initializer->address_reference == CTOOL_C_AST_NONE &&
                   initializer->address_addend == 0 &&
                   initializer->first_element == CTOOL_C_AST_NONE &&
                   initializer->element_count == 0u
               ? 1
               : 0;
}

int validate_object(const ctool_c_translation_unit_t *unit, const ctool_elf32_object_t *object) {
    static const char *const section_names[] = {"",        ".data",   ".bss",     ".rel.data",
                                                ".symtab", ".strtab", ".shstrtab"};
    static const char *const symbol_names[] = {
        "",         "local_word", "atomic_word", "hidden_zero",      "imported",
        "callback", "message",    "common_zero", "imported_pointer", "hook"};
    static const ctool_u8 expected_data[] = {0x44u, 0x33u, 0x22u, 0x11u, 0x88u, 0x77u, 0x66u,
                                             0x55u, 0x6fu, 0x6bu, 0x00u, 0x00u, 0x00u, 0x00u,
                                             0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u};
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_data = obj_test_find_section(object, ".rel.data");
    const ctool_elf32_symbol_t *local_word = obj_test_find_symbol(object, "local_word");
    const ctool_elf32_symbol_t *atomic_word = obj_test_find_symbol(object, "atomic_word");
    const ctool_elf32_symbol_t *hidden_zero = obj_test_find_symbol(object, "hidden_zero");
    const ctool_elf32_symbol_t *imported = obj_test_find_symbol(object, "imported");
    const ctool_elf32_symbol_t *callback = obj_test_find_symbol(object, "callback");
    const ctool_elf32_symbol_t *message = obj_test_find_symbol(object, "message");
    const ctool_elf32_symbol_t *common_zero = obj_test_find_symbol(object, "common_zero");
    const ctool_elf32_symbol_t *imported_pointer = obj_test_find_symbol(object, "imported_pointer");
    const ctool_elf32_symbol_t *hook = obj_test_find_symbol(object, "hook");
    ctool_u32 index;

    if (object->file_type != CTOOL_ELF32_ET_REL || object->entry_point != 0u ||
        object->flags != 0u || object->program_header_count != 0u ||
        object->program_headers != (const ctool_elf32_program_header_t *)0 ||
        object->section_count != 7u || object->symbol_count != 10u ||
        object->relocation_count != 2u) {
        (void)fprintf(stderr, "ELF32 object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < 7u; index++) {
        if (object->sections[index].file_index != index ||
            obj_test_string_equal(object->sections[index].name, section_names[index]) == 0) {
            (void)fprintf(stderr, "ELF32 section order differs at index %u\n", index);
            return 0;
        }
    }
    if (obj_test_find_section(object, ".rodata") != (const ctool_elf32_section_t *)0 ||
        data == (const ctool_elf32_section_t *)0 || data->type != CTOOL_ELF32_SHT_PROGBITS ||
        data->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE) || data->alignment != 4u ||
        data->entry_size != 0u || data->size != 20u ||
        data->contents.size != (ctool_u32)sizeof(expected_data) ||
        memcmp(data->contents.data, expected_data, sizeof(expected_data)) != 0 ||
        data->relocation_first != 0u || data->relocation_count != 2u ||
        bss == (const ctool_elf32_section_t *)0 || bss->type != CTOOL_ELF32_SHT_NOBITS ||
        bss->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE) || bss->alignment != 4u ||
        bss->entry_size != 0u || bss->size != 8u || bss->contents.size != 0u ||
        bss->relocation_count != 0u || rel_data == (const ctool_elf32_section_t *)0 ||
        rel_data->file_index != 3u) {
        (void)fprintf(stderr, "ELF32 static storage differs\n");
        return 0;
    }

    for (index = 0u; index < 10u; index++) {
        if (object->symbols[index].file_index != index ||
            obj_test_string_equal(object->symbols[index].name, symbol_names[index]) == 0) {
            (void)fprintf(stderr, "ELF32 symbol order differs at index %u\n", index);
            return 0;
        }
    }
    if (!obj_test_symbol_matches(local_word, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, data->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(atomic_word, 2u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, data->file_index, 4u, 4u) ||
        !obj_test_symbol_matches(hidden_zero, 3u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(imported, 4u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(callback, 5u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(message, 6u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, data->file_index, 8u, 4u) ||
        !obj_test_symbol_matches(common_zero, 7u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 bss->file_index, 4u, 4u) ||
        !obj_test_symbol_matches(imported_pointer, 8u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 data->file_index, 12u, 4u) ||
        !obj_test_symbol_matches(hook, 9u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, data->file_index, 16u, 4u) ||
        !validate_nonzero_atomic_integer(unit)) {
        (void)fprintf(stderr, "ELF32 symbol semantics differ\n");
        return 0;
    }
    if (object->symbols[0].binding != CTOOL_ELF32_BIND_LOCAL ||
        object->symbols[0].type != CTOOL_ELF32_SYMBOL_NOTYPE ||
        object->symbols[0].placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        object->symbols[0].section_file_index != CTOOL_ELF32_NO_SECTION) {
        (void)fprintf(stderr, "ELF32 null symbol differs\n");
        return 0;
    }

    if (object->relocations[0].relocation_section_file_index != rel_data->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != data->file_index ||
        object->relocations[0].offset != 12u ||
        object->relocations[0].symbol_file_index != imported->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != 0 ||
        object->relocations[1].relocation_section_file_index != rel_data->file_index ||
        object->relocations[1].entry_index != 1u ||
        object->relocations[1].target_section_file_index != data->file_index ||
        object->relocations[1].offset != 16u ||
        object->relocations[1].symbol_file_index != callback->file_index ||
        object->relocations[1].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[1].addend_known != CTOOL_TRUE || object->relocations[1].addend != 0) {
        (void)fprintf(stderr, "ELF32 static relocations differ\n");
        return 0;
    }
    return 1;
}

int validate_layout_object(const ctool_elf32_object_t *object) {
    static const char *const section_names[] = {"",          ".rodata", ".data",   ".bss",
                                                ".rel.data", ".symtab", ".strtab", ".shstrtab"};
    static const char *const symbol_names[] = {
        "",           "const_word",      "const_record", "local_data",
        "local_zero", "masked_zero",     "data_pointer", "zero_pointer",
        "array_data", "array_second",    "array_offset", ".LC0",
        "const_text", "literal_pointer", "holder"};
    static const ctool_u8 expected_rodata[] = {0xd4u, 0xc3u, 0xb2u, 0xa1u, 0x78u, 0x79u, 0x00u,
                                               0x00u, 0x5au, 0x8du, 0x00u, 0x00u, 0x44u, 0x33u,
                                               0x22u, 0x11u, 0x68u, 0x69u, 0x00u};
    static const ctool_u8 expected_data[] = {
        0x07u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x09u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u, 0x03u,
        0x00u, 0x00u, 0x00u, 0x04u, 0x00u, 0x00u, 0x00u, 0x08u, 0x00u, 0x00u, 0x00u};
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_data = obj_test_find_section(object, ".rel.data");
    const ctool_elf32_symbol_t *const_word = obj_test_find_symbol(object, "const_word");
    const ctool_elf32_symbol_t *const_text = obj_test_find_symbol(object, "const_text");
    const ctool_elf32_symbol_t *const_record = obj_test_find_symbol(object, "const_record");
    const ctool_elf32_symbol_t *local_data = obj_test_find_symbol(object, "local_data");
    const ctool_elf32_symbol_t *local_zero = obj_test_find_symbol(object, "local_zero");
    const ctool_elf32_symbol_t *masked_zero = obj_test_find_symbol(object, "masked_zero");
    const ctool_elf32_symbol_t *literal_pointer = obj_test_find_symbol(object, "literal_pointer");
    const ctool_elf32_symbol_t *data_pointer = obj_test_find_symbol(object, "data_pointer");
    const ctool_elf32_symbol_t *zero_pointer = obj_test_find_symbol(object, "zero_pointer");
    const ctool_elf32_symbol_t *array_data = obj_test_find_symbol(object, "array_data");
    const ctool_elf32_symbol_t *array_second = obj_test_find_symbol(object, "array_second");
    const ctool_elf32_symbol_t *array_offset = obj_test_find_symbol(object, "array_offset");
    const ctool_elf32_symbol_t *holder = obj_test_find_symbol(object, "holder");
    const ctool_elf32_symbol_t *literal = obj_test_find_symbol(object, ".LC0");
    ctool_u32 index;

    if (object->file_type != CTOOL_ELF32_ET_REL || object->entry_point != 0u ||
        object->flags != 0u || object->program_header_count != 0u ||
        object->program_headers != (const ctool_elf32_program_header_t *)0 ||
        object->section_count != 8u || object->symbol_count != 15u ||
        object->relocation_count != 6u || object->symbol_table_section_file_index != 5u) {
        (void)fprintf(stderr, "source-derived ELF32 inventory differs\n");
        return 0;
    }
    for (index = 0u; index < 8u; index++) {
        if (object->sections[index].file_index != index ||
            obj_test_string_equal(object->sections[index].name, section_names[index]) == 0) {
            (void)fprintf(stderr, "source-derived section order differs at index %u\n", index);
            return 0;
        }
    }
    if (rodata == (const ctool_elf32_section_t *)0 || rodata->type != CTOOL_ELF32_SHT_PROGBITS ||
        rodata->flags != CTOOL_ELF32_SHF_ALLOC || rodata->alignment != 4u ||
        rodata->entry_size != 0u || rodata->size != 19u ||
        rodata->contents.size != (ctool_u32)sizeof(expected_rodata) ||
        memcmp(rodata->contents.data, expected_rodata, sizeof(expected_rodata)) != 0 ||
        rodata->relocation_count != 0u || data == (const ctool_elf32_section_t *)0 ||
        data->type != CTOOL_ELF32_SHT_PROGBITS ||
        data->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE) || data->alignment != 4u ||
        data->entry_size != 0u || data->size != 44u ||
        data->contents.size != (ctool_u32)sizeof(expected_data) ||
        memcmp(data->contents.data, expected_data, sizeof(expected_data)) != 0 ||
        data->relocation_first != 0u || data->relocation_count != 6u ||
        bss == (const ctool_elf32_section_t *)0 || bss->type != CTOOL_ELF32_SHT_NOBITS ||
        bss->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE) || bss->alignment != 4u ||
        bss->entry_size != 0u || bss->size != 8u || bss->contents.size != 0u ||
        bss->relocation_count != 0u || rel_data == (const ctool_elf32_section_t *)0 ||
        rel_data->file_index != 4u) {
        (void)fprintf(stderr, "source-derived static storage differs\n");
        return 0;
    }

    for (index = 0u; index < 15u; index++) {
        if (object->symbols[index].file_index != index ||
            obj_test_string_equal(object->symbols[index].name, symbol_names[index]) == 0) {
            (void)fprintf(stderr, "source-derived symbol order differs at index %u\n", index);
            return 0;
        }
    }
    if (!obj_test_symbol_matches(const_word, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, rodata->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(const_record, 2u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 8u, 8u) ||
        !obj_test_symbol_matches(local_data, 3u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, data->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(local_zero, 4u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(masked_zero, 5u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 4u, 4u) ||
        !obj_test_symbol_matches(data_pointer, 6u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 data->file_index, 8u, 4u) ||
        !obj_test_symbol_matches(zero_pointer, 7u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 data->file_index, 12u, 4u) ||
        !obj_test_symbol_matches(array_data, 8u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, data->file_index, 24u, 12u) ||
        !obj_test_symbol_matches(array_second, 9u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 data->file_index, 36u, 4u) ||
        !obj_test_symbol_matches(array_offset, 10u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 data->file_index, 40u, 4u) ||
        !obj_test_symbol_matches(literal, 11u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, rodata->file_index, 16u, 3u) ||
        !obj_test_symbol_matches(const_text, 12u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 4u, 4u) ||
        !obj_test_symbol_matches(literal_pointer, 13u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 data->file_index, 4u, 4u) ||
        !obj_test_symbol_matches(holder, 14u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, data->file_index, 16u, 8u)) {
        (void)fprintf(stderr, "source-derived symbol semantics differ\n");
        return 0;
    }
    if (object->symbols[0].binding != CTOOL_ELF32_BIND_LOCAL ||
        object->symbols[0].type != CTOOL_ELF32_SYMBOL_NOTYPE ||
        object->symbols[0].placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        object->symbols[0].section_file_index != CTOOL_ELF32_NO_SECTION) {
        (void)fprintf(stderr, "source-derived null symbol differs\n");
        return 0;
    }

    if (object->relocations[0].relocation_section_file_index != rel_data->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != data->file_index ||
        object->relocations[0].offset != 4u ||
        object->relocations[0].symbol_file_index != literal->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != 0 ||
        object->relocations[1].relocation_section_file_index != rel_data->file_index ||
        object->relocations[1].entry_index != 1u ||
        object->relocations[1].target_section_file_index != data->file_index ||
        object->relocations[1].offset != 8u ||
        object->relocations[1].symbol_file_index != local_data->file_index ||
        object->relocations[1].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[1].addend_known != CTOOL_TRUE || object->relocations[1].addend != 0 ||
        object->relocations[2].relocation_section_file_index != rel_data->file_index ||
        object->relocations[2].entry_index != 2u ||
        object->relocations[2].target_section_file_index != data->file_index ||
        object->relocations[2].offset != 12u ||
        object->relocations[2].symbol_file_index != local_zero->file_index ||
        object->relocations[2].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[2].addend_known != CTOOL_TRUE || object->relocations[2].addend != 0 ||
        object->relocations[3].relocation_section_file_index != rel_data->file_index ||
        object->relocations[3].entry_index != 3u ||
        object->relocations[3].target_section_file_index != data->file_index ||
        object->relocations[3].offset != 20u ||
        object->relocations[3].symbol_file_index != local_data->file_index ||
        object->relocations[3].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[3].addend_known != CTOOL_TRUE || object->relocations[3].addend != 0 ||
        object->relocations[4].relocation_section_file_index != rel_data->file_index ||
        object->relocations[4].entry_index != 4u ||
        object->relocations[4].target_section_file_index != data->file_index ||
        object->relocations[4].offset != 36u ||
        object->relocations[4].symbol_file_index != array_data->file_index ||
        object->relocations[4].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[4].addend_known != CTOOL_TRUE || object->relocations[4].addend != 4 ||
        object->relocations[5].relocation_section_file_index != rel_data->file_index ||
        object->relocations[5].entry_index != 5u ||
        object->relocations[5].target_section_file_index != data->file_index ||
        object->relocations[5].offset != 40u ||
        object->relocations[5].symbol_file_index != array_data->file_index ||
        object->relocations[5].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[5].addend_known != CTOOL_TRUE || object->relocations[5].addend != 8) {
        (void)fprintf(stderr, "source-derived static relocations differ\n");
        return 0;
    }
    return 1;
}
