/**
 * @file bit_fields.cc
 * @brief Check bit-field promotion, stores and mutation.
 *
 * Execute decoded operations to catch changes to neighboring fields.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"

int run_block_enum_object(const char *host_root) {
    static const char enum_source[] =
        "int cursor_constants(void) {\n"
        "  enum { CURSOR_W = 8, CURSOR_H = 10, CURSOR_PAD = 1 };\n"
        "  return CURSOR_W + CURSOR_H + CURSOR_PAD;\n"
        "}\n"
        "int repl_constants(void) {\n"
        "  enum { CC_REPL_LINE_MAX = 512,\n"
        "         CC_REPL_SRC_MAX = 64 * 1024 };\n"
        "  return CC_REPL_LINE_MAX + CC_REPL_SRC_MAX;\n"
        "}\n"
        "int shadow_constant(int input) {\n"
        "  enum { VALUE = 3 };\n"
        "  {\n"
        "    enum { VALUE = 5 };\n"
        "    input += VALUE;\n"
        "  }\n"
        "  return input + VALUE;\n"
        "}\n"
        "int member_constants(void) {\n"
        "  struct Holder { enum { MEMBER_FIRST = 19, MEMBER_LAST = 23 } value; };\n"
        "  return MEMBER_FIRST + MEMBER_LAST;\n"
        "}\n"
        "int parameter_constants(\n"
        "    enum { PARAM_FIRST = 13, PARAM_LAST = 17 } value) {\n"
        "  return value + PARAM_FIRST + PARAM_LAST;\n"
        "}\n"
        "int size_constant(void) {\n"
        "  (void)sizeof(enum SizeTag { SIZE_VALUE = 11 });\n"
        "  return SIZE_VALUE;\n"
        "}\n"
        "int cast_constant(int input) {\n"
        "  return (enum CastTag { CAST_VALUE = 7 })input + CAST_VALUE;\n"
        "}\n"
        "int align_constant(void) {\n"
        "  (void)_Alignof(enum AlignTag { ALIGN_VALUE = 13 });\n"
        "  return ALIGN_VALUE;\n"
        "}\n"
        "int literal_constant(void) {\n"
        "  return (enum LiteralTag { LITERAL_VALUE = 17 }){ LITERAL_VALUE };\n"
        "}\n"
        "int offset_constant(void) {\n"
        "  return __builtin_offsetof(\n"
        "      struct Offset { enum { OFFSET_VALUE = 19 } member;\n"
        "                      int tail; }, tail) + OFFSET_VALUE;\n"
        "}\n"
        "int case_constant(int input) {\n"
        "  switch (input) {\n"
        "  case (enum CaseTag { CASE_VALUE = 23 })23:\n"
        "    return CASE_VALUE;\n"
        "  default:\n"
        "    return 0;\n"
        "  }\n"
        "}\n"
        "int iteration_constant(int input) {\n"
        "  for (; input; (enum IterTag { ITER_VALUE = 29 })input) {\n"
        "    return ITER_VALUE;\n"
        "  }\n"
        "  return 0;\n"
        "}\n"
        "int variadic_constant(int marker, ...) {\n"
        "  __builtin_va_list cursor;\n"
        "  __builtin_va_start(cursor, marker);\n"
        "  int value = __builtin_va_arg(\n"
        "      cursor, enum VaTag { VA_VALUE = 31 });\n"
        "  __builtin_va_end(cursor);\n"
        "  return value + VA_VALUE;\n"
        "}\n"
        "int designator_constant(void) {\n"
        "  int values[1] = {\n"
        "      [sizeof(enum DesignatorTag { DESIGNATOR_VALUE = 0 }) - 4] =\n"
        "          DESIGNATOR_VALUE\n"
        "  };\n"
        "  return values[0];\n"
        "}\n"
        "int literal_designator_constant(void) {\n"
        "  return ((int[1]) {\n"
        "      [sizeof(enum LiteralDesignatorTag {\n"
        "          LITERAL_DESIGNATOR_VALUE = 0 }) - 4] =\n"
        "          LITERAL_DESIGNATOR_VALUE\n"
        "  })[0];\n"
        "}\n";
    static const char direct_source[] =
        "int cursor_constants(void) {\n"
        "  return 8 + 10 + 1;\n"
        "}\n"
        "int repl_constants(void) {\n"
        "  return 512 + 65536;\n"
        "}\n"
        "int shadow_constant(int input) {\n"
        "  {\n"
        "    input += 5;\n"
        "  }\n"
        "  return input + 3;\n"
        "}\n"
        "int member_constants(void) {\n"
        "  return 19 + 23;\n"
        "}\n"
        "int parameter_constants(int value) {\n"
        "  return value + 13 + 17;\n"
        "}\n"
        "int size_constant(void) {\n"
        "  (void)sizeof(int);\n"
        "  return 11;\n"
        "}\n"
        "int cast_constant(int input) {\n"
        "  return (int)input + 7;\n"
        "}\n"
        "int align_constant(void) {\n"
        "  (void)_Alignof(int);\n"
        "  return 13;\n"
        "}\n"
        "int literal_constant(void) {\n"
        "  return (int){ 17 };\n"
        "}\n"
        "int offset_constant(void) {\n"
        "  return __builtin_offsetof(\n"
        "      struct Offset { int member; int tail; }, tail) + 19;\n"
        "}\n"
        "int case_constant(int input) {\n"
        "  switch (input) {\n"
        "  case (int)23:\n"
        "    return 23;\n"
        "  default:\n"
        "    return 0;\n"
        "  }\n"
        "}\n"
        "int iteration_constant(int input) {\n"
        "  for (; input; (int)input) {\n"
        "    return 29;\n"
        "  }\n"
        "  return 0;\n"
        "}\n"
        "int variadic_constant(int marker, ...) {\n"
        "  __builtin_va_list cursor;\n"
        "  __builtin_va_start(cursor, marker);\n"
        "  int value = __builtin_va_arg(cursor, int);\n"
        "  __builtin_va_end(cursor);\n"
        "  return value + 31;\n"
        "}\n"
        "int designator_constant(void) {\n"
        "  int values[1] = { [0] = 0 };\n"
        "  return values[0];\n"
        "}\n"
        "int literal_designator_constant(void) {\n"
        "  return ((int[1]) { [0] = 0 })[0];\n"
        "}\n";
    static const char *const enumerator_names[] = {
        "CURSOR_W",        "CURSOR_H",      "CURSOR_PAD",       "CC_REPL_LINE_MAX",
        "CC_REPL_SRC_MAX", "VALUE",         "MEMBER_FIRST",     "MEMBER_LAST",
        "PARAM_FIRST",     "PARAM_LAST",    "SIZE_VALUE",       "CAST_VALUE",
        "ALIGN_VALUE",     "LITERAL_VALUE", "OFFSET_VALUE",     "CASE_VALUE",
        "ITER_VALUE",      "VA_VALUE",      "DESIGNATOR_VALUE", "LITERAL_DESIGNATOR_VALUE"};
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *enum_output = (ctool_buffer_t *)0;
    ctool_buffer_t *direct_output = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t enum_unit;
    ctool_c_translation_unit_t direct_unit;
    unit_snapshot_t enum_snapshot;
    unit_snapshot_t direct_snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t enum_bytes;
    ctool_bytes_t direct_bytes;
    const ctool_elf32_section_t *text;
    ctool_u32 enumerator_name_count =
        (ctool_u32)(sizeof(enumerator_names) / sizeof(enumerator_names[0]));
    ctool_u32 expression_event_count = 0u;
    ctool_u32 initializer_event_count = 0u;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&enum_unit, 0, sizeof(enum_unit));
    (void)memset(&direct_unit, 0, sizeof(direct_unit));
    (void)memset(&enum_snapshot, 0, sizeof(enum_snapshot));
    (void)memset(&direct_snapshot, 0, sizeof(direct_snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/block-enum-object.c", enum_source, CTOOL_TRUE,
                                    &enum_unit) ||
        !obj_test_parse_source_mode(job, "/block-enum-object.c", direct_source, CTOOL_TRUE,
                                    &direct_unit) ||
        enum_unit.block_binding_count != 24u || direct_unit.block_binding_count != 3u ||
        enum_unit.function_definition_count != 15u ||
        enum_unit.function_definitions[3].first_block_binding != 7u ||
        enum_unit.function_definitions[3].block_binding_count != 0u ||
        enum_unit.function_definitions[4].first_block_binding != 9u ||
        enum_unit.function_definitions[4].block_binding_count != 2u ||
        enum_unit.function_definitions[12].first_block_binding != 18u ||
        enum_unit.function_definitions[12].block_binding_count != 0u ||
        enum_unit.function_definitions[13].first_block_binding != 21u ||
        enum_unit.function_definitions[13].block_binding_count != 0u ||
        enum_unit.function_definitions[14].first_block_binding != 23u ||
        enum_unit.function_definitions[14].block_binding_count != 0u ||
        !obj_test_take_unit_snapshot(&enum_unit, &enum_snapshot) ||
        !obj_test_take_unit_snapshot(&direct_unit, &direct_snapshot)) {
        goto cleanup;
    }
    for (index = 0u; index < enum_unit.block_binding_count; index++) {
        const ctool_c_block_binding_t *binding = &enum_unit.block_bindings[index];
        if (binding->kind == CTOOL_C_BINDING_ENUMERATOR) {
            if (binding->storage != CTOOL_C_STORAGE_NONE ||
                binding->linkage_binding != CTOOL_C_AST_NONE ||
                binding->initializer != CTOOL_C_AST_NONE) {
                (void)fprintf(stderr, "block enum object metadata differs\n");
                goto cleanup;
            }
            if (index >= 11u) {
                const ctool_c_expression_t *expression;
                ctool_u32 expected_child_offset = index == 20u ? 1u : 0u;
                if (index == 22u || index == 23u) {
                    const ctool_c_initializer_t *initializer;
                    if (binding->activation_expression != CTOOL_C_AST_NONE ||
                        binding->activation_initializer >= enum_unit.initializer_count) {
                        (void)fprintf(stderr, "block enum object initializer event differs\n");
                        goto cleanup;
                    }
                    initializer = &enum_unit.initializers[binding->activation_initializer];
                    if (initializer->first_block_binding != index ||
                        initializer->block_binding_count != 1u) {
                        (void)fprintf(stderr, "block enum object initializer ownership differs\n");
                        goto cleanup;
                    }
                    initializer_event_count++;
                    continue;
                }
                if (binding->activation_expression >= enum_unit.expression_count ||
                    binding->activation_initializer != CTOOL_C_AST_NONE) {
                    (void)fprintf(stderr, "block enum object event index differs\n");
                    goto cleanup;
                }
                expression = &enum_unit.expressions[binding->activation_expression];
                if (expression->first_block_binding != index ||
                    expression->block_binding_count != 1u ||
                    expression->block_binding_child_offset != expected_child_offset) {
                    (void)fprintf(stderr, "block enum object event ownership differs\n");
                    goto cleanup;
                }
                expression_event_count++;
            } else if (binding->activation_expression != CTOOL_C_AST_NONE ||
                       binding->activation_initializer != CTOOL_C_AST_NONE) {
                (void)fprintf(stderr, "block enum declaration event metadata differs\n");
                goto cleanup;
            }
        } else if (binding->kind != CTOOL_C_BINDING_OBJECT ||
                   (index != 18u && index != 19u && index != 21u) ||
                   binding->activation_expression != CTOOL_C_AST_NONE ||
                   binding->activation_initializer != CTOOL_C_AST_NONE) {
            (void)fprintf(stderr, "block enum object metadata differs\n");
            goto cleanup;
        }
    }
    if (expression_event_count != 8u || initializer_event_count != 2u) {
        (void)fprintf(stderr, "block enum object event count differs\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &enum_output);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &direct_output);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "block enum object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &enum_unit, enum_output,
                                                       "block enum object emission") ||
        !obj_test_expect_object_success_preserves_unit(job, &direct_unit, direct_output,
                                                       "literal object emission")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    enum_bytes = ctool_buffer_view(enum_output);
    direct_bytes = ctool_buffer_view(direct_output);
    if (enum_bytes.size == 0u || enum_bytes.size != direct_bytes.size ||
        memcmp(enum_bytes.data, direct_bytes.data, (size_t)enum_bytes.size) != 0) {
        ctool_u32 mismatch = 0u;
        ctool_u32 common =
            enum_bytes.size < direct_bytes.size ? enum_bytes.size : direct_bytes.size;
        while (mismatch < common && enum_bytes.data[mismatch] == direct_bytes.data[mismatch]) {
            mismatch++;
        }
        (void)fprintf(stderr, "block enums changed the emitted object at %u (%u/%u)\n", mismatch,
                      enum_bytes.size, direct_bytes.size);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/block-enum-object.o");
    object_source.contents = enum_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    text = status == CTOOL_OK ? obj_test_find_section(&object, ".text")
                              : (const ctool_elf32_section_t *)0;
    if (!obj_test_check_status(status, CTOOL_OK, "read block enum object") ||
        text == (const ctool_elf32_section_t *)0 || text->contents.size == 0u ||
        object.relocation_count != 0u ||
        obj_test_find_symbol(&object, "cursor_constants") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "repl_constants") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "shadow_constant") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "member_constants") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "parameter_constants") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "size_constant") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "cast_constant") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "align_constant") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "literal_constant") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "offset_constant") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "case_constant") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "iteration_constant") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "variadic_constant") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "designator_constant") == (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "literal_designator_constant") ==
            (const ctool_elf32_symbol_t *)0) {
        (void)fprintf(stderr, "block enum ELF inventory differs\n");
        goto cleanup;
    }
    for (index = 0u; index < enumerator_name_count; index++) {
        if (obj_test_find_symbol(&object, enumerator_names[index]) !=
            (const ctool_elf32_symbol_t *)0) {
            (void)fprintf(stderr, "block enum created an ELF symbol\n");
            goto cleanup;
        }
    }
    passed = 1;

cleanup:
    obj_test_dispose_unit_snapshot(&direct_snapshot);
    obj_test_dispose_unit_snapshot(&enum_snapshot);
    if (direct_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(direct_output);
    }
    if (enum_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(enum_output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("block-enums: ok");
        return 0;
    }
    return 1;
}

static int bit_field_promotion_oracle_execute(ctool_job_t *job, const ctool_elf32_section_t *text,
                                              const ctool_elf32_symbol_t *symbol,
                                              ctool_u32 initial_storage, ctool_u32 second_argument,
                                              ctool_u32 *result) {
    narrow_oracle_machine_t machine;
    const ctool_u32 object_address = 32u;
    ctool_u32 cursor = 0u;
    ctool_u32 observed;
    ctool_bool returned = CTOOL_FALSE;
    if (job == NULL || text == NULL || symbol == NULL || result == NULL ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    (void)memset(&machine, 0xcd, sizeof(machine));
    machine.registers[NARROW_ORACLE_ESP] = NARROW_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = 64u;
    if (!narrow_oracle_write_memory(&machine, object_address, 32u, initial_storage) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, 0x13579bdfu) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u, 32u,
                                    object_address) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 8u, 32u,
                                    second_argument)) {
        return 0;
    }
    while (cursor < symbol->size && returned == CTOOL_FALSE) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u ||
            !narrow_oracle_step(&machine, &decoded.instruction, &returned)) {
            (void)fprintf(stderr, "bit-field promotion oracle stopped at %u on %s\n",
                          (unsigned)cursor,
                          status == CTOOL_OK && decoded.kind == CTOOL_X86_DECODE_KNOWN
                              ? ctool_x86_mnemonic_name(decoded.instruction.mnemonic).data
                              : "invalid instruction");
            return 0;
        }
        cursor += decoded.consumed;
    }
    if (returned == CTOOL_FALSE || cursor != symbol->size ||
        machine.registers[NARROW_ORACLE_ESP] != NARROW_ORACLE_INITIAL_ESP ||
        machine.registers[NARROW_ORACLE_EBP] != 64u ||
        machine.registers[NARROW_ORACLE_EBX] != 0xcdcdcdcdu ||
        machine.registers[NARROW_ORACLE_ESI] != 0xcdcdcdcdu ||
        machine.registers[NARROW_ORACLE_EDI] != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, object_address, 32u, &observed) ||
        observed != initial_storage ||
        !narrow_oracle_read_memory(&machine, object_address - 4u, 32u, &observed) ||
        observed != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, object_address + 4u, 32u, &observed) ||
        observed != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, &observed) ||
        observed != 0x13579bdfu ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u, 32u, &observed) ||
        observed != object_address ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 8u, 32u, &observed) ||
        observed != second_argument) {
        return 0;
    }
    *result = machine.registers[NARROW_ORACLE_EAX];
    return 1;
}

static int validate_bit_field_promotion_object(ctool_job_t *job,
                                               const ctool_elf32_object_t *object) {
    typedef struct {
        const char *name;
        const ctool_u8 *bytes;
        ctool_u32 byte_count;
        const ctool_x86_mnemonic_t *instructions;
        ctool_u32 instruction_count;
        ctool_u32 offset;
    } bit_field_promotion_function_t;

    typedef struct {
        const char *name;
        ctool_u32 storage;
        ctool_u32 second_argument;
        ctool_u32 expected;
    } bit_field_promotion_case_t;

    static const ctool_u8 shift_red_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u,
        0x8bu, 0x00u, 0xc1u, 0xe0u, 0x08u, 0xc1u, 0xe8u, 0x18u, 0x50u, 0x68u, 0x03u,
        0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0xd3u, 0xf8u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t shift_red_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_SHL,   CTOOL_X86_MN_SHR,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_SAR,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u8 mask_green_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u,
        0x8bu, 0x00u, 0xc1u, 0xe0u, 0x10u, 0xc1u, 0xe8u, 0x18u, 0x50u, 0x68u, 0xfcu,
        0x00u, 0x00u, 0x00u, 0x59u, 0x58u, 0x21u, 0xc8u, 0x50u, 0x68u, 0x03u, 0x00u,
        0x00u, 0x00u, 0x59u, 0x58u, 0xd3u, 0xe0u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t mask_green_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_SHL,  CTOOL_X86_MN_SHR,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_AND,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_SHL,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    static const ctool_u8 shift_blue_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x8bu,
        0x00u, 0xc1u, 0xe0u, 0x18u, 0xc1u, 0xe8u, 0x18u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u,
        0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0xd3u, 0xe0u, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t shift_blue_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_SHL,   CTOOL_X86_MN_SHR,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_POP,
        CTOOL_X86_MN_SHL,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const bit_field_promotion_function_t functions[] = {
        {"shift_red", shift_red_bytes, (ctool_u32)sizeof(shift_red_bytes), shift_red_instructions,
         (ctool_u32)(sizeof(shift_red_instructions) / sizeof(shift_red_instructions[0])), 0u},
        {"mask_green", mask_green_bytes, (ctool_u32)sizeof(mask_green_bytes),
         mask_green_instructions,
         (ctool_u32)(sizeof(mask_green_instructions) / sizeof(mask_green_instructions[0])), 33u},
        {"shift_blue", shift_blue_bytes, (ctool_u32)sizeof(shift_blue_bytes),
         shift_blue_instructions,
         (ctool_u32)(sizeof(shift_blue_instructions) / sizeof(shift_blue_instructions[0])), 76u}};
    static const bit_field_promotion_case_t cases[] = {
        {"shift_red", 0x00ff0000u, 0u, 31u},
        {"shift_red", 0x00800000u, 0u, 16u},
        {"shift_red", 0x00000000u, 0u, 0u},
        {"mask_green", 0x0000ff00u, 0u, 0x7e0u},
        {"mask_green", 0x00000300u, 0u, 0u},
        {"shift_blue", 0x0000007eu, 4u, 0x7e0u},
        {"shift_blue", 0x00000001u, 30u, 0x40000000u},
        {"shift_blue", 0x00000000u, 31u, 0u}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 index;
    if (job == NULL || object == NULL || text == NULL || text->contents.data == NULL ||
        text->contents.size != 111u || text->relocation_count != 0u ||
        object->relocation_count != 0u || object->symbol_count != 4u) {
        (void)fprintf(stderr,
                      "bit-field promotion ELF inventory differs: text=%u "
                      "symbols=%u relocations=%u\n",
                      text == NULL ? 0u : (unsigned)text->contents.size,
                      object == NULL ? 0u : (unsigned)object->symbol_count,
                      object == NULL ? 0u : (unsigned)object->relocation_count);
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(functions) / sizeof(functions[0])); index++) {
        const bit_field_promotion_function_t *expected = &functions[index];
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, expected->name);
        if (symbol == NULL ||
            !obj_test_symbol_matches(symbol, symbol->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                     CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                     text->file_index, expected->offset, expected->byte_count) ||
            !obj_test_decode_function(job, text, symbol, expected->instructions,
                                      expected->instruction_count, expected->bytes,
                                      expected->byte_count, NULL, 0u, expected->name)) {
            (void)fprintf(stderr, "bit-field promotion function %s differs\n", expected->name);
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cases) / sizeof(cases[0])); index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, cases[index].name);
        ctool_u32 result = 0u;
        if (symbol == NULL ||
            !bit_field_promotion_oracle_execute(job, text, symbol, cases[index].storage,
                                                cases[index].second_argument, &result) ||
            result != cases[index].expected) {
            (void)fprintf(stderr,
                          "bit-field promotion result %s case %u differs: "
                          "eax=%08x\n",
                          cases[index].name, (unsigned)index, (unsigned)result);
            return 0;
        }
    }
    return 1;
}

int run_bit_field_promotion_object(const char *host_root) {
    static const char source[] = "struct color {\n"
                                 "  unsigned int b : 8;\n"
                                 "  unsigned int g : 8;\n"
                                 "  unsigned int r : 8;\n"
                                 "  unsigned int a : 8;\n"
                                 "};\n"
                                 "int shift_red(struct color *state) {\n"
                                 "  return state->r >> 3;\n"
                                 "}\n"
                                 "int mask_green(struct color *state) {\n"
                                 "  return (state->g & 0xFC) << 3;\n"
                                 "}\n"
                                 "int shift_blue(struct color *state, int offset) {\n"
                                 "  return state->b << offset;\n"
                                 "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_buffer_t *output = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t bytes;
    ctool_u8 *first_object = NULL;
    ctool_u32 first_object_size = 0u;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_bit_field_promotion_active_sources_are_unchanged(job) ||
        !obj_test_parse_source(job, "/bit-field-promotion-object.c", source, &unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &output);
    if (!obj_test_check_status(status, CTOOL_OK, "bit-field promotion object buffer") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, output,
                                                       "bit-field promotion object emission")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    first_object_size = bytes.size;
    first_object = (ctool_u8 *)malloc((size_t)first_object_size);
    if (first_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(first_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, output, "repeat bit-field promotion object emission")) {
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    if (bytes.size != first_object_size ||
        memcmp(bytes.data, first_object, (size_t)bytes.size) != 0) {
        (void)fprintf(stderr, "bit-field promotion object is not deterministic\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    if (!obj_test_check_status(status, CTOOL_OK, "limited bit-field promotion buffer") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &unit, limited, CTOOL_ERR_LIMIT, CTOOL_C_EMIT_DIAG_LIMIT,
            "CupidC object emission exceeded a configured resource limit",
            "limited bit-field promotion object") ||
        ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, output, "recovered bit-field promotion object emission")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    if (bytes.size != first_object_size ||
        memcmp(bytes.data, first_object, (size_t)bytes.size) != 0) {
        (void)fprintf(stderr, "bit-field promotion recovery changed the object\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/bit-field-promotion-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read bit-field promotion object") ||
        !validate_bit_field_promotion_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(first_object);
    if (limited != (ctool_buffer_t *)0) {
        ctool_buffer_close(limited);
    }
    if (output != (ctool_buffer_t *)0) {
        ctool_buffer_close(output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("bit-field-promotions: ok");
        return 0;
    }
    return 1;
}

static int bit_field_store_oracle_execute(ctool_job_t *job, const ctool_elf32_section_t *text,
                                          const ctool_elf32_symbol_t *symbol,
                                          ctool_u32 initial_storage, ctool_u32 value,
                                          ctool_u32 *result, ctool_u32 *stored_value) {
    narrow_oracle_machine_t machine;
    const ctool_u32 object_address = 32u;
    ctool_u32 cursor = 0u;
    ctool_u32 observed;
    ctool_bool returned = CTOOL_FALSE;
    if (job == NULL || text == NULL || symbol == NULL || result == NULL || stored_value == NULL ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    (void)memset(&machine, 0xcd, sizeof(machine));
    machine.registers[NARROW_ORACLE_ESP] = NARROW_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = 64u;
    if (!narrow_oracle_write_memory(&machine, object_address, 32u, initial_storage) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, 0x13579bdfu) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u, 32u,
                                    object_address) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 8u, 32u, value)) {
        return 0;
    }
    while (cursor < symbol->size && returned == CTOOL_FALSE) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u ||
            !narrow_oracle_step(&machine, &decoded.instruction, &returned)) {
            (void)fprintf(stderr, "bit-field store oracle stopped at %u on %s\n", (unsigned)cursor,
                          status == CTOOL_OK && decoded.kind == CTOOL_X86_DECODE_KNOWN
                              ? ctool_x86_mnemonic_name(decoded.instruction.mnemonic).data
                              : "invalid instruction");
            return 0;
        }
        cursor += decoded.consumed;
    }
    if (returned == CTOOL_FALSE || cursor != symbol->size ||
        machine.registers[NARROW_ORACLE_ESP] != NARROW_ORACLE_INITIAL_ESP ||
        machine.registers[NARROW_ORACLE_EBP] != 64u ||
        !narrow_oracle_read_memory(&machine, object_address, 32u, stored_value) ||
        !narrow_oracle_read_memory(&machine, object_address - 4u, 32u, &observed) ||
        observed != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, object_address + 4u, 32u, &observed) ||
        observed != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, &observed) ||
        observed != 0x13579bdfu ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u, 32u, &observed) ||
        observed != object_address ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 8u, 32u, &observed) ||
        observed != value) {
        return 0;
    }
    *result = machine.registers[NARROW_ORACLE_EAX];
    return 1;
}

static int validate_bit_field_store_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                             const ctool_elf32_symbol_t *symbol,
                                             ctool_u32 expected_and, ctool_u32 expected_or,
                                             ctool_u32 expected_shl, ctool_u32 expected_sar,
                                             ctool_u32 expected_storage_loads) {
    ctool_u32 cursor = 0u;
    ctool_u32 and_count = 0u;
    ctool_u32 or_count = 0u;
    ctool_u32 shl_count = 0u;
    ctool_u32 sar_count = 0u;
    ctool_u32 storage_loads = 0u;
    ctool_u32 storage_stores = 0u;
    ctool_u32 returns = 0u;
    if (job == NULL || text == NULL || symbol == NULL || symbol->size == 0u ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value) {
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
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "bit-field store decode failed at %u\n", (unsigned)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_AND) {
            and_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_OR) {
            or_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SHL) {
            shl_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SAR) {
            sar_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_RET) {
            returns++;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
            instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
            instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
            instruction->operands[0].as.reg.index == NARROW_ORACLE_EAX &&
            instruction->operands[1].kind == CTOOL_X86_OPERAND_MEMORY &&
            instruction->operands[1].width_bits == 32u &&
            instruction->operands[1].as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
            (instruction->operands[1].as.memory.base.index == NARROW_ORACLE_EAX ||
             instruction->operands[1].as.memory.base.index == NARROW_ORACLE_EBP)) {
            storage_loads++;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
            instruction->operands[0].kind == CTOOL_X86_OPERAND_MEMORY &&
            instruction->operands[0].width_bits == 32u &&
            instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER &&
            instruction->operands[1].as.reg.class_id == CTOOL_X86_REG_GPR32) {
            storage_stores++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != symbol->size || and_count != expected_and || or_count != expected_or ||
        shl_count != expected_shl || sar_count != expected_sar ||
        storage_loads != expected_storage_loads || storage_stores != 1u || returns != 1u) {
        (void)fprintf(stderr,
                      "bit-field store instruction inventory differs: "
                      "and=%u or=%u shl=%u sar=%u loads=%u stores=%u returns=%u\n",
                      (unsigned)and_count, (unsigned)or_count, (unsigned)shl_count,
                      (unsigned)sar_count, (unsigned)storage_loads, (unsigned)storage_stores,
                      (unsigned)returns);
        return 0;
    }
    return 1;
}

static int validate_bit_field_store_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    typedef struct {
        const char *name;
        ctool_u32 and_count;
        ctool_u32 or_count;
        ctool_u32 shl_count;
        ctool_u32 sar_count;
        ctool_u32 storage_loads;
    } bit_field_function_t;

    typedef struct {
        const char *name;
        ctool_u32 initial_storage;
        ctool_u32 value;
        ctool_u32 expected_result;
        ctool_u32 expected_storage;
    } bit_field_case_t;

    static const bit_field_function_t functions[] = {{"write_red", 2u, 1u, 1u, 0u, 3u},
                                                     {"write_delta", 2u, 1u, 2u, 1u, 3u},
                                                     {"write_whole", 0u, 0u, 0u, 0u, 2u},
                                                     {"write_indexed_red", 2u, 1u, 1u, 0u, 3u}};
    static const bit_field_case_t cases[] = {
        {"write_red", 0xa5b6c7d8u, 0x123u, 0x23u, 0xa523c7d8u},
        {"write_red", 0xa5b6c7d8u, 0xffffffffu, 0xffu, 0xa5ffc7d8u},
        {"write_delta", 0xa5b6c7d8u, 0x1fu, 0xffffffffu, 0xa5b6dfd8u},
        {"write_delta", 0xa5b6c7d8u, 0x12u, 0xfffffff2u, 0xa5b6d2d8u},
        {"write_delta", 0xa5b6c7d8u, 0x0fu, 0x0fu, 0xa5b6cfd8u},
        {"write_whole", 0xa5b6c7d8u, 0x12345678u, 0x12345678u, 0x12345678u}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *colors = obj_test_find_symbol(object, "colors");
    ctool_u32 expected_offset = 0u;
    ctool_u32 index;
    if (job == NULL || object == NULL || text == NULL || bss == NULL || rel_text == NULL ||
        colors == NULL || text->contents.data == NULL || text->contents.size == 0u ||
        text->relocation_count != 1u || object->relocation_count != 1u ||
        bss->type != CTOOL_ELF32_SHT_NOBITS || bss->alignment != 4u || bss->size != 1024u ||
        bss->contents.size != 0u ||
        !obj_test_symbol_matches(colors, colors->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 bss->file_index, 0u, 1024u) ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].symbol_file_index != colors->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != 0) {
        (void)fprintf(stderr, "bit-field store ELF inventory differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(functions) / sizeof(functions[0])); index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, functions[index].name);
        if (symbol == NULL || symbol->binding != CTOOL_ELF32_BIND_GLOBAL ||
            symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            symbol->section_file_index != text->file_index || symbol->value != expected_offset ||
            !validate_bit_field_store_function(
                job, text, symbol, functions[index].and_count, functions[index].or_count,
                functions[index].shl_count, functions[index].sar_count,
                functions[index].storage_loads)) {
            (void)fprintf(stderr, "bit-field store function %s differs\n", functions[index].name);
            return 0;
        }
        expected_offset += symbol->size;
    }
    if (expected_offset != text->contents.size) {
        (void)fprintf(stderr, "bit-field store text coverage differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cases) / sizeof(cases[0])); index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, cases[index].name);
        ctool_u32 result = 0u;
        ctool_u32 stored_value = 0u;
        if (symbol == NULL ||
            !bit_field_store_oracle_execute(job, text, symbol, cases[index].initial_storage,
                                            cases[index].value, &result, &stored_value) ||
            result != cases[index].expected_result ||
            stored_value != cases[index].expected_storage) {
            (void)fprintf(stderr,
                          "bit-field store result %s case %u differs: eax=%08x "
                          "storage=%08x\n",
                          cases[index].name, (unsigned)index, (unsigned)result,
                          (unsigned)stored_value);
            return 0;
        }
    }
    return 1;
}

int run_bit_field_store_object(const char *host_root) {
    static const char source[] = "typedef unsigned int uint32_t;\n"
                                 "struct color {\n"
                                 "  uint32_t b : 8;\n"
                                 "  uint32_t g : 8;\n"
                                 "  uint32_t r : 8;\n"
                                 "  uint32_t a : 8;\n"
                                 "};\n"
                                 "struct signed_flags {\n"
                                 "  unsigned int pad : 8;\n"
                                 "  signed int delta : 5;\n"
                                 "  unsigned int rest : 19;\n"
                                 "};\n"
                                 "struct whole { unsigned int value : 32; };\n"
                                 "static struct color colors[256];\n"
                                 "uint32_t write_red(struct color *state, uint32_t value) {\n"
                                 "  return state->r = value;\n"
                                 "}\n"
                                 "int write_delta(struct signed_flags *state, int value) {\n"
                                 "  return state->delta = value;\n"
                                 "}\n"
                                 "uint32_t write_whole(struct whole *state, uint32_t value) {\n"
                                 "  return state->value = value;\n"
                                 "}\n"
                                 "uint32_t write_indexed_red(uint32_t index, uint32_t value) {\n"
                                 "  return colors[index].r = value;\n"
                                 "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_buffer_t *output = (ctool_buffer_t *)0;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t bytes;
    ctool_u8 *first_object = NULL;
    ctool_u32 first_object_size = 0u;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_source_contains(
            job, "/kernel/doom/src/i_video.h", "load active Doom video header",
            "the active Doom color record changed", "struct color {", NULL) ||
        !obj_test_active_source_contains(job, "/kernel/doom/src/i_video.cc",
                                         "load active Doom video source",
                                         "the active Doom bit-field write changed",
                                         "colors[i].r = gammatable[usegamma][*palette++];", NULL) ||
        !obj_test_parse_source(job, "/bit-field-store-object.c", source, &unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &output);
    if (!obj_test_check_status(status, CTOOL_OK, "bit-field store object buffer") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, output,
                                                       "bit-field store object emission")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    first_object_size = bytes.size;
    first_object = (ctool_u8 *)malloc((size_t)first_object_size);
    if (first_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(first_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, output,
                                                       "repeat bit-field store object emission")) {
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    if (bytes.size != first_object_size ||
        memcmp(bytes.data, first_object, (size_t)bytes.size) != 0) {
        (void)fprintf(stderr, "bit-field store object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/bit-field-store-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read bit-field store object") ||
        !validate_bit_field_store_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(first_object);
    if (output != (ctool_buffer_t *)0) {
        ctool_buffer_close(output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("bit-field-stores: ok");
        return 0;
    }
    return 1;
}

static int validate_bit_field_mutation_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                                const ctool_elf32_symbol_t *symbol,
                                                ctool_u32 expected_eax_indirect_loads,
                                                ctool_u32 expected_memory_stores) {
    ctool_u32 cursor = 0u;
    ctool_u32 eax_indirect_loads = 0u;
    ctool_u32 memory_stores = 0u;
    ctool_u32 returns = 0u;
    if (job == NULL || text == NULL || symbol == NULL || symbol->size == 0u ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value) {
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
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "bit-field mutation decode failed at %u\n", (unsigned)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
            instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
            instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
            instruction->operands[0].as.reg.index == NARROW_ORACLE_EAX &&
            instruction->operands[1].kind == CTOOL_X86_OPERAND_MEMORY &&
            instruction->operands[1].width_bits == 32u &&
            instruction->operands[1].as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
            (instruction->operands[1].as.memory.base.index == NARROW_ORACLE_EAX ||
             instruction->operands[1].as.memory.base.index == NARROW_ORACLE_EBP)) {
            eax_indirect_loads++;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
            instruction->operands[0].kind == CTOOL_X86_OPERAND_MEMORY &&
            instruction->operands[0].width_bits == 32u &&
            instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER &&
            instruction->operands[1].as.reg.class_id == CTOOL_X86_REG_GPR32) {
            memory_stores++;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_RET) {
            returns++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != symbol->size || eax_indirect_loads != expected_eax_indirect_loads ||
        memory_stores != expected_memory_stores || returns != 1u) {
        (void)fprintf(stderr,
                      "bit-field mutation instruction inventory differs: "
                      "loads=%u stores=%u returns=%u\n",
                      (unsigned)eax_indirect_loads, (unsigned)memory_stores, (unsigned)returns);
        return 0;
    }
    return 1;
}

static int validate_bit_field_designator_side_effect(ctool_job_t *job,
                                                     const ctool_elf32_object_t *object,
                                                     const ctool_elf32_section_t *text) {
    narrow_oracle_machine_t machine;
    const ctool_elf32_symbol_t *symbol =
        obj_test_find_symbol(object, "indexed_postfix_increment_once");
    const ctool_u32 array_address = 32u;
    const ctool_u32 index_address = 48u;
    ctool_u32 cursor = 0u;
    ctool_u32 observed;
    ctool_bool returned = CTOOL_FALSE;
    if (job == NULL || object == NULL || text == NULL || symbol == NULL ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    (void)memset(&machine, 0xcd, sizeof(machine));
    machine.registers[NARROW_ORACLE_ESP] = NARROW_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = 64u;
    if (!narrow_oracle_write_memory(&machine, array_address, 32u, 0x11223344u) ||
        !narrow_oracle_write_memory(&machine, array_address + 4u, 32u, 0xa5b6c7ffu) ||
        !narrow_oracle_write_memory(&machine, index_address, 32u, 1u) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, 0x13579bdfu) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u, 32u, array_address) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 8u, 32u, index_address)) {
        return 0;
    }
    while (cursor < symbol->size && returned == CTOOL_FALSE) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u ||
            !narrow_oracle_step(&machine, &decoded.instruction, &returned)) {
            (void)fprintf(stderr, "bit-field designator oracle stopped at %u\n", (unsigned)cursor);
            return 0;
        }
        cursor += decoded.consumed;
    }
    if (returned == CTOOL_FALSE || cursor != symbol->size ||
        machine.registers[NARROW_ORACLE_EAX] != 7u ||
        machine.registers[NARROW_ORACLE_ESP] != NARROW_ORACLE_INITIAL_ESP ||
        machine.registers[NARROW_ORACLE_EBP] != 64u ||
        !narrow_oracle_read_memory(&machine, array_address, 32u, &observed) ||
        observed != 0x11223344u ||
        !narrow_oracle_read_memory(&machine, array_address + 4u, 32u, &observed) ||
        observed != 0xa5b6c78fu ||
        !narrow_oracle_read_memory(&machine, index_address, 32u, &observed) || observed != 2u ||
        !narrow_oracle_read_memory(&machine, array_address - 4u, 32u, &observed) ||
        observed != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, array_address + 8u, 32u, &observed) ||
        observed != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, index_address - 4u, 32u, &observed) ||
        observed != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, index_address + 4u, 32u, &observed) ||
        observed != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, &observed) ||
        observed != 0x13579bdfu ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u, 32u, &observed) ||
        observed != array_address ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 8u, 32u, &observed) ||
        observed != index_address) {
        (void)fprintf(stderr, "bit-field designator side effect differs\n");
        return 0;
    }
    return 1;
}

static int validate_bit_field_mutation_results(ctool_job_t *job, const ctool_elf32_object_t *object,
                                               const ctool_elf32_section_t *text) {
    typedef struct {
        const char *name;
        ctool_u32 initial_storage;
        ctool_u32 right;
        ctool_u32 expected_result;
        ctool_u32 expected_storage;
    } bit_field_mutation_case_t;

    static const bit_field_mutation_case_t cases[] = {
        {"prefix_increment", 0xa5b6c7ffu, 0u, 0u, 0xa5b6c78fu},
        {"prefix_decrement", 0xa5b6c78fu, 0u, 7u, 0xa5b6c7ffu},
        {"postfix_increment", 0xa5b6c7ffu, 0u, 7u, 0xa5b6c78fu},
        {"postfix_decrement", 0xa5b6c78fu, 0u, 0u, 0xa5b6c7ffu},
        {"multiply_field", 0xa5b6c7bfu, 3u, 1u, 0xa5b6c79fu},
        {"divide_field", 0xa5b6c7ffu, 2u, 3u, 0xa5b6c7bfu},
        {"remainder_field", 0xa5b6c7ffu, 4u, 3u, 0xa5b6c7bfu},
        {"add_field", 0xa5b6c7efu, 5u, 3u, 0xa5b6c7bfu},
        {"subtract_field", 0xa5b6c79fu, 3u, 6u, 0xa5b6c7efu},
        {"shift_left_field", 0xa5b6c7bfu, 2u, 4u, 0xa5b6c7cfu},
        {"shift_right_field", 0xa5b6c7efu, 1u, 3u, 0xa5b6c7bfu},
        {"and_field", 0xa5b6c7ffu, 2u, 2u, 0xa5b6c7afu},
        {"xor_field", 0xa5b6c7dfu, 3u, 6u, 0xa5b6c7efu},
        {"or_field", 0xa5b6c79fu, 4u, 5u, 0xa5b6c7dfu},
        {"signed_prefix_decrement", 0xa5b6c7cfu, 0u, 3u, 0xa5b6c7bfu},
        {"signed_postfix_increment", 0xa5b6c7bfu, 0u, 3u, 0xa5b6c7cfu},
        {"signed_add_field", 0xa5b6c7efu, 1u, 0xffffffffu, 0xa5b6c7ffu},
        {"whole_prefix_increment", 0xffffffffu, 0u, 0u, 0u},
        {"whole_postfix_increment", 0xffffffffu, 0u, 0xffffffffu, 0u}};
    ctool_u32 index;
    for (index = 0u; index < (ctool_u32)(sizeof(cases) / sizeof(cases[0])); index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, cases[index].name);
        ctool_u32 result = 0u;
        ctool_u32 stored_value = 0u;
        if (symbol == NULL ||
            !bit_field_store_oracle_execute(job, text, symbol, cases[index].initial_storage,
                                            cases[index].right, &result, &stored_value) ||
            result != cases[index].expected_result ||
            stored_value != cases[index].expected_storage) {
            (void)fprintf(stderr,
                          "bit-field mutation result %s case %u differs: "
                          "eax=%08x storage=%08x\n",
                          cases[index].name, (unsigned)index, (unsigned)result,
                          (unsigned)stored_value);
            return 0;
        }
    }
    return validate_bit_field_designator_side_effect(job, object, text);
}

static int validate_bit_field_mutation_object(ctool_job_t *job,
                                              const ctool_elf32_object_t *object) {
    typedef struct {
        const char *name;
        ctool_u32 eax_indirect_loads;
        ctool_u32 memory_stores;
    } bit_field_mutation_function_t;

    static const bit_field_mutation_function_t functions[] = {
        {"prefix_increment", 3u, 1u},
        {"prefix_decrement", 3u, 1u},
        {"postfix_increment", 3u, 1u},
        {"postfix_decrement", 3u, 1u},
        {"indexed_postfix_increment_once", 5u, 2u},
        {"multiply_field", 4u, 1u},
        {"divide_field", 4u, 1u},
        {"remainder_field", 4u, 1u},
        {"add_field", 4u, 1u},
        {"subtract_field", 4u, 1u},
        {"shift_left_field", 4u, 1u},
        {"shift_right_field", 4u, 1u},
        {"and_field", 4u, 1u},
        {"xor_field", 4u, 1u},
        {"or_field", 4u, 1u},
        {"signed_prefix_decrement", 3u, 1u},
        {"signed_postfix_increment", 3u, 1u},
        {"signed_add_field", 4u, 1u},
        {"whole_prefix_increment", 2u, 1u},
        {"whole_postfix_increment", 2u, 1u}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 expected_offset = 0u;
    ctool_u32 index;
    if (job == NULL || object == NULL || text == NULL || text->contents.data == NULL ||
        text->contents.size != 1287u || text->relocation_count != 0u ||
        object->relocation_count != 0u || object->symbol_count != 21u) {
        (void)fprintf(stderr,
                      "bit-field mutation ELF inventory differs: text=%u "
                      "symbols=%u relocations=%u\n",
                      text == NULL ? 0u : (unsigned)text->contents.size,
                      object == NULL ? 0u : (unsigned)object->symbol_count,
                      object == NULL ? 0u : (unsigned)object->relocation_count);
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(functions) / sizeof(functions[0])); index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, functions[index].name);
        if (symbol == NULL || symbol->binding != CTOOL_ELF32_BIND_GLOBAL ||
            symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            symbol->section_file_index != text->file_index || symbol->value != expected_offset ||
            !validate_bit_field_mutation_function(job, text, symbol,
                                                  functions[index].eax_indirect_loads,
                                                  functions[index].memory_stores)) {
            (void)fprintf(stderr, "bit-field mutation function %s differs\n",
                          functions[index].name);
            return 0;
        }
        expected_offset += symbol->size;
    }
    if (expected_offset != text->contents.size) {
        (void)fprintf(stderr, "bit-field mutation text coverage differs\n");
        return 0;
    }
    return validate_bit_field_mutation_results(job, object, text);
}

int run_bit_field_mutation_object(const char *host_root) {
    static const char source[] =
        "struct flags {\n"
        "  unsigned int before : 4;\n"
        "  unsigned int value : 3;\n"
        "  unsigned int after : 25;\n"
        "};\n"
        "unsigned int prefix_increment(struct flags *state) {\n"
        "  return ++state->value;\n"
        "}\n"
        "unsigned int prefix_decrement(struct flags *state) {\n"
        "  return --state->value;\n"
        "}\n"
        "unsigned int postfix_increment(struct flags *state) {\n"
        "  return state->value++;\n"
        "}\n"
        "unsigned int postfix_decrement(struct flags *state) {\n"
        "  return state->value--;\n"
        "}\n"
        "unsigned int indexed_postfix_increment_once(\n"
        "    struct flags *states, unsigned int *index) {\n"
        "  return states[(*index)++].value++;\n"
        "}\n"
        "unsigned int multiply_field(struct flags *state, int right) {\n"
        "  return state->value *= right;\n"
        "}\n"
        "unsigned int divide_field(struct flags *state, int right) {\n"
        "  return state->value /= right;\n"
        "}\n"
        "unsigned int remainder_field(struct flags *state, int right) {\n"
        "  return state->value %= right;\n"
        "}\n"
        "unsigned int add_field(struct flags *state, int right) {\n"
        "  return state->value += right;\n"
        "}\n"
        "unsigned int subtract_field(struct flags *state, int right) {\n"
        "  return state->value -= right;\n"
        "}\n"
        "unsigned int shift_left_field(struct flags *state, int right) {\n"
        "  return state->value <<= right;\n"
        "}\n"
        "unsigned int shift_right_field(struct flags *state, int right) {\n"
        "  return state->value >>= right;\n"
        "}\n"
        "unsigned int and_field(struct flags *state, int right) {\n"
        "  return state->value &= right;\n"
        "}\n"
        "unsigned int xor_field(struct flags *state, int right) {\n"
        "  return state->value ^= right;\n"
        "}\n"
        "unsigned int or_field(struct flags *state, int right) {\n"
        "  return state->value |= right;\n"
        "}\n"
        "struct signed_flags {\n"
        "  unsigned int before : 4;\n"
        "  signed int value : 3;\n"
        "  unsigned int after : 25;\n"
        "};\n"
        "int signed_prefix_decrement(struct signed_flags *state) {\n"
        "  return --state->value;\n"
        "}\n"
        "int signed_postfix_increment(struct signed_flags *state) {\n"
        "  return state->value++;\n"
        "}\n"
        "int signed_add_field(struct signed_flags *state, int right) {\n"
        "  return state->value += right;\n"
        "}\n"
        "struct whole { volatile unsigned int value : 32; };\n"
        "unsigned int whole_prefix_increment(struct whole *state) {\n"
        "  return ++state->value;\n"
        "}\n"
        "unsigned int whole_postfix_increment(struct whole *state) {\n"
        "  return state->value++;\n"
        "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_buffer_t *output = (ctool_buffer_t *)0;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t bytes;
    ctool_u8 *first_object = NULL;
    ctool_u32 first_object_size = 0u;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/bit-field-mutation-object.c", source, &unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &output);
    if (!obj_test_check_status(status, CTOOL_OK, "bit-field mutation object buffer") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, output,
                                                       "bit-field mutation object emission")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    first_object_size = bytes.size;
    first_object = (ctool_u8 *)malloc((size_t)first_object_size);
    if (first_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(first_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, output, "repeat bit-field mutation object emission")) {
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    if (bytes.size != first_object_size ||
        memcmp(bytes.data, first_object, (size_t)bytes.size) != 0) {
        (void)fprintf(stderr, "bit-field mutation object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/bit-field-mutation-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read bit-field mutation object") ||
        !validate_bit_field_mutation_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(first_object);
    if (output != (ctool_buffer_t *)0) {
        ctool_buffer_close(output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("bit-field-mutations: ok");
        return 0;
    }
    return 1;
}
