/**
 * @file entry.cc
 * @brief Check register snapshots, naked functions and kernel entry code.
 *
 * Follow the stack through saved registers, call sites and entry stubs.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"

static int register_snapshot_oracle_execute(ctool_job_t *job, const ctool_elf32_section_t *text,
                                            const ctool_elf32_symbol_t *symbol,
                                            ctool_u32 *result_out) {
    static const ctool_u32 return_address = 0x13579bdfu;
    static const ctool_u32 initial_ebx = 0x33445566u;
    static const ctool_u32 initial_esi = 0x778899aau;
    static const ctool_u32 initial_edi = 0xbbccddefu;
    narrow_oracle_machine_t machine;
    ctool_u32 preserved;
    ctool_u32 cursor = 0u;
    ctool_bool returned = CTOOL_FALSE;
    if (job == NULL || text == NULL || symbol == NULL || result_out == NULL ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    (void)memset(&machine, 0, sizeof(machine));
    machine.registers[NARROW_ORACLE_EAX] = 0x11223344u;
    machine.registers[NARROW_ORACLE_ECX] = 0x22334455u;
    machine.registers[NARROW_ORACLE_EDX] = 0x44556677u;
    machine.registers[NARROW_ORACLE_EBX] = initial_ebx;
    machine.registers[NARROW_ORACLE_ESP] = NARROW_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = 64u;
    machine.registers[NARROW_ORACLE_ESI] = initial_esi;
    machine.registers[NARROW_ORACLE_EDI] = initial_edi;
    if (!narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, return_address)) {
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
            return 0;
        }
        cursor += decoded.consumed;
    }
    if (returned == CTOOL_FALSE || cursor != symbol->size ||
        machine.registers[NARROW_ORACLE_ESP] != NARROW_ORACLE_INITIAL_ESP ||
        machine.registers[NARROW_ORACLE_EBP] != 64u ||
        machine.registers[NARROW_ORACLE_EBX] != initial_ebx ||
        machine.registers[NARROW_ORACLE_ESI] != initial_esi ||
        machine.registers[NARROW_ORACLE_EDI] != initial_edi ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, &preserved) ||
        preserved != return_address) {
        return 0;
    }
    *result_out = machine.registers[NARROW_ORACLE_EAX];
    return 1;
}

static int validate_flags_snapshot_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                            const ctool_elf32_symbol_t *symbol, int expect_cli) {
    static const ctool_u8 plain_bytes[] = {0x9cu, 0x58u};
    static const ctool_u8 cli_bytes[] = {0x9cu, 0x58u, 0xfau};
    const ctool_u8 *expected_bytes = expect_cli != 0 ? cli_bytes : plain_bytes;
    ctool_u32 expected_size =
        expect_cli != 0 ? (ctool_u32)sizeof(cli_bytes) : (ctool_u32)sizeof(plain_bytes);
    ctool_u32 cursor = 0u;
    ctool_u32 target_count = 0u;
    if (job == NULL || text == NULL || symbol == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value) {
        (void)fprintf(stderr, "flags snapshot function range differs\n");
        return 0;
    }
    if (symbol->size != (expect_cli != 0 ? 47u : 46u)) {
        (void)fprintf(stderr, "flags snapshot function size differs: %u\n",
                      (unsigned int)symbol->size);
        return 0;
    }
    while (cursor < symbol->size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_PUSHF) {
            if (remaining.size < expected_size ||
                memcmp(remaining.data, expected_bytes, (size_t)expected_size) != 0) {
                (void)fprintf(stderr, "flags snapshot instruction bytes differ\n");
                return 0;
            }
            target_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != symbol->size || target_count != 1u) {
        (void)fprintf(stderr, "flags snapshot instruction count differs: %u\n",
                      (unsigned int)target_count);
        return 0;
    }
    return 1;
}

static int validate_flags_restore_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                           const ctool_elf32_symbol_t *symbol) {
    ctool_u32 cursor = 0u;
    ctool_u32 restore_count = 0u;
    if (job == NULL || text == NULL || symbol == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value) {
        (void)fprintf(stderr, "flags restore function range differs\n");
        return 0;
    }
    while (cursor < symbol->size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_POPF) {
            const ctool_u8 *function_bytes = text->contents.data + symbol->value;
            static const ctool_u8 expected_restore[] = {0x58u, 0x50u, 0x9du};
            if (decoded.instruction.operand_count != 0u || decoded.consumed != 1u || cursor < 2u ||
                memcmp(function_bytes + cursor - 2u, expected_restore, sizeof(expected_restore)) !=
                    0) {
                (void)fprintf(stderr, "flags restore instruction bytes differ\n");
                return 0;
            }
            restore_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != symbol->size || restore_count != 1u) {
        (void)fprintf(stderr, "flags restore instruction count differs: %u\n",
                      (unsigned int)restore_count);
        return 0;
    }
    return 1;
}

static int validate_register_snapshot_assembly_object(ctool_job_t *job,
                                                      const ctool_elf32_object_t *object) {
    static const char *const names[] = {"snapshot_eax", "snapshot_ebx", "snapshot_ecx",
                                        "snapshot_edx", "snapshot_esi", "snapshot_edi",
                                        "snapshot_ebp", "snapshot_esp", "snapshot_esp_alias"};
    static const ctool_u8 source_registers[] = {0u, 3u, 1u, 2u, 6u, 7u, 5u, 4u, 4u};
    static const ctool_u8 target_bytes[][2] = {{0x89u, 0xc0u}, {0x89u, 0xd8u}, {0x89u, 0xc8u},
                                               {0x89u, 0xd0u}, {0x89u, 0xf0u}, {0x89u, 0xf8u},
                                               {0x89u, 0xe8u}, {0x89u, 0xe0u}, {0x89u, 0xe0u}};
    static const ctool_u8 esp_function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x0cu, 0x8du, 0x45u, 0xfcu, 0x50u, 0x89u, 0x9du,
        0xf8u, 0xffu, 0xffu, 0xffu, 0x89u, 0xe0u, 0x89u, 0x85u, 0xf4u, 0xffu, 0xffu, 0xffu,
        0x8bu, 0x9du, 0xf8u, 0xffu, 0xffu, 0xffu, 0x58u, 0x8bu, 0x8du, 0xf4u, 0xffu, 0xffu,
        0xffu, 0x89u, 0x08u, 0x8bu, 0x45u, 0xfcu, 0x89u, 0xc0u, 0xc9u, 0xc3u,
    };
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    if (job == NULL || text == NULL || text->contents.data == NULL ||
        object->relocation_count != 0u) {
        (void)fprintf(stderr, "register snapshot object shape differs\n");
        return 0;
    }
    {
        ctool_u32 function_index;
        for (function_index = 0u; function_index < (ctool_u32)(sizeof(names) / sizeof(names[0]));
             function_index++) {
            const ctool_elf32_symbol_t *symbol =
                obj_test_find_symbol(object, names[function_index]);
            ctool_u32 cursor = 0u;
            ctool_u32 target_count = 0u;
            if (symbol == NULL || symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
                symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
                symbol->value > text->contents.size ||
                symbol->size > text->contents.size - symbol->value || symbol->size != 46u ||
                memcmp(text->contents.data + symbol->value + symbol->size - 4u, "\x89\xc0\xc9\xc3",
                       4u) != 0 ||
                (function_index == 7u &&
                 (sizeof(esp_function_bytes) != 46u ||
                  memcmp(text->contents.data + symbol->value, esp_function_bytes,
                         sizeof(esp_function_bytes)) != 0))) {
                (void)fprintf(stderr, "register snapshot function %s shape differs: %u bytes\n",
                              names[function_index],
                              symbol == NULL ? 0u : (unsigned int)symbol->size);
                return 0;
            }
            while (cursor < symbol->size) {
                ctool_x86_decoded_t decoded;
                ctool_bytes_t remaining = ctool_bytes(text->contents.data + symbol->value + cursor,
                                                      symbol->size - cursor);
                ctool_status_t status;
                (void)memset(&decoded, 0xa5, sizeof(decoded));
                status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
                if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
                    decoded.consumed == 0u) {
                    return 0;
                }
                if (cursor < symbol->size - 4u &&
                    decoded.instruction.mnemonic == CTOOL_X86_MN_MOV &&
                    decoded.instruction.operand_count == 2u &&
                    decoded.instruction.operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                    decoded.instruction.operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                    decoded.instruction.operands[0].as.reg.index == 0u &&
                    decoded.instruction.operands[1].kind == CTOOL_X86_OPERAND_REGISTER &&
                    decoded.instruction.operands[1].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                    decoded.instruction.operands[1].as.reg.index ==
                        source_registers[function_index]) {
                    if (decoded.consumed != 2u || remaining.size < 2u ||
                        memcmp(remaining.data, target_bytes[function_index], 2u) != 0) {
                        (void)fprintf(stderr, "register snapshot function %s target bytes differ\n",
                                      names[function_index]);
                        return 0;
                    }
                    target_count++;
                }
                cursor += decoded.consumed;
            }
            if (cursor != symbol->size || target_count != 1u) {
                (void)fprintf(stderr, "register snapshot function %s target count differs: %u\n",
                              names[function_index], (unsigned int)target_count);
                return 0;
            }
        }
    }
    {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, "snapshot_return_slot");
        ctool_u32 cursor = 0u;
        ctool_u32 target_count = 0u;
        if (symbol == NULL || symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
            symbol->size > text->contents.size - symbol->value) {
            (void)fprintf(stderr, "return slot snapshot range differs\n");
            return 0;
        }
        while (cursor < symbol->size) {
            ctool_x86_decoded_t decoded;
            ctool_bytes_t remaining =
                ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
            ctool_status_t status;
            (void)memset(&decoded, 0xa5, sizeof(decoded));
            status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
            if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
                decoded.consumed == 0u) {
                return 0;
            }
            if (decoded.instruction.mnemonic == CTOOL_X86_MN_MOV &&
                decoded.instruction.operand_count == 2u &&
                decoded.instruction.operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                decoded.instruction.operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                decoded.instruction.operands[0].as.reg.index == 0u &&
                decoded.instruction.operands[1].kind == CTOOL_X86_OPERAND_MEMORY &&
                decoded.instruction.operands[1].as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                decoded.instruction.operands[1].as.memory.base.index == 5u &&
                decoded.instruction.operands[1].as.memory.index.class_id == CTOOL_X86_REG_NONE &&
                decoded.instruction.operands[1].as.memory.displacement.kind ==
                    CTOOL_X86_VALUE_CONSTANT &&
                decoded.instruction.operands[1].as.memory.displacement.bits == 4u) {
                static const ctool_u8 return_slot_bytes[] = {0x8bu, 0x85u, 0x04u,
                                                             0x00u, 0x00u, 0x00u};
                if (decoded.consumed != (ctool_u32)sizeof(return_slot_bytes) ||
                    remaining.size < (ctool_u32)sizeof(return_slot_bytes) ||
                    memcmp(remaining.data, return_slot_bytes, sizeof(return_slot_bytes)) != 0) {
                    (void)fprintf(stderr, "return slot snapshot bytes differ\n");
                    return 0;
                }
                target_count++;
            }
            cursor += decoded.consumed;
        }
        if (symbol->size != 50u || cursor != symbol->size || target_count != 1u) {
            (void)fprintf(stderr, "return slot snapshot shape differs: %u bytes, %u reads\n",
                          (unsigned int)symbol->size, (unsigned int)target_count);
            return 0;
        }
    }
    if (!validate_flags_snapshot_function(job, text, obj_test_find_symbol(object, "snapshot_flags"),
                                          0) ||
        !validate_flags_snapshot_function(job, text,
                                          obj_test_find_symbol(object, "snapshot_flags_cli"), 1) ||
        !validate_flags_restore_function(job, text,
                                         obj_test_find_symbol(object, "restore_flags"))) {
        return 0;
    }
    {
        static const struct {
            const char *name;
            ctool_u32 expected;
        } cases[] = {{"snapshot_ebx", 0x33445566u},
                     {"snapshot_esi", 0x778899aau},
                     {"snapshot_edi", 0xbbccddefu},
                     {"snapshot_ebp", NARROW_ORACLE_INITIAL_ESP - 4u},
                     {"snapshot_esp", NARROW_ORACLE_INITIAL_ESP - 20u},
                     {"snapshot_esp_alias", NARROW_ORACLE_INITIAL_ESP - 20u},
                     {"snapshot_return_slot", 0x13579bdfu}};

        ctool_u32 case_index;
        for (case_index = 0u; case_index < (ctool_u32)(sizeof(cases) / sizeof(cases[0]));
             case_index++) {
            ctool_u32 result = 0u;
            if (!register_snapshot_oracle_execute(
                    job, text, obj_test_find_symbol(object, cases[case_index].name), &result) ||
                result != cases[case_index].expected) {
                (void)fprintf(stderr, "register snapshot execution %s differs: %08x\n",
                              cases[case_index].name, (unsigned int)result);
                return 0;
            }
        }
    }
    return 1;
}

int run_register_snapshot_assembly_object(const char *host_root) {
    static const char source[] = "unsigned snapshot_eax(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"movl %%eax, %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "unsigned snapshot_ebx(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"movl %%ebx, %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "unsigned snapshot_ecx(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"movl %%ecx, %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "unsigned snapshot_edx(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"movl %%edx, %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "unsigned snapshot_esi(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"movl %%esi, %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "unsigned snapshot_edi(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"movl %%edi, %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "unsigned snapshot_ebp(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"movl %%ebp, %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "unsigned snapshot_esp(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"movl %%esp, %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "unsigned snapshot_esp_alias(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"mov %%esp, %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "unsigned snapshot_return_slot(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"movl 4(%%ebp), %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "unsigned snapshot_flags(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"pushfl\\n\\tpopl %0\\n\\t\" : "
                                 "\"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "unsigned snapshot_flags_cli(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"pushf; pop %0; cli\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "void restore_flags(unsigned value) {\n"
                                 "  __asm__ volatile(\"pushl %0\\n\\tpopfl\\n\\t\" : : "
                                 "\"r\"(value) : \"cc\");\n"
                                 "}\n";
    static const ctool_u32 invalid_template_assemblies[] = {0u, 0u,  0u,  0u,  0u, 0u,
                                                            9u, 10u, 10u, 11u, 11u};
    static const char *const invalid_templates[] = {
        "movw %%esp, %0",      "movl %0, %%esp",      "movl %%cr0, %0",         "movl %%esp, %1",
        "movl %%esp, %0; nop", "nop; movl %%esp, %0", "movl 8(%%ebp), %0",      "pushfl; popw %0",
        "pushfl popl %0",      "pushf; pop %0; sti",  "pushf; pop %0; cli; nop"};
    static const char *const invalid_template_contexts[] = {
        "word register snapshot",
        "reversed register snapshot",
        "control register snapshot",
        "unavailable register snapshot operand",
        "register snapshot with a trailing instruction",
        "register snapshot with a leading instruction",
        "wrong return slot displacement",
        "word flags destination",
        "flags snapshot without an instruction separator",
        "flags snapshot followed by STI",
        "flags snapshot with a trailing instruction"};
    static const char extra_output_source[] = "void bad(void) {\n"
                                              "  unsigned first;\n"
                                              "  unsigned second;\n"
                                              "  __asm__ volatile(\"mov %%esp, %0\" : "
                                              "\"=r\"(first), \"=r\"(second));\n"
                                              "}\n";
    static const char matching_input_source[] = "unsigned bad(unsigned input) {\n"
                                                "  unsigned output;\n"
                                                "  __asm__ volatile(\"mov %%esp, %0\" : "
                                                "\"=r\"(output) : \"0\"(input));\n"
                                                "  return output;\n"
                                                "}\n";
    static const char pointer_output_source[] =
        "void *bad(void) {\n"
        "  void *output;\n"
        "  __asm__ volatile(\"mov %%esp, %0\" : \"=r\"(output));\n"
        "  return output;\n"
        "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_translation_unit_t extra_output_unit;
    ctool_c_translation_unit_t matching_input_unit;
    ctool_c_translation_unit_t pointer_output_unit;
    ctool_c_assembly_t mutant_assemblies[13];
    ctool_c_assembly_operand_t mutant_operands[13];
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&extra_output_unit, 0, sizeof(extra_output_unit));
    (void)memset(&matching_input_unit, 0, sizeof(matching_input_unit));
    (void)memset(&pointer_output_unit, 0, sizeof(pointer_output_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/register-snapshot-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 13u || unit.assembly_count != 13u ||
        unit.assembly_operand_count != 13u ||
        !obj_test_parse_source_mode(job, "/register-snapshot-extra-output.c", extra_output_source,
                                    CTOOL_TRUE, &extra_output_unit) ||
        !obj_test_parse_source_mode(job, "/register-snapshot-matching-input.c",
                                    matching_input_source, CTOOL_TRUE, &matching_input_unit) ||
        !obj_test_parse_source_mode(job, "/register-snapshot-pointer-output.c",
                                    pointer_output_source, CTOOL_TRUE, &pointer_output_unit) ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "register snapshot assembly object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "register snapshot assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first register snapshot assembly object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, second, "repeat register snapshot assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "register snapshot assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/register-snapshot-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read register snapshot assembly object") ||
        !validate_register_snapshot_assembly_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.assemblies, sizeof(mutant_assemblies));
    (void)memcpy(mutant_operands, unit.assembly_operands, sizeof(mutant_operands));
    mutant = unit;
    mutant.assemblies = mutant_assemblies;
    mutant.assembly_operands = mutant_operands;
    for (index = 0u; index < (ctool_u32)(sizeof(invalid_templates) / sizeof(invalid_templates[0]));
         index++) {
        ctool_u32 assembly_index = invalid_template_assemblies[index];
        mutant_assemblies[assembly_index].template_text = ctool_string(invalid_templates[index]);
        if (!obj_test_expect_object_failure_preserves_unit(
                job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                "GNU inline assembly template is outside this i386 emission "
                "slice",
                invalid_template_contexts[index]) ||
            ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
            obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
            goto cleanup;
        }
        mutant_assemblies[assembly_index] = unit.assemblies[assembly_index];
    }

    mutant_assemblies[0].flags = 0u;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "nonvolatile register snapshot") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[10].flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "flags snapshot with a memory clobber") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[10] = unit.assemblies[10];

    mutant_operands[0].constraint = ctool_string("=a");
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "fixed-register snapshot output") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_assemblies[0].flags |= 0x80000000u;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "register snapshot with an unknown flag") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].template_text.data = NULL;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "register snapshot with missing template storage") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_operands[0].expression = unit.expression_count;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "register snapshot with an unavailable output expression") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_operands[0].type = unit.graph.type_count;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "register snapshot with an unavailable output type") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_assemblies[12].flags &= ~CTOOL_C_ASSEMBLY_CC_CLOBBER;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "flags restore without cc clobber") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[12] = unit.assemblies[12];

    mutant_assemblies[12].template_text = ctool_string("nop");
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "unrelated object cc clobber template") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[12] = unit.assemblies[12];

    mutant_operands[12].constraint = ctool_string("a");
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "flags restore fixed-register object input") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[12] = unit.assembly_operands[12];

    if (!obj_test_expect_object_failure_preserves_unit(
            job, &extra_output_unit, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "register snapshot with two outputs") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &matching_input_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "register snapshot with a matching input") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &pointer_output_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "register snapshot with a pointer output") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "register snapshot assembly recovery")) {
        goto cleanup;
    }
    if (ctool_buffer_view(failure).size != first_bytes.size ||
        memcmp(ctool_buffer_view(failure).data, first_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "register snapshot assembly recovery object differs\n");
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
        (void)puts("register-snapshot-assembly: ok");
        return 0;
    }
    return 1;
}

static int call_next_oracle_execute(ctool_job_t *job, const ctool_elf32_section_t *text,
                                    const ctool_elf32_symbol_t *symbol, ctool_u32 *result_out) {
    static const ctool_u32 code_base = 0x00400000u;
    static const ctool_u32 caller_return = 0x13579bdfu;
    static const ctool_u32 initial_ebx = 0x33445566u;
    static const ctool_u32 initial_esi = 0x778899aau;
    static const ctool_u32 initial_edi = 0xbbccddefu;
    narrow_oracle_machine_t machine;
    ctool_u32 preserved;
    ctool_u32 cursor = 0u;
    ctool_u32 call_count = 0u;
    ctool_bool returned = CTOOL_FALSE;
    if (job == NULL || text == NULL || symbol == NULL || result_out == NULL ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    (void)memset(&machine, 0, sizeof(machine));
    machine.registers[NARROW_ORACLE_EAX] = 0x11223344u;
    machine.registers[NARROW_ORACLE_ECX] = 0x22334455u;
    machine.registers[NARROW_ORACLE_EDX] = 0x44556677u;
    machine.registers[NARROW_ORACLE_EBX] = initial_ebx;
    machine.registers[NARROW_ORACLE_ESP] = NARROW_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = 64u;
    machine.registers[NARROW_ORACLE_ESI] = initial_esi;
    machine.registers[NARROW_ORACLE_EDI] = initial_edi;
    if (!narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, caller_return)) {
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
            decoded.consumed == 0u) {
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL) {
            ctool_u32 stack_pointer;
            ctool_u32 call_return;
            static const ctool_u8 call_bytes[] = {0xe8u, 0x00u, 0x00u, 0x00u, 0x00u};
            if (decoded.instruction.operand_count != 1u ||
                decoded.instruction.operands[0].kind != CTOOL_X86_OPERAND_RELATIVE ||
                decoded.consumed != (ctool_u32)sizeof(call_bytes) ||
                remaining.size < (ctool_u32)sizeof(call_bytes) ||
                memcmp(remaining.data, call_bytes, sizeof(call_bytes)) != 0) {
                return 0;
            }
            stack_pointer = machine.registers[NARROW_ORACLE_ESP] - 4u;
            call_return = code_base + symbol->value + cursor + decoded.consumed;
            if (!narrow_oracle_write_memory(&machine, stack_pointer, 32u, call_return)) {
                return 0;
            }
            machine.registers[NARROW_ORACLE_ESP] = stack_pointer;
            call_count++;
        } else if (!narrow_oracle_step(&machine, &decoded.instruction, &returned)) {
            return 0;
        }
        cursor += decoded.consumed;
    }
    if (returned == CTOOL_FALSE || cursor != symbol->size || call_count != 1u ||
        machine.registers[NARROW_ORACLE_ESP] != NARROW_ORACLE_INITIAL_ESP ||
        machine.registers[NARROW_ORACLE_EBP] != 64u ||
        machine.registers[NARROW_ORACLE_EBX] != initial_ebx ||
        machine.registers[NARROW_ORACLE_ESI] != initial_esi ||
        machine.registers[NARROW_ORACLE_EDI] != initial_edi ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, &preserved) ||
        preserved != caller_return) {
        return 0;
    }
    *result_out = machine.registers[NARROW_ORACLE_EAX];
    return 1;
}

static int validate_call_next_assembly_object(ctool_job_t *job,
                                              const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x0cu, 0x8du, 0x45u, 0xfcu, 0x50u, 0x89u, 0x9du, 0xf8u,
        0xffu, 0xffu, 0xffu, 0xe8u, 0x00u, 0x00u, 0x00u, 0x00u, 0x58u, 0x89u, 0x85u, 0xf4u, 0xffu,
        0xffu, 0xffu, 0x8bu, 0x9du, 0xf8u, 0xffu, 0xffu, 0xffu, 0x58u, 0x8bu, 0x8du, 0xf4u, 0xffu,
        0xffu, 0xffu, 0x89u, 0x08u, 0x8bu, 0x45u, 0xfcu, 0x89u, 0xc0u, 0xc9u, 0xc3u};
    static const ctool_u32 code_base = 0x00400000u;
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, "capture_eip");
    ctool_u32 cursor = 0u;
    ctool_u32 call_count = 0u;
    ctool_u32 pop_after_call_count = 0u;
    ctool_u32 oracle_result = 0u;
    if (job == NULL || text == NULL || symbol == NULL || text->contents.data == NULL ||
        object->relocation_count != 0u || symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        symbol->size != (ctool_u32)sizeof(expected_bytes) || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value ||
        memcmp(text->contents.data + symbol->value, expected_bytes, sizeof(expected_bytes)) != 0) {
        (void)fprintf(stderr, "call-next assembly object bytes differ\n");
        return 0;
    }
    while (cursor < symbol->size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL) {
            if (cursor != 16u || decoded.instruction.operand_count != 1u ||
                decoded.instruction.operands[0].kind != CTOOL_X86_OPERAND_RELATIVE ||
                decoded.consumed != 5u) {
                return 0;
            }
            call_count++;
        } else if (cursor == 21u && decoded.instruction.mnemonic == CTOOL_X86_MN_POP &&
                   decoded.instruction.operand_count == 1u &&
                   decoded.instruction.operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   decoded.instruction.operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                   decoded.instruction.operands[0].as.reg.index == 0u) {
            pop_after_call_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != symbol->size || call_count != 1u || pop_after_call_count != 1u ||
        !call_next_oracle_execute(job, text, symbol, &oracle_result) ||
        oracle_result != code_base + symbol->value + 21u) {
        (void)fprintf(stderr, "call-next assembly decoder or state oracle differs: %08x\n",
                      (unsigned int)oracle_result);
        return 0;
    }
    return 1;
}

int run_call_next_assembly_object(const char *host_root) {
    static const char source[] = "unsigned capture_eip(void) {\n"
                                 "  unsigned value;\n"
                                 "  __asm__ volatile(\"call 1f\\n1: popl %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_buffer_t *limited = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assembly;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/call-next-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 1u || unit.assembly_count != 1u ||
        unit.assembly_operand_count != 1u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "call-next assembly object setup failed\n");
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
    if (!obj_test_check_status(status, CTOOL_OK, "call-next assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first call-next assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat call-next assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size == 0u || first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "call-next assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/call-next-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read call-next assembly object") ||
        !validate_call_next_assembly_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    mutant = unit;
    mutant_assembly = unit.assemblies[0];
    mutant_assembly.template_text = ctool_string("call 1f; 1: popl %0");
    mutant.assemblies = &mutant_assembly;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "call-next assembly with a noncanonical separator") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    mutant_assembly = unit.assemblies[0];
    mutant_assembly.template_text = ctool_string("nop; call 1f\n1: popl %0");
    mutant.assemblies = &mutant_assembly;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission "
            "slice",
            "call-next assembly with a leading instruction") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &unit, limited, CTOOL_ERR_LIMIT, CTOOL_C_EMIT_DIAG_LIMIT,
            "CupidC object emission exceeded a configured resource limit",
            "limited call-next assembly object") ||
        ctool_buffer_rewind(limited, 0u) != CTOOL_OK ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "call-next assembly recovery") ||
        ctool_buffer_view(failure).size != first_bytes.size ||
        memcmp(ctool_buffer_view(failure).data, first_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "call-next assembly recovery object differs\n");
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
        (void)puts("call-next-assembly: ok");
        return 0;
    }
    return 1;
}

static int validate_naked_function_decoding(ctool_job_t *job, const ctool_elf32_section_t *text,
                                            const ctool_elf32_symbol_t *symbol,
                                            const ctool_x86_mnemonic_t *expected,
                                            ctool_u32 expected_count) {
    ctool_u32 cursor = 0u;
    ctool_u32 instruction = 0u;
    if (job == NULL || text == NULL || symbol == NULL || expected == NULL || expected_count == 0u ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    while (cursor < symbol->size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u || instruction >= expected_count ||
            decoded.instruction.mnemonic != expected[instruction]) {
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL ||
            decoded.instruction.mnemonic == CTOOL_X86_MN_JMP) {
            if (decoded.instruction.operand_count != 1u ||
                decoded.instruction.operands[0].kind != CTOOL_X86_OPERAND_RELATIVE ||
                decoded.consumed != 5u) {
                return 0;
            }
        } else if (decoded.instruction.operand_count != 0u || decoded.consumed != 1u) {
            return 0;
        }
        instruction++;
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && instruction == expected_count ? 1 : 0;
}

static int validate_naked_functions_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 wrapper_bytes[] = {0x60u, 0xe8u, 0xfcu, 0xffu,
                                             0xffu, 0xffu, 0x61u, 0xcfu};
    static const ctool_u8 panic_bytes[] = {0xfau, 0xf4u, 0xe9u, 0xfau, 0xffu, 0xffu, 0xffu};
    static const ctool_x86_mnemonic_t wrapper_instructions[] = {
        CTOOL_X86_MN_PUSHA, CTOOL_X86_MN_CALL, CTOOL_X86_MN_POPA, CTOOL_X86_MN_IRET};
    static const ctool_x86_mnemonic_t panic_instructions[] = {CTOOL_X86_MN_CLI, CTOOL_X86_MN_HLT,
                                                              CTOOL_X86_MN_JMP};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *handler = obj_test_find_symbol(object, "ipi_handler");
    const ctool_elf32_symbol_t *wrapper = obj_test_find_symbol(object, "wrapper");
    const ctool_elf32_symbol_t *panic = obj_test_find_symbol(object, "panic");
    const ctool_elf32_relocation_t *relocation =
        object->relocation_count == 1u ? &object->relocations[0] : NULL;
    if (text == NULL || text->contents.data == NULL ||
        text->contents.size != (ctool_u32)(sizeof(wrapper_bytes) + sizeof(panic_bytes)) ||
        handler == NULL || wrapper == NULL || panic == NULL ||
        handler->placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        handler->binding != CTOOL_ELF32_BIND_GLOBAL ||
        handler->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        wrapper->binding != CTOOL_ELF32_BIND_LOCAL ||
        wrapper->section_file_index != text->file_index || wrapper->value != 0u ||
        wrapper->size != (ctool_u32)sizeof(wrapper_bytes) ||
        panic->binding != CTOOL_ELF32_BIND_LOCAL || panic->section_file_index != text->file_index ||
        panic->value != (ctool_u32)sizeof(wrapper_bytes) ||
        panic->size != (ctool_u32)sizeof(panic_bytes) ||
        memcmp(text->contents.data + wrapper->value, wrapper_bytes, sizeof(wrapper_bytes)) != 0 ||
        memcmp(text->contents.data + panic->value, panic_bytes, sizeof(panic_bytes)) != 0 ||
        relocation == NULL || relocation->target_section_file_index != text->file_index ||
        relocation->offset != wrapper->value + 2u ||
        relocation->symbol_file_index != handler->file_index ||
        relocation->type != CTOOL_ELF32_R_386_PC32 || relocation->addend_known != CTOOL_TRUE ||
        relocation->addend != -4 ||
        !validate_naked_function_decoding(
            job, text, wrapper, wrapper_instructions,
            (ctool_u32)(sizeof(wrapper_instructions) / sizeof(wrapper_instructions[0]))) ||
        !validate_naked_function_decoding(
            job, text, panic, panic_instructions,
            (ctool_u32)(sizeof(panic_instructions) / sizeof(panic_instructions[0])))) {
        (void)fprintf(stderr, "naked function ELF, bytes, or ABI differ\n");
        return 0;
    }
    return 1;
}

int run_naked_functions_object(const char *host_root) {
    static const char source[] =
        "typedef int scalar_t;\n"
        "void ipi_handler(void);\n"
        "__attribute__((naked)) static void wrapper(void) {\n"
        "  __asm__ volatile(\"pushal\\ncall ipi_handler\\npopal\\niret\\n\");\n"
        "}\n"
        "__attribute__((naked)) static void panic(void) {\n"
        "  __asm__ volatile(\"cli\\n1: hlt\\njmp 1b\\n\");\n"
        "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_binding_t *mutant_bindings = NULL;
    ctool_c_assembly_t *mutant_assemblies = NULL;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 scalar = CTOOL_C_AST_NONE;
    ctool_u32 handler = CTOOL_C_AST_NONE;
    ctool_u32 wrapper = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/naked-functions-object.c", source, CTOOL_TRUE, &unit) ||
        unit.function_definition_count != 2u || unit.assembly_count != 2u ||
        unit.assembly_operand_count != 0u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "naked function object setup failed\n");
        goto cleanup;
    }
    for (index = 0u; index < unit.binding_count; index++) {
        if (obj_test_string_equal(unit.bindings[index].name, "scalar_t") != 0) {
            scalar = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "ipi_handler") != 0) {
            handler = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "wrapper") != 0) {
            wrapper = index;
        }
    }
    if (scalar >= unit.binding_count || handler >= unit.binding_count ||
        wrapper >= unit.binding_count ||
        unit.assemblies[0].direct_call_binding_plus_one != handler + 1u) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "naked function object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first naked function object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat naked function object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size == 0u || first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "naked function object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/naked-functions-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read naked function object") ||
        !validate_naked_functions_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (unit.binding_count != 0u &&
        sizeof(*mutant_bindings) > SIZE_MAX / (size_t)unit.binding_count) {
        goto cleanup;
    }
    mutant_bindings =
        (ctool_c_binding_t *)malloc((size_t)unit.binding_count * sizeof(*mutant_bindings));
    mutant_assemblies =
        (ctool_c_assembly_t *)malloc((size_t)unit.assembly_count * sizeof(*mutant_assemblies));
    if (mutant_bindings == NULL || mutant_assemblies == NULL) {
        goto cleanup;
    }
    mutant = unit;
    mutant.bindings = mutant_bindings;
    mutant.assemblies = mutant_assemblies;
    (void)memcpy(mutant_bindings, unit.bindings,
                 (size_t)unit.binding_count * sizeof(*mutant_bindings));
    (void)memcpy(mutant_assemblies, unit.assemblies,
                 (size_t)unit.assembly_count * sizeof(*mutant_assemblies));

    mutant_bindings[scalar].attributes |= CTOOL_C_DECL_ATTR_NAKED;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "naked attribute forged onto a typedef") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(mutant_bindings, unit.bindings,
                 (size_t)unit.binding_count * sizeof(*mutant_bindings));
    mutant_bindings[wrapper].attributes &= ~CTOOL_C_DECL_ATTR_NAKED;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_STATEMENT,
            "naked control-transfer assembly requires a naked function",
            "naked control bytes without naked metadata") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(mutant_bindings, unit.bindings,
                 (size_t)unit.binding_count * sizeof(*mutant_bindings));
    mutant_assemblies[0].direct_call_binding_plus_one = wrapper + 1u;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "forged naked direct-call object metadata") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.assemblies,
                 (size_t)unit.assembly_count * sizeof(*mutant_assemblies));
    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "naked function object recovery") ||
        ctool_buffer_view(failure).size != first_bytes.size ||
        memcmp(ctool_buffer_view(failure).data, first_bytes.data, (size_t)first_bytes.size) != 0) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(mutant_assemblies);
    free(mutant_bindings);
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
        (void)puts("naked-functions: ok");
        return 0;
    }
    return 1;
}

static int operand_free_assembly_is_target(ctool_x86_mnemonic_t mnemonic) {
    return mnemonic == CTOOL_X86_MN_PAUSE || mnemonic == CTOOL_X86_MN_NOP ||
                   mnemonic == CTOOL_X86_MN_STI || mnemonic == CTOOL_X86_MN_HLT ||
                   mnemonic == CTOOL_X86_MN_CLI || mnemonic == CTOOL_X86_MN_CLD ||
                   mnemonic == CTOOL_X86_MN_SFENCE || mnemonic == CTOOL_X86_MN_FNINIT
               ? 1
               : 0;
}

static int operand_free_assembly_uses_ebx(const ctool_x86_instruction_t *instruction) {
    ctool_u32 operand_index;
    if (instruction == NULL) {
        return 0;
    }
    for (operand_index = 0u; operand_index < instruction->operand_count; operand_index++) {
        const ctool_x86_operand_t *operand = &instruction->operands[operand_index];
        if ((operand->kind == CTOOL_X86_OPERAND_REGISTER &&
             operand->as.reg.class_id == CTOOL_X86_REG_GPR32 && operand->as.reg.index == 3u) ||
            (operand->kind == CTOOL_X86_OPERAND_MEMORY &&
             ((operand->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
               operand->as.memory.base.index == 3u) ||
              (operand->as.memory.index.class_id == CTOOL_X86_REG_GPR32 &&
               operand->as.memory.index.index == 3u)))) {
            return 1;
        }
    }
    return 0;
}

static int validate_operand_free_assembly_function(
    ctool_job_t *job, const ctool_elf32_section_t *text, const ctool_elf32_symbol_t *symbol,
    const ctool_x86_mnemonic_t *expected, ctool_u32 expected_count, const ctool_u8 *expected_bytes,
    ctool_u32 expected_byte_count) {
    ctool_u32 cursor = 0u;
    ctool_u32 found = 0u;
    if (job == NULL || text == NULL || symbol == NULL ||
        (expected_count != 0u && expected == NULL) || expected_bytes == NULL ||
        expected_byte_count == 0u || symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value || symbol->size != expected_byte_count ||
        memcmp(text->contents.data + symbol->value, expected_bytes, (size_t)expected_byte_count) !=
            0) {
        return 0;
    }
    while (cursor < symbol->size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u || operand_free_assembly_uses_ebx(&decoded.instruction)) {
            return 0;
        }
        if (operand_free_assembly_is_target(decoded.instruction.mnemonic)) {
            if (found >= expected_count || decoded.instruction.mnemonic != expected[found] ||
                decoded.instruction.operand_count != 0u) {
                return 0;
            }
            found++;
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && found == expected_count ? 1 : 0;
}

static int validate_operand_free_assembly_object(ctool_job_t *job,
                                                 const ctool_elf32_object_t *object) {
    static const ctool_x86_mnemonic_t basic_expected[] = {CTOOL_X86_MN_PAUSE, CTOOL_X86_MN_NOP,
                                                          CTOOL_X86_MN_STI, CTOOL_X86_MN_HLT};
    static const ctool_x86_mnemonic_t extended_expected[] = {
        CTOOL_X86_MN_CLI, CTOOL_X86_MN_CLD, CTOOL_X86_MN_SFENCE, CTOOL_X86_MN_FNINIT};
    static const ctool_u8 basic_bytes[] = {0x55u, 0x89u, 0xe5u, 0xf3u, 0x90u,
                                           0x90u, 0xfbu, 0xf4u, 0xc9u, 0xc3u};
    static const ctool_u8 extended_bytes[] = {0x55u, 0x89u, 0xe5u, 0xfau, 0xfcu, 0x0fu,
                                              0xaeu, 0xf8u, 0xdbu, 0xe3u, 0xc9u, 0xc3u};
    static const ctool_u8 barrier_bytes[] = {0x55u, 0x89u, 0xe5u, 0xc9u, 0xc3u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    if (text == NULL || text->contents.data == NULL || object->relocation_count != 0u ||
        !validate_operand_free_assembly_function(
            job, text, obj_test_find_symbol(object, "basic_wait"), basic_expected,
            (ctool_u32)(sizeof(basic_expected) / sizeof(basic_expected[0])), basic_bytes,
            (ctool_u32)sizeof(basic_bytes)) ||
        !validate_operand_free_assembly_function(
            job, text, obj_test_find_symbol(object, "extended_state"), extended_expected,
            (ctool_u32)(sizeof(extended_expected) / sizeof(extended_expected[0])), extended_bytes,
            (ctool_u32)sizeof(extended_bytes)) ||
        !validate_operand_free_assembly_function(
            job, text, obj_test_find_symbol(object, "memory_barrier"), NULL, 0u, barrier_bytes,
            (ctool_u32)sizeof(barrier_bytes))) {
        (void)fprintf(stderr, "operand-free assembly object differs\n");
        return 0;
    }
    return 1;
}

int run_operand_free_assembly_object(const char *host_root) {
    static const char source[] = "void basic_wait(void) {\n"
                                 "  __asm__(\"pause; nop; sti; hlt\");\n"
                                 "}\n"
                                 "void extended_state(void) {\n"
                                 "  __asm__ volatile("
                                 "\"cli; cld; sfence; fninit\" : : : \"memory\");\n"
                                 "}\n"
                                 "void memory_barrier(void) {\n"
                                 "  __asm__ volatile(\"\" : : : \"memory\");\n"
                                 "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assemblies[3];
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/operand-free-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 3u || unit.assembly_count != 3u ||
        unit.assembly_operand_count != 0u || unit.assembly_operands != NULL ||
        unit.assemblies == NULL ||
        unit.assemblies[1].flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        unit.assemblies[2].template_text.size != 0u ||
        unit.assemblies[2].flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "operand-free assembly object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "operand-free assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first operand-free assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat operand-free assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "operand-free assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/operand-free-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read operand-free assembly object") ||
        !validate_operand_free_assembly_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.assemblies, sizeof(mutant_assemblies));
    mutant_assemblies[0].template_text = ctool_string("pause; rdtsc");
    mutant = unit;
    mutant.assemblies = mutant_assemblies;
    if (!obj_test_expect_object_failure(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "operand-free assembly partial template failure") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    mutant_assemblies[0] = unit.assemblies[0];
    mutant_assemblies[2].flags &= ~CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "empty barrier missing memory clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    mutant_assemblies[2] = unit.assemblies[2];
    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "operand-free assembly recovery")) {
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
        (void)puts("operand-free-assembly: ok");
        return 0;
    }
    return 1;
}

static int kernel_start_register_operand(const ctool_x86_operand_t *operand, ctool_u8 index) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                   operand->width_bits == 32u && operand->as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                   operand->as.reg.index == index
               ? 1
               : 0;
}

static int kernel_start_immediate_operand(const ctool_x86_operand_t *operand, ctool_u32 bits) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_IMMEDIATE &&
                   operand->width_bits == 32u &&
                   operand->as.value.kind == CTOOL_X86_VALUE_CONSTANT &&
                   operand->as.value.bits == bits
               ? 1
               : 0;
}

static int validate_kernel_start_decoding(ctool_job_t *job, const ctool_elf32_section_t *text,
                                          const ctool_elf32_symbol_t *symbol) {
    static const ctool_u32 offsets[] = {3u, 8u, 10u, 15u, 20u, 22u, 25u, 27u, 28u, 30u, 35u};
    static const ctool_x86_mnemonic_t mnemonics[] = {
        CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_SUB,   CTOOL_X86_MN_SHR, CTOOL_X86_MN_XOR, CTOOL_X86_MN_CLD,
        CTOOL_X86_MN_STOSD, CTOOL_X86_MN_CALL};
    ctool_x86_decoded_t decoded[10];
    ctool_u32 index;
    if (job == NULL || text == NULL || symbol == NULL || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    for (index = 0u; index < 10u; index++) {
        ctool_bytes_t remaining = ctool_bytes(text->contents.data + symbol->value + offsets[index],
                                              symbol->size - offsets[index]);
        ctool_status_t status;
        (void)memset(&decoded[index], 0xa5, sizeof(decoded[index]));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded[index]);
        if (status != CTOOL_OK || decoded[index].kind != CTOOL_X86_DECODE_KNOWN ||
            decoded[index].instruction.mnemonic != mnemonics[index] ||
            decoded[index].consumed != offsets[index + 1u] - offsets[index]) {
            return 0;
        }
    }
    if (decoded[0].instruction.operand_count != 2u ||
        !kernel_start_register_operand(&decoded[0].instruction.operands[0], 4u) ||
        !kernel_start_immediate_operand(&decoded[0].instruction.operands[1], 0x01100000u) ||
        decoded[1].instruction.operand_count != 2u ||
        !kernel_start_register_operand(&decoded[1].instruction.operands[0], 5u) ||
        !kernel_start_register_operand(&decoded[1].instruction.operands[1], 4u) ||
        decoded[2].instruction.operand_count != 2u ||
        !kernel_start_register_operand(&decoded[2].instruction.operands[0], 7u) ||
        !kernel_start_immediate_operand(&decoded[2].instruction.operands[1], 0u) ||
        decoded[3].instruction.operand_count != 2u ||
        !kernel_start_register_operand(&decoded[3].instruction.operands[0], 1u) ||
        !kernel_start_immediate_operand(&decoded[3].instruction.operands[1], 0u) ||
        decoded[4].instruction.operand_count != 2u ||
        !kernel_start_register_operand(&decoded[4].instruction.operands[0], 1u) ||
        !kernel_start_register_operand(&decoded[4].instruction.operands[1], 7u) ||
        decoded[5].instruction.operand_count != 2u ||
        !kernel_start_register_operand(&decoded[5].instruction.operands[0], 1u) ||
        decoded[5].instruction.operands[1].kind != CTOOL_X86_OPERAND_IMMEDIATE ||
        decoded[5].instruction.operands[1].as.value.kind != CTOOL_X86_VALUE_CONSTANT ||
        decoded[5].instruction.operands[1].as.value.bits != 2u ||
        decoded[6].instruction.operand_count != 2u ||
        !kernel_start_register_operand(&decoded[6].instruction.operands[0], 0u) ||
        !kernel_start_register_operand(&decoded[6].instruction.operands[1], 0u) ||
        decoded[7].instruction.operand_count != 0u || decoded[7].instruction.prefixes != 0u ||
        decoded[8].instruction.operand_count != 0u ||
        decoded[8].instruction.prefixes != CTOOL_X86_PREFIX_REP ||
        decoded[9].instruction.operand_count != 1u ||
        decoded[9].instruction.operands[0].kind != CTOOL_X86_OPERAND_RELATIVE ||
        decoded[9].instruction.operands[0].as.value.kind != CTOOL_X86_VALUE_CONSTANT ||
        decoded[9].instruction.operands[0].as.value.bits != 0xfffffffcu ||
        decoded[9].encoding.field_count != 1u ||
        decoded[9].encoding.fields[0].kind != CTOOL_X86_FIELD_RELATIVE ||
        decoded[9].encoding.fields[0].operand_index != 0u ||
        decoded[9].encoding.fields[0].byte_offset != 1u ||
        decoded[9].encoding.fields[0].byte_width != 4u ||
        decoded[9].encoding.fields[0].pc_bias != 4u ||
        decoded[9].encoding.fields[0].encoded_addend != -4 ||
        decoded[2].encoding.field_count != 1u ||
        decoded[2].encoding.fields[0].kind != CTOOL_X86_FIELD_IMMEDIATE ||
        decoded[2].encoding.fields[0].operand_index != 1u ||
        decoded[2].encoding.fields[0].byte_offset != 1u ||
        decoded[2].encoding.fields[0].byte_width != 4u || decoded[3].encoding.field_count != 1u ||
        decoded[3].encoding.fields[0].kind != CTOOL_X86_FIELD_IMMEDIATE ||
        decoded[3].encoding.fields[0].operand_index != 1u ||
        decoded[3].encoding.fields[0].byte_offset != 1u ||
        decoded[3].encoding.fields[0].byte_width != 4u) {
        return 0;
    }
    return 1;
}

static int validate_kernel_start_assembly_object(ctool_job_t *job,
                                                 const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0xbcu, 0x00u, 0x00u, 0x10u, 0x01u, 0x89u, 0xe5u, 0xbfu,
        0x00u, 0x00u, 0x00u, 0x00u, 0xb9u, 0x00u, 0x00u, 0x00u, 0x00u, 0x29u, 0xf9u,
        0xc1u, 0xe9u, 0x02u, 0x31u, 0xc0u, 0xfcu, 0xf3u, 0xabu, 0xe8u, 0xfcu, 0xffu,
        0xffu, 0xffu, 0xfau, 0xf4u, 0xe9u, 0xfau, 0xffu, 0xffu, 0xffu};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_SUB,   CTOOL_X86_MN_SHR,
        CTOOL_X86_MN_XOR,  CTOOL_X86_MN_CLD, CTOOL_X86_MN_STOSD, CTOOL_X86_MN_CALL,
        CTOOL_X86_MN_CLI,  CTOOL_X86_MN_HLT, CTOOL_X86_MN_JMP};
    static const ctool_u32 branch_targets[] = {36u};
    static const ctool_u32 relocation_offsets[] = {11u, 16u, 31u};
    static const char *const relocation_symbols[] = {"_bss_start", "_kernel_end", "kmain"};
    static const ctool_u8 symbol_types[] = {CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_OBJECT,
                                            CTOOL_ELF32_SYMBOL_FUNCTION};
    static const ctool_u8 relocation_types[] = {CTOOL_ELF32_R_386_32, CTOOL_ELF32_R_386_32,
                                                CTOOL_ELF32_R_386_PC32};
    static const ctool_i32 relocation_addends[] = {0, 0, -4};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text.start");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text.start");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "_start");
    ctool_u32 index;
    if (object == NULL || text == NULL || rel_text == NULL || function == NULL ||
        text->contents.data == NULL || text->contents.size != (ctool_u32)sizeof(function_bytes) ||
        text->relocation_first != 0u || text->relocation_count != 3u ||
        object->relocation_count != 3u || object->relocations == NULL ||
        object->symbol_count != 5u ||
        !obj_test_symbol_matches(function, function->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 0u, (ctool_u32)sizeof(function_bytes)) ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), branch_targets,
                                  1u, "_start") ||
        !validate_kernel_start_decoding(job, text, function)) {
        (void)fprintf(stderr, "kernel start assembly object differs\n");
        return 0;
    }
    for (index = 0u; index < 3u; index++) {
        const ctool_elf32_symbol_t *symbol =
            obj_test_find_symbol(object, relocation_symbols[index]);
        if (symbol == NULL ||
            !obj_test_symbol_matches(symbol, symbol->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                     symbol_types[index], CTOOL_ELF32_SYMBOL_UNDEFINED,
                                     CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
            object->relocations[index].relocation_section_file_index != rel_text->file_index ||
            object->relocations[index].entry_index != index ||
            object->relocations[index].target_section_file_index != text->file_index ||
            object->relocations[index].offset != relocation_offsets[index] ||
            object->relocations[index].symbol_file_index != symbol->file_index ||
            object->relocations[index].type != relocation_types[index] ||
            object->relocations[index].addend_known != CTOOL_TRUE ||
            object->relocations[index].addend != relocation_addends[index]) {
            (void)fprintf(stderr, "kernel start assembly relocation %u differs\n",
                          (unsigned int)index);
            return 0;
        }
    }
    return 1;
}

int run_kernel_start_assembly_object(const char *host_root) {
    static const char source[] = "extern unsigned int _kernel_end;\n"
                                 "extern unsigned int _bss_start;\n"
                                 "void kmain(void);\n"
                                 "void _start(void) __attribute__((section(\".text.start\")));\n"
                                 "void _start(void) {\n"
                                 "  asm volatile(\"mov $0x1100000, %%esp\\nmov %%esp, %%ebp\\n"
                                 "mov $_bss_start, %%edi\\nmov $_kernel_end, %%ecx\\n"
                                 "sub %%edi, %%ecx\\nshr $2, %%ecx\\n"
                                 "xor %%eax, %%eax\\ncld\\nrep stosl\\n\""
                                 " : : : \"eax\", \"ecx\", \"edi\", \"memory\");\n"
                                 "  kmain();\n"
                                 "}\n";
    static const char invalid_message[] = "CupidC IR lowering received an invalid translation unit";
    static const char framed_source[] =
        "extern unsigned int _kernel_end;\n"
        "extern unsigned int _bss_start;\n"
        "void kmain(void);\n"
        "void _start(void) __attribute__((section(\".text.start\")));\n"
        "void _start(void) {\n"
        "  asm volatile(\"mov $0xF00000, %%esp\\nmov %%esp, %%ebp\\n"
        "mov $_bss_start, %%edi\\nmov $_kernel_end, %%ecx\\n"
        "sub %%edi, %%ecx\\nshr $2, %%ecx\\n"
        "xor %%eax, %%eax\\ncld\\nrep stosl\\n\""
        " : : : \"eax\", \"ecx\", \"edi\", \"memory\");\n"
        "  int local = 0;\n"
        "  if (local == 0) kmain();\n"
        "}\n";
    static const char nested_source[] =
        "extern unsigned int _kernel_end;\n"
        "extern unsigned int _bss_start;\n"
        "void kmain(void);\n"
        "void _start(void) __attribute__((section(\".text.start\")));\n"
        "void _start(void) {\n"
        "  { asm volatile(\"cld\"); }\n"
        "  kmain();\n"
        "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_buffer_t *limited = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t framed_unit;
    ctool_c_translation_unit_t nested_unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assembly;
    ctool_c_assembly_t nested_assembly;
    ctool_c_binding_t *mutant_bindings = NULL;
    ctool_c_statement_t *mutant_statements = NULL;
    ctool_c_type_node_t *mutant_types = NULL;
    ctool_u32 *mutant_statement_children = NULL;
    ctool_u32 bss_start_binding = CTOOL_C_AST_NONE;
    ctool_u32 kernel_end_binding = CTOOL_C_AST_NONE;
    ctool_u32 start_binding = CTOOL_C_AST_NONE;
    ctool_u32 assembly_statement = CTOOL_C_AST_NONE;
    ctool_u32 body_statement;
    ctool_u32 index;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_bytes_t recovered_bytes;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&framed_unit, 0, sizeof(framed_unit));
    (void)memset(&nested_unit, 0, sizeof(nested_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/kernel-start-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 1u || unit.assembly_count != 1u ||
        unit.assembly_operand_count != 0u || unit.assemblies == NULL ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "kernel start assembly object setup failed\n");
        goto cleanup;
    }
    for (index = 0u; index < unit.binding_count; index++) {
        if (obj_test_string_equal(unit.bindings[index].name, "_bss_start") != 0) {
            bss_start_binding = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "_kernel_end") != 0) {
            kernel_end_binding = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "_start") != 0) {
            start_binding = index;
        }
    }
    for (index = 0u; index < unit.statement_count; index++) {
        if (unit.statements[index].kind == CTOOL_C_STATEMENT_ASSEMBLY &&
            unit.statements[index].assembly == 0u) {
            assembly_statement = index;
            break;
        }
    }
    body_statement = unit.function_definitions[0].body;
    mutant_bindings =
        (ctool_c_binding_t *)malloc((size_t)unit.binding_count * sizeof(*mutant_bindings));
    mutant_statements =
        (ctool_c_statement_t *)malloc((size_t)unit.statement_count * sizeof(*mutant_statements));
    mutant_types =
        (ctool_c_type_node_t *)malloc((size_t)unit.graph.type_count * sizeof(*mutant_types));
    mutant_statement_children = (ctool_u32 *)malloc((size_t)unit.statement_child_count *
                                                    sizeof(*mutant_statement_children));
    if (bss_start_binding == CTOOL_C_AST_NONE || kernel_end_binding == CTOOL_C_AST_NONE ||
        start_binding == CTOOL_C_AST_NONE || assembly_statement == CTOOL_C_AST_NONE ||
        body_statement >= unit.statement_count ||
        unit.statements[body_statement].kind != CTOOL_C_STATEMENT_COMPOUND ||
        unit.statements[body_statement].child_count < 2u || mutant_bindings == NULL ||
        mutant_statements == NULL || mutant_types == NULL || mutant_statement_children == NULL) {
        (void)fprintf(stderr, "kernel start assembly mutation setup failed\n");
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
    if (!obj_test_check_status(status, CTOOL_OK, "kernel start assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first kernel start assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat kernel start assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size == 0u || first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "kernel start assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/kernel-start-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read kernel start assembly object") ||
        !validate_kernel_start_assembly_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    if (!obj_test_parse_source_mode(job, "/kernel-start-framed-object.c", framed_source, CTOOL_TRUE,
                                    &framed_unit) ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &framed_unit, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "kernel entry stack reset cannot use a compiler-managed frame",
            "kernel stack reset with compiler-managed frame") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    if (!obj_test_parse_source_mode(job, "/kernel-start-nested-object.c", nested_source, CTOOL_TRUE,
                                    &nested_unit) ||
        nested_unit.assembly_count != 1u || nested_unit.assemblies == NULL ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    nested_assembly = nested_unit.assemblies[0];
    nested_assembly.template_text = unit.assemblies[0].template_text;
    nested_assembly.flags = unit.assemblies[0].flags;
    mutant = nested_unit;
    mutant.assemblies = &nested_assembly;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel stack reset nested in an entry compound") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    mutant_assembly = unit.assemblies[0];
    mutant_assembly.flags &= ~CTOOL_C_ASSEMBLY_EDI_CLOBBER;
    mutant = unit;
    mutant.assemblies = &mutant_assembly;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel start assembly missing edi clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    mutant_assembly = unit.assemblies[0];
    mutant_assembly.direct_call_binding_plus_one = 1u;
    mutant = unit;
    mutant.assemblies = &mutant_assembly;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel start assembly forged direct call") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    mutant_assembly = unit.assemblies[0];
    mutant_assembly.output_count = 1u;
    mutant = unit;
    mutant.assemblies = &mutant_assembly;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel start assembly forged output") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(mutant_bindings, unit.bindings,
                 (size_t)unit.binding_count * sizeof(*mutant_bindings));
    mutant = unit;
    mutant.bindings = mutant_bindings;
    mutant_bindings[bss_start_binding].type = unit.graph.type_count;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel start BSS symbol type out of range") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_bindings[bss_start_binding] = unit.bindings[bss_start_binding];
    mutant_bindings[bss_start_binding].type = unit.bindings[start_binding].type;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel start BSS symbol with function type") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_bindings[bss_start_binding] = unit.bindings[bss_start_binding];
    mutant_bindings[kernel_end_binding].linkage = CTOOL_C_LINKAGE_NONE;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel end symbol without external linkage") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_bindings[kernel_end_binding] = unit.bindings[kernel_end_binding];
    mutant_bindings[kernel_end_binding].file_scope_visible = CTOOL_FALSE;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel end symbol hidden from file scope") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_bindings[kernel_end_binding] = unit.bindings[kernel_end_binding];
    mutant_bindings[start_binding].name = ctool_string("ordinary");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel stack reset outside _start") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(mutant_types, unit.graph.types,
                 (size_t)unit.graph.type_count * sizeof(*mutant_types));
    mutant = unit;
    mutant.graph.types = mutant_types;
    mutant_types[unit.function_definitions[0].declared_type].has_prototype = CTOOL_FALSE;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel stack reset with old-style entry type") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(mutant_statements, unit.statements,
                 (size_t)unit.statement_count * sizeof(*mutant_statements));
    mutant = unit;
    mutant.statements = mutant_statements;
    mutant_statements[assembly_statement].assembly = unit.assembly_count;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel start statement with forged assembly reference") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(mutant_statement_children, unit.statement_children,
                 (size_t)unit.statement_child_count * sizeof(*mutant_statement_children));
    {
        ctool_u32 first_child = unit.statements[body_statement].first_child;
        ctool_u32 first_statement = mutant_statement_children[first_child];
        mutant_statement_children[first_child] = mutant_statement_children[first_child + 1u];
        mutant_statement_children[first_child + 1u] = first_statement;
    }
    mutant = unit;
    mutant.statement_children = mutant_statement_children;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "kernel stack reset after compiler-managed work") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    if (!obj_test_expect_object_failure(job, &unit, limited, CTOOL_ERR_LIMIT,
                                        CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                        "limited kernel start assembly object") ||
        ctool_buffer_rewind(limited, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "kernel start assembly recovery")) {
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(failure);
    if (recovered_bytes.size != first_bytes.size ||
        memcmp(recovered_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "kernel start assembly object did not recover\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(mutant_statement_children);
    free(mutant_types);
    free(mutant_statements);
    free(mutant_bindings);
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
        (void)puts("kernel-start-assembly: ok");
        return 0;
    }
    return 1;
}
