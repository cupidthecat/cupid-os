/**
 * @file integer.cc
 * @brief Check repeated emission of integer expressions and branches.
 *
 * Compare object bytes and diagnostics before and after reusing the output
 * buffer.
 */

#include "contract.h"
#include "validation.h"

static int validate_paint_multiplication_object(ctool_job_t *job,
                                                const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0x8bu, 0x00u, 0x50u,
        0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x58u, 0x8bu, 0x00u, 0x89u, 0xc1u, 0x58u, 0x29u, 0xc8u, 0x50u, 0x68u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x58u, 0x8bu, 0x00u, 0x89u, 0xc1u, 0x58u, 0x0fu, 0xafu, 0xc1u, 0x89u,
        0xc1u, 0x58u, 0x01u, 0xc8u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 expected_data[] = {0x38u, 0x00u, 0x00u, 0x00u, 0x14u, 0x00u,
                                             0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_SUB,   CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_IMUL, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,  CTOOL_X86_MN_ADD,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 relocation_offsets[] = {4u, 20u, 34u, 60u, 76u, 90u};
    static const char *const relocation_symbols[] = {"CANVAS_X", "view_x", "zoom_level",
                                                     "CANVAS_Y", "view_y", "zoom_level"};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *canvas_x = obj_test_find_symbol(object, "CANVAS_X");
    const ctool_elf32_symbol_t *canvas_y = obj_test_find_symbol(object, "CANVAS_Y");
    const ctool_elf32_symbol_t *zoom = obj_test_find_symbol(object, "zoom_level");
    const ctool_elf32_symbol_t *view_x = obj_test_find_symbol(object, "view_x");
    const ctool_elf32_symbol_t *view_y = obj_test_find_symbol(object, "view_y");
    const ctool_elf32_symbol_t *function_x = obj_test_find_symbol(object, "canvas_to_screen_x");
    const ctool_elf32_symbol_t *function_y = obj_test_find_symbol(object, "canvas_to_screen_y");
    ctool_u32 relocation;
    if (text == NULL || data == NULL || bss == NULL || rel_text == NULL || canvas_x == NULL ||
        canvas_y == NULL || zoom == NULL || view_x == NULL || view_y == NULL ||
        function_x == NULL || function_y == NULL || text->contents.size != 112u ||
        text->relocation_first != 0u || text->relocation_count != 6u ||
        data->contents.size != (ctool_u32)sizeof(expected_data) || data->contents.data == NULL ||
        memcmp(data->contents.data, expected_data, sizeof(expected_data)) != 0 ||
        bss->type != CTOOL_ELF32_SHT_NOBITS || bss->alignment != 4u || bss->size != 8u ||
        bss->contents.size != 0u || object->symbol_count != 8u || object->relocation_count != 6u ||
        object->relocations == NULL ||
        !obj_test_symbol_matches(canvas_x, 1u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, data->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(canvas_y, 2u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, data->file_index, 4u, 4u) ||
        !obj_test_symbol_matches(zoom, 3u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, data->file_index, 8u, 4u) ||
        !obj_test_symbol_matches(view_x, 4u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(view_y, 5u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 4u, 4u) ||
        !obj_test_symbol_matches(function_x, 6u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, 56u) ||
        !obj_test_symbol_matches(function_y, 7u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 56u, 56u) ||
        !obj_test_decode_function(job, text, function_x, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), NULL, 0u,
                                  "canvas_to_screen_x") ||
        !obj_test_decode_function(job, text, function_y, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), NULL, 0u,
                                  "canvas_to_screen_y")) {
        (void)fprintf(stderr, "Paint multiplication object differs\n");
        return 0;
    }
    for (relocation = 0u; relocation < 6u; relocation++) {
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
            (void)fprintf(stderr, "Paint multiplication relocation %lu differs\n",
                          (unsigned long)relocation);
            return 0;
        }
    }
    return 1;
}

static int validate_unsigned_multiplication_object(ctool_job_t *job,
                                                   const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x01u,
        0x00u, 0x00u, 0x80u, 0x59u, 0x58u, 0x0fu, 0xafu, 0xc1u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP, CTOOL_X86_MN_IMUL,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "multiply_unsigned");
    if (text == NULL || rel_text != NULL || function == NULL ||
        text->contents.size != (ctool_u32)sizeof(function_bytes) || text->relocation_count != 0u ||
        object->symbol_count != 2u || object->relocation_count != 0u ||
        !obj_test_symbol_matches(function, 1u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), NULL, 0u,
                                  "multiply_unsigned")) {
        (void)fprintf(stderr, "unsigned multiplication object differs\n");
        return 0;
    }
    return 1;
}

static int validate_division_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 signed_divide_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x99u, 0xf7u, 0xf9u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 signed_remainder_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x99u, 0xf7u, 0xf9u, 0x52u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 unsigned_divide_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u,
        0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u,
        0x58u, 0x31u, 0xd2u, 0xf7u, 0xf1u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 unsigned_remainder_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u,
        0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u,
        0x58u, 0x31u, 0xd2u, 0xf7u, 0xf1u, 0x52u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t signed_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_POP,   CTOOL_X86_MN_CDQ,
        CTOOL_X86_MN_IDIV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t signed_remainder_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_POP, CTOOL_X86_MN_CDQ,
        CTOOL_X86_MN_IDIV, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP, CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t unsigned_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_POP,   CTOOL_X86_MN_XOR,
        CTOOL_X86_MN_DIV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t unsigned_remainder_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_POP, CTOOL_X86_MN_XOR,
        CTOOL_X86_MN_DIV,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP, CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *signed_divide = obj_test_find_symbol(object, "signed_divide");
    const ctool_elf32_symbol_t *signed_remainder = obj_test_find_symbol(object, "signed_remainder");
    const ctool_elf32_symbol_t *unsigned_divide = obj_test_find_symbol(object, "unsigned_divide");
    const ctool_elf32_symbol_t *unsigned_remainder =
        obj_test_find_symbol(object, "unsigned_remainder");
    ctool_u32 signed_divide_offset = 0u;
    ctool_u32 signed_remainder_offset =
        signed_divide_offset + (ctool_u32)sizeof(signed_divide_bytes);
    ctool_u32 unsigned_divide_offset =
        signed_remainder_offset + (ctool_u32)sizeof(signed_remainder_bytes);
    ctool_u32 unsigned_remainder_offset =
        unsigned_divide_offset + (ctool_u32)sizeof(unsigned_divide_bytes);
    ctool_u32 total_size = unsigned_remainder_offset + (ctool_u32)sizeof(unsigned_remainder_bytes);
    if (text == NULL || rel_text != NULL || signed_divide == NULL || signed_remainder == NULL ||
        unsigned_divide == NULL || unsigned_remainder == NULL ||
        text->contents.size != total_size || text->relocation_count != 0u ||
        object->symbol_count != 5u || object->relocation_count != 0u ||
        !obj_test_symbol_matches(signed_divide, 1u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, signed_divide_offset,
                                 (ctool_u32)sizeof(signed_divide_bytes)) ||
        !obj_test_symbol_matches(signed_remainder, 2u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, signed_remainder_offset,
                                 (ctool_u32)sizeof(signed_remainder_bytes)) ||
        !obj_test_symbol_matches(unsigned_divide, 3u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, unsigned_divide_offset,
                                 (ctool_u32)sizeof(unsigned_divide_bytes)) ||
        !obj_test_symbol_matches(unsigned_remainder, 4u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, unsigned_remainder_offset,
                                 (ctool_u32)sizeof(unsigned_remainder_bytes)) ||
        !obj_test_decode_function(
            job, text, signed_divide, signed_instructions,
            (ctool_u32)(sizeof(signed_instructions) / sizeof(signed_instructions[0])),
            signed_divide_bytes, (ctool_u32)sizeof(signed_divide_bytes), NULL, 0u,
            "signed_divide") ||
        !obj_test_decode_function(job, text, signed_remainder, signed_remainder_instructions,
                                  (ctool_u32)(sizeof(signed_remainder_instructions) /
                                              sizeof(signed_remainder_instructions[0])),
                                  signed_remainder_bytes, (ctool_u32)sizeof(signed_remainder_bytes),
                                  NULL, 0u, "signed_remainder") ||
        !obj_test_decode_function(
            job, text, unsigned_divide, unsigned_instructions,
            (ctool_u32)(sizeof(unsigned_instructions) / sizeof(unsigned_instructions[0])),
            unsigned_divide_bytes, (ctool_u32)sizeof(unsigned_divide_bytes), NULL, 0u,
            "unsigned_divide") ||
        !obj_test_decode_function(job, text, unsigned_remainder, unsigned_remainder_instructions,
                                  (ctool_u32)(sizeof(unsigned_remainder_instructions) /
                                              sizeof(unsigned_remainder_instructions[0])),
                                  unsigned_remainder_bytes,
                                  (ctool_u32)sizeof(unsigned_remainder_bytes), NULL, 0u,
                                  "unsigned_remainder")) {
        (void)fprintf(stderr, "division object differs\n");
        return 0;
    }
    return 1;
}

static int validate_branch_fit_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x7fu,
        0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x96u, 0xc0u, 0x0fu, 0xb6u,
        0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x0au, 0x00u, 0x00u, 0x00u, 0x68u,
        0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x2fu, 0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x08u,
        0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x80u, 0xffu, 0xffu, 0xffu, 0x59u, 0x58u, 0x39u,
        0xc8u, 0x0fu, 0x93u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu,
        0x84u, 0x0au, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x05u,
        0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0x85u, 0xc0u, 0x0fu,
        0x84u, 0x0au, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x05u,
        0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 signed_less_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu,
        0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x39u, 0xc8u, 0x0fu,
        0x9cu, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 signed_less_equal_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu,
        0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x39u, 0xc8u, 0x0fu,
        0x9eu, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 unsigned_less_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu,
        0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x39u, 0xc8u, 0x0fu,
        0x92u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u32 branch_targets[] = {45u, 92u, 87u, 92u, 111u, 116u};
    static const ctool_x86_mnemonic_t branch_instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,   CTOOL_X86_MN_CMP,
        CTOOL_X86_MN_SETBE, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,    CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_CMP,   CTOOL_X86_MN_SETAE, CTOOL_X86_MN_MOVZX,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_JMP,   CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,    CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_JMP,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t signed_less_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP, CTOOL_X86_MN_CMP,
        CTOOL_X86_MN_SETL, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t signed_less_equal_instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP, CTOOL_X86_MN_CMP,
        CTOOL_X86_MN_SETLE, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t unsigned_less_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP, CTOOL_X86_MN_CMP,
        CTOOL_X86_MN_SETB, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "asm_branch_fits_i8");
    const ctool_elf32_symbol_t *signed_less = obj_test_find_symbol(object, "signed_less");
    const ctool_elf32_symbol_t *signed_less_equal =
        obj_test_find_symbol(object, "signed_less_equal");
    const ctool_elf32_symbol_t *unsigned_less = obj_test_find_symbol(object, "unsigned_less");
    ctool_u32 signed_less_offset = (ctool_u32)sizeof(function_bytes);
    ctool_u32 signed_less_equal_offset = signed_less_offset + (ctool_u32)sizeof(signed_less_bytes);
    ctool_u32 unsigned_less_offset =
        signed_less_equal_offset + (ctool_u32)sizeof(signed_less_equal_bytes);
    ctool_u32 total_size = unsigned_less_offset + (ctool_u32)sizeof(unsigned_less_bytes);
    if (text == NULL || rel_text != NULL || function == NULL || signed_less == NULL ||
        signed_less_equal == NULL || unsigned_less == NULL || text->contents.size != total_size ||
        text->relocation_count != 0u || object->symbol_count != 5u ||
        object->relocation_count != 0u ||
        !obj_test_symbol_matches(function, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        !obj_test_symbol_matches(signed_less, 2u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, signed_less_offset,
                                 (ctool_u32)sizeof(signed_less_bytes)) ||
        !obj_test_symbol_matches(signed_less_equal, 3u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, signed_less_equal_offset,
                                 (ctool_u32)sizeof(signed_less_equal_bytes)) ||
        !obj_test_symbol_matches(unsigned_less, 4u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, unsigned_less_offset,
                                 (ctool_u32)sizeof(unsigned_less_bytes)) ||
        !obj_test_decode_function(
            job, text, function, branch_instructions,
            (ctool_u32)(sizeof(branch_instructions) / sizeof(branch_instructions[0])),
            function_bytes, (ctool_u32)sizeof(function_bytes), branch_targets,
            (ctool_u32)(sizeof(branch_targets) / sizeof(branch_targets[0])),
            "asm_branch_fits_i8") ||
        !obj_test_decode_function(
            job, text, signed_less, signed_less_instructions,
            (ctool_u32)(sizeof(signed_less_instructions) / sizeof(signed_less_instructions[0])),
            signed_less_bytes, (ctool_u32)sizeof(signed_less_bytes), NULL, 0u, "signed_less") ||
        !obj_test_decode_function(job, text, signed_less_equal, signed_less_equal_instructions,
                                  (ctool_u32)(sizeof(signed_less_equal_instructions) /
                                              sizeof(signed_less_equal_instructions[0])),
                                  signed_less_equal_bytes,
                                  (ctool_u32)sizeof(signed_less_equal_bytes), NULL, 0u,
                                  "signed_less_equal") ||
        !obj_test_decode_function(
            job, text, unsigned_less, unsigned_less_instructions,
            (ctool_u32)(sizeof(unsigned_less_instructions) / sizeof(unsigned_less_instructions[0])),
            unsigned_less_bytes, (ctool_u32)sizeof(unsigned_less_bytes), NULL, 0u,
            "unsigned_less")) {
        (void)fprintf(stderr, "branch-range object differs\n");
        return 0;
    }
    return 1;
}

static int validate_aes_rotw_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 rotw_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x08u,
        0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0xd3u, 0xe0u, 0x50u, 0x8bu, 0x85u, 0x08u, 0x00u,
        0x00u, 0x00u, 0x50u, 0x68u, 0x18u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0xd3u, 0xe8u,
        0x89u, 0xc1u, 0x58u, 0x09u, 0xc8u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 signed_right_shift_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0xd3u, 0xf8u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t rotw_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP, CTOOL_X86_MN_POP,  CTOOL_X86_MN_SHL,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP, CTOOL_X86_MN_SHR,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_OR,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t signed_right_shift_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP, CTOOL_X86_MN_SAR,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *rotw_symbol = obj_test_find_symbol(object, "rotw");
    const ctool_elf32_symbol_t *signed_right_shift_symbol =
        obj_test_find_symbol(object, "signed_right_shift");
    ctool_u32 signed_right_shift_offset = (ctool_u32)sizeof(rotw_bytes);
    ctool_u32 total_size = signed_right_shift_offset + (ctool_u32)sizeof(signed_right_shift_bytes);
    if (text == NULL || rel_text != NULL || rotw_symbol == NULL ||
        signed_right_shift_symbol == NULL || text->contents.size != total_size ||
        text->relocation_count != 0u || object->symbol_count != 3u ||
        object->relocation_count != 0u ||
        !obj_test_symbol_matches(rotw_symbol, 1u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, (ctool_u32)sizeof(rotw_bytes)) ||
        !obj_test_symbol_matches(signed_right_shift_symbol, 2u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, signed_right_shift_offset,
                                 (ctool_u32)sizeof(signed_right_shift_bytes)) ||
        !obj_test_decode_function(
            job, text, rotw_symbol, rotw_instructions,
            (ctool_u32)(sizeof(rotw_instructions) / sizeof(rotw_instructions[0])), rotw_bytes,
            (ctool_u32)sizeof(rotw_bytes), NULL, 0u, "rotw") ||
        !obj_test_decode_function(
            job, text, signed_right_shift_symbol, signed_right_shift_instructions,
            (ctool_u32)(sizeof(signed_right_shift_instructions) /
                        sizeof(signed_right_shift_instructions[0])),
            signed_right_shift_bytes, (ctool_u32)sizeof(signed_right_shift_bytes), NULL, 0u,
            "signed_right_shift")) {
        (void)fprintf(stderr, "AES word-rotation object differs\n");
        return 0;
    }
    return 1;
}

static int validate_align_up_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x01u, 0xc8u, 0x50u, 0x68u, 0x01u, 0x00u, 0x00u,
        0x00u, 0x59u, 0x58u, 0x29u, 0xc8u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u,
        0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x29u, 0xc8u, 0x89u, 0xc0u, 0xf7u, 0xd0u,
        0x89u, 0xc1u, 0x58u, 0x21u, 0xc8u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_ADD,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_SUB,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_SUB,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_NOT,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_AND,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "align_up");
    if (text == NULL || rel_text != NULL || function == NULL ||
        text->contents.size != (ctool_u32)sizeof(function_bytes) || text->relocation_count != 0u ||
        object->symbol_count != 2u || object->relocation_count != 0u ||
        !obj_test_symbol_matches(function, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), NULL, 0u,
                                  "align_up")) {
        (void)fprintf(stderr, "memory alignment object differs\n");
        return 0;
    }
    return 1;
}

static int validate_integer_unary_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 unary_plus_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u,
                                                0x00u, 0x00u, 0x50u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 negate_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u,
                                            0x00u, 0x00u, 0x00u, 0x89u, 0xc0u, 0xf7u,
                                            0xd8u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 logical_not_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x89u, 0xc0u, 0x85u,
        0xc0u, 0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t unary_plus_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t negate_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_NEG,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t logical_not_instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_TEST,  CTOOL_X86_MN_SETE, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *unary_plus = obj_test_find_symbol(object, "unary_plus");
    const ctool_elf32_symbol_t *signed_negate = obj_test_find_symbol(object, "signed_negate");
    const ctool_elf32_symbol_t *unsigned_negate = obj_test_find_symbol(object, "unsigned_negate");
    const ctool_elf32_symbol_t *logical_not = obj_test_find_symbol(object, "logical_not");
    ctool_u32 unary_plus_offset = 0u;
    ctool_u32 signed_negate_offset = unary_plus_offset + (ctool_u32)sizeof(unary_plus_bytes);
    ctool_u32 unsigned_negate_offset = signed_negate_offset + (ctool_u32)sizeof(negate_bytes);
    ctool_u32 logical_not_offset = unsigned_negate_offset + (ctool_u32)sizeof(negate_bytes);
    ctool_u32 total_size = logical_not_offset + (ctool_u32)sizeof(logical_not_bytes);
    if (text == NULL || rel_text != NULL || unary_plus == NULL || signed_negate == NULL ||
        unsigned_negate == NULL || logical_not == NULL || text->contents.size != total_size ||
        text->relocation_count != 0u || object->symbol_count != 5u ||
        object->relocation_count != 0u ||
        !obj_test_symbol_matches(unary_plus, 1u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, unary_plus_offset,
                                 (ctool_u32)sizeof(unary_plus_bytes)) ||
        !obj_test_symbol_matches(signed_negate, 2u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, signed_negate_offset,
                                 (ctool_u32)sizeof(negate_bytes)) ||
        !obj_test_symbol_matches(unsigned_negate, 3u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, unsigned_negate_offset,
                                 (ctool_u32)sizeof(negate_bytes)) ||
        !obj_test_symbol_matches(logical_not, 4u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, logical_not_offset,
                                 (ctool_u32)sizeof(logical_not_bytes)) ||
        !obj_test_decode_function(
            job, text, unary_plus, unary_plus_instructions,
            (ctool_u32)(sizeof(unary_plus_instructions) / sizeof(unary_plus_instructions[0])),
            unary_plus_bytes, (ctool_u32)sizeof(unary_plus_bytes), NULL, 0u, "unary_plus") ||
        !obj_test_decode_function(
            job, text, signed_negate, negate_instructions,
            (ctool_u32)(sizeof(negate_instructions) / sizeof(negate_instructions[0])), negate_bytes,
            (ctool_u32)sizeof(negate_bytes), NULL, 0u, "signed_negate") ||
        !obj_test_decode_function(
            job, text, unsigned_negate, negate_instructions,
            (ctool_u32)(sizeof(negate_instructions) / sizeof(negate_instructions[0])), negate_bytes,
            (ctool_u32)sizeof(negate_bytes), NULL, 0u, "unsigned_negate") ||
        !obj_test_decode_function(
            job, text, logical_not, logical_not_instructions,
            (ctool_u32)(sizeof(logical_not_instructions) / sizeof(logical_not_instructions[0])),
            logical_not_bytes, (ctool_u32)sizeof(logical_not_bytes), NULL, 0u, "logical_not")) {
        (void)fprintf(stderr, "integer unary object differs\n");
        return 0;
    }
    return 1;
}

static int validate_integer_cast_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 signed_bits_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x89u, 0xc0u,
        0xf7u, 0xd0u, 0x50u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x01u,
        0xc8u, 0x89u, 0xc0u, 0xf7u, 0xd8u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u8 unsigned_bits_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u,
                                                   0x00u, 0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t signed_bits_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_NOT,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_ADD,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_NEG,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_x86_mnemonic_t unsigned_bits_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *signed_bits = obj_test_find_symbol(object, "signed_bits_magnitude");
    const ctool_elf32_symbol_t *unsigned_bits = obj_test_find_symbol(object, "unsigned_bits");
    ctool_u32 unsigned_bits_offset = (ctool_u32)sizeof(signed_bits_bytes);
    ctool_u32 total_size = unsigned_bits_offset + (ctool_u32)sizeof(unsigned_bits_bytes);
    if (text == NULL || rel_text != NULL || signed_bits == NULL || unsigned_bits == NULL ||
        text->contents.size != total_size || text->relocation_count != 0u ||
        object->symbol_count != 3u || object->relocation_count != 0u ||
        !obj_test_symbol_matches(signed_bits, 1u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, (ctool_u32)sizeof(signed_bits_bytes)) ||
        !obj_test_symbol_matches(unsigned_bits, 2u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, unsigned_bits_offset,
                                 (ctool_u32)sizeof(unsigned_bits_bytes)) ||
        !obj_test_decode_function(
            job, text, signed_bits, signed_bits_instructions,
            (ctool_u32)(sizeof(signed_bits_instructions) / sizeof(signed_bits_instructions[0])),
            signed_bits_bytes, (ctool_u32)sizeof(signed_bits_bytes), NULL, 0u,
            "signed_bits_magnitude") ||
        !obj_test_decode_function(
            job, text, unsigned_bits, unsigned_bits_instructions,
            (ctool_u32)(sizeof(unsigned_bits_instructions) / sizeof(unsigned_bits_instructions[0])),
            unsigned_bits_bytes, (ctool_u32)sizeof(unsigned_bits_bytes), NULL, 0u,
            "unsigned_bits")) {
        (void)fprintf(stderr, "integer cast object differs\n");
        return 0;
    }
    return 1;
}

static int validate_signed_bits_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0xffu, 0xffu,
        0xffu, 0x7fu, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x96u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x50u,
        0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x0au, 0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x08u, 0x00u,
        0x00u, 0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x68u, 0x00u, 0x00u, 0x00u, 0x80u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x94u, 0xc0u, 0x0fu,
        0xb6u, 0xc0u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x16u, 0x00u, 0x00u, 0x00u, 0x68u,
        0xffu, 0xffu, 0xffu, 0x7fu, 0x58u, 0xf7u, 0xd8u, 0x50u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u,
        0x59u, 0x58u, 0x29u, 0xc8u, 0x89u, 0xc0u, 0xc9u, 0xc3u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
        0x00u, 0x89u, 0xc0u, 0xf7u, 0xd0u, 0x50u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u,
        0x01u, 0xc8u, 0x89u, 0xc0u, 0xf7u, 0xd8u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u32 branch_targets[] = {45u, 99u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,  CTOOL_X86_MN_CMP,
        CTOOL_X86_MN_SETBE, CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,    CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,  CTOOL_X86_MN_CMP,
        CTOOL_X86_MN_SETE,  CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_TEST,  CTOOL_X86_MN_JE,    CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_NEG,   CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,   CTOOL_X86_MN_SUB,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,  CTOOL_X86_MN_NOT,
        CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_ADD,   CTOOL_X86_MN_MOV,   CTOOL_X86_MN_NEG,  CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "dis_signed_bits");
    if (text == NULL || rel_text != NULL || function == NULL ||
        text->contents.size != (ctool_u32)sizeof(function_bytes) || text->relocation_count != 0u ||
        object->symbol_count != 2u || object->relocation_count != 0u ||
        !obj_test_symbol_matches(function, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), branch_targets,
                                  (ctool_u32)(sizeof(branch_targets) / sizeof(branch_targets[0])),
                                  "dis_signed_bits")) {
        (void)fprintf(stderr, "signed-bit object differs\n");
        return 0;
    }
    return 1;
}

int check_integer_emission(ctool_job_t *job, ctool_buffer_t *second) {
    static const char integer_unary_text[] =
        "int unary_plus(int value) { return +value; }\n"
        "int signed_negate(int value) { return -value; }\n"
        "unsigned int unsigned_negate(unsigned int value) { return -value; }\n"
        "int logical_not(unsigned int value) { return !value; }\n";
    static const char multiplication_text[] = "int CANVAS_X = 56;\n"
                                              "int CANVAS_Y = 20;\n"
                                              "int zoom_level = 1;\n"
                                              "int view_x = 0;\n"
                                              "int view_y = 0;\n"
                                              "int canvas_to_screen_x(int cx) {\n"
                                              "  return CANVAS_X + (cx - view_x) * zoom_level;\n"
                                              "}\n"
                                              "int canvas_to_screen_y(int cy) {\n"
                                              "  return CANVAS_Y + (cy - view_y) * zoom_level;\n"
                                              "}\n";
    static const char unsigned_multiplication_text[] =
        "unsigned int multiply_unsigned(unsigned int value) {\n"
        "  return value * 0x80000001u;\n"
        "}\n";
    static const char division_text[] =
        "int signed_divide(int left, int right) { return left / right; }\n"
        "int signed_remainder(int left, int right) { return left % right; }\n"
        "unsigned int unsigned_divide(unsigned int left, "
        "unsigned int right) {\n"
        "  return left / right;\n"
        "}\n"
        "unsigned int unsigned_remainder(unsigned int left, "
        "unsigned int right) {\n"
        "  return left % right;\n"
        "}\n";
    static const char branch_fit_text[] =
        "typedef unsigned int ctool_u32;\n"
        "typedef int ctool_bool;\n"
        "#define CTOOL_FALSE 0\n"
        "#define CTOOL_TRUE 1\n"
        "static ctool_bool asm_branch_fits_i8(ctool_u32 bits) {\n"
        "  return bits <= 0x7fu || bits >= 0xffffff80u ? CTOOL_TRUE : "
        "CTOOL_FALSE;\n"
        "}\n"
        "int signed_less(int left, int right) { return left < right; }\n"
        "int signed_less_equal(int left, int right) { return left <= right; }\n"
        "int unsigned_less(unsigned int left, unsigned int right) {\n"
        "  return left < right;\n"
        "}\n";
    static const char aes_rotw_text[] =
        "typedef unsigned int uint32_t;\n"
        "static uint32_t rotw(uint32_t w) { return (w << 8) | (w >> 24); }\n"
        "int signed_right_shift(int value, int count) { return value >> count; }\n";
    ctool_c_translation_unit_t multiplication_unit;
    ctool_c_translation_unit_t unsigned_multiplication_unit;
    ctool_c_translation_unit_t division_unit;
    ctool_c_translation_unit_t branch_fit_unit;
    ctool_c_translation_unit_t aes_rotw_unit;
    ctool_c_translation_unit_t align_up_unit;
    ctool_c_translation_unit_t integer_unary_unit;
    ctool_c_translation_unit_t integer_cast_unit;
    ctool_c_translation_unit_t signed_bits_unit;
    unit_snapshot_t multiplication_snapshot;
    unit_snapshot_t unsigned_multiplication_snapshot;
    unit_snapshot_t division_snapshot;
    unit_snapshot_t branch_fit_snapshot;
    unit_snapshot_t aes_rotw_snapshot;
    unit_snapshot_t align_up_snapshot;
    unit_snapshot_t integer_unary_snapshot;
    unit_snapshot_t integer_cast_snapshot;
    unit_snapshot_t signed_bits_snapshot;
    ctool_u8 *multiplication_object = NULL;
    ctool_u32 multiplication_object_size = 0u;
    ctool_u8 *division_object = NULL;
    ctool_u32 division_object_size = 0u;
    ctool_u8 *branch_fit_object = NULL;
    ctool_u32 branch_fit_object_size = 0u;
    ctool_u8 *aes_rotw_object = NULL;
    ctool_u32 aes_rotw_object_size = 0u;
    ctool_u8 *align_up_object = NULL;
    ctool_u32 align_up_object_size = 0u;
    ctool_u8 *integer_unary_object = NULL;
    ctool_u32 integer_unary_object_size = 0u;
    ctool_u8 *integer_cast_object = NULL;
    ctool_u32 integer_cast_object_size = 0u;
    ctool_u8 *signed_bits_object = NULL;
    ctool_u32 signed_bits_object_size = 0u;
    char *align_up_text = NULL;
    char *integer_cast_text = NULL;
    char *signed_bits_text = NULL;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_arena_mark_t mark;
    ctool_bytes_t bytes;
    ctool_status_t status;
    ctool_u32 diagnostic_count;
    int passed = 0;

    (void)memset(&multiplication_unit, 0, sizeof(multiplication_unit));
    (void)memset(&unsigned_multiplication_unit, 0, sizeof(unsigned_multiplication_unit));
    (void)memset(&division_unit, 0, sizeof(division_unit));
    (void)memset(&branch_fit_unit, 0, sizeof(branch_fit_unit));
    (void)memset(&aes_rotw_unit, 0, sizeof(aes_rotw_unit));
    (void)memset(&align_up_unit, 0, sizeof(align_up_unit));
    (void)memset(&integer_unary_unit, 0, sizeof(integer_unary_unit));
    (void)memset(&integer_cast_unit, 0, sizeof(integer_cast_unit));
    (void)memset(&signed_bits_unit, 0, sizeof(signed_bits_unit));
    (void)memset(&multiplication_snapshot, 0, sizeof(multiplication_snapshot));
    (void)memset(&unsigned_multiplication_snapshot, 0, sizeof(unsigned_multiplication_snapshot));
    (void)memset(&division_snapshot, 0, sizeof(division_snapshot));
    (void)memset(&branch_fit_snapshot, 0, sizeof(branch_fit_snapshot));
    (void)memset(&aes_rotw_snapshot, 0, sizeof(aes_rotw_snapshot));
    (void)memset(&align_up_snapshot, 0, sizeof(align_up_snapshot));
    (void)memset(&integer_unary_snapshot, 0, sizeof(integer_unary_snapshot));
    (void)memset(&integer_cast_snapshot, 0, sizeof(integer_cast_snapshot));
    (void)memset(&signed_bits_snapshot, 0, sizeof(signed_bits_snapshot));
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/active-paint-multiplication.c", multiplication_text,
                               &multiplication_unit) ||
        !obj_test_take_unit_snapshot(&multiplication_unit, &multiplication_snapshot)) {
        (void)fprintf(stderr, "Paint multiplication object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &multiplication_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first Paint multiplication object") ||
        bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&multiplication_snapshot, &multiplication_unit) == 0) {
        (void)fprintf(stderr, "first Paint multiplication emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    multiplication_object_size = bytes.size;
    multiplication_object = (ctool_u8 *)malloc((size_t)multiplication_object_size);
    if (multiplication_object == NULL) {
        (void)fprintf(stderr, "Paint multiplication snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(multiplication_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &multiplication_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat Paint multiplication object") ||
        bytes.size != multiplication_object_size ||
        memcmp(bytes.data, multiplication_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&multiplication_snapshot, &multiplication_unit) == 0) {
        (void)fprintf(stderr, "Paint multiplication emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-paint-multiplication.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read Paint multiplication object") ||
        !validate_paint_multiplication_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/unsigned-multiplication.c", unsigned_multiplication_text,
                               &unsigned_multiplication_unit) ||
        !obj_test_take_unit_snapshot(&unsigned_multiplication_unit,
                                     &unsigned_multiplication_snapshot)) {
        (void)fprintf(stderr, "unsigned multiplication object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unsigned_multiplication_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "unsigned multiplication object") ||
        bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&unsigned_multiplication_snapshot,
                                       &unsigned_multiplication_unit) == 0) {
        (void)fprintf(stderr, "unsigned multiplication emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/unsigned-multiplication.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read unsigned multiplication object") ||
        !validate_unsigned_multiplication_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/division.c", division_text, &division_unit) ||
        !obj_test_take_unit_snapshot(&division_unit, &division_snapshot)) {
        (void)fprintf(stderr, "division object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &division_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first division object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&division_snapshot, &division_unit) == 0) {
        (void)fprintf(stderr, "first division emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    division_object_size = bytes.size;
    division_object = (ctool_u8 *)malloc((size_t)division_object_size);
    if (division_object == NULL) {
        (void)fprintf(stderr, "division object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(division_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &division_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat division object") ||
        bytes.size != division_object_size ||
        memcmp(bytes.data, division_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&division_snapshot, &division_unit) == 0) {
        (void)fprintf(stderr, "division emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/division.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read division object") ||
        !validate_division_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/active-asm-branch-fits-i8.c", branch_fit_text,
                               &branch_fit_unit) ||
        !obj_test_take_unit_snapshot(&branch_fit_unit, &branch_fit_snapshot)) {
        (void)fprintf(stderr, "branch-range object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &branch_fit_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first branch-range object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&branch_fit_snapshot, &branch_fit_unit) == 0) {
        (void)fprintf(stderr, "first branch-range emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    branch_fit_object_size = bytes.size;
    branch_fit_object = (ctool_u8 *)malloc((size_t)branch_fit_object_size);
    if (branch_fit_object == NULL) {
        (void)fprintf(stderr, "branch-range object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(branch_fit_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &branch_fit_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat branch-range object") ||
        bytes.size != branch_fit_object_size ||
        memcmp(bytes.data, branch_fit_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&branch_fit_snapshot, &branch_fit_unit) == 0) {
        (void)fprintf(stderr, "branch-range emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-asm-branch-fits-i8.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read branch-range object") ||
        !validate_branch_fit_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/active-aes-rotw.c", aes_rotw_text, &aes_rotw_unit) ||
        !obj_test_take_unit_snapshot(&aes_rotw_unit, &aes_rotw_snapshot)) {
        (void)fprintf(stderr, "AES word-rotation object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &aes_rotw_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first AES word-rotation object") ||
        bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&aes_rotw_snapshot, &aes_rotw_unit) == 0) {
        (void)fprintf(stderr, "first AES word-rotation emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    aes_rotw_object_size = bytes.size;
    aes_rotw_object = (ctool_u8 *)malloc((size_t)aes_rotw_object_size);
    if (aes_rotw_object == NULL) {
        (void)fprintf(stderr, "AES word-rotation object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(aes_rotw_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &aes_rotw_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat AES word-rotation object") ||
        bytes.size != aes_rotw_object_size ||
        memcmp(bytes.data, aes_rotw_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&aes_rotw_snapshot, &aes_rotw_unit) == 0) {
        (void)fprintf(stderr, "AES word-rotation emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-aes-rotw.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read AES word-rotation object") ||
        !validate_aes_rotw_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    align_up_text = obj_test_make_align_up_fixture();
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK || align_up_text == NULL ||
        !obj_test_parse_source_mode(job, "/active-memory-align-up.c", align_up_text, CTOOL_TRUE,
                                    &align_up_unit) ||
        !obj_test_take_unit_snapshot(&align_up_unit, &align_up_snapshot)) {
        (void)fprintf(stderr, "memory alignment object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &align_up_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first memory alignment object") ||
        bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&align_up_snapshot, &align_up_unit) == 0) {
        (void)fprintf(stderr, "first memory alignment emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    align_up_object_size = bytes.size;
    align_up_object = (ctool_u8 *)malloc((size_t)align_up_object_size);
    if (align_up_object == NULL) {
        (void)fprintf(stderr, "memory alignment snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(align_up_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &align_up_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat memory alignment object") ||
        bytes.size != align_up_object_size ||
        memcmp(bytes.data, align_up_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&align_up_snapshot, &align_up_unit) == 0) {
        (void)fprintf(stderr, "memory alignment emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-memory-align-up.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read memory alignment object") ||
        !validate_align_up_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/integer-unary.c", integer_unary_text, &integer_unary_unit) ||
        !obj_test_take_unit_snapshot(&integer_unary_unit, &integer_unary_snapshot)) {
        (void)fprintf(stderr, "integer unary object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &integer_unary_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first integer unary object") ||
        bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&integer_unary_snapshot, &integer_unary_unit) == 0) {
        (void)fprintf(stderr, "first integer unary emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    integer_unary_object_size = bytes.size;
    integer_unary_object = (ctool_u8 *)malloc((size_t)integer_unary_object_size);
    if (integer_unary_object == NULL) {
        (void)fprintf(stderr, "integer unary snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(integer_unary_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &integer_unary_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat integer unary object") ||
        bytes.size != integer_unary_object_size ||
        memcmp(bytes.data, integer_unary_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&integer_unary_snapshot, &integer_unary_unit) == 0) {
        (void)fprintf(stderr, "integer unary emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/integer-unary.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read integer unary object") ||
        !validate_integer_unary_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    integer_cast_text = obj_test_make_integer_cast_fixture();
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK || integer_cast_text == NULL ||
        !obj_test_parse_source(job, "/integer-cast.c", integer_cast_text, &integer_cast_unit) ||
        !obj_test_take_unit_snapshot(&integer_cast_unit, &integer_cast_snapshot)) {
        (void)fprintf(stderr, "integer cast object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &integer_cast_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first integer cast object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&integer_cast_snapshot, &integer_cast_unit) == 0) {
        (void)fprintf(stderr, "first integer cast emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    integer_cast_object_size = bytes.size;
    integer_cast_object = (ctool_u8 *)malloc((size_t)integer_cast_object_size);
    if (integer_cast_object == NULL) {
        (void)fprintf(stderr, "integer cast snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(integer_cast_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &integer_cast_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat integer cast object") ||
        bytes.size != integer_cast_object_size ||
        memcmp(bytes.data, integer_cast_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&integer_cast_snapshot, &integer_cast_unit) == 0) {
        (void)fprintf(stderr, "integer cast emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/integer-cast.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read integer cast object") ||
        !validate_integer_cast_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    signed_bits_text = obj_test_make_signed_bits_fixture();
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK || signed_bits_text == NULL ||
        !obj_test_parse_source(job, "/active-cupiddis-signed-bits.c", signed_bits_text,
                               &signed_bits_unit) ||
        !obj_test_take_unit_snapshot(&signed_bits_unit, &signed_bits_snapshot)) {
        (void)fprintf(stderr, "signed-bit object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &signed_bits_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first signed-bit object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&signed_bits_snapshot, &signed_bits_unit) == 0) {
        (void)fprintf(stderr, "first signed-bit emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    signed_bits_object_size = bytes.size;
    signed_bits_object = (ctool_u8 *)malloc((size_t)signed_bits_object_size);
    if (signed_bits_object == NULL) {
        (void)fprintf(stderr, "signed-bit snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(signed_bits_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &signed_bits_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat signed-bit object") ||
        bytes.size != signed_bits_object_size ||
        memcmp(bytes.data, signed_bits_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&signed_bits_snapshot, &signed_bits_unit) == 0) {
        (void)fprintf(stderr, "signed-bit emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-cupiddis-signed-bits.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read signed-bit object") ||
        !validate_signed_bits_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(multiplication_object);
    free(division_object);
    free(branch_fit_object);
    free(aes_rotw_object);
    free(align_up_object);
    free(integer_unary_object);
    free(integer_cast_object);
    free(signed_bits_object);
    obj_test_dispose_unit_snapshot(&division_snapshot);
    obj_test_dispose_unit_snapshot(&branch_fit_snapshot);
    obj_test_dispose_unit_snapshot(&aes_rotw_snapshot);
    obj_test_dispose_unit_snapshot(&align_up_snapshot);
    obj_test_dispose_unit_snapshot(&integer_unary_snapshot);
    obj_test_dispose_unit_snapshot(&integer_cast_snapshot);
    obj_test_dispose_unit_snapshot(&signed_bits_snapshot);
    obj_test_dispose_unit_snapshot(&unsigned_multiplication_snapshot);
    obj_test_dispose_unit_snapshot(&multiplication_snapshot);
    free(align_up_text);
    free(integer_cast_text);
    free(signed_bits_text);
    return passed;
}
