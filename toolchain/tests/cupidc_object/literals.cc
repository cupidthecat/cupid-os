/**
 * @file literals.cc
 * @brief Check field assignments, block statics and compound literals.
 *
 * Check relocations and repeat field stores against the original translation
 * unit.
 */

#include "contract.h"
#include "modes.h"
#include "validation.h"
#include "symbolic.h"

static const char active_compound_literal_call[] =
    "  return pp_string_equal(value, (ctool_string_t){literal, size});";

static int validate_file_assignment_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x08u, 0x00u,
        0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "vga_set_vsync_wait");
    const ctool_elf32_symbol_t *state = obj_test_find_symbol(object, "vga_wait_vsync");
    if (text == NULL || bss == NULL || rel_text == NULL || function == NULL || state == NULL ||
        text->contents.size != (ctool_u32)sizeof(function_bytes) || text->relocation_first != 0u ||
        text->relocation_count != 1u || bss->type != CTOOL_ELF32_SHT_NOBITS ||
        bss->alignment != 4u || bss->size != 4u || bss->contents.size != 0u ||
        object->symbol_count != 3u || object->relocation_count != 1u ||
        object->relocations == NULL ||
        !obj_test_symbol_matches(state, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(function, 2u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].offset != 4u ||
        object->relocations[0].symbol_file_index != state->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != 0 ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), NULL, 0u,
                                  "vga_set_vsync_wait")) {
        (void)fprintf(stderr, "file assignment object differs\n");
        return 0;
    }
    return 1;
}

static int validate_file_member_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u,
                                              0x00u, 0x58u, 0x83u, 0xc0u, 0x08u, 0x50u, 0x58u,
                                              0x8bu, 0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_ADD,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "timer_get_frequency");
    const ctool_elf32_symbol_t *state = obj_test_find_symbol(object, "timer_state");
    if (text == NULL || bss == NULL || rel_text == NULL || function == NULL || state == NULL ||
        text->contents.size != (ctool_u32)sizeof(function_bytes) || text->relocation_first != 0u ||
        text->relocation_count != 1u || bss->type != CTOOL_ELF32_SHT_NOBITS ||
        bss->alignment != 4u || bss->size != 20u || bss->contents.size != 0u ||
        object->symbol_count != 3u || object->relocation_count != 1u ||
        object->relocations == NULL ||
        !obj_test_symbol_matches(state, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 0u, 20u) ||
        !obj_test_symbol_matches(function, 2u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].offset != 4u ||
        object->relocations[0].symbol_file_index != state->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != 0 ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), NULL, 0u,
                                  "timer_get_frequency")) {
        (void)fprintf(stderr, "file-member object differs\n");
        return 0;
    }
    return 1;
}

static int validate_bit_field_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 unsigned_function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0x8bu, 0x00u,
        0xc1u, 0xe0u, 0x08u, 0xc1u, 0xe8u, 0x18u, 0x50u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t unsigned_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_SHL,   CTOOL_X86_MN_SHR,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u8 signed_function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0x83u, 0xc0u, 0x04u,
        0x8bu, 0x00u, 0xc1u, 0xe0u, 0x18u, 0xc1u, 0xf8u, 0x1bu, 0x50u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t signed_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_ADD,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_SHL,   CTOOL_X86_MN_SAR,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP, CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u8 whole_function_bytes[] = {0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u,
                                                    0x00u, 0x00u, 0x58u, 0x83u, 0xc0u, 0x08u,
                                                    0x8bu, 0x00u, 0x50u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t whole_instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_ADD,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *unsigned_function = obj_test_find_symbol(object, "read_red");
    const ctool_elf32_symbol_t *signed_function = obj_test_find_symbol(object, "read_delta");
    const ctool_elf32_symbol_t *whole_function = obj_test_find_symbol(object, "read_whole");
    const ctool_elf32_symbol_t *unsigned_state = obj_test_find_symbol(object, "color_state");
    const ctool_elf32_symbol_t *signed_state = obj_test_find_symbol(object, "signed_state");
    if (text == NULL || bss == NULL || rel_text == NULL || unsigned_function == NULL ||
        signed_function == NULL || whole_function == NULL || unsigned_state == NULL ||
        signed_state == NULL ||
        text->contents.size !=
            (ctool_u32)(sizeof(unsigned_function_bytes) + sizeof(signed_function_bytes) +
                        sizeof(whole_function_bytes)) ||
        text->relocation_first != 0u || text->relocation_count != 3u ||
        bss->type != CTOOL_ELF32_SHT_NOBITS || bss->alignment != 4u || bss->size != 16u ||
        bss->contents.size != 0u || object->symbol_count != 6u || object->relocation_count != 3u ||
        object->relocations == NULL ||
        !obj_test_symbol_matches(unsigned_state, 1u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 bss->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(signed_state, 2u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 bss->file_index, 4u, 12u) ||
        !obj_test_symbol_matches(unsigned_function, 3u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u,
                                 (ctool_u32)sizeof(unsigned_function_bytes)) ||
        !obj_test_symbol_matches(signed_function, 4u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, (ctool_u32)sizeof(unsigned_function_bytes),
                                 (ctool_u32)sizeof(signed_function_bytes)) ||
        !obj_test_symbol_matches(
            whole_function, 5u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
            CTOOL_ELF32_SYMBOL_DEFINED, text->file_index,
            (ctool_u32)(sizeof(unsigned_function_bytes) + sizeof(signed_function_bytes)),
            (ctool_u32)sizeof(whole_function_bytes)) ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].offset != 4u ||
        object->relocations[0].symbol_file_index != unsigned_state->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != 0 ||
        object->relocations[1].relocation_section_file_index != rel_text->file_index ||
        object->relocations[1].entry_index != 1u ||
        object->relocations[1].target_section_file_index != text->file_index ||
        object->relocations[1].offset != 25u ||
        object->relocations[1].symbol_file_index != signed_state->file_index ||
        object->relocations[1].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[1].addend_known != CTOOL_TRUE || object->relocations[1].addend != 0 ||
        object->relocations[2].relocation_section_file_index != rel_text->file_index ||
        object->relocations[2].entry_index != 2u ||
        object->relocations[2].target_section_file_index != text->file_index ||
        object->relocations[2].offset != 49u ||
        object->relocations[2].symbol_file_index != signed_state->file_index ||
        object->relocations[2].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[2].addend_known != CTOOL_TRUE || object->relocations[2].addend != 0 ||
        !obj_test_decode_function(
            job, text, unsigned_function, unsigned_instructions,
            (ctool_u32)(sizeof(unsigned_instructions) / sizeof(unsigned_instructions[0])),
            unsigned_function_bytes, (ctool_u32)sizeof(unsigned_function_bytes), NULL, 0u,
            "read_red") ||
        !obj_test_decode_function(
            job, text, signed_function, signed_instructions,
            (ctool_u32)(sizeof(signed_instructions) / sizeof(signed_instructions[0])),
            signed_function_bytes, (ctool_u32)sizeof(signed_function_bytes), NULL, 0u,
            "read_delta") ||
        !obj_test_decode_function(
            job, text, whole_function, whole_instructions,
            (ctool_u32)(sizeof(whole_instructions) / sizeof(whole_instructions[0])),
            whole_function_bytes, (ctool_u32)sizeof(whole_function_bytes), NULL, 0u,
            "read_whole")) {
        (void)fprintf(stderr, "bit-field object differs\n");
        return 0;
    }
    return 1;
}

static int validate_chained_assignment_object(ctool_job_t *job,
                                              const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u,
        0x89u, 0x08u, 0x51u, 0x59u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_POP,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP, CTOOL_X86_MN_POP,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP, CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 relocation_offsets[] = {4u, 9u};
    static const char *const relocation_symbols[] = {"first_state", "second_state"};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *first = obj_test_find_symbol(object, "first_state");
    const ctool_elf32_symbol_t *second = obj_test_find_symbol(object, "second_state");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "set_both");
    ctool_u32 relocation;
    if (text == NULL || bss == NULL || rel_text == NULL || first == NULL || second == NULL ||
        function == NULL || text->contents.size != (ctool_u32)sizeof(function_bytes) ||
        text->relocation_first != 0u || text->relocation_count != 2u ||
        bss->type != CTOOL_ELF32_SHT_NOBITS || bss->alignment != 4u || bss->size != 8u ||
        bss->contents.size != 0u || object->symbol_count != 4u || object->relocation_count != 2u ||
        object->relocations == NULL ||
        !obj_test_symbol_matches(first, 1u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(second, 2u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 4u, 4u) ||
        !obj_test_symbol_matches(function, 3u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), NULL, 0u,
                                  "set_both")) {
        (void)fprintf(stderr, "chained assignment object differs\n");
        return 0;
    }
    for (relocation = 0u; relocation < 2u; relocation++) {
        const ctool_elf32_symbol_t *symbol =
            obj_test_find_symbol(object, relocation_symbols[relocation]);
        if (symbol == NULL ||
            object->relocations[relocation].relocation_section_file_index != rel_text->file_index ||
            object->relocations[relocation].entry_index != relocation ||
            object->relocations[relocation].target_section_file_index != text->file_index ||
            object->relocations[relocation].offset != relocation_offsets[relocation] ||
            object->relocations[relocation].symbol_file_index != symbol->file_index ||
            object->relocations[relocation].type != CTOOL_ELF32_R_386_32 ||
            object->relocations[relocation].addend_known != CTOOL_TRUE ||
            object->relocations[relocation].addend != 0) {
            (void)fprintf(stderr, "chained assignment relocation differs\n");
            return 0;
        }
    }
    return 1;
}

static int validate_simd_cpuid_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 simd_cpuid_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x31u, 0xc8u, 0x50u, 0x68u, 0x01u, 0x00u, 0x00u,
        0x00u, 0x68u, 0x15u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0xd3u, 0xe0u, 0x89u, 0xc1u, 0x58u,
        0x21u, 0xc8u, 0x50u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu,
        0x95u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t simd_cpuid_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,   CTOOL_X86_MN_XOR,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_SHL,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_AND,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_CMP,   CTOOL_X86_MN_SETNE, CTOOL_X86_MN_MOVZX,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *simd_cpuid_symbol =
        obj_test_find_symbol(object, "simd_cpuid_changed");
    if (text == NULL || rel_text != NULL || simd_cpuid_symbol == NULL ||
        text->contents.size != (ctool_u32)sizeof(simd_cpuid_bytes) ||
        text->relocation_count != 0u || object->symbol_count != 2u ||
        object->relocation_count != 0u ||
        !obj_test_symbol_matches(simd_cpuid_symbol, 1u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, (ctool_u32)sizeof(simd_cpuid_bytes)) ||
        !obj_test_decode_function(
            job, text, simd_cpuid_symbol, simd_cpuid_instructions,
            (ctool_u32)(sizeof(simd_cpuid_instructions) / sizeof(simd_cpuid_instructions[0])),
            simd_cpuid_bytes, (ctool_u32)sizeof(simd_cpuid_bytes), NULL, 0u,
            "simd_cpuid_changed")) {
        (void)fprintf(stderr, "CPUID toggle object differs\n");
        return 0;
    }
    return 1;
}

int check_assignment_emission(ctool_job_t *job, ctool_buffer_t *second) {
    static const char simd_cpuid_text[] =
        "typedef unsigned int uint32_t;\n"
        "typedef enum { false = 0, true = 1 } bool;\n"
        "static bool simd_cpuid_changed(uint32_t before, uint32_t after) {\n"
        "    return ((before ^ after) & (1u << 21)) != 0u;\n"
        "}\n";
    static const char file_assignment_text[] =
        "typedef enum { false = 0, true = 1 } bool;\n"
        "static bool vga_wait_vsync = false;\n"
        "void vga_set_vsync_wait(bool enabled) { vga_wait_vsync = enabled; }\n";
    static const char file_member_text[] = "typedef unsigned int uint32_t;\n"
                                           "typedef unsigned long long uint64_t;\n"
                                           "typedef enum { false = 0, true = 1 } bool;\n"
                                           "typedef struct {\n"
                                           "  uint64_t ticks;\n"
                                           "  uint32_t frequency;\n"
                                           "  uint32_t ms_per_tick;\n"
                                           "  bool is_calibrated;\n"
                                           "} timer_state_t;\n"
                                           "static timer_state_t timer_state = {\n"
                                           "    .ticks = 0,\n"
                                           "    .frequency = 0,\n"
                                           "    .ms_per_tick = 0,\n"
                                           "    .is_calibrated = false\n"
                                           "};\n"
                                           "uint32_t timer_get_frequency(void) {\n"
                                           "    return timer_state.frequency;\n"
                                           "}\n";
    static const char bit_field_text[] =
        "typedef unsigned int uint32_t;\n"
        "struct color {\n"
        "  uint32_t b : 8;\n"
        "  uint32_t g : 8;\n"
        "  uint32_t r : 8;\n"
        "  uint32_t a : 8;\n"
        "};\n"
        "static volatile struct color color_state;\n"
        "struct signed_flags {\n"
        "  unsigned int word;\n"
        "  unsigned int prefix : 3;\n"
        "  signed int delta : 5;\n"
        "  unsigned int whole : 32;\n"
        "};\n"
        "static struct signed_flags signed_state;\n"
        "uint32_t read_red(void) { return color_state.r; }\n"
        "int read_delta(void) { return signed_state.delta; }\n"
        "unsigned int read_whole(void) { return signed_state.whole; }\n";
    static const char chained_assignment_text[] =
        "int first_state;\n"
        "int second_state;\n"
        "int set_both(int value) { return first_state = second_state = value; }\n";
    ctool_c_translation_unit_t simd_cpuid_unit;
    ctool_c_translation_unit_t file_assignment_unit;
    ctool_c_translation_unit_t file_member_unit;
    ctool_c_translation_unit_t bit_field_unit;
    ctool_c_translation_unit_t chained_assignment_unit;
    unit_snapshot_t simd_cpuid_snapshot;
    unit_snapshot_t file_assignment_snapshot;
    unit_snapshot_t file_member_snapshot;
    unit_snapshot_t bit_field_snapshot;
    unit_snapshot_t chained_assignment_snapshot;
    ctool_u8 *simd_cpuid_object = NULL;
    ctool_u32 simd_cpuid_object_size = 0u;
    ctool_u8 *file_member_object = NULL;
    ctool_u32 file_member_object_size = 0u;
    ctool_u8 *bit_field_object = NULL;
    ctool_u32 bit_field_object_size = 0u;
    ctool_u8 *chained_assignment_object = NULL;
    ctool_u32 chained_assignment_object_size = 0u;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_arena_mark_t mark;
    ctool_bytes_t bytes;
    ctool_status_t status;
    ctool_u32 diagnostic_count;
    int passed = 0;

    (void)memset(&simd_cpuid_unit, 0, sizeof(simd_cpuid_unit));
    (void)memset(&file_assignment_unit, 0, sizeof(file_assignment_unit));
    (void)memset(&file_member_unit, 0, sizeof(file_member_unit));
    (void)memset(&bit_field_unit, 0, sizeof(bit_field_unit));
    (void)memset(&chained_assignment_unit, 0, sizeof(chained_assignment_unit));
    (void)memset(&simd_cpuid_snapshot, 0, sizeof(simd_cpuid_snapshot));
    (void)memset(&file_assignment_snapshot, 0, sizeof(file_assignment_snapshot));
    (void)memset(&file_member_snapshot, 0, sizeof(file_member_snapshot));
    (void)memset(&bit_field_snapshot, 0, sizeof(bit_field_snapshot));
    (void)memset(&chained_assignment_snapshot, 0, sizeof(chained_assignment_snapshot));
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/active-simd-cpuid.c", simd_cpuid_text, &simd_cpuid_unit) ||
        !obj_test_take_unit_snapshot(&simd_cpuid_unit, &simd_cpuid_snapshot)) {
        (void)fprintf(stderr, "CPUID toggle object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &simd_cpuid_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first CPUID toggle object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&simd_cpuid_snapshot, &simd_cpuid_unit) == 0) {
        (void)fprintf(stderr, "first CPUID toggle emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    simd_cpuid_object_size = bytes.size;
    simd_cpuid_object = (ctool_u8 *)malloc((size_t)simd_cpuid_object_size);
    if (simd_cpuid_object == NULL) {
        (void)fprintf(stderr, "CPUID toggle object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(simd_cpuid_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &simd_cpuid_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat CPUID toggle object") ||
        bytes.size != simd_cpuid_object_size ||
        memcmp(bytes.data, simd_cpuid_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&simd_cpuid_snapshot, &simd_cpuid_unit) == 0) {
        (void)fprintf(stderr, "CPUID toggle emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-simd-cpuid.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read CPUID toggle object") ||
        !validate_simd_cpuid_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/active-vga-file-assignment.c", file_assignment_text,
                               &file_assignment_unit) ||
        !obj_test_take_unit_snapshot(&file_assignment_unit, &file_assignment_snapshot)) {
        (void)fprintf(stderr, "file assignment object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &file_assignment_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "file assignment object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&file_assignment_snapshot, &file_assignment_unit) == 0) {
        (void)fprintf(stderr, "file assignment emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-vga-file-assignment.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read file assignment object") ||
        !validate_file_assignment_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/active-timer-frequency.c", file_member_text,
                               &file_member_unit) ||
        !obj_test_take_unit_snapshot(&file_member_unit, &file_member_snapshot)) {
        (void)fprintf(stderr, "file-member object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &file_member_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "file-member object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&file_member_snapshot, &file_member_unit) == 0) {
        (void)fprintf(stderr, "file-member emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-timer-frequency.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read file-member object") ||
        !validate_file_member_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    file_member_object_size = bytes.size;
    file_member_object = (ctool_u8 *)malloc((size_t)bytes.size);
    if (file_member_object == NULL) {
        (void)fprintf(stderr, "file-member object copy failed\n");
        goto cleanup;
    }
    (void)memcpy(file_member_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        (void)fprintf(stderr, "file-member repeat rewind failed\n");
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &file_member_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeated file-member object") ||
        bytes.size != file_member_object_size ||
        memcmp(bytes.data, file_member_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&file_member_snapshot, &file_member_unit) == 0) {
        (void)fprintf(stderr, "file-member emission is not deterministic\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/active-doom-color.c", bit_field_text, &bit_field_unit) ||
        !obj_test_take_unit_snapshot(&bit_field_unit, &bit_field_snapshot)) {
        (void)fprintf(stderr, "bit-field object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &bit_field_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "bit-field object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&bit_field_snapshot, &bit_field_unit) == 0) {
        (void)fprintf(stderr, "bit-field emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-doom-color.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read bit-field object") ||
        !validate_bit_field_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    bit_field_object_size = bytes.size;
    bit_field_object = (ctool_u8 *)malloc((size_t)bytes.size);
    if (bit_field_object == NULL) {
        (void)fprintf(stderr, "bit-field object copy failed\n");
        goto cleanup;
    }
    (void)memcpy(bit_field_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        (void)fprintf(stderr, "bit-field repeat rewind failed\n");
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &bit_field_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeated bit-field object") ||
        bytes.size != bit_field_object_size ||
        memcmp(bytes.data, bit_field_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&bit_field_snapshot, &bit_field_unit) == 0) {
        (void)fprintf(stderr, "bit-field emission is not deterministic\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/chained-assignment.c", chained_assignment_text,
                               &chained_assignment_unit) ||
        !obj_test_take_unit_snapshot(&chained_assignment_unit, &chained_assignment_snapshot)) {
        (void)fprintf(stderr, "chained assignment object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &chained_assignment_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "chained assignment object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&chained_assignment_snapshot, &chained_assignment_unit) ==
            0) {
        (void)fprintf(stderr, "chained assignment emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    chained_assignment_object_size = bytes.size;
    chained_assignment_object = (ctool_u8 *)malloc((size_t)chained_assignment_object_size);
    if (chained_assignment_object == NULL) {
        (void)fprintf(stderr, "chained assignment snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(chained_assignment_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &chained_assignment_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat chained assignment object") ||
        bytes.size != chained_assignment_object_size ||
        memcmp(bytes.data, chained_assignment_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&chained_assignment_snapshot, &chained_assignment_unit) ==
            0) {
        (void)fprintf(stderr, "chained assignment emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/chained-assignment.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read chained assignment object") ||
        !validate_chained_assignment_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(simd_cpuid_object);
    free(file_member_object);
    free(bit_field_object);
    free(chained_assignment_object);
    obj_test_dispose_unit_snapshot(&bit_field_snapshot);
    obj_test_dispose_unit_snapshot(&file_member_snapshot);
    obj_test_dispose_unit_snapshot(&file_assignment_snapshot);
    obj_test_dispose_unit_snapshot(&chained_assignment_snapshot);
    obj_test_dispose_unit_snapshot(&simd_cpuid_snapshot);
    return passed;
}

static const ctool_elf32_relocation_t *
find_relocation_at(const ctool_elf32_object_t *object, ctool_u32 target_section, ctool_u32 offset) {
    ctool_u32 index;
    for (index = 0u; index < object->relocation_count; index++) {
        if (object->relocations[index].target_section_file_index == target_section &&
            object->relocations[index].offset == offset) {
            return &object->relocations[index];
        }
    }
    return (const ctool_elf32_relocation_t *)0;
}

int block_static_relocation_matches(const ctool_elf32_object_t *object,
                                    const ctool_elf32_section_t *target_section, ctool_u32 offset,
                                    const ctool_elf32_symbol_t *symbol) {
    const ctool_elf32_relocation_t *relocation =
        target_section == (const ctool_elf32_section_t *)0
            ? (const ctool_elf32_relocation_t *)0
            : find_relocation_at(object, target_section->file_index, offset);
    return relocation != (const ctool_elf32_relocation_t *)0 &&
                   symbol != (const ctool_elf32_symbol_t *)0 &&
                   relocation->symbol_file_index == symbol->file_index &&
                   relocation->type == CTOOL_ELF32_R_386_32 &&
                   relocation->addend_known == CTOOL_TRUE && relocation->addend == 0
               ? 1
               : 0;
}

static int validate_block_static_object(const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_rodata[] = {'0', '1', '2', '3', 0u, 'o', 'k', 0u,  0u,  0u, 0u,
                                               0u,  't', 'a', 'g', 0u, 'd', 'e', 'a', 'd', 0u};
    static const ctool_u8 expected_data[] = {
        9u,  0u, 0u, 0u, 5u,  0u, 0u, 0u, 7u,    0u,    0u,    0u,    8u,    0u,    0u,    0u,
        3u,  0u, 0u, 0u, 0u,  0u, 0u, 0u, 0u,    0u,    0u,    0u,    0u,    0u,    0u,    0u,
        0u,  0u, 0u, 0u, 0u,  0u, 0u, 0u, 0x88u, 0x77u, 0x66u, 0x55u, 0x44u, 0x33u, 0x22u, 0x11u,
        11u, 0u, 0u, 0u, 22u, 0u, 0u, 0u, 13u,   0u,    0u,    0u,    0u,    0u,    0u,    0u};
    static const char *const static_names[] = {
        ".LBS0.hex",     ".LBS1.value",   ".LBS2.zero",    ".LBS3.values", ".LBS4.holder",
        ".LBS5.label",   ".LBS6.refs",    ".LBS7.wide",    ".LBS8.same",   ".LBS9.same",
        ".LBS10.unused", ".LBS11.target", ".LBS12.pointer"};
    static const ctool_u32 static_values[] = {0u,  4u,  0u,  8u,  16u, 8u, 32u,
                                              40u, 48u, 52u, 16u, 56u, 60u};
    static const ctool_u32 static_sizes[] = {5u, 4u, 4u, 8u, 16u, 4u, 8u, 8u, 4u, 4u, 5u, 4u, 4u};
    static const ctool_u32 text_reference_counts[] = {1u, 2u, 2u, 1u, 1u, 0u, 1u,
                                                      0u, 1u, 1u, 0u, 0u, 1u};
    static const ctool_u8 short_frame_reservation[] = {0x83u, 0xecu};
    static const ctool_u8 long_frame_reservation[] = {0x81u, 0xecu};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_section_t *rel_rodata = obj_test_find_section(object, ".rel.rodata");
    const ctool_elf32_section_t *rel_data = obj_test_find_section(object, ".rel.data");
    const ctool_elf32_symbol_t *file_state = obj_test_find_symbol(object, "file_state");
    const ctool_elf32_symbol_t *callback = obj_test_find_symbol(object, "callback");
    const ctool_elf32_symbol_t *external_state = obj_test_find_symbol(object, "external_state");
    const ctool_elf32_symbol_t *literal_ok = obj_test_find_symbol(object, ".LC0");
    const ctool_elf32_symbol_t *literal_tag = obj_test_find_symbol(object, ".LC1");
    const ctool_elf32_symbol_t *bump = obj_test_find_symbol(object, "bump");
    const ctool_elf32_symbol_t *shadow = obj_test_find_symbol(object, "shadow");
    const ctool_elf32_symbol_t *dead = obj_test_find_symbol(object, "dead");
    const ctool_elf32_symbol_t *static_symbols[13];
    ctool_u32 seen_text_references[13];
    ctool_u32 index;
    if (text == (const ctool_elf32_section_t *)0 || rodata == (const ctool_elf32_section_t *)0 ||
        data == (const ctool_elf32_section_t *)0 || bss == (const ctool_elf32_section_t *)0 ||
        rel_text == (const ctool_elf32_section_t *)0 ||
        rel_rodata == (const ctool_elf32_section_t *)0 ||
        rel_data == (const ctool_elf32_section_t *)0 ||
        rodata->contents.size != (ctool_u32)sizeof(expected_rodata) ||
        memcmp(rodata->contents.data, expected_rodata, sizeof(expected_rodata)) != 0 ||
        data->contents.size != (ctool_u32)sizeof(expected_data) ||
        memcmp(data->contents.data, expected_data, sizeof(expected_data)) != 0 || bss->size != 4u ||
        bss->alignment != 4u || text->relocation_count != 11u || rodata->relocation_count != 1u ||
        data->relocation_count != 6u || object->relocation_count != 18u ||
        file_state == (const ctool_elf32_symbol_t *)0 ||
        file_state->binding != CTOOL_ELF32_BIND_LOCAL ||
        file_state->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        file_state->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        file_state->section_file_index != data->file_index || file_state->value != 0u ||
        file_state->size != 4u || callback == (const ctool_elf32_symbol_t *)0 ||
        callback->placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        external_state == (const ctool_elf32_symbol_t *)0 ||
        external_state->placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        literal_ok == (const ctool_elf32_symbol_t *)0 ||
        literal_ok->section_file_index != rodata->file_index || literal_ok->value != 5u ||
        literal_ok->size != 3u || literal_tag == (const ctool_elf32_symbol_t *)0 ||
        literal_tag->section_file_index != rodata->file_index || literal_tag->value != 12u ||
        literal_tag->size != 4u || bump == (const ctool_elf32_symbol_t *)0 ||
        shadow == (const ctool_elf32_symbol_t *)0 || dead == (const ctool_elf32_symbol_t *)0 ||
        obj_test_symbol_bytes_contain(text, bump, short_frame_reservation,
                                      (ctool_u32)sizeof(short_frame_reservation)) != 0 ||
        obj_test_symbol_bytes_contain(text, bump, long_frame_reservation,
                                      (ctool_u32)sizeof(long_frame_reservation)) != 0 ||
        obj_test_symbol_bytes_contain(text, shadow, short_frame_reservation,
                                      (ctool_u32)sizeof(short_frame_reservation)) != 0 ||
        obj_test_symbol_bytes_contain(text, dead, short_frame_reservation,
                                      (ctool_u32)sizeof(short_frame_reservation)) != 0) {
        (void)fprintf(stderr,
                      "block-static ELF inventory differs: sections=%d/%d/%d/%d rel=%d/%d/%d "
                      "sizes=%lu/%lu/%lu relocs=%lu/%lu/%lu/%lu\n",
                      text != NULL, rodata != NULL, data != NULL, bss != NULL, rel_text != NULL,
                      rel_rodata != NULL, rel_data != NULL,
                      rodata != NULL ? (unsigned long)rodata->contents.size : 0ul,
                      data != NULL ? (unsigned long)data->contents.size : 0ul,
                      bss != NULL ? (unsigned long)bss->size : 0ul,
                      text != NULL ? (unsigned long)text->relocation_count : 0ul,
                      rodata != NULL ? (unsigned long)rodata->relocation_count : 0ul,
                      data != NULL ? (unsigned long)data->relocation_count : 0ul,
                      (unsigned long)object->relocation_count);
        return 0;
    }
    for (index = 0u; index < 13u; index++) {
        const ctool_elf32_section_t *section =
            index == 0u || index == 5u || index == 10u ? rodata : (index == 2u ? bss : data);
        static_symbols[index] = obj_test_find_symbol(object, static_names[index]);
        seen_text_references[index] = 0u;
        if (static_symbols[index] == (const ctool_elf32_symbol_t *)0 ||
            static_symbols[index]->binding != CTOOL_ELF32_BIND_LOCAL ||
            static_symbols[index]->type != CTOOL_ELF32_SYMBOL_OBJECT ||
            static_symbols[index]->visibility != CTOOL_ELF32_VIS_DEFAULT ||
            static_symbols[index]->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            static_symbols[index]->section_file_index != section->file_index ||
            static_symbols[index]->value != static_values[index] ||
            static_symbols[index]->size != static_sizes[index]) {
            (void)fprintf(stderr, "block-static symbol %s differs\n", static_names[index]);
            return 0;
        }
    }
    if (!block_static_relocation_matches(object, data, 20u, file_state) ||
        !block_static_relocation_matches(object, data, 24u, callback) ||
        !block_static_relocation_matches(object, data, 28u, literal_ok) ||
        !block_static_relocation_matches(object, data, 32u, file_state) ||
        !block_static_relocation_matches(object, data, 36u, external_state) ||
        !block_static_relocation_matches(object, rodata, 8u, literal_tag) ||
        !block_static_relocation_matches(object, data, 60u, static_symbols[11])) {
        (void)fprintf(stderr, "block-static initializer relocations differ\n");
        return 0;
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        ctool_u32 symbol_index;
        if (relocation->target_section_file_index != text->file_index) {
            continue;
        }
        if (relocation->type != CTOOL_ELF32_R_386_32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != 0) {
            (void)fprintf(stderr, "block-static text relocation differs\n");
            return 0;
        }
        for (symbol_index = 0u; symbol_index < 13u; symbol_index++) {
            if (relocation->symbol_file_index == static_symbols[symbol_index]->file_index) {
                seen_text_references[symbol_index]++;
                break;
            }
        }
        if (symbol_index == 13u) {
            (void)fprintf(stderr, "block-static text target differs\n");
            return 0;
        }
    }
    for (index = 0u; index < 13u; index++) {
        if (seen_text_references[index] != text_reference_counts[index]) {
            (void)fprintf(stderr, "block-static text count for %s differs\n", static_names[index]);
            return 0;
        }
    }
    return 1;
}

int run_block_static_object(const char *host_root) {
    static const char source[] =
        "typedef int callback_t(int);\n"
        "typedef struct {\n"
        "  int count; int *state; callback_t *call; const char *name;\n"
        "} holder_t;\n"
        "extern int external_state;\n"
        "extern int callback(int);\n"
        "static int file_state = 9;\n"
        "int bump(int delta) {\n"
        "  static const char hex[] = \"0123\";\n"
        "  static int value = 5;\n"
        "  static int zero;\n"
        "  static int values[2] = {7, 8};\n"
        "  static holder_t holder = {3, &file_state, callback, \"ok\"};\n"
        "  static const char *const label = \"tag\";\n"
        "  static int *refs[2] = {&file_state, &external_state};\n"
        "  static unsigned long long wide = 0x1122334455667788ULL;\n"
        "  value += delta;\n"
        "  zero = value;\n"
        "  return hex[zero & 3] + values[1] + holder.count + *refs[0];\n"
        "}\n"
        "int shadow(int choose) {\n"
        "  static int same = 11;\n"
        "  if (choose) { static int same = 22; return same; }\n"
        "  return same;\n"
        "}\n"
        "int dead(void) { return 0; static const char unused[] = \"dead\"; }\n"
        "int block_pointer(void) {\n"
        "  static int target = 13;\n"
        "  static int *pointer = &target;\n"
        "  return *pointer;\n"
        "}\n";
    static const char referenced_wide_source[] = "long long read_wide(void) {\n"
                                                 "  static long long wide = 7;\n"
                                                 "  return wide;\n"
                                                 "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t referenced_wide_unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_block_binding_t *invalid_block_bindings = NULL;
    ctool_c_initializer_t *invalid_initializers = NULL;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_arena_mark_t mark;
    ctool_u32 diagnostic_count;
    ctool_u32 root;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&referenced_wide_unit, 0, sizeof(referenced_wide_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/block-static.c", source, &unit) ||
        unit.block_binding_count != 13u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "block-static object buffer")) {
        goto cleanup;
    }
    if (!obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first block-static object")) {
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    if (!obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat block-static object")) {
        goto cleanup;
    }
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "block-static object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/block-static.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read block-static object") ||
        !validate_block_static_object(&object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &unit, limited, CTOOL_ERR_LIMIT, CTOOL_C_EMIT_DIAG_LIMIT,
            "CupidC object emission exceeded a configured resource limit",
            "limited block-static object")) {
        goto cleanup;
    }
    invalid_block_bindings = (ctool_c_block_binding_t *)malloc((size_t)unit.block_binding_count *
                                                               sizeof(*invalid_block_bindings));
    invalid_initializers = (ctool_c_initializer_t *)malloc((size_t)unit.initializer_count *
                                                           sizeof(*invalid_initializers));
    if (invalid_block_bindings == NULL || invalid_initializers == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_block_bindings, unit.block_bindings,
                 (size_t)unit.block_binding_count * sizeof(*invalid_block_bindings));
    (void)memcpy(invalid_initializers, unit.initializers,
                 (size_t)unit.initializer_count * sizeof(*invalid_initializers));
    invalid_unit = unit;
    invalid_unit.block_bindings = invalid_block_bindings;
    invalid_block_bindings[0].initializer = CTOOL_C_AST_NONE;
    if (ctool_buffer_rewind(first, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, first, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "missing block-static initializer")) {
        goto cleanup;
    }
    invalid_block_bindings[0] = unit.block_bindings[0];
    invalid_block_bindings[0].initializer = unit.initializer_count;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, first, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "out-of-range block-static initializer")) {
        goto cleanup;
    }
    invalid_block_bindings[0] = unit.block_bindings[0];
    invalid_unit.block_bindings = unit.block_bindings;
    invalid_unit.initializers = invalid_initializers;
    root = unit.block_bindings[0].initializer;
    invalid_initializers[root].type = unit.block_bindings[1].type;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, first, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "mismatched block-static initializer type")) {
        goto cleanup;
    }
    invalid_initializers[root] = unit.initializers[root];
    invalid_initializers[root].kind = CTOOL_C_INITIALIZER_EXPRESSION;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, first, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "runtime block-static initializer")) {
        goto cleanup;
    }
    if (!obj_test_parse_source(job, "/referenced-wide-static.c", referenced_wide_source,
                               &referenced_wide_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &referenced_wide_unit, first,
                                                       "referenced wide block-static object") ||
        ctool_buffer_rewind(first, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    first_bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "recovered block-static object") ||
        first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)second_bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_initializers);
    free(invalid_block_bindings);
    obj_test_dispose_unit_snapshot(&snapshot);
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
    if (passed != 0) {
        (void)puts("block-statics: ok");
        return 0;
    }
    return 1;
}

static int validate_compound_literal_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                              const ctool_elf32_symbol_t *function,
                                              ctool_u32 *call_offset_out) {
    aggregate_symbolic_value_t registers[8];
    aggregate_symbolic_value_t stack[AGGREGATE_SYMBOLIC_STACK_LIMIT];
    static const ctool_i32 expected_member_offsets[] = {0, 4};
    ctool_u32 stack_depth = 0u;
    ctool_u32 cursor = 0u;
    ctool_u32 member_store_count = 0u;
    ctool_u32 compound_zero_count = 0u;
    ctool_u32 outgoing_zero_count = 0u;
    ctool_u32 structure_copy_count = 0u;
    ctool_u32 staging_commit_count = 0u;
    ctool_u32 persistent_read_count = 0u;
    ctool_u32 call_count = 0u;
    ctool_u32 return_count = 0u;
    ctool_i32 staging_start = 0;
    ctool_i32 persistent_start = 0;
    int cld_ready = 0;
    ctool_u32 index;
    if (job == (ctool_job_t *)0 || text == (const ctool_elf32_section_t *)0 ||
        function == (const ctool_elf32_symbol_t *)0 || call_offset_out == (ctool_u32 *)0 ||
        text->contents.data == NULL || function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        function->section_file_index != text->file_index || function->value > text->contents.size ||
        function->size > text->contents.size - function->value) {
        (void)fprintf(stderr, "compound literal function range differs\n");
        return 0;
    }
    for (index = 0u; index < 8u; index++) {
        registers[index] = aggregate_unknown_value();
    }
    *call_offset_out = CTOOL_C_AST_NONE;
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
            (void)fprintf(stderr, "compound literal decode failed at byte %u\n", cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_PUSH && instruction->operand_count == 1u) {
            if (stack_depth >= AGGREGATE_SYMBOLIC_STACK_LIMIT) {
                (void)fprintf(stderr, "compound literal symbolic stack overflowed\n");
                return 0;
            }
            stack[stack_depth++] = aggregate_read_operand(&instruction->operands[0], registers);
        } else if (instruction->mnemonic == CTOOL_X86_MN_POP && instruction->operand_count == 1u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            if (stack_depth == 0u ||
                aggregate_gpr_index(instruction->operands[0].as.reg, &destination) == 0) {
                (void)fprintf(stderr, "compound literal symbolic stack underflowed\n");
                return 0;
            }
            registers[destination] = stack[--stack_depth];
        } else if (instruction->mnemonic == CTOOL_X86_MN_LEA && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_MEMORY) {
            ctool_u32 destination;
            ctool_i32 frame_offset;
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) == 0) {
                return 0;
            }
            if (aggregate_memory_frame_offset(&instruction->operands[1].as.memory, registers,
                                              &frame_offset) != 0) {
                registers[destination].kind = AGGREGATE_SYMBOLIC_FRAME_ADDRESS;
                registers[destination].frame_offset = frame_offset;
                registers[destination].bits = 0u;
            } else {
                registers[destination] = aggregate_unknown_value();
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u) {
            const ctool_x86_operand_t *destination = &instruction->operands[0];
            const ctool_x86_operand_t *source = &instruction->operands[1];
            if (destination->kind == CTOOL_X86_OPERAND_REGISTER) {
                ctool_u32 destination_index;
                if (aggregate_gpr_index(destination->as.reg, &destination_index) != 0) {
                    registers[destination_index] = aggregate_read_operand(source, registers);
                }
            } else if (destination->kind == CTOOL_X86_OPERAND_MEMORY && compound_zero_count != 0u) {
                ctool_i32 frame_offset;
                if (aggregate_memory_frame_offset(&destination->as.memory, registers,
                                                  &frame_offset) != 0 &&
                    frame_offset >= staging_start && frame_offset < staging_start + 8) {
                    ctool_i32 relative = frame_offset - staging_start;
                    if (member_store_count >= (ctool_u32)(sizeof(expected_member_offsets) /
                                                          sizeof(expected_member_offsets[0])) ||
                        destination->width_bits != 32u ||
                        relative != expected_member_offsets[member_store_count]) {
                        (void)fprintf(stderr, "compound literal member store %u differs\n",
                                      member_store_count);
                        return 0;
                    }
                    member_store_count++;
                }
            }
        } else if ((instruction->mnemonic == CTOOL_X86_MN_ADD ||
                    instruction->mnemonic == CTOOL_X86_MN_SUB) &&
                   instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            aggregate_symbolic_value_t amount =
                aggregate_read_operand(&instruction->operands[1], registers);
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) != 0) {
                if (instruction->mnemonic == CTOOL_X86_MN_SUB &&
                    instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER &&
                    aggregate_register_is(instruction->operands[1].as.reg, destination)) {
                    registers[destination].kind = AGGREGATE_SYMBOLIC_CONSTANT;
                    registers[destination].bits = 0u;
                } else if (amount.kind == AGGREGATE_SYMBOLIC_CONSTANT &&
                           aggregate_adjust_symbolic_value(&registers[destination],
                                                           instruction->mnemonic == CTOOL_X86_MN_ADD
                                                               ? (ctool_i32)amount.bits
                                                               : -(ctool_i32)amount.bits) == 0) {
                    return 0;
                } else if (amount.kind != AGGREGATE_SYMBOLIC_CONSTANT) {
                    registers[destination] = aggregate_unknown_value();
                }
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_XOR && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) != 0) {
                if (aggregate_register_is(instruction->operands[1].as.reg, destination)) {
                    registers[destination].kind = AGGREGATE_SYMBOLIC_CONSTANT;
                    registers[destination].bits = 0u;
                } else {
                    registers[destination] = aggregate_unknown_value();
                }
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_CLD) {
            cld_ready = 1;
        } else if (instruction->mnemonic == CTOOL_X86_MN_STOSB) {
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP || cld_ready == 0 ||
                (registers[7].kind != AGGREGATE_SYMBOLIC_FRAME_ADDRESS &&
                 registers[7].kind != AGGREGATE_SYMBOLIC_UNKNOWN) ||
                registers[1].kind != AGGREGATE_SYMBOLIC_CONSTANT ||
                registers[0].kind != AGGREGATE_SYMBOLIC_CONSTANT || registers[0].bits != 0u) {
                (void)fprintf(stderr, "compound literal zeroing shape differs\n");
                return 0;
            }
            if (registers[7].kind == AGGREGATE_SYMBOLIC_FRAME_ADDRESS && registers[1].bits == 8u) {
                if (compound_zero_count != 0u || registers[7].frame_offset >= 0) {
                    (void)fprintf(stderr, "compound literal staging object differs\n");
                    return 0;
                }
                staging_start = registers[7].frame_offset;
                compound_zero_count++;
            } else if (registers[1].bits == 16u) {
                outgoing_zero_count++;
            } else {
                (void)fprintf(stderr, "compound literal zero extent differs: %u\n",
                              registers[1].bits);
                return 0;
            }
            cld_ready = 0;
            (void)aggregate_adjust_symbolic_value(&registers[7], (ctool_i32)registers[1].bits);
            registers[1].bits = 0u;
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOVSB) {
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP || cld_ready == 0 ||
                registers[1].kind != AGGREGATE_SYMBOLIC_CONSTANT || registers[1].bits != 8u) {
                (void)fprintf(stderr, "compound literal structure copy differs\n");
                return 0;
            }
            if (registers[6].kind == AGGREGATE_SYMBOLIC_FRAME_ADDRESS &&
                registers[6].frame_offset == staging_start) {
                if (staging_commit_count != 0u || member_store_count != 2u ||
                    registers[7].kind != AGGREGATE_SYMBOLIC_FRAME_ADDRESS ||
                    registers[7].frame_offset >= 0 || registers[7].frame_offset == staging_start ||
                    (registers[7].frame_offset < staging_start + 8 &&
                     staging_start < registers[7].frame_offset + 8) ||
                    (registers[7].frame_offset & 3) != 0) {
                    (void)fprintf(stderr, "compound literal staging commit differs\n");
                    return 0;
                }
                persistent_start = registers[7].frame_offset;
                staging_commit_count++;
            } else if (staging_commit_count != 0u &&
                       registers[6].kind == AGGREGATE_SYMBOLIC_FRAME_ADDRESS &&
                       registers[6].frame_offset == persistent_start) {
                persistent_read_count++;
            }
            structure_copy_count++;
            cld_ready = 0;
            (void)aggregate_adjust_symbolic_value(&registers[6], 8);
            (void)aggregate_adjust_symbolic_value(&registers[7], 8);
            registers[1].bits = 0u;
        } else if (instruction->mnemonic == CTOOL_X86_MN_CALL) {
            const ctool_x86_field_t *field;
            if (call_count != 0u || instruction->operand_count != 1u ||
                instruction->operands[0].kind != CTOOL_X86_OPERAND_RELATIVE ||
                decoded.encoding.field_count != 1u) {
                (void)fprintf(stderr, "compound literal call shape differs\n");
                return 0;
            }
            field = &decoded.encoding.fields[0];
            if (field->kind != CTOOL_X86_FIELD_RELATIVE || field->byte_width != 4u ||
                function->value > 0xffffffffu - cursor ||
                function->value + cursor > 0xffffffffu - field->byte_offset) {
                (void)fprintf(stderr, "compound literal call field differs\n");
                return 0;
            }
            *call_offset_out = function->value + cursor + (ctool_u32)field->byte_offset;
            call_count++;
            registers[0] = aggregate_unknown_value();
            registers[1] = aggregate_unknown_value();
            registers[2] = aggregate_unknown_value();
        } else if (instruction->mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != function->size || compound_zero_count != 1u || outgoing_zero_count != 1u ||
        member_store_count != 2u || staging_commit_count != 1u || persistent_read_count == 0u ||
        structure_copy_count < 3u || call_count != 1u || return_count != 1u ||
        *call_offset_out == CTOOL_C_AST_NONE) {
        (void)fprintf(stderr,
                      "compound literal instruction inventory differs: "
                      "zero=%u outgoing-zero=%u stores=%u commits=%u reads=%u "
                      "copies=%u calls=%u returns=%u\n",
                      compound_zero_count, outgoing_zero_count, member_store_count,
                      staging_commit_count, persistent_read_count, structure_copy_count, call_count,
                      return_count);
        return 0;
    }
    return 1;
}

static int validate_compound_literal_array_function(ctool_job_t *job,
                                                    const ctool_elf32_section_t *text,
                                                    const ctool_elf32_symbol_t *function) {
    aggregate_symbolic_value_t registers[8];
    ctool_u32 cursor = 0u;
    ctool_u32 zero_count = 0u;
    ctool_u32 element_store_count = 0u;
    ctool_u32 commit_count = 0u;
    ctool_u32 persistent_read_count = 0u;
    ctool_u32 return_count = 0u;
    ctool_u32 index;
    if (job == (ctool_job_t *)0 || text == (const ctool_elf32_section_t *)0 ||
        function == (const ctool_elf32_symbol_t *)0 || text->contents.data == NULL ||
        function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        function->section_file_index != text->file_index || function->value > text->contents.size ||
        function->size > text->contents.size - function->value) {
        return 0;
    }
    for (index = 0u; index < 8u; index++) {
        registers[index] = aggregate_unknown_value();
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
            (void)fprintf(stderr, "array compound literal decode failed at byte %u\n", cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u) {
            const ctool_x86_operand_t *destination = &instruction->operands[0];
            const ctool_x86_operand_t *source = &instruction->operands[1];
            if (destination->kind == CTOOL_X86_OPERAND_REGISTER) {
                ctool_u32 destination_index;
                if (aggregate_gpr_index(destination->as.reg, &destination_index) != 0) {
                    registers[destination_index] = aggregate_read_operand(source, registers);
                }
            } else if (destination->kind == CTOOL_X86_OPERAND_MEMORY &&
                       source->kind == CTOOL_X86_OPERAND_REGISTER &&
                       destination->width_bits == 32u && zero_count == 1u && commit_count == 0u) {
                element_store_count++;
            }
            if (source->kind == CTOOL_X86_OPERAND_MEMORY && source->width_bits == 32u &&
                commit_count == 1u) {
                persistent_read_count++;
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_XOR && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) != 0) {
                if (aggregate_register_is(instruction->operands[1].as.reg, destination)) {
                    registers[destination].kind = AGGREGATE_SYMBOLIC_CONSTANT;
                    registers[destination].bits = 0u;
                } else {
                    registers[destination] = aggregate_unknown_value();
                }
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_STOSB) {
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP ||
                registers[1].kind != AGGREGATE_SYMBOLIC_CONSTANT || registers[1].bits != 8u ||
                zero_count != 0u || commit_count != 0u) {
                (void)fprintf(stderr, "array compound literal zero differs\n");
                return 0;
            }
            zero_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOVSB) {
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP ||
                registers[1].kind != AGGREGATE_SYMBOLIC_CONSTANT || registers[1].bits != 8u ||
                zero_count != 1u || element_store_count != 2u || commit_count != 0u) {
                (void)fprintf(stderr, "array compound literal commit differs\n");
                return 0;
            }
            commit_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != function->size || zero_count != 1u || element_store_count != 2u ||
        commit_count != 1u || persistent_read_count == 0u || return_count != 1u) {
        (void)fprintf(stderr,
                      "array compound literal instruction inventory differs: "
                      "zero=%u stores=%u commits=%u reads=%u returns=%u\n",
                      zero_count, element_store_count, commit_count, persistent_read_count,
                      return_count);
        return 0;
    }
    return 1;
}

static int validate_compound_literal_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *target = obj_test_find_symbol(object, "pp_string_equal");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "pp_string_equal_literal");
    const ctool_elf32_symbol_t *array_function =
        obj_test_find_symbol(object, "array_literal_value");
    const ctool_elf32_relocation_t *relocation;
    ctool_u32 call_offset = CTOOL_C_AST_NONE;
    if (text == (const ctool_elf32_section_t *)0 || rel_text == (const ctool_elf32_section_t *)0 ||
        target == (const ctool_elf32_symbol_t *)0 || function == (const ctool_elf32_symbol_t *)0 ||
        array_function == (const ctool_elf32_symbol_t *)0 || text->contents.data == NULL ||
        object->symbol_count != 4u || object->relocation_count != 1u ||
        object->relocations == NULL || text->relocation_first != 0u ||
        text->relocation_count != 1u ||
        !obj_test_symbol_matches(target, 1u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(function, 2u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 function->size) ||
        !obj_test_symbol_matches(array_function, 3u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, array_function->value, array_function->size) ||
        function->size == 0u || array_function->size == 0u ||
        function->size > array_function->value || array_function->value > text->contents.size ||
        array_function->size != text->contents.size - array_function->value ||
        !validate_compound_literal_function(job, text, function, &call_offset) ||
        !validate_compound_literal_array_function(job, text, array_function) ||
        !validate_call_alignment_function(job, text, function, 1u, 0u, 0u, 0u, 0u,
                                          "pp_string_equal_literal")) {
        (void)fprintf(stderr, "compound literal object inventory differs\n");
        return 0;
    }
    relocation = &object->relocations[0];
    if (relocation->relocation_section_file_index != rel_text->file_index ||
        relocation->entry_index != 0u ||
        relocation->target_section_file_index != text->file_index ||
        relocation->offset != call_offset || relocation->symbol_file_index != target->file_index ||
        relocation->type != CTOOL_ELF32_R_386_PC32 || relocation->addend_known != CTOOL_TRUE ||
        relocation->addend != -4) {
        (void)fprintf(stderr, "compound literal call relocation differs\n");
        return 0;
    }
    return 1;
}

int run_compound_literal_object(const char *host_root) {
    static const char source[] =
        "typedef unsigned int ctool_u32;\n"
        "typedef int ctool_bool;\n"
        "typedef struct { const char *data; ctool_u32 size; } ctool_string_t;\n"
        "ctool_bool pp_string_equal(ctool_string_t left, ctool_string_t right);\n"
        "ctool_bool pp_string_equal_literal(ctool_string_t value,\n"
        "                                   const char *literal,\n"
        "                                   ctool_u32 size) {\n"
        "  return pp_string_equal(value, (ctool_string_t){literal, size});\n"
        "}\n"
        "ctool_u32 array_literal_value(ctool_u32 left, ctool_u32 right) {\n"
        "  return *(ctool_u32[]){left, right};\n"
        "}\n";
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
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u8 *expected_object = NULL;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_source_contains(
            job, "/toolchain/cupidc_pp.cc", "load active CupidC preprocessor source",
            "the active compound-literal call to pp_string_equal changed",
            active_compound_literal_call, NULL) ||
        !obj_test_parse_source(job, "/compound-literal-object.c", source, &unit) ||
        unit.function_definition_count != 2u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "compound literal object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "compound literal object buffers")) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    first_bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first compound literal object") ||
        first_bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object = (ctool_u8 *)malloc((size_t)first_bytes.size);
    if (expected_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(expected_object, first_bytes.data, (size_t)first_bytes.size);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    second_bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat compound literal object") ||
        second_bytes.size != first_bytes.size ||
        memcmp(second_bytes.data, expected_object, (size_t)second_bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "compound literal object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/compound-literal-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read compound literal object") ||
        !validate_compound_literal_object(job, &object)) {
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
        (void)puts("compound-literals: ok");
        return 0;
    }
    return 1;
}
