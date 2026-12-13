/**
 * @file pointers.cc
 * @brief Check pointer arithmetic, comparisons and indirect calls.
 *
 * Check scaled addressing, null handling and function pointer relocations.
 */

#include "contract.h"
#include "modes.h"

static const char pointer_value_object_source[] =
    "typedef struct { int member; } value_t;\n"
    "typedef int row_a_t[2];\n"
    "typedef const row_a_t wrapped_row_t;\n"
    "typedef const int row_b_t[2];\n"
    "value_t global_value;\n"
    "value_t *global_pointer;\n"
    "int read_indirect(int *pointer) { return *pointer; }\n"
    "int *address_member(void) { return &global_value.member; }\n"
    "void write_indirect(int *pointer, int value) { *pointer = value; }\n"
    "wrapped_row_t *pass_pointer(row_b_t *pointer) { return pointer; }\n"
    "const int *qualify_pointer(int *pointer) { return pointer; }\n"
    "void *erase_pointer(int *pointer) { return pointer; }\n"
    "int *restore_pointer(void *pointer) { return pointer; }\n"
    "wrapped_row_t *copy_pointer(row_b_t *const volatile pointer) {\n"
    "  wrapped_row_t *const volatile copy = pointer;\n"
    "  return copy;\n"
    "}\n"
    "void set_global_pointer(value_t *pointer) { global_pointer = pointer; }\n"
    "void clear_global_pointer(void) { global_pointer = 0; }\n"
    "int read_global_member(void) { return global_pointer->member; }\n"
    "wrapped_row_t *call_pointer_result(row_b_t *pointer) { return pass_pointer(pointer); }\n";

static const char typed_null_pointer_object_source[] = "#define NULL ((void *)0)\n"
                                                       "typedef unsigned char uint8_t;\n"
                                                       "const uint8_t *typed_null(void) {\n"
                                                       "  const uint8_t *body = NULL;\n"
                                                       "  return body;\n"
                                                       "}\n"
                                                       "const uint8_t *integer_null(void) {\n"
                                                       "  const uint8_t *body = 0;\n"
                                                       "  return body;\n"
                                                       "}\n";

static const char pointer_comparison_object_source[] =
    "typedef struct ctool_arena ctool_arena_t;\n"
    "typedef struct { ctool_arena_t *arena; } ctool_job_t;\n"
    "ctool_arena_t *ctool_job_arena(ctool_job_t *job) {\n"
    "  return job != (ctool_job_t *)0 ? job->arena : (ctool_arena_t *)0;\n"
    "}\n"
    "int object_pointer_equal(const int *left, volatile int *right) {\n"
    "  return left == right;\n"
    "}\n"
    "int object_pointer_less(const int *left, volatile int *right) {\n"
    "  return left < right;\n"
    "}\n"
    "unsigned int object_pointer_bits(const int *pointer) {\n"
    "  return (unsigned int)pointer;\n"
    "}\n"
    "void *object_pointer_erase(int *pointer) { return (void *)pointer; }\n"
    "int *object_pointer_restore(void *pointer) { return (int *)pointer; }\n";

static const char pointer_condition_object_source[] =
    "int pointer_not(int *pointer) { return !pointer; }\n"
    "int pointer_and(int *left, int *right) { return left && right; }\n"
    "int pointer_or(int *left, int *right) { return left || right; }\n"
    "int pointer_select(int *pointer) { return pointer ? 1 : 0; }\n"
    "int pointer_if(int *pointer) { if (pointer) return 1; return 0; }\n"
    "int pointer_while(int *pointer) { while (pointer) break; return 0; }\n"
    "int pointer_do(int *pointer) {\n"
    "  do { if (pointer) break; } while (pointer);\n"
    "  return 0;\n"
    "}\n"
    "int pointer_for(int *pointer) { for (; pointer;) break; return 0; }\n";

static const char pointer_arithmetic_object_source[] =
    "typedef struct { int first; int second; int third; } triple_t;\n"
    "int *advance(int *pointer, int index) { return pointer + index; }\n"
    "int *reverse_add(int index, int *pointer) { return index + pointer; }\n"
    "int *retreat(int *pointer, int index) { return pointer - index; }\n"
    "int distance(int *end, const int *begin) { return end - begin; }\n"
    "int read_index(int *pointer, unsigned int index) { return pointer[index]; }\n"
    "int read_reverse(int *pointer, unsigned int index) { return index[pointer]; }\n"
    "char *advance_byte(char *pointer, int index) { return pointer + index; }\n"
    "triple_t *advance_triple(triple_t *pointer, int index) { return pointer + index; }\n"
    "int triple_distance(triple_t *end, const triple_t *begin) { return end - begin; }\n"
    "static int global_values[4];\n"
    "int *global_start(void) { return global_values; }\n"
    "int read_global_index(unsigned int index) { return global_values[index]; }\n"
    "int *prefix_advance(int *pointer) { return ++pointer; }\n"
    "int *postfix_retreat(int *pointer) { return pointer--; }\n"
    "int *assign_advance(int *pointer, unsigned int index) { return pointer += index; }\n"
    "int *assign_retreat(int *pointer, unsigned int index) { return pointer -= index; }\n"
    "typedef unsigned short uint16_t;\n"
    "uint16_t *advance_read_sector(uint16_t *buf) { return buf += 256; }\n"
    "const uint16_t *advance_write_sector(const uint16_t *buf) { return buf += 256; }\n"
    "int *postfix_advance(int *pointer) { return pointer++; }\n"
    "int *prefix_retreat(int *pointer) { return --pointer; }\n";

static const char incomplete_array_member_object_source[] =
    "typedef unsigned char uint8_t;\n"
    "typedef unsigned int uint32_t;\n"
    "typedef struct {\n"
    "  const char *name;\n"
    "  const uint8_t *der;\n"
    "  uint32_t der_len;\n"
    "} ca_root_t;\n"
    "extern const ca_root_t TLS_CA_BUNDLE[];\n"
    "const uint8_t *bundle_der(uint32_t i) {\n"
    "  return TLS_CA_BUNDLE[i].der;\n"
    "}\n";

static int validate_pointer_value_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x8bu, 0x00u,
        0x89u, 0xc0u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u,
        0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u,
        0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x89u, 0x08u, 0x51u,
        0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x04u, 0x8du, 0x45u, 0xfcu, 0x50u,
        0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x8bu, 0x45u,
        0xfcu, 0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u,
        0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x59u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u,
        0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0x8bu, 0x00u, 0x50u, 0x58u, 0x50u, 0x58u, 0x8bu,
        0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
        0x00u, 0x50u, 0x59u, 0x83u, 0xecu, 0x04u, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u,
        0xc4u, 0x08u, 0x50u, 0x58u, 0xc9u, 0xc3u};
    static const char *const function_names[] = {
        "read_indirect",      "address_member",       "write_indirect",     "pass_pointer",
        "qualify_pointer",    "erase_pointer",        "restore_pointer",    "copy_pointer",
        "set_global_pointer", "clear_global_pointer", "read_global_member", "call_pointer_result"};
    static const ctool_u32 function_offsets[] = {0u,  17u,  30u,  55u,  68u,  81u,
                                                 94u, 107u, 135u, 158u, 179u, 200u};
    static const ctool_u32 function_sizes[] = {17u, 13u, 25u, 13u, 13u, 13u,
                                               13u, 28u, 23u, 21u, 21u, 27u};
    static const ctool_u32 relocation_offsets[] = {21u, 139u, 162u, 183u, 216u};
    static const char *const relocation_symbols[] = {
        "global_value", "global_pointer", "global_pointer", "global_pointer", "pass_pointer"};
    static const ctool_u32 relocation_types[] = {CTOOL_ELF32_R_386_32, CTOOL_ELF32_R_386_32,
                                                 CTOOL_ELF32_R_386_32, CTOOL_ELF32_R_386_32,
                                                 CTOOL_ELF32_R_386_PC32};
    static const ctool_i32 relocation_addends[] = {0, 0, 0, 0, -4};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *global_value = obj_test_find_symbol(object, "global_value");
    const ctool_elf32_symbol_t *global_pointer = obj_test_find_symbol(object, "global_pointer");
    ctool_u32 return_count = 0u;
    ctool_u32 call_count = 0u;
    ctool_u32 cursor = 0u;
    ctool_u32 index;
    if (text == NULL || bss == NULL || rel_text == NULL || global_value == NULL ||
        global_pointer == NULL || text->contents.data == NULL ||
        text->contents.size != (ctool_u32)sizeof(expected_text) ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        text->relocation_count != 5u || object->relocation_count != 5u ||
        object->relocations == NULL || object->symbol_count != 15u ||
        bss->type != CTOOL_ELF32_SHT_NOBITS || bss->alignment != 4u || bss->size != 8u ||
        bss->contents.size != 0u ||
        !obj_test_symbol_matches(global_value, global_value->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 bss->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(global_pointer, global_pointer->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 4u, 4u)) {
        (void)fprintf(stderr, "pointer value object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
         index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, function_names[index]);
        if (function == NULL || function->binding != CTOOL_ELF32_BIND_GLOBAL ||
            function->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            function->section_file_index != text->file_index ||
            function->value != function_offsets[index] || function->size != function_sizes[index] ||
            function->value > text->contents.size ||
            function->size > text->contents.size - function->value) {
            (void)fprintf(stderr, "pointer function %s differs\n", function_names[index]);
            return 0;
        }
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        const ctool_elf32_symbol_t *target =
            obj_test_find_symbol(object, relocation_symbols[index]);
        if (relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->entry_index != index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->offset != relocation_offsets[index] || target == NULL ||
            relocation->symbol_file_index != target->file_index ||
            relocation->type != (ctool_u32)relocation_types[index] ||
            relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != relocation_addends[index]) {
            (void)fprintf(stderr, "pointer relocation %u differs\n", (unsigned)index);
            return 0;
        }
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
            (void)fprintf(stderr, "pointer object decode failed at %u\n", (unsigned)cursor);
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL) {
            call_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size || return_count != 12u || call_count != 1u) {
        (void)fprintf(stderr, "pointer object operations differ (%u/%u)\n", (unsigned)return_count,
                      (unsigned)call_count);
        return 0;
    }
    return 1;
}

static int validate_typed_null_pointer_object(const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *typed = obj_test_find_symbol(object, "typed_null");
    const ctool_elf32_symbol_t *integer = obj_test_find_symbol(object, "integer_null");
    if (text == NULL || typed == NULL || integer == NULL || text->contents.data == NULL ||
        text->relocation_count != 0u || object->relocation_count != 0u ||
        typed->binding != CTOOL_ELF32_BIND_GLOBAL || typed->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        typed->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        typed->section_file_index != text->file_index ||
        integer->binding != CTOOL_ELF32_BIND_GLOBAL ||
        integer->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        integer->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        integer->section_file_index != text->file_index || typed->size == 0u ||
        typed->size != integer->size || typed->value > text->contents.size ||
        typed->size > text->contents.size - typed->value || integer->value > text->contents.size ||
        integer->size > text->contents.size - integer->value ||
        memcmp(text->contents.data + typed->value, text->contents.data + integer->value,
               (size_t)typed->size) != 0) {
        (void)fprintf(stderr, "typed null pointer object differs\n");
        return 0;
    }
    return 1;
}

static int validate_pointer_comparison_object(ctool_job_t *job,
                                              const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x95u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x50u,
        0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x12u, 0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x08u, 0x00u,
        0x00u, 0x00u, 0x50u, 0x58u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u, 0xe9u, 0x05u, 0x00u, 0x00u,
        0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu,
        0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u,
        0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u,
        0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u,
        0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x92u, 0xc0u, 0x0fu,
        0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u,
        0x00u, 0x00u, 0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u,
        0x00u, 0x00u, 0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u,
        0x00u, 0x00u, 0x50u, 0x58u, 0xc9u, 0xc3u};
    static const char *const function_names[] = {"ctool_job_arena",      "object_pointer_equal",
                                                 "object_pointer_less",  "object_pointer_bits",
                                                 "object_pointer_erase", "object_pointer_restore"};
    static const ctool_u32 function_offsets[] = {0u, 61u, 92u, 123u, 136u, 149u};
    static const ctool_u32 function_sizes[] = {61u, 31u, 31u, 13u, 13u, 13u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 compare_count = 0u;
    ctool_u32 equal_count = 0u;
    ctool_u32 not_equal_count = 0u;
    ctool_u32 below_count = 0u;
    ctool_u32 return_count = 0u;
    ctool_u32 cursor = 0u;
    ctool_u32 index;
    if (text == NULL || text->contents.data == NULL ||
        text->contents.size != (ctool_u32)sizeof(expected_text) ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        text->relocation_count != 0u || object->relocation_count != 0u ||
        object->symbol_count != 7u) {
        (void)fprintf(stderr, "pointer comparison object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
         index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, function_names[index]);
        if (function == NULL || function->binding != CTOOL_ELF32_BIND_GLOBAL ||
            function->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            function->section_file_index != text->file_index ||
            function->value != function_offsets[index] || function->size != function_sizes[index] ||
            function->value > text->contents.size ||
            function->size > text->contents.size - function->value) {
            (void)fprintf(stderr, "pointer comparison function %s differs\n",
                          function_names[index]);
            return 0;
        }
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
            (void)fprintf(stderr, "pointer comparison decode failed at %u\n", (unsigned int)cursor);
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_CMP) {
            compare_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_SETE) {
            equal_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_SETNE) {
            not_equal_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_SETB) {
            below_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size || compare_count != 3u || equal_count != 1u ||
        not_equal_count != 1u || below_count != 1u || return_count != 6u) {
        (void)fprintf(stderr, "pointer comparison operations differ (%u/%u/%u/%u/%u)\n",
                      (unsigned int)compare_count, (unsigned int)equal_count,
                      (unsigned int)not_equal_count, (unsigned int)below_count,
                      (unsigned int)return_count);
        return 0;
    }
    return 1;
}

static int validate_pointer_condition_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u,
        0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u,
        0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x1au,
        0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u,
        0x0fu, 0x84u, 0x0au, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x05u,
        0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u,
        0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u,
        0x0au, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x1fu, 0x00u, 0x00u,
        0x00u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u,
        0x0au, 0x00u, 0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x05u, 0x00u, 0x00u,
        0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu,
        0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x0au, 0x00u,
        0x00u, 0x00u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x05u, 0x00u, 0x00u, 0x00u, 0x68u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u,
        0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x08u, 0x00u, 0x00u, 0x00u,
        0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x05u, 0x00u, 0x00u, 0x00u, 0xe9u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu,
        0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x05u, 0x00u,
        0x00u, 0x00u, 0xe9u, 0x15u, 0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u,
        0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x05u, 0x00u, 0x00u, 0x00u, 0xe9u, 0xd6u, 0xffu,
        0xffu, 0xffu, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u,
        0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x05u,
        0x00u, 0x00u, 0x00u, 0xe9u, 0x00u, 0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x58u, 0xc9u, 0xc3u};
    static const char *const function_names[] = {"pointer_not",    "pointer_and", "pointer_or",
                                                 "pointer_select", "pointer_if",  "pointer_while",
                                                 "pointer_do",     "pointer_for"};
    static const ctool_u32 function_offsets[] = {0u, 23u, 76u, 139u, 176u, 211u, 243u, 296u};
    static const ctool_u32 function_sizes[] = {23u, 53u, 63u, 37u, 35u, 32u, 53u, 32u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 test_count = 0u;
    ctool_u32 set_equal_count = 0u;
    ctool_u32 return_count = 0u;
    ctool_u32 cursor = 0u;
    ctool_u32 index;
    if (text == NULL || text->contents.data == NULL ||
        text->contents.size != (ctool_u32)sizeof(expected_text) ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        text->relocation_count != 0u || object->relocation_count != 0u ||
        object->symbol_count != 9u) {
        (void)fprintf(stderr, "pointer condition object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
         index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, function_names[index]);
        if (function == NULL || function->binding != CTOOL_ELF32_BIND_GLOBAL ||
            function->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            function->section_file_index != text->file_index ||
            function->value != function_offsets[index] || function->size != function_sizes[index] ||
            function->value > text->contents.size ||
            function->size > text->contents.size - function->value) {
            (void)fprintf(stderr, "pointer condition function %s differs\n", function_names[index]);
            return 0;
        }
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
            (void)fprintf(stderr, "pointer condition decode failed at %u\n", (unsigned int)cursor);
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_TEST) {
            test_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_SETE) {
            set_equal_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size || test_count != 11u || set_equal_count != 1u ||
        return_count != 9u) {
        (void)fprintf(stderr, "pointer condition operations differ (%u/%u/%u)\n",
                      (unsigned int)test_count, (unsigned int)set_equal_count,
                      (unsigned int)return_count);
        return 0;
    }
    return 1;
}

static int validate_pointer_arithmetic_object(ctool_job_t *job,
                                              const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu,
        0xcau, 0x01u, 0xc8u, 0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u,
        0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u,
        0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu, 0xc2u, 0x01u, 0xc8u, 0x50u, 0x58u, 0xc9u,
        0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u,
        0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu,
        0xafu, 0xcau, 0x29u, 0xc8u, 0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u,
        0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u,
        0x58u, 0x29u, 0xc8u, 0xb9u, 0x04u, 0x00u, 0x00u, 0x00u, 0x99u, 0xf7u, 0xf9u, 0x50u, 0x58u,
        0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu,
        0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u,
        0x0fu, 0xafu, 0xcau, 0x01u, 0xc8u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u,
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x08u,
        0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu,
        0xc2u, 0x01u, 0xc8u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u, 0x55u, 0x89u,
        0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u,
        0x00u, 0x50u, 0x59u, 0x58u, 0x01u, 0xc8u, 0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u,
        0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u,
        0x50u, 0x59u, 0x58u, 0xbau, 0x0cu, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu, 0xcau, 0x01u, 0xc8u,
        0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u,
        0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0x29u, 0xc8u, 0xb9u,
        0x0cu, 0x00u, 0x00u, 0x00u, 0x99u, 0xf7u, 0xf9u, 0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u,
        0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x68u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u,
        0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu, 0xcau, 0x01u, 0xc8u, 0x50u, 0x58u, 0x8bu,
        0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8du, 0x85u, 0x08u, 0x00u, 0x00u,
        0x00u, 0x50u, 0x58u, 0x50u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u, 0x68u, 0x01u, 0x00u, 0x00u,
        0x00u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu, 0xcau, 0x01u, 0xc8u,
        0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8du,
        0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x50u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u,
        0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu,
        0xafu, 0xcau, 0x29u, 0xc8u, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x51u, 0x68u, 0x01u, 0x00u,
        0x00u, 0x00u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu, 0xcau, 0x01u,
        0xc8u, 0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8du, 0x85u, 0x08u, 0x00u, 0x00u,
        0x00u, 0x50u, 0x58u, 0x50u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u,
        0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu, 0xcau,
        0x01u, 0xc8u, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u,
        0xe5u, 0x8du, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x50u, 0x50u, 0x58u, 0x8bu,
        0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0xbau, 0x04u,
        0x00u, 0x00u, 0x00u, 0x0fu, 0xafu, 0xcau, 0x29u, 0xc8u, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u,
        0x51u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8du, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u,
        0x50u, 0x58u, 0x50u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u, 0x68u, 0x00u, 0x01u, 0x00u, 0x00u,
        0x59u, 0x58u, 0xbau, 0x02u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu, 0xcau, 0x01u, 0xc8u, 0x50u,
        0x59u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8du, 0x85u,
        0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x50u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u, 0x68u,
        0x00u, 0x01u, 0x00u, 0x00u, 0x59u, 0x58u, 0xbau, 0x02u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu,
        0xcau, 0x01u, 0xc8u, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0xc9u, 0xc3u, 0x55u,
        0x89u, 0xe5u, 0x8du, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x50u, 0x50u, 0x58u,
        0x8bu, 0x00u, 0x50u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u,
        0x00u, 0x00u, 0x0fu, 0xafu, 0xcau, 0x01u, 0xc8u, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x51u,
        0x68u, 0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu,
        0xafu, 0xcau, 0x29u, 0xc8u, 0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8du, 0x85u,
        0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x50u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u, 0x68u,
        0x01u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu,
        0xcau, 0x29u, 0xc8u, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0xc9u, 0xc3u};
    static const char *const function_names[] = {"advance",
                                                 "reverse_add",
                                                 "retreat",
                                                 "distance",
                                                 "read_index",
                                                 "read_reverse",
                                                 "advance_byte",
                                                 "advance_triple",
                                                 "triple_distance",
                                                 "global_start",
                                                 "read_global_index",
                                                 "prefix_advance",
                                                 "postfix_retreat",
                                                 "assign_advance",
                                                 "assign_retreat",
                                                 "advance_read_sector",
                                                 "advance_write_sector",
                                                 "postfix_advance",
                                                 "prefix_retreat"};
    static const ctool_u32 function_offsets[] = {0u,   33u,  66u,  99u,  132u, 169u, 206u,
                                                 231u, 264u, 297u, 308u, 343u, 386u, 447u,
                                                 492u, 537u, 580u, 623u, 684u};
    static const ctool_u32 function_sizes[] = {33u, 33u, 33u, 33u, 37u, 37u, 25u, 33u, 33u, 11u,
                                               35u, 43u, 61u, 45u, 45u, 43u, 43u, 61u, 43u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *global_values = obj_test_find_symbol(object, "global_values");
    ctool_u32 add_count = 0u;
    ctool_u32 subtract_count = 0u;
    ctool_u32 multiply_count = 0u;
    ctool_u32 divide_count = 0u;
    ctool_u32 return_count = 0u;
    ctool_u32 cursor = 0u;
    ctool_u32 index;
    if (text == NULL || bss == NULL || rel_text == NULL || global_values == NULL ||
        text->contents.data == NULL || text->contents.size != (ctool_u32)sizeof(expected_text) ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        text->relocation_first != 0u || text->relocation_count != 2u ||
        object->relocation_count != 2u || object->relocations == NULL ||
        object->symbol_count != 21u || bss->type != CTOOL_ELF32_SHT_NOBITS ||
        bss->alignment != 4u || bss->size != 16u || bss->contents.size != 0u ||
        !obj_test_symbol_matches(global_values, global_values->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 bss->file_index, 0u, 16u)) {
        (void)fprintf(stderr, "pointer arithmetic object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
         index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, function_names[index]);
        if (function == NULL || function->binding != CTOOL_ELF32_BIND_GLOBAL ||
            function->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            function->section_file_index != text->file_index ||
            function->value != function_offsets[index] || function->size != function_sizes[index] ||
            function->value > text->contents.size ||
            function->size > text->contents.size - function->value) {
            (void)fprintf(stderr, "pointer arithmetic function %s differs\n",
                          function_names[index]);
            return 0;
        }
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        static const ctool_u32 relocation_offsets[] = {301u, 312u};
        if (relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->entry_index != index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->offset != relocation_offsets[index] ||
            relocation->symbol_file_index != global_values->file_index ||
            relocation->type != CTOOL_ELF32_R_386_32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != 0) {
            (void)fprintf(stderr, "pointer arithmetic relocation %u differs\n",
                          (unsigned int)index);
            return 0;
        }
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
            (void)fprintf(stderr, "pointer arithmetic decode failed at %u\n", (unsigned int)cursor);
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_ADD) {
            add_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_SUB) {
            subtract_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_IMUL) {
            multiply_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_IDIV) {
            divide_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size || add_count != 13u || subtract_count != 7u ||
        multiply_count != 17u || divide_count != 2u || return_count != 19u) {
        (void)fprintf(stderr, "pointer arithmetic operations differ (%u/%u/%u/%u/%u)\n",
                      (unsigned int)add_count, (unsigned int)subtract_count,
                      (unsigned int)multiply_count, (unsigned int)divide_count,
                      (unsigned int)return_count);
        return 0;
    }
    return 1;
}

static int validate_incomplete_array_member_object(ctool_job_t *job,
                                                   const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x8bu, 0x85u,
        0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0xbau, 0x0cu, 0x00u,
        0x00u, 0x00u, 0x0fu, 0xafu, 0xcau, 0x01u, 0xc8u, 0x50u, 0x58u, 0x83u,
        0xc0u, 0x04u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x50u, 0x58u, 0xc9u, 0xc3u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "bundle_der");
    const ctool_elf32_symbol_t *bundle = obj_test_find_symbol(object, "TLS_CA_BUNDLE");
    ctool_u32 cursor = 0u;
    if (text == NULL || rel_text == NULL || function == NULL || bundle == NULL ||
        text->contents.data == NULL || text->contents.size != (ctool_u32)sizeof(expected_text) ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        text->relocation_first != 0u || text->relocation_count != 1u ||
        object->relocation_count != 1u || object->relocations == NULL ||
        !obj_test_symbol_matches(function, function->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, text->contents.size) ||
        !obj_test_symbol_matches(bundle, bundle->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].offset != 4u ||
        object->relocations[0].symbol_file_index != bundle->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != 0) {
        (void)fprintf(stderr, "incomplete array member object inventory differs\n");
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
            (void)fprintf(stderr, "incomplete array member decode failed at %u\n",
                          (unsigned int)cursor);
            return 0;
        }
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size) {
        (void)fprintf(stderr, "incomplete array member text coverage differs\n");
        return 0;
    }
    return 1;
}

int run_pointer_value_object(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t typed_null_unit;
    unit_snapshot_t snapshot;
    unit_snapshot_t typed_null_snapshot;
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
    (void)memset(&typed_null_unit, 0, sizeof(typed_null_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    (void)memset(&typed_null_snapshot, 0, sizeof(typed_null_snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/pointer-value-object.c", pointer_value_object_source,
                               &unit) ||
        unit.function_definition_count != 12u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "pointer value object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "pointer value object buffers")) {
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first pointer value object") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "first pointer value emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object_size = bytes.size;
    expected_object = (ctool_u8 *)malloc((size_t)expected_object_size);
    if (expected_object == NULL) {
        (void)fprintf(stderr, "pointer object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expected_object, bytes.data, (size_t)bytes.size);

    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat pointer value object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "pointer value emission is not deterministic\n");
        goto cleanup;
    }

    object_source.path.text = ctool_string("/pointer-value-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read pointer value object") ||
        !validate_pointer_value_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    free(expected_object);
    expected_object = NULL;
    expected_object_size = 0u;
    if (ctool_buffer_rewind(first, 0u) != CTOOL_OK || ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/typed-null-pointer-object.c",
                               typed_null_pointer_object_source, &typed_null_unit) ||
        typed_null_unit.function_definition_count != 2u ||
        !obj_test_take_unit_snapshot(&typed_null_unit, &typed_null_snapshot)) {
        (void)fprintf(stderr, "typed null pointer object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &typed_null_unit, first);
    bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first typed null pointer object") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&typed_null_snapshot, &typed_null_unit) == 0) {
        (void)fprintf(stderr, "first typed null pointer emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object_size = bytes.size;
    expected_object = (ctool_u8 *)malloc((size_t)expected_object_size);
    if (expected_object == NULL) {
        (void)fprintf(stderr, "typed null pointer object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expected_object, bytes.data, (size_t)bytes.size);

    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &typed_null_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat typed null pointer object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&typed_null_snapshot, &typed_null_unit) == 0) {
        (void)fprintf(stderr, "typed null pointer emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/typed-null-pointer-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read typed null pointer object") ||
        !validate_typed_null_pointer_object(&object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(expected_object);
    obj_test_dispose_unit_snapshot(&typed_null_snapshot);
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
        (void)puts("pointer-values: ok");
        return 0;
    }
    return 1;
}

int run_pointer_comparison_object(const char *host_root) {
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
        !obj_test_parse_source(job, "/pointer-comparison-object.c",
                               pointer_comparison_object_source, &unit) ||
        unit.function_definition_count != 6u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "pointer comparison object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "pointer comparison object buffers")) {
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first pointer comparison object") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "first pointer comparison emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object_size = bytes.size;
    expected_object = (ctool_u8 *)malloc((size_t)expected_object_size);
    if (expected_object == NULL) {
        (void)fprintf(stderr, "pointer comparison snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expected_object, bytes.data, (size_t)bytes.size);

    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat pointer comparison object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "pointer comparison emission is not deterministic\n");
        goto cleanup;
    }

    object_source.path.text = ctool_string("/pointer-comparison-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read pointer comparison object") ||
        !validate_pointer_comparison_object(job, &object)) {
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
        (void)puts("pointer-comparisons: ok");
        return 0;
    }
    return 1;
}

int run_pointer_condition_object(const char *host_root) {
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
        !obj_test_parse_source(job, "/pointer-condition-object.c", pointer_condition_object_source,
                               &unit) ||
        unit.function_definition_count != 8u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "pointer condition object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "pointer condition object buffers")) {
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first pointer condition object") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "first pointer condition emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object_size = bytes.size;
    expected_object = (ctool_u8 *)malloc((size_t)expected_object_size);
    if (expected_object == NULL) {
        (void)fprintf(stderr, "pointer condition snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expected_object, bytes.data, (size_t)bytes.size);

    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat pointer condition object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "pointer condition emission is not deterministic\n");
        goto cleanup;
    }

    object_source.path.text = ctool_string("/pointer-condition-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read pointer condition object") ||
        !validate_pointer_condition_object(job, &object)) {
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
        (void)puts("pointer-conditions: ok");
        return 0;
    }
    return 1;
}

int run_pointer_arithmetic_object(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t incomplete_array_unit;
    unit_snapshot_t snapshot;
    unit_snapshot_t incomplete_array_snapshot;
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
    (void)memset(&incomplete_array_unit, 0, sizeof(incomplete_array_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    (void)memset(&incomplete_array_snapshot, 0, sizeof(incomplete_array_snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/pointer-arithmetic-object.c",
                               pointer_arithmetic_object_source, &unit) ||
        unit.function_definition_count != 19u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "pointer arithmetic object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "pointer arithmetic object buffers")) {
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first pointer arithmetic object") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "first pointer arithmetic emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object_size = bytes.size;
    expected_object = (ctool_u8 *)malloc((size_t)expected_object_size);
    if (expected_object == NULL) {
        (void)fprintf(stderr, "pointer arithmetic snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expected_object, bytes.data, (size_t)bytes.size);

    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat pointer arithmetic object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "pointer arithmetic emission is not deterministic\n");
        goto cleanup;
    }

    object_source.path.text = ctool_string("/pointer-arithmetic-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read pointer arithmetic object") ||
        !validate_pointer_arithmetic_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    free(expected_object);
    expected_object = NULL;
    expected_object_size = 0u;
    if (ctool_buffer_rewind(first, 0u) != CTOOL_OK || ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/incomplete-array-member-object.c",
                               incomplete_array_member_object_source, &incomplete_array_unit) ||
        incomplete_array_unit.function_definition_count != 1u ||
        !obj_test_take_unit_snapshot(&incomplete_array_unit, &incomplete_array_snapshot)) {
        (void)fprintf(stderr, "incomplete array member object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &incomplete_array_unit, first);
    bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first incomplete array member object") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&incomplete_array_snapshot, &incomplete_array_unit) == 0) {
        (void)fprintf(stderr, "first incomplete array member emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object_size = bytes.size;
    expected_object = (ctool_u8 *)malloc((size_t)expected_object_size);
    if (expected_object == NULL) {
        (void)fprintf(stderr, "incomplete array member object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expected_object, bytes.data, (size_t)bytes.size);

    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &incomplete_array_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat incomplete array member object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&incomplete_array_snapshot, &incomplete_array_unit) == 0) {
        (void)fprintf(stderr, "incomplete array member emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/incomplete-array-member-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read incomplete array member object") ||
        !validate_incomplete_array_member_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(expected_object);
    obj_test_dispose_unit_snapshot(&incomplete_array_snapshot);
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
        (void)puts("pointer-arithmetic: ok");
        return 0;
    }
    return 1;
}

static int validate_function_pointer_call_object(ctool_job_t *job,
                                                 const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x44u, 0x24u, 0x04u, 0xffu, 0xd0u, 0x83u, 0xc4u, 0x08u,
        0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u,
        0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u,
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x44u, 0x24u, 0x04u, 0xffu, 0xd0u, 0x83u, 0xc4u, 0x08u,
        0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u,
        0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x44u, 0x24u, 0x04u, 0xffu,
        0xd0u, 0x83u, 0xc4u, 0x08u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u,
        0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x10u,
        0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x14u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x4cu,
        0x24u, 0x08u, 0x8bu, 0x14u, 0x24u, 0x89u, 0x54u, 0x24u, 0x08u, 0x89u, 0x0cu, 0x24u, 0x83u,
        0xecu, 0x08u, 0x8bu, 0x4cu, 0x24u, 0x08u, 0x89u, 0x0cu, 0x24u, 0x8bu, 0x4cu, 0x24u, 0x0cu,
        0x89u, 0x4cu, 0x24u, 0x04u, 0x8bu, 0x4cu, 0x24u, 0x10u, 0x89u, 0x4cu, 0x24u, 0x08u, 0x8bu,
        0x44u, 0x24u, 0x14u, 0xffu, 0xd0u, 0x83u, 0xc4u, 0x18u, 0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u,
        0x89u, 0xe5u, 0x83u, 0xecu, 0x04u, 0x8du, 0x45u, 0xfcu, 0x50u, 0x8bu, 0x85u, 0x08u, 0x00u,
        0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x8bu,
        0x45u, 0xfcu, 0x50u, 0x59u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0x68u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x58u, 0x8bu, 0x00u, 0x50u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u,
        0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x85u, 0xc0u, 0x0fu, 0x84u, 0x0cu, 0x00u, 0x00u,
        0x00u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0xe9u, 0x05u, 0x00u, 0x00u, 0x00u,
        0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u,
        0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u,
        0x58u, 0x39u, 0xc8u, 0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u,
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x59u, 0x58u, 0x39u, 0xc8u, 0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u,
        0xc0u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x58u, 0x85u, 0xc0u, 0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0x85u, 0xc0u,
        0x0fu, 0x94u, 0xc0u, 0x0fu, 0xb6u, 0xc0u, 0x89u, 0xc0u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u,
        0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x89u,
        0x08u, 0x51u, 0x58u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0x8bu, 0x00u, 0x50u, 0x58u,
        0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x59u,
        0x83u, 0xecu, 0x04u, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x08u, 0x50u,
        0x58u, 0xc9u, 0xc3u};
    static const ctool_u32 relocation_offsets[] = {34u,  45u,  216u, 231u, 274u,
                                                   378u, 383u, 394u, 421u, 0u};
    static const ctool_u32 relocation_types[] = {
        CTOOL_ELF32_R_386_32,   CTOOL_ELF32_R_386_32, CTOOL_ELF32_R_386_32, CTOOL_ELF32_R_386_32,
        CTOOL_ELF32_R_386_32,   CTOOL_ELF32_R_386_32, CTOOL_ELF32_R_386_32, CTOOL_ELF32_R_386_32,
        CTOOL_ELF32_R_386_PC32, CTOOL_ELF32_R_386_32};
    static const ctool_i32 relocation_addends[] = {0, 0, 0, 0, 0, 0, 0, 0, -4, 0};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_section_t *rel_data = obj_test_find_section(object, ".rel.data");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "invoke");
    const ctool_elf32_symbol_t *address = obj_test_find_symbol(object, "target_address");
    const ctool_elf32_symbol_t *explicit_address =
        obj_test_find_symbol(object, "explicit_target_address");
    const ctool_elf32_symbol_t *dereferenced = obj_test_find_symbol(object, "invoke_dereferenced");
    const ctool_elf32_symbol_t *notify = obj_test_find_symbol(object, "notify");
    const ctool_elf32_symbol_t *three = obj_test_find_symbol(object, "invoke_three");
    const ctool_elf32_symbol_t *stored = obj_test_find_symbol(object, "stored_callback");
    const ctool_elf32_symbol_t *use = obj_test_find_symbol(object, "use_callback");
    const ctool_elf32_symbol_t *target = obj_test_find_symbol(object, "target");
    const ctool_elf32_symbol_t *round_trip = obj_test_find_symbol(object, "round_trip");
    const ctool_elf32_symbol_t *select = obj_test_find_symbol(object, "select_callback");
    const ctool_elf32_symbol_t *equal = obj_test_find_symbol(object, "callbacks_equal");
    const ctool_elf32_symbol_t *missing = obj_test_find_symbol(object, "callback_missing");
    const ctool_elf32_symbol_t *present = obj_test_find_symbol(object, "callback_present");
    const ctool_elf32_symbol_t *install = obj_test_find_symbol(object, "install_target");
    const ctool_elf32_symbol_t *forward = obj_test_find_symbol(object, "forward_callback");
    const ctool_elf32_symbol_t *relocation_symbols[] = {target, target, stored, stored, target,
                                                        stored, target, stored, use,    target};
    ctool_u32 cursor = 0u;
    ctool_u32 indirect_call_count = 0u;
    ctool_u32 direct_call_count = 0u;
    ctool_u32 return_count = 0u;
    if (text == NULL || data == NULL || rel_text == NULL || rel_data == NULL || function == NULL ||
        address == NULL || explicit_address == NULL || dereferenced == NULL || notify == NULL ||
        three == NULL || stored == NULL || use == NULL || target == NULL || round_trip == NULL ||
        select == NULL || equal == NULL || missing == NULL || present == NULL || install == NULL ||
        forward == NULL || object->relocations == NULL || object->relocation_count != 10u ||
        text->relocation_count != 9u || data->relocation_count != 1u ||
        object->symbol_count != 17u || text->contents.size != 432u ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        data->type != CTOOL_ELF32_SHT_PROGBITS || data->alignment != 4u || data->size != 4u ||
        data->contents.size != 4u || data->contents.data == NULL || data->contents.data[0] != 0u ||
        data->contents.data[1] != 0u || data->contents.data[2] != 0u ||
        data->contents.data[3] != 0u || function->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        function->section_file_index != text->file_index || function->value != 0u ||
        function->size != 30u ||
        !obj_test_symbol_matches(address, address->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 30u, 11u) ||
        !obj_test_symbol_matches(explicit_address, explicit_address->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 41u, 11u) ||
        !obj_test_symbol_matches(dereferenced, dereferenced->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 52u, 30u) ||
        !obj_test_symbol_matches(notify, notify->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 82u, 28u) ||
        !obj_test_symbol_matches(three, three->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 110u, 84u) ||
        !obj_test_symbol_matches(target, target->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(stored, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, data->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(use, use->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(round_trip, round_trip->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 194u, 48u) ||
        !obj_test_symbol_matches(select, select->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 242u, 39u) ||
        !obj_test_symbol_matches(equal, equal->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 281u, 31u) ||
        !obj_test_symbol_matches(missing, missing->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 312u, 29u) ||
        !obj_test_symbol_matches(present, present->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 341u, 33u) ||
        !obj_test_symbol_matches(install, install->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 374u, 31u) ||
        !obj_test_symbol_matches(forward, forward->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 405u, 27u)) {
        (void)fprintf(stderr, "function pointer object inventory differs\n");
        return 0;
    }
    for (cursor = 0u; cursor < object->relocation_count; cursor++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[cursor];
        const ctool_elf32_section_t *target_section = cursor < 9u ? text : data;
        const ctool_elf32_section_t *relocation_section = cursor < 9u ? rel_text : rel_data;
        if (relocation_symbols[cursor] == NULL ||
            relocation->relocation_section_file_index != relocation_section->file_index ||
            relocation->entry_index != (cursor < 9u ? cursor : 0u) ||
            relocation->target_section_file_index != target_section->file_index ||
            relocation->offset != relocation_offsets[cursor] ||
            relocation->symbol_file_index != relocation_symbols[cursor]->file_index ||
            relocation->type != relocation_types[cursor] ||
            relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != relocation_addends[cursor]) {
            (void)fprintf(stderr, "function pointer relocation %u differs\n", (unsigned int)cursor);
            return 0;
        }
    }
    cursor = 0u;
    while (cursor < text->contents.size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + cursor, text->contents.size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "function pointer object decode failed at %u (0x%02x)\n",
                          (unsigned int)cursor, (unsigned int)text->contents.data[cursor]);
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL) {
            if (decoded.instruction.operand_count != 1u) {
                (void)fprintf(stderr, "function pointer call operand differs\n");
                return 0;
            }
            if (decoded.instruction.operands[0].kind == CTOOL_X86_OPERAND_REGISTER) {
                if (decoded.instruction.operands[0].as.reg.class_id != CTOOL_X86_REG_GPR32 ||
                    decoded.instruction.operands[0].as.reg.index != 0u) {
                    (void)fprintf(stderr, "indirect callback operand differs\n");
                    return 0;
                }
                indirect_call_count++;
            } else if (decoded.instruction.operands[0].kind == CTOOL_X86_OPERAND_RELATIVE) {
                direct_call_count++;
            } else {
                (void)fprintf(stderr, "function pointer call form differs\n");
                return 0;
            }
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size || indirect_call_count != 4u || direct_call_count != 1u ||
        return_count != 13u) {
        (void)fprintf(stderr, "function pointer instruction inventory differs\n");
        return 0;
    }
    return 1;
}

static int validate_local_function_address_object(const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x89u, 0xc0u, 0xc9u,
        0xc3u, 0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *target = obj_test_find_symbol(object, "local_target");
    const ctool_elf32_symbol_t *address = obj_test_find_symbol(object, "local_target_address");
    const ctool_elf32_relocation_t *relocation;
    if (text == NULL || rel_text == NULL || target == NULL || address == NULL ||
        object->symbol_count != 3u || object->relocation_count != 1u ||
        text->relocation_count != 1u || text->contents.size != 24u ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        !obj_test_symbol_matches(target, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u, 13u) ||
        !obj_test_symbol_matches(address, address->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 13u, 11u)) {
        (void)fprintf(stderr, "local function address inventory differs\n");
        return 0;
    }
    relocation = &object->relocations[0];
    if (relocation->relocation_section_file_index != rel_text->file_index ||
        relocation->entry_index != 0u ||
        relocation->target_section_file_index != text->file_index || relocation->offset != 17u ||
        relocation->symbol_file_index != target->file_index ||
        relocation->type != CTOOL_ELF32_R_386_32 || relocation->addend_known != CTOOL_TRUE ||
        relocation->addend != 0) {
        (void)fprintf(stderr, "local function address relocation differs\n");
        return 0;
    }
    return 1;
}

int run_function_pointer_object(const char *host_root) {
    static const char source_text[] =
        "typedef int (*callback_t)(int);\n"
        "extern int target(int);\n"
        "int invoke(callback_t callback, int value) { return callback(value); }\n"
        "callback_t target_address(void) { return target; }\n"
        "callback_t explicit_target_address(void) { return &target; }\n"
        "int invoke_dereferenced(callback_t callback, int value) {\n"
        "  return (*callback)(value);\n"
        "}\n"
        "typedef void (*notify_t)(int);\n"
        "void notify(notify_t callback, int value) { callback(value); }\n"
        "typedef int (*combine_t)(int, int, int);\n"
        "int invoke_three(combine_t callback, int a, int b, int c) {\n"
        "  return callback(a, b, c);\n"
        "}\n"
        "extern int use_callback(callback_t);\n"
        "static callback_t stored_callback = target;\n"
        "callback_t round_trip(callback_t callback) {\n"
        "  callback_t local = callback;\n"
        "  stored_callback = local;\n"
        "  return stored_callback;\n"
        "}\n"
        "callback_t select_callback(callback_t callback) {\n"
        "  return callback ? callback : target;\n"
        "}\n"
        "int callbacks_equal(callback_t left, callback_t right) {\n"
        "  return left == right;\n"
        "}\n"
        "int callback_missing(callback_t callback) { return callback == 0; }\n"
        "int callback_present(callback_t callback) { return !!callback; }\n"
        "callback_t install_target(void) {\n"
        "  stored_callback = target;\n"
        "  return stored_callback;\n"
        "}\n"
        "int forward_callback(callback_t callback) {\n"
        "  return use_callback(callback);\n"
        "}\n";
    static const char atomic_source[] =
        "typedef int (*callback_t)(int);\n"
        "callback_t _Atomic shared_callback;\n"
        "int callback_is_set(void) { return shared_callback != 0; }\n";
    static const char local_address_source[] =
        "typedef int (*callback_t)(int);\n"
        "static int local_target(int value) { return value; }\n"
        "callback_t local_target_address(void) { return local_target; }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *output = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t atomic_unit;
    ctool_c_translation_unit_t local_address_unit;
    unit_snapshot_t local_address_snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t bytes;
    ctool_u8 *first_object = NULL;
    ctool_u32 first_object_size = 0u;
    ctool_arena_mark_t mark;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&atomic_unit, 0, sizeof(atomic_unit));
    (void)memset(&local_address_unit, 0, sizeof(local_address_unit));
    (void)memset(&local_address_snapshot, 0, sizeof(local_address_snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_object_sources_are_unchanged(job) ||
        !obj_test_parse_source(job, "/function-pointer-object.c", source_text, &unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &output);
    if (!obj_test_check_status(status, CTOOL_OK, "function pointer object buffer")) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, output);
    bytes = ctool_buffer_view(output);
    if (!obj_test_check_status(status, CTOOL_OK, "function pointer object emission") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_object_size = bytes.size;
    first_object = (ctool_u8 *)malloc((size_t)first_object_size);
    if (first_object == NULL) {
        (void)fprintf(stderr, "function pointer object copy failed\n");
        goto cleanup;
    }
    (void)memcpy(first_object, bytes.data, (size_t)first_object_size);
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK) {
        (void)fprintf(stderr, "function pointer object rewind failed\n");
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, output);
    bytes = ctool_buffer_view(output);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat function pointer object") ||
        bytes.size != first_object_size ||
        memcmp(bytes.data, first_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)fprintf(stderr, "function pointer emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/function-pointer-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read function pointer object") ||
        !validate_function_pointer_call_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/local-function-address-object.c", local_address_source,
                               &local_address_unit) ||
        !obj_test_take_unit_snapshot(&local_address_unit, &local_address_snapshot)) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &local_address_unit, output);
    bytes = ctool_buffer_view(output);
    if (!obj_test_check_status(status, CTOOL_OK, "local function address object") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&local_address_snapshot, &local_address_unit) == 0) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/local-function-address-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read local function address object") ||
        !validate_local_function_address_object(&object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/atomic-function-pointer-object.c", atomic_source,
                               &atomic_unit) ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &atomic_unit, output, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "atomic function pointer object")) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(first_object);
    obj_test_dispose_unit_snapshot(&local_address_snapshot);
    if (output != (ctool_buffer_t *)0) {
        ctool_buffer_close(output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("function-pointers: ok");
        return 0;
    }
    return 1;
}

static int validate_function_pointer_cast_object(const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0xc9u, 0xc3u,
        0x55u, 0x89u, 0xe5u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0xc9u, 0xc3u, 0x55u, 0x89u,
        0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0xc9u, 0xc3u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *entry = obj_test_find_symbol(object, "entry");
    const ctool_elf32_symbol_t *change = obj_test_find_symbol(object, "change_signature");
    const ctool_elf32_symbol_t *bits = obj_test_find_symbol(object, "entry_bits");
    const ctool_elf32_symbol_t *restore = obj_test_find_symbol(object, "restore_entry");
    const ctool_elf32_relocation_t *relocation;

    if (text == NULL || rel_text == NULL || entry == NULL || change == NULL || bits == NULL ||
        restore == NULL || object->symbol_count != 5u || object->relocation_count != 1u ||
        text->relocation_count != 1u || text->alignment != 1u ||
        text->contents.size != (ctool_u32)sizeof(expected_text) ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        !obj_test_symbol_matches(entry, entry->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(change, change->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, 13u) ||
        !obj_test_symbol_matches(bits, bits->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 13u, 11u) ||
        !obj_test_symbol_matches(restore, restore->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 24u, 13u)) {
        (void)fprintf(stderr, "function pointer cast object inventory differs\n");
        return 0;
    }
    relocation = &object->relocations[0];
    if (relocation->relocation_section_file_index != rel_text->file_index ||
        relocation->entry_index != 0u ||
        relocation->target_section_file_index != text->file_index || relocation->offset != 17u ||
        relocation->symbol_file_index != entry->file_index ||
        relocation->type != CTOOL_ELF32_R_386_32 || relocation->addend_known != CTOOL_TRUE ||
        relocation->addend != 0) {
        (void)fprintf(stderr, "function pointer cast relocation differs\n");
        return 0;
    }
    return 1;
}

int run_function_pointer_cast_object(const char *host_root) {
    static const char source_text[] = "typedef void (*entry_t)(void);\n"
                                      "typedef void (*argument_entry_t)(unsigned);\n"
                                      "extern void entry(unsigned);\n"
                                      "entry_t change_signature(argument_entry_t value) {\n"
                                      "  return (entry_t)value;\n"
                                      "}\n"
                                      "unsigned entry_bits(void) { return (unsigned)entry; }\n"
                                      "argument_entry_t restore_entry(unsigned value) {\n"
                                      "  return (argument_entry_t)value;\n"
                                      "}\n";
    static const char *const rejected_sources[] = {
        "typedef int (*callback_t)(int);\n"
        "callback_t from_object(void *value) { return (callback_t)value; }\n",
        "typedef int (*callback_t)(int);\n"
        "void *to_object(callback_t value) { return (void *)value; }\n",
        "typedef int (*callback_t)(int);\n"
        "callback_t from_narrow(unsigned char value) {\n"
        "  return (callback_t)value;\n"
        "}\n",
        "typedef int (*callback_t)(int);\n"
        "unsigned long long to_wide(callback_t value) {\n"
        "  return (unsigned long long)value;\n"
        "}\n"};
    static const char *const rejected_paths[] = {
        "/function-pointer-cast-object-from-object.c", "/function-pointer-cast-object-to-object.c",
        "/function-pointer-cast-object-from-narrow.c", "/function-pointer-cast-object-to-wide.c"};
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t rejected_unit;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/function-pointer-cast-object.c", source_text, &unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "function pointer cast buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "function pointer cast object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat function pointer cast object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "function pointer cast objects are not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/function-pointer-cast-object.o");
    object_source.contents = first_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read function pointer cast object") ||
        !validate_function_pointer_cast_object(&object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(rejected_sources) / sizeof(rejected_sources[0]));
         index++) {
        (void)memset(&rejected_unit, 0, sizeof(rejected_unit));
        if (!obj_test_parse_source(job, rejected_paths[index], rejected_sources[index],
                                   &rejected_unit) ||
            !obj_test_expect_object_failure_preserves_unit(
                job, &rejected_unit, failure, CTOOL_ERR_UNSUPPORTED,
                CTOOL_C_IR_DIAG_UNSUPPORTED_CONVERSION,
                "CupidC IR lowering does not yet support this conversion",
                "unsupported function pointer cast object")) {
            goto cleanup;
        }
    }
    passed = 1;

cleanup:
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
        (void)puts("function-pointer-casts: ok");
        return 0;
    }
    return 1;
}
