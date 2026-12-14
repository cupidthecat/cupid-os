/**
 * @file declarations.cc
 * @brief Check function declarations, variadic calls and block scope.
 *
 * Compile separate scope and linkage cases through the same host adapter.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "validation.h"
#include "symbolic.h"

static int variadic_oracle_execute(ctool_job_t *job, const ctool_elf32_section_t *text,
                                   const ctool_elf32_symbol_t *symbol, ctool_u32 first,
                                   ctool_u32 second, ctool_u32 third, ctool_u32 *result_out) {
    narrow_oracle_machine_t machine;
    ctool_u32 first_pointer = 224u;
    ctool_u32 cursor = 0u;
    ctool_u32 preserved;
    ctool_bool returned = CTOOL_FALSE;
    if (job == NULL || text == NULL || symbol == NULL || result_out == NULL ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    (void)memset(&machine, 0, sizeof(machine));
    machine.registers[NARROW_ORACLE_ESP] = NARROW_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = 64u;
    if (!narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, 0x13579bdfu) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u, 32u, 0x11111111u) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 8u, 32u, 0x22222222u) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 12u, 32u,
                                    first_pointer) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 16u, 32u, second) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 20u, 32u, third) ||
        !narrow_oracle_write_memory(&machine, first_pointer, 32u, first)) {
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
            (void)fprintf(stderr, "variadic callee oracle stopped at %u on %s\n",
                          (unsigned int)cursor,
                          status == CTOOL_OK && decoded.kind == CTOOL_X86_DECODE_KNOWN
                              ? ctool_x86_mnemonic_name(decoded.instruction.mnemonic).data
                              : "invalid instruction");
            return 0;
        }
        cursor += decoded.consumed;
    }
    if (returned == CTOOL_FALSE || cursor != symbol->size ||
        machine.registers[NARROW_ORACLE_ESP] != NARROW_ORACLE_INITIAL_ESP ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, &preserved) ||
        preserved != 0x13579bdfu ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u, 32u, &preserved) ||
        preserved != 0x11111111u ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 8u, 32u, &preserved) ||
        preserved != 0x22222222u ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 12u, 32u, &preserved) ||
        preserved != first_pointer ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 16u, 32u, &preserved) ||
        preserved != second ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 20u, 32u, &preserved) ||
        preserved != third) {
        return 0;
    }
    *result_out = machine.registers[NARROW_ORACLE_EAX];
    return 1;
}

static int validate_variadic_callee_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "sum_after");
    ctool_u32 cursor = 0u;
    ctool_u32 positive_frame_offsets = 0u;
    ctool_u32 returns = 0u;
    ctool_u32 leaves = 0u;
    ctool_u32 result = 0u;
    if (text == NULL || function == NULL || text->relocation_count != 0u ||
        object->relocation_count != 0u || function->size == 0u ||
        function->size != text->contents.size ||
        !obj_test_symbol_matches(function, function->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, text->contents.size)) {
        return 0;
    }
    while (cursor < function->size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + function->value + cursor, function->size - cursor);
        ctool_u32 operand;
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            return 0;
        }
        for (operand = 0u; operand < decoded.instruction.operand_count; operand++) {
            const ctool_x86_operand_t *value = &decoded.instruction.operands[operand];
            if (value->kind == CTOOL_X86_OPERAND_MEMORY &&
                value->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                value->as.memory.base.index == NARROW_ORACLE_EBP &&
                value->as.memory.displacement.kind == CTOOL_X86_VALUE_CONSTANT &&
                (ctool_i32)value->as.memory.displacement.bits > 0) {
                if ((ctool_i32)value->as.memory.displacement.bits != 16) {
                    return 0;
                }
                positive_frame_offsets++;
            }
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            returns++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_LEAVE) {
            leaves++;
        }
        cursor += decoded.consumed;
    }
    return cursor == function->size && positive_frame_offsets == 1u && returns == 1u &&
                   leaves == 1u &&
                   variadic_oracle_execute(job, text, function, 0x01020304u, 0x10203040u,
                                           0x55667788u, &result) &&
                   result == 0x21426384u
               ? 1
               : 0;
}

static int validate_old_style_empty_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *tick = obj_test_find_symbol(object, "tick");
    const ctool_elf32_symbol_t *invoke = obj_test_find_symbol(object, "invoke");
    const ctool_elf32_symbol_t *consume = obj_test_find_symbol(object, "consume");
    const ctool_elf32_symbol_t *promoted = obj_test_find_symbol(object, "invoke_promoted");
    const ctool_elf32_symbol_t *indirect = obj_test_find_symbol(object, "invoke_indirect");
    ctool_u32 cursor;
    ctool_u32 call_offset = CTOOL_C_AST_NONE;
    ctool_u32 calls = 0u;
    ctool_u32 returns = 0u;
    ctool_u32 tick_calls = 0u;
    ctool_u32 consume_calls = 0u;
    ctool_u32 relocation;

    if (text == NULL || rel_text == NULL || tick == NULL || invoke == NULL || consume == NULL ||
        promoted == NULL || indirect == NULL || text->contents.data == NULL ||
        object->symbol_count != 6u || object->relocation_count != 2u ||
        object->relocations == NULL || text->relocation_first != 0u ||
        text->relocation_count != 2u || text->contents.size != 177u ||
        structure_text_fingerprint(text->contents) != 0x991e3310u || tick->size != 11u ||
        invoke->size != 18u || promoted->size != 70u || indirect->size != 78u ||
        tick->value != 0u || invoke->value != tick->size ||
        promoted->value != invoke->value + invoke->size ||
        indirect->value != promoted->value + promoted->size ||
        indirect->size != text->contents.size - indirect->value ||
        !obj_test_symbol_matches(tick, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u, tick->size) ||
        !obj_test_symbol_matches(invoke, 2u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, invoke->value,
                                 invoke->size) ||
        !obj_test_symbol_matches(promoted, 3u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, promoted->value,
                                 promoted->size) ||
        !obj_test_symbol_matches(indirect, 4u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, indirect->value,
                                 indirect->size) ||
        !obj_test_symbol_matches(consume, 5u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !validate_call_alignment_function(job, text, invoke, 1u, 0u, 0u, 0u, 0u, "invoke") ||
        !validate_call_alignment_function(job, text, promoted, 1u, 0u, 0u, 0u, 0u,
                                          "invoke_promoted") ||
        !validate_call_alignment_function(job, text, indirect, 1u, 0u, 0u, 0u, 0u,
                                          "invoke_indirect") ||
        !validate_call_alignment_arguments(job, text, promoted, CTOOL_FALSE, "invoke_promoted") ||
        !validate_call_alignment_arguments(job, text, indirect, CTOOL_TRUE, "invoke_indirect")) {
        return 0;
    }
    cursor = 0u;
    while (cursor < invoke->size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + invoke->value + cursor, invoke->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL) {
            call_offset = invoke->value + cursor + 1u;
            calls++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            returns++;
        }
        cursor += decoded.consumed;
    }
    for (relocation = 0u; relocation < object->relocation_count; relocation++) {
        const ctool_elf32_relocation_t *entry = &object->relocations[relocation];
        if (entry->relocation_section_file_index != rel_text->file_index ||
            entry->entry_index != relocation ||
            entry->target_section_file_index != text->file_index ||
            entry->addend_known != CTOOL_TRUE) {
            return 0;
        }
        if (entry->type == CTOOL_ELF32_R_386_PC32 && entry->addend == -4 &&
            entry->symbol_file_index == tick->file_index && entry->offset == call_offset) {
            tick_calls++;
        } else if (entry->type == CTOOL_ELF32_R_386_PC32 && entry->addend == -4 &&
                   entry->symbol_file_index == consume->file_index) {
            consume_calls++;
        } else {
            return 0;
        }
    }
    return cursor == invoke->size && calls == 1u && returns == 1u &&
                   call_offset != CTOOL_C_AST_NONE && tick_calls == 1u && consume_calls == 1u
               ? 1
               : 0;
}

int run_old_style_empty_object(const char *host_root) {
    static const char source[] = "extern int consume();\n"
                                 "static int tick();\n"
                                 "static int tick()\n"
                                 "{\n"
                                 "  return 37;\n"
                                 "}\n"
                                 "static int invoke(void)\n"
                                 "{\n"
                                 "  return tick();\n"
                                 "}\n"
                                 "static int invoke_promoted(void)\n"
                                 "{\n"
                                 "  return consume(0x11223344u, 0x55667788u, 0x99aabbccu);\n"
                                 "}\n"
                                 "static int invoke_indirect(int (*callee)())\n"
                                 "{\n"
                                 "  return callee(0x11223344u, 0x55667788u, 0x99aabbccu);\n"
                                 "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));

    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/old-style-empty-object.c", source, CTOOL_FALSE, &unit) ||
        unit.function_definition_count != 4u) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "old-style empty object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first old-style empty object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat old-style empty object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, first_bytes.size) != 0) {
        (void)fprintf(stderr, "old-style empty object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/old-style-empty-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read old-style empty object") ||
        !validate_old_style_empty_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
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
        (void)puts("old-style-empty-functions: ok");
        return 0;
    }
    return 1;
}

static int doom_implicit_function_call_offset(ctool_job_t *job, const ctool_elf32_section_t *text,
                                              const ctool_elf32_symbol_t *function,
                                              ctool_u32 *offset_out) {
    ctool_u32 cursor = 0u;
    ctool_u32 calls = 0u;
    ctool_u32 returns = 0u;
    ctool_u32 call_offset = CTOOL_C_AST_NONE;
    if (text == NULL || function == NULL || function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        function->section_file_index != text->file_index || function->value > text->contents.size ||
        function->size > text->contents.size - function->value) {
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
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL) {
            call_offset = function->value + cursor + 1u;
            calls++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            returns++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != function->size || calls != 1u || returns != 1u ||
        call_offset == CTOOL_C_AST_NONE) {
        return 0;
    }
    *offset_out = call_offset;
    return 1;
}

static int validate_doom_implicit_function_object(ctool_job_t *job,
                                                  const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *before = obj_test_find_symbol(object, "before");
    const ctool_elf32_symbol_t *after = obj_test_find_symbol(object, "after");
    const ctool_elf32_symbol_t *legacy = obj_test_find_symbol(object, "legacy");
    ctool_u32 before_call;
    ctool_u32 after_call;
    ctool_u32 matched = 0u;
    ctool_u32 relocation;
    if (text == NULL || rel_text == NULL || before == NULL || after == NULL || legacy == NULL ||
        before->binding != CTOOL_ELF32_BIND_GLOBAL || before->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        after->binding != CTOOL_ELF32_BIND_GLOBAL || after->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        legacy->binding != CTOOL_ELF32_BIND_GLOBAL || legacy->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        legacy->placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        legacy->section_file_index != CTOOL_ELF32_NO_SECTION || legacy->value != 0u ||
        legacy->size != 0u || text->relocation_count != 2u || object->relocation_count != 2u ||
        !doom_implicit_function_call_offset(job, text, before, &before_call) ||
        !doom_implicit_function_call_offset(job, text, after, &after_call)) {
        return 0;
    }
    for (relocation = 0u; relocation < object->relocation_count; relocation++) {
        const ctool_elf32_relocation_t *entry = &object->relocations[relocation];
        if (entry->relocation_section_file_index != rel_text->file_index ||
            entry->target_section_file_index != text->file_index ||
            entry->symbol_file_index != legacy->file_index ||
            entry->type != CTOOL_ELF32_R_386_PC32 || entry->addend_known != CTOOL_TRUE ||
            entry->addend != -4 || (entry->offset != before_call && entry->offset != after_call)) {
            return 0;
        }
        matched++;
    }
    return matched == 2u && before_call != after_call ? 1 : 0;
}

int run_doom_implicit_function_object(const char *host_root) {
    static const char source[] = "int before(signed char small, float ratio) {\n"
                                 "  return legacy(small, ratio);\n"
                                 "}\n"
                                 "int legacy(int value, double ratio);\n"
                                 "int after(void) {\n"
                                 "  return legacy(3, 4.0);\n"
                                 "}\n";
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
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_features(job, "/doom-implicit-object.c", source, CTOOL_FALSE,
                                        CTOOL_TRUE, CTOOL_FALSE, &unit) ||
        unit.function_definition_count != 2u || unit.block_binding_count != 1u ||
        unit.block_bindings[0].implicit_function_declaration != CTOOL_TRUE) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "Doom implicit object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first Doom implicit object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat Doom implicit object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, first_bytes.size) != 0) {
        (void)fprintf(stderr, "Doom implicit object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/doom-implicit-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read Doom implicit object") ||
        !validate_doom_implicit_function_object(job, &object)) {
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
        (void)puts("doom-implicit-functions: ok");
        return 0;
    }
    return 1;
}

static int validate_block_record_object(const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_rodata[] = {0u, 0u,  0u,  0u,  1u,  0u,  0u,  0u,  0u,  0u,  0u,
                                               0u, 2u,  0u,  0u,  0u,  0u,  0u,  0u,  0u,  3u,  0u,
                                               0u, 0u,  'd', 'o', 'o', 'm', '2', 0u,  't', 'n', 't',
                                               0u, 'p', 'l', 'u', 't', 'o', 'n', 'i', 'a', 0u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "block_records");
    const ctool_elf32_symbol_t *static_function =
        obj_test_find_symbol(object, "block_record_static");
    const ctool_elf32_symbol_t *packs = obj_test_find_symbol(object, ".LBS1.packs");
    const ctool_elf32_symbol_t *doom2 = obj_test_find_symbol(object, ".LC0");
    const ctool_elf32_symbol_t *tnt = obj_test_find_symbol(object, ".LC1");
    const ctool_elf32_symbol_t *plutonia = obj_test_find_symbol(object, ".LC2");
    const ctool_elf32_relocation_t *packs_reference =
        text == (const ctool_elf32_section_t *)0 || text->relocation_count != 1u ||
                text->relocation_first >= object->relocation_count
            ? (const ctool_elf32_relocation_t *)0
            : &object->relocations[text->relocation_first];
    ctool_u32 fingerprint =
        text == (const ctool_elf32_section_t *)0 ? 0u : structure_text_fingerprint(text->contents);
    if (text == (const ctool_elf32_section_t *)0 || rodata == (const ctool_elf32_section_t *)0 ||
        function == (const ctool_elf32_symbol_t *)0 ||
        static_function == (const ctool_elf32_symbol_t *)0 ||
        packs == (const ctool_elf32_symbol_t *)0 || doom2 == (const ctool_elf32_symbol_t *)0 ||
        tnt == (const ctool_elf32_symbol_t *)0 || plutonia == (const ctool_elf32_symbol_t *)0 ||
        text->contents.size != 91u || fingerprint != 0xe181bfb0u || text->relocation_count != 1u ||
        rodata->contents.size != 43u || rodata->size != 43u || rodata->alignment != 4u ||
        rodata->relocation_count != 3u ||
        memcmp(rodata->contents.data, expected_rodata, sizeof(expected_rodata)) != 0 ||
        object->symbol_count != 7u || object->relocation_count != 4u ||
        !obj_test_symbol_matches(function, function->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, 53u) ||
        !obj_test_symbol_matches(static_function, static_function->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 53u, 38u) ||
        !obj_test_symbol_matches(packs, packs->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 0u, 24u) ||
        !obj_test_symbol_matches(doom2, doom2->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 24u, 6u) ||
        !obj_test_symbol_matches(tnt, tnt->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 30u, 4u) ||
        !obj_test_symbol_matches(plutonia, plutonia->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 34u, 9u) ||
        packs_reference == (const ctool_elf32_relocation_t *)0 ||
        packs_reference->target_section_file_index != text->file_index ||
        packs_reference->offset != 57u || packs_reference->symbol_file_index != packs->file_index ||
        packs_reference->type != CTOOL_ELF32_R_386_32 ||
        packs_reference->addend_known != CTOOL_TRUE || packs_reference->addend != 0 ||
        !block_static_relocation_matches(object, rodata, 0u, doom2) ||
        !block_static_relocation_matches(object, rodata, 8u, tnt) ||
        !block_static_relocation_matches(object, rodata, 16u, plutonia)) {
        (void)fprintf(
            stderr,
            "block record object differs: text=%u fingerprint=%08x "
            "symbols=%u relocations=%u function=%u/%u packs=%u/%u "
            "rodata=%u/%u/%u binding=%u/%u/%u indices=%u/%u/%u "
            "text-rel=%u/%u/%u/%d\n",
            text == (const ctool_elf32_section_t *)0 ? 0u : text->contents.size, fingerprint,
            object->symbol_count, object->relocation_count,
            static_function == (const ctool_elf32_symbol_t *)0 ? 0u : static_function->value,
            static_function == (const ctool_elf32_symbol_t *)0 ? 0u : static_function->size,
            packs == (const ctool_elf32_symbol_t *)0 ? 0u : packs->value,
            packs == (const ctool_elf32_symbol_t *)0 ? 0u : packs->size,
            rodata == (const ctool_elf32_section_t *)0 ? 0u : rodata->contents.size,
            rodata == (const ctool_elf32_section_t *)0 ? 0u : rodata->alignment,
            rodata == (const ctool_elf32_section_t *)0 ? 0u : rodata->relocation_count,
            function == (const ctool_elf32_symbol_t *)0 ? 0u : function->binding,
            static_function == (const ctool_elf32_symbol_t *)0 ? 0u : static_function->binding,
            packs == (const ctool_elf32_symbol_t *)0 ? 0u : packs->binding,
            function == (const ctool_elf32_symbol_t *)0 ? 0u : function->file_index,
            static_function == (const ctool_elf32_symbol_t *)0 ? 0u : static_function->file_index,
            packs == (const ctool_elf32_symbol_t *)0 ? 0u : packs->file_index,
            packs_reference == (const ctool_elf32_relocation_t *)0 ? 0u : packs_reference->offset,
            packs_reference == (const ctool_elf32_relocation_t *)0 ? 0u : packs_reference->type,
            packs_reference == (const ctool_elf32_relocation_t *)0
                ? 0u
                : packs_reference->symbol_file_index,
            packs_reference == (const ctool_elf32_relocation_t *)0 ? 0 : packs_reference->addend);
        return 0;
    }
    return 1;
}

int run_block_record_object(const char *host_root) {
    static const char source[] =
        "typedef unsigned int ctool_u32;\n"
        "ctool_u32 block_records(void) {\n"
        "  struct Value;\n"
        "  struct Value { ctool_u32 member; };\n"
        "  struct Value value = { 7u };\n"
        "  return value.member;\n"
        "}\n"
        "ctool_u32 block_record_static(void) {\n"
        "  static const struct { char *name; ctool_u32 mission; } packs[] = {\n"
        "    { \"doom2\", 1u },\n"
        "    { \"tnt\", 2u },\n"
        "    { \"plutonia\", 3u },\n"
        "  };\n"
        "  return packs[1].mission;\n"
        "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));

    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/block-record-object.c", source, &unit) ||
        unit.tag_count != 0u || unit.block_binding_count != 2u ||
        unit.function_definition_count != 2u) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "block record object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first block record object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat block record object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, first_bytes.size) != 0) {
        (void)fprintf(stderr, "block record object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/block-record-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read block record object") ||
        !validate_block_record_object(&object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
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
        (void)puts("block-records: ok");
        return 0;
    }
    return 1;
}

int run_variadic_callee_object(const char *host_root) {
    static const char source[] = "typedef __builtin_va_list va_list;\n"
                                 "int sum_after(int prefix, int marker, ...) {\n"
                                 "  va_list ap;\n"
                                 "  va_list copy;\n"
                                 "  int *first;\n"
                                 "  unsigned long second;\n"
                                 "  unsigned long original_second;\n"
                                 "  __builtin_va_start(ap, marker);\n"
                                 "  first = __builtin_va_arg(ap, int *);\n"
                                 "  __builtin_va_copy(copy, ap);\n"
                                 "  second = __builtin_va_arg(copy, unsigned long);\n"
                                 "  original_second = __builtin_va_arg(ap, unsigned long);\n"
                                 "  __builtin_va_end(copy);\n"
                                 "  __builtin_va_end(ap);\n"
                                 "  return *first + second + original_second;\n"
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
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u8 *expected_object = NULL;
    ctool_u32 diagnostic_count;
    ctool_arena_mark_t mark;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/variadic-object.c", source, CTOOL_TRUE, &unit) ||
        unit.function_definition_count != 1u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "variadic callee object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "variadic callee object buffers")) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    first_bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first variadic callee object") ||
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
    if (!obj_test_check_status(status, CTOOL_OK, "repeat variadic callee object") ||
        second_bytes.size != first_bytes.size ||
        memcmp(second_bytes.data, expected_object, (size_t)second_bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "variadic callee object emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/variadic-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read variadic callee object") ||
        !validate_variadic_callee_object(job, &object)) {
        (void)fprintf(stderr, "variadic callee object differs\n");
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
        (void)puts("variadic-callees: ok");
        return 0;
    }
    return 1;
}

int run_block_extern_object(const char *host_root) {
    static const char source[] = "unsigned int read_external_clock(void) {\n"
                                 "  extern unsigned int external_clock;\n"
                                 "  return external_clock;\n"
                                 "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *output = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t bytes;
    ctool_u8 *first_object = NULL;
    ctool_u32 first_object_size = 0u;
    ctool_u32 linked_index = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/block-extern-object.c", source, &unit) ||
        unit.block_binding_count != 1u ||
        unit.block_bindings[0].storage != CTOOL_C_STORAGE_EXTERN ||
        unit.block_bindings[0].initializer != CTOOL_C_AST_NONE ||
        unit.block_bindings[0].linkage_binding >= unit.binding_count ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        goto cleanup;
    }
    linked_index = unit.block_bindings[0].linkage_binding;
    if (unit.bindings[linked_index].kind != CTOOL_C_BINDING_OBJECT ||
        unit.bindings[linked_index].linkage != CTOOL_C_LINKAGE_EXTERNAL ||
        unit.bindings[linked_index].file_scope_visible != CTOOL_FALSE) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &output);
    if (!obj_test_check_status(status, CTOOL_OK, "block extern object buffer") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, output,
                                                       "block extern object emission")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    first_object_size = bytes.size;
    first_object = (ctool_u8 *)malloc((size_t)first_object_size);
    if (first_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(first_object, bytes.data, (size_t)first_object_size);
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, output,
                                                       "repeat block extern object emission")) {
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    if (bytes.size != first_object_size ||
        memcmp(bytes.data, first_object, (size_t)bytes.size) != 0) {
        (void)fprintf(stderr, "block extern object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/block-extern-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read block extern object") ||
        object.symbol_count != 3u || !validate_external_object_load(&object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    for (index = 0u; index < object.symbol_count; index++) {
        const ctool_elf32_symbol_t *symbol = &object.symbols[index];
        if (symbol->type == CTOOL_ELF32_SYMBOL_OBJECT &&
            obj_test_string_equal(symbol->name, "external_clock") == 0) {
            (void)fprintf(stderr, "block extern created a second object symbol\n");
            goto cleanup;
        }
    }
    passed = 1;

cleanup:
    free(first_object);
    obj_test_dispose_unit_snapshot(&snapshot);
    if (output != (ctool_buffer_t *)0) {
        ctool_buffer_close(output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("block-externs: ok");
        return 0;
    }
    return 1;
}

static int validate_block_function_object(const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *invoke = obj_test_find_symbol(object, "invoke_external");
    const ctool_elf32_symbol_t *invoke_old = obj_test_find_symbol(object, "invoke_old_style");
    const ctool_elf32_symbol_t *address = obj_test_find_symbol(object, "address_external");
    const ctool_elf32_symbol_t *helper = obj_test_find_symbol(object, "external_helper");
    ctool_u32 helper_symbols = 0u;
    ctool_u32 direct_calls = 0u;
    ctool_u32 function_addresses = 0u;
    ctool_u32 index;

    if (text == (const ctool_elf32_section_t *)0 || rel_text == (const ctool_elf32_section_t *)0 ||
        invoke == (const ctool_elf32_symbol_t *)0 ||
        invoke_old == (const ctool_elf32_symbol_t *)0 ||
        address == (const ctool_elf32_symbol_t *)0 || helper == (const ctool_elf32_symbol_t *)0 ||
        text->contents.size == 0u || text->relocation_first != 0u || text->relocation_count != 3u ||
        object->symbol_count != 5u || object->relocation_count != 3u ||
        object->relocations == NULL ||
        !obj_test_symbol_matches(invoke_old, invoke_old->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, invoke_old->size) ||
        invoke_old->size == 0u ||
        !obj_test_symbol_matches(invoke, invoke->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, invoke_old->size, invoke->size) ||
        invoke->size == 0u ||
        !obj_test_symbol_matches(address, address->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, invoke_old->size + invoke->size,
                                 address->size) ||
        address->size == 0u || invoke_old->size > text->contents.size ||
        invoke->size > text->contents.size - invoke_old->size ||
        address->size != text->contents.size - invoke_old->size - invoke->size ||
        !obj_test_symbol_matches(helper, helper->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u)) {
        (void)fprintf(stderr, "block function ELF inventory differs\n");
        return 0;
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        if (relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->entry_index != index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->offset > text->contents.size ||
            text->contents.size - relocation->offset < 4u ||
            relocation->symbol_file_index != helper->file_index ||
            relocation->addend_known != CTOOL_TRUE) {
            (void)fprintf(stderr, "block function relocation metadata differs\n");
            return 0;
        }
        if (relocation->type == CTOOL_ELF32_R_386_PC32 && relocation->addend == -4) {
            direct_calls++;
        } else if (relocation->type == CTOOL_ELF32_R_386_32 && relocation->addend == 0) {
            function_addresses++;
        } else {
            (void)fprintf(stderr, "block function relocation kind differs: %u/%d\n",
                          relocation->type, relocation->addend);
            return 0;
        }
    }
    for (index = 0u; index < object->symbol_count; index++) {
        const ctool_elf32_symbol_t *symbol = &object->symbols[index];
        if (symbol->type == CTOOL_ELF32_SYMBOL_FUNCTION &&
            obj_test_string_equal(symbol->name, "external_helper") != 0) {
            helper_symbols++;
        }
    }
    if (helper_symbols != 1u || direct_calls != 2u || function_addresses != 1u) {
        (void)fprintf(stderr, "block function symbol use differs: %u/%u/%u\n", helper_symbols,
                      direct_calls, function_addresses);
        return 0;
    }
    return 1;
}

int run_block_function_object(const char *host_root) {
    static const char block_source[] = "int invoke_old_style(void) {\n"
                                       "  int external_helper();\n"
                                       "  return external_helper();\n"
                                       "}\n"
                                       "int invoke_external(int value);\n"
                                       "int invoke_external(int value) {\n"
                                       "  int external_helper(int value);\n"
                                       "  return external_helper(value);\n"
                                       "}\n"
                                       "int (*address_external(void))() {\n"
                                       "  int external_helper();\n"
                                       "  return external_helper;\n"
                                       "}\n";
    static const char file_source[] = "int invoke_old_style(void);\n"
                                      "int external_helper();\n"
                                      "int invoke_old_style(void) {\n"
                                      "  return external_helper();\n"
                                      "}\n"
                                      "int invoke_external(int value);\n"
                                      "int external_helper(int value);\n"
                                      "int invoke_external(int value) {\n"
                                      "  return external_helper(value);\n"
                                      "}\n"
                                      "int (*address_external(void))() {\n"
                                      "  return external_helper;\n"
                                      "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *block_output = (ctool_buffer_t *)0;
    ctool_buffer_t *file_output = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t block_unit;
    ctool_c_translation_unit_t file_unit;
    unit_snapshot_t block_snapshot;
    unit_snapshot_t file_snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t block_bytes;
    ctool_bytes_t file_bytes;
    ctool_u8 *first_object = NULL;
    ctool_u32 first_object_size = 0u;
    ctool_u32 linked_index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&block_unit, 0, sizeof(block_unit));
    (void)memset(&file_unit, 0, sizeof(file_unit));
    (void)memset(&block_snapshot, 0, sizeof(block_snapshot));
    (void)memset(&file_snapshot, 0, sizeof(file_snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/block-function-object.c", block_source, &block_unit) ||
        !obj_test_parse_source(job, "/block-function-object.c", file_source, &file_unit) ||
        block_unit.block_binding_count != 3u || file_unit.block_binding_count != 0u ||
        block_unit.block_bindings[0].kind != CTOOL_C_BINDING_FUNCTION ||
        block_unit.block_bindings[0].storage != CTOOL_C_STORAGE_NONE ||
        block_unit.block_bindings[0].initializer != CTOOL_C_AST_NONE ||
        block_unit.block_bindings[0].linkage_binding >= block_unit.binding_count ||
        block_unit.block_bindings[1].kind != CTOOL_C_BINDING_FUNCTION ||
        block_unit.block_bindings[1].storage != CTOOL_C_STORAGE_NONE ||
        block_unit.block_bindings[1].initializer != CTOOL_C_AST_NONE ||
        block_unit.block_bindings[1].linkage_binding !=
            block_unit.block_bindings[0].linkage_binding ||
        block_unit.block_bindings[2].kind != CTOOL_C_BINDING_FUNCTION ||
        block_unit.block_bindings[2].storage != CTOOL_C_STORAGE_NONE ||
        block_unit.block_bindings[2].initializer != CTOOL_C_AST_NONE ||
        block_unit.block_bindings[2].linkage_binding !=
            block_unit.block_bindings[0].linkage_binding ||
        block_unit.block_bindings[0].type >= block_unit.graph.type_count ||
        block_unit.block_bindings[1].type >= block_unit.graph.type_count ||
        block_unit.block_bindings[2].type >= block_unit.graph.type_count ||
        block_unit.graph.types[block_unit.block_bindings[0].type].kind != CTOOL_C_TYPE_FUNCTION ||
        block_unit.graph.types[block_unit.block_bindings[1].type].kind != CTOOL_C_TYPE_FUNCTION ||
        block_unit.graph.types[block_unit.block_bindings[2].type].kind != CTOOL_C_TYPE_FUNCTION ||
        block_unit.graph.types[block_unit.block_bindings[0].type].has_prototype != CTOOL_FALSE ||
        block_unit.graph.types[block_unit.block_bindings[1].type].has_prototype != CTOOL_TRUE ||
        block_unit.graph.types[block_unit.block_bindings[2].type].has_prototype != CTOOL_FALSE ||
        !obj_test_take_unit_snapshot(&block_unit, &block_snapshot) ||
        !obj_test_take_unit_snapshot(&file_unit, &file_snapshot)) {
        goto cleanup;
    }
    linked_index = block_unit.block_bindings[0].linkage_binding;
    if (block_unit.bindings[linked_index].kind != CTOOL_C_BINDING_FUNCTION ||
        block_unit.bindings[linked_index].linkage != CTOOL_C_LINKAGE_EXTERNAL ||
        block_unit.bindings[linked_index].file_scope_visible != CTOOL_FALSE) {
        (void)fprintf(stderr, "block function linkage metadata differs\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &block_output);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &file_output);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "block function object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &block_unit, block_output,
                                                       "block function object emission")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    block_bytes = ctool_buffer_view(block_output);
    first_object_size = block_bytes.size;
    first_object = (ctool_u8 *)malloc((size_t)first_object_size);
    if (first_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(first_object, block_bytes.data, (size_t)first_object_size);
    if (ctool_buffer_rewind(block_output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &block_unit, block_output,
                                                       "repeat block function object emission") ||
        !obj_test_expect_object_success_preserves_unit(job, &file_unit, file_output,
                                                       "file prototype object emission")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    block_bytes = ctool_buffer_view(block_output);
    file_bytes = ctool_buffer_view(file_output);
    if (block_bytes.size == 0u || block_bytes.size != first_object_size ||
        memcmp(block_bytes.data, first_object, (size_t)block_bytes.size) != 0 ||
        block_bytes.size != file_bytes.size ||
        memcmp(block_bytes.data, file_bytes.data, (size_t)block_bytes.size) != 0) {
        (void)fprintf(stderr, "block function changed the emitted object\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/block-function-object.o");
    object_source.contents = block_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read block function object") ||
        !validate_block_function_object(&object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(first_object);
    obj_test_dispose_unit_snapshot(&file_snapshot);
    obj_test_dispose_unit_snapshot(&block_snapshot);
    if (file_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(file_output);
    }
    if (block_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(block_output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("block-functions: ok");
        return 0;
    }
    return 1;
}

int run_block_typedef_object(const char *host_root) {
    static const char typedef_source[] = "unsigned int block_typedef(unsigned int input) {\n"
                                         "  typedef unsigned char byte_t;\n"
                                         "  byte_t value = (byte_t)input;\n"
                                         "  return value;\n"
                                         "}\n";
    static const char direct_source[] = "unsigned int block_typedef(unsigned int input) {\n"
                                        "  unsigned char value = (unsigned char)input;\n"
                                        "  return value;\n"
                                        "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *typedef_output = (ctool_buffer_t *)0;
    ctool_buffer_t *direct_output = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t typedef_unit;
    ctool_c_translation_unit_t direct_unit;
    unit_snapshot_t typedef_snapshot;
    unit_snapshot_t direct_snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t typedef_bytes;
    ctool_bytes_t direct_bytes;
    const ctool_elf32_section_t *text;
    const ctool_elf32_symbol_t *function;
    ctool_u32 typedef_index;
    ctool_u32 value_index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&typedef_unit, 0, sizeof(typedef_unit));
    (void)memset(&direct_unit, 0, sizeof(direct_unit));
    (void)memset(&typedef_snapshot, 0, sizeof(typedef_snapshot));
    (void)memset(&direct_snapshot, 0, sizeof(direct_snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/block-typedef-object.c", typedef_source, &typedef_unit) ||
        !obj_test_parse_source(job, "/block-typedef-object.c", direct_source, &direct_unit) ||
        !obj_test_take_unit_snapshot(&typedef_unit, &typedef_snapshot) ||
        !obj_test_take_unit_snapshot(&direct_unit, &direct_snapshot)) {
        goto cleanup;
    }
    if (typedef_unit.block_binding_count != 2u || direct_unit.block_binding_count != 1u) {
        (void)fprintf(stderr, "block typedef object bindings differ\n");
        goto cleanup;
    }
    typedef_index = 0u;
    value_index = 1u;
    if (typedef_unit.block_bindings[typedef_index].kind != CTOOL_C_BINDING_TYPEDEF ||
        typedef_unit.block_bindings[typedef_index].storage != CTOOL_C_STORAGE_TYPEDEF ||
        typedef_unit.block_bindings[typedef_index].initializer != CTOOL_C_AST_NONE ||
        typedef_unit.block_bindings[typedef_index].linkage_binding != CTOOL_C_AST_NONE ||
        typedef_unit.block_bindings[value_index].kind != CTOOL_C_BINDING_OBJECT ||
        typedef_unit.block_bindings[value_index].type !=
            typedef_unit.block_bindings[typedef_index].type) {
        (void)fprintf(stderr, "block typedef object metadata differs\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &typedef_output);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &direct_output);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "block typedef object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &typedef_unit, typedef_output,
                                                       "block typedef object emission") ||
        !obj_test_expect_object_success_preserves_unit(job, &direct_unit, direct_output,
                                                       "direct spelling object emission")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    typedef_bytes = ctool_buffer_view(typedef_output);
    direct_bytes = ctool_buffer_view(direct_output);
    if (typedef_bytes.size == 0u || typedef_bytes.size != direct_bytes.size ||
        memcmp(typedef_bytes.data, direct_bytes.data, (size_t)typedef_bytes.size) != 0) {
        (void)fprintf(stderr, "block typedef changed the emitted object\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/block-typedef-object.o");
    object_source.contents = typedef_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read block typedef object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    text = obj_test_find_section(&object, ".text");
    function = obj_test_find_symbol(&object, "block_typedef");
    if (text == (const ctool_elf32_section_t *)0 || function == (const ctool_elf32_symbol_t *)0 ||
        text->contents.size == 0u || object.relocation_count != 0u ||
        !obj_test_symbol_matches(function, function->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, text->contents.size) ||
        obj_test_find_symbol(&object, "byte_t") != (const ctool_elf32_symbol_t *)0 ||
        obj_test_find_symbol(&object, "value") != (const ctool_elf32_symbol_t *)0) {
        (void)fprintf(stderr, "block typedef ELF inventory differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    obj_test_dispose_unit_snapshot(&direct_snapshot);
    obj_test_dispose_unit_snapshot(&typedef_snapshot);
    if (direct_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(direct_output);
    }
    if (typedef_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(typedef_output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("block-typedefs: ok");
        return 0;
    }
    return 1;
}

int run_block_static_assert_object(const char *host_root) {
    static const char assertion_source[] =
        "int unevaluated(void);\n"
        "int checked(void) {\n"
        "  _Static_assert(sizeof(enum { FIRST = 9 }) == 4, \"enum declaration\");\n"
        "  _Static_assert(sizeof((enum { SECOND = 11 })0) == 4, \"expression declaration\");\n"
        "  _Static_assert(sizeof(unevaluated()) == 4, \"no call\");\n"
        "  _Static_assert(1 || (1 / 0), \"skipped fault\");\n"
        "  { _Static_assert(_Alignof(int) == 4, \"nested\"); }\n"
        "  return FIRST + SECOND;\n"
        "  _Static_assert(sizeof(enum { AFTER_RETURN = 1 }) == 4, \"unreachable\");\n"
        "}\n"
        "void empty(void) { _Static_assert(1, \"empty\"); }\n";
    static const char direct_source[] = "int unevaluated(void);\n"
                                        "int checked(void) { { } return 9 + 11; }\n"
                                        "void empty(void) { }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *assertion_output = NULL;
    ctool_buffer_t *direct_output = NULL;
    ctool_c_translation_unit_t assertion_unit;
    ctool_c_translation_unit_t direct_unit;
    ctool_bytes_t assertion_bytes;
    ctool_bytes_t direct_bytes;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_u32 index;
    int passed = 0;
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/block-static-assert-object.c", assertion_source,
                               &assertion_unit) ||
        !obj_test_parse_source(job, "/block-static-assert-object.c", direct_source, &direct_unit) ||
        !obj_test_check_status(
            ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &assertion_output),
            CTOOL_OK, "block assertion output buffer") ||
        !obj_test_check_status(
            ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &direct_output), CTOOL_OK,
            "plain output buffer") ||
        !obj_test_expect_object_success_preserves_unit(job, &assertion_unit, assertion_output,
                                                       "block assertion object") ||
        !obj_test_expect_object_success_preserves_unit(job, &direct_unit, direct_output,
                                                       "plain object")) {
        if (job != NULL)
            (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    assertion_bytes = ctool_buffer_view(assertion_output);
    direct_bytes = ctool_buffer_view(direct_output);
    if (assertion_bytes.size == 0u || assertion_bytes.size != direct_bytes.size ||
        memcmp(assertion_bytes.data, direct_bytes.data, (size_t)assertion_bytes.size) != 0) {
        (void)fprintf(stderr, "block assertions changed the object bytes\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/block-static-assert-object.o");
    object_source.contents = assertion_bytes;
    if (!obj_test_check_status(ctool_elf32_read(job, &object_source, &object), CTOOL_OK,
                               "read block assertion object") ||
        object.relocation_count != 0u) {
        goto cleanup;
    }
    for (index = 0u; index < object.symbol_count; index++) {
        if (obj_test_string_equal(object.symbols[index].name, "FIRST") ||
            obj_test_string_equal(object.symbols[index].name, "SECOND") ||
            obj_test_string_equal(object.symbols[index].name, "AFTER_RETURN")) {
            (void)fprintf(stderr, "assertion enumerator acquired a symbol\n");
            goto cleanup;
        }
    }
    if (ctool_buffer_rewind(assertion_output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &assertion_unit, assertion_output,
                                                       "repeat block assertion object")) {
        goto cleanup;
    }
    assertion_bytes = ctool_buffer_view(assertion_output);
    if (assertion_bytes.size != direct_bytes.size ||
        memcmp(assertion_bytes.data, direct_bytes.data, (size_t)assertion_bytes.size) != 0) {
        goto cleanup;
    }
    passed = 1;
cleanup:
    if (direct_output != NULL)
        ctool_buffer_close(direct_output);
    if (assertion_output != NULL)
        ctool_buffer_close(assertion_output);
    if (job != NULL)
        ctool_job_close(job);
    if (passed != 0) {
        (void)puts("block-static-asserts: ok");
        return 0;
    }
    return 1;
}
