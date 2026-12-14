/**
 * @file attributes.cc
 * @brief Check section placement, function attributes and FPU policy.
 *
 * Inspect emitted symbols and reject floating work in the FPU setup path.
 */

#include "contract.h"
#include "modes.h"

static int instruction_uses_floating_register(const ctool_x86_instruction_t *instruction) {
    ctool_u32 index;
    if (instruction == NULL) {
        return 0;
    }
    for (index = 0u; index < instruction->operand_count; index++) {
        const ctool_x86_operand_t *operand = &instruction->operands[index];
        if (operand->kind == CTOOL_X86_OPERAND_REGISTER &&
            (operand->as.reg.class_id == CTOOL_X86_REG_X87 ||
             operand->as.reg.class_id == CTOOL_X86_REG_MMX ||
             operand->as.reg.class_id == CTOOL_X86_REG_XMM)) {
            return 1;
        }
    }
    return 0;
}

static int instruction_is_floating_work(const ctool_x86_instruction_t *instruction) {
    ctool_x86_mnemonic_t mnemonic;
    if (instruction == NULL) {
        return 0;
    }
    mnemonic = instruction->mnemonic;
    return instruction_uses_floating_register(instruction) != 0 ||
                   (mnemonic >= CTOOL_X86_MN_F2XM1 && mnemonic <= CTOOL_X86_MN_FYL2X) ||
                   mnemonic == CTOOL_X86_MN_LDMXCSR || mnemonic == CTOOL_X86_MN_STMXCSR ||
                   mnemonic == CTOOL_X86_MN_SFENCE
               ? 1
               : 0;
}

int run_fpu_init_codegen_policy(const char *host_root, const char *object_path) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_path_t path;
    ctool_source_t source;
    ctool_elf32_object_t object;
    const ctool_elf32_section_t *text;
    const ctool_elf32_symbol_t *symbol;
    ctool_u32 cursor = 0u;
    ctool_u32 cr4_writes = 0u;
    ctool_u32 fninit_count = 0u;
    ctool_u32 ldmxcsr_count = 0u;
    ctool_status_t status;
    int passed = 0;

    if (!obj_test_open_job(host_root, &adapter, &config, &job)) {
        goto cleanup;
    }
    path.text = ctool_string(object_path);
    (void)memset(&source, 0xa5, sizeof(source));
    status = ctool_job_load_source(job, &path, &source);
    (void)memset(&object, 0xa5, sizeof(object));
    if (status == CTOOL_OK) {
        status = ctool_elf32_read(job, &source, &object);
    }
    text = status == CTOOL_OK ? obj_test_find_section(&object, ".text")
                              : (const ctool_elf32_section_t *)0;
    symbol = status == CTOOL_OK ? obj_test_find_symbol(&object, "fpu_init_cpu")
                                : (const ctool_elf32_symbol_t *)0;
    if (!obj_test_check_status(status, CTOOL_OK, "read FPU production object") || text == NULL ||
        symbol == NULL || symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        symbol->section_file_index != text->file_index || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value || symbol->size == 0u) {
        (void)fprintf(stderr, "FPU initialization function range differs\n");
        goto cleanup;
    }

    while (cursor < symbol->size) {
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        int writes_cr4;
        int floating_work;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "FPU initialization decode failed at %u\n", (unsigned int)cursor);
            goto cleanup;
        }
        instruction = &decoded.instruction;
        writes_cr4 = instruction->mnemonic == CTOOL_X86_MN_MOV &&
                             instruction->operand_count == 2u &&
                             instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                             instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_CONTROL &&
                             instruction->operands[0].as.reg.index == 4u
                         ? 1
                         : 0;
        floating_work = instruction_is_floating_work(instruction);

        if (instruction->mnemonic == CTOOL_X86_MN_CALL) {
            (void)fprintf(stderr, "FPU initialization contains a runtime helper call\n");
            goto cleanup;
        }
        if (writes_cr4 != 0) {
            if (cr4_writes != 0u || fninit_count != 0u || ldmxcsr_count != 0u) {
                (void)fprintf(stderr, "FPU CR4 enable ordering differs\n");
                goto cleanup;
            }
            cr4_writes++;
        } else if (floating_work != 0) {
            if (cr4_writes != 1u) {
                (void)fprintf(stderr, "FPU work appears before the CR4 enable\n");
                goto cleanup;
            }
            if (instruction->mnemonic == CTOOL_X86_MN_FNINIT) {
                if (fninit_count != 0u || ldmxcsr_count != 0u) {
                    (void)fprintf(stderr, "FNINIT ordering differs\n");
                    goto cleanup;
                }
                fninit_count++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_LDMXCSR) {
                if (fninit_count != 1u || ldmxcsr_count != 0u || instruction->operand_count != 1u ||
                    instruction->operands[0].kind != CTOOL_X86_OPERAND_MEMORY ||
                    instruction->operands[0].width_bits != 32u) {
                    (void)fprintf(stderr, "LDMXCSR ordering or width differs\n");
                    goto cleanup;
                }
                ldmxcsr_count++;
            } else {
                (void)fprintf(stderr, "unexpected FPU, MMX, or SSE work in fpu_init_cpu\n");
                goto cleanup;
            }
        }
        cursor += decoded.consumed;
    }
    if (cursor != symbol->size || cr4_writes != 1u || fninit_count != 1u || ldmxcsr_count != 1u) {
        (void)fprintf(stderr, "FPU initialization policy counts differ\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("fpu-init-codegen-policy: ok");
        return 0;
    }
    return 1;
}

int run_section_attributes_object(const char *host_root) {
    static const char source[] = "extern int imported_value;\n"
                                 "extern int imported_call(void);\n"
                                 "static const int boot_magic "
                                 "__attribute__((aligned(16), section(\".boot.rodata\"))) = "
                                 "0x11223344;\n"
                                 "int boot_zero __attribute__((section(\".boot.data\"))) = 0;\n"
                                 "int boot_value __attribute__((section(\".boot.data\"))) = 5;\n"
                                 "int *boot_pointer __attribute__((section(\".boot.ptr\"))) = "
                                 "&boot_value;\n"
                                 "int boot_entry(void) "
                                 "__attribute__((section(\".text.start\")));\n"
                                 "int boot_entry(void) {\n"
                                 "  return imported_call() + imported_value + boot_value;\n"
                                 "}\n"
                                 "int boot_helper(void) "
                                 "__attribute__((section(\".text.start\")));\n"
                                 "int boot_helper(void) { return boot_entry(); }\n"
                                 "int ordinary_entry(void) { return 0; }\n";
    static const char incompatible_data_source[] =
        "int writable __attribute__((section(\".shared\"))) = 1;\n"
        "const int readonly __attribute__((section(\".shared\"))) = 2;\n";
    static const char incompatible_code_source[] =
        "int payload __attribute__((section(\".mixed\"))) = 1;\n"
        "int routine(void) __attribute__((section(\".mixed\")));\n"
        "int routine(void) { return payload; }\n";
    static const char section_conflict_message[] =
        "ELF section name is reused with incompatible flags";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t incompatible_data_unit;
    ctool_c_translation_unit_t incompatible_code_unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_binding_t *invalid_bindings = NULL;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    const ctool_elf32_section_t *boot_rodata;
    const ctool_elf32_section_t *boot_data;
    const ctool_elf32_section_t *boot_ptr;
    const ctool_elf32_section_t *start_text;
    const ctool_elf32_section_t *plain_text;
    const ctool_elf32_section_t *rel_ptr;
    const ctool_elf32_section_t *rel_start;
    const ctool_elf32_symbol_t *boot_magic;
    const ctool_elf32_symbol_t *boot_zero;
    const ctool_elf32_symbol_t *boot_value;
    const ctool_elf32_symbol_t *boot_pointer;
    const ctool_elf32_symbol_t *boot_entry;
    const ctool_elf32_symbol_t *boot_helper;
    const ctool_elf32_symbol_t *ordinary_entry;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 boot_value_binding;
    ctool_u32 index;
    ctool_u32 ptr_relocations = 0u;
    ctool_u32 start_relocations = 0u;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));

    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/section-attributes-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        !obj_test_parse_source_mode(job, "/section-flags-data.c", incompatible_data_source,
                                    CTOOL_TRUE, &incompatible_data_unit) ||
        !obj_test_parse_source_mode(job, "/section-flags-code.c", incompatible_code_source,
                                    CTOOL_TRUE, &incompatible_code_unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "section attribute object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first section attribute object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat section attribute object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "section attribute object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/section-attributes-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read section attribute object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    boot_rodata = obj_test_find_section(&object, ".boot.rodata");
    boot_data = obj_test_find_section(&object, ".boot.data");
    boot_ptr = obj_test_find_section(&object, ".boot.ptr");
    start_text = obj_test_find_section(&object, ".text.start");
    plain_text = obj_test_find_section(&object, ".text");
    rel_ptr = obj_test_find_section(&object, ".rel.boot.ptr");
    rel_start = obj_test_find_section(&object, ".rel.text.start");
    boot_magic = obj_test_find_symbol(&object, "boot_magic");
    boot_zero = obj_test_find_symbol(&object, "boot_zero");
    boot_value = obj_test_find_symbol(&object, "boot_value");
    boot_pointer = obj_test_find_symbol(&object, "boot_pointer");
    boot_entry = obj_test_find_symbol(&object, "boot_entry");
    boot_helper = obj_test_find_symbol(&object, "boot_helper");
    ordinary_entry = obj_test_find_symbol(&object, "ordinary_entry");
    if (boot_rodata == NULL || boot_rodata->type != CTOOL_ELF32_SHT_PROGBITS ||
        boot_rodata->flags != CTOOL_ELF32_SHF_ALLOC || boot_rodata->alignment != 16u ||
        boot_rodata->size != 4u || boot_rodata->contents.size != 4u ||
        boot_rodata->contents.data[0] != 0x44u || boot_rodata->contents.data[1] != 0x33u ||
        boot_rodata->contents.data[2] != 0x22u || boot_rodata->contents.data[3] != 0x11u ||
        boot_data == NULL || boot_data->type != CTOOL_ELF32_SHT_PROGBITS ||
        boot_data->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE) ||
        boot_data->alignment != 4u || boot_data->size != 8u || boot_data->contents.size != 8u ||
        boot_data->contents.data[0] != 0u || boot_data->contents.data[1] != 0u ||
        boot_data->contents.data[2] != 0u || boot_data->contents.data[3] != 0u ||
        boot_data->contents.data[4] != 5u || boot_data->contents.data[5] != 0u ||
        boot_data->contents.data[6] != 0u || boot_data->contents.data[7] != 0u ||
        boot_ptr == NULL || boot_ptr->type != CTOOL_ELF32_SHT_PROGBITS ||
        boot_ptr->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE) ||
        boot_ptr->alignment != 4u || boot_ptr->size != 4u || start_text == NULL ||
        start_text->type != CTOOL_ELF32_SHT_PROGBITS ||
        start_text->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR) ||
        start_text->alignment != 1u || start_text->size == 0u || plain_text == NULL ||
        plain_text->flags != (CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR) ||
        rel_ptr == NULL || boot_ptr->relocation_count != 1u || rel_start == NULL ||
        start_text->relocation_count != 4u || obj_test_find_section(&object, ".bss") != NULL ||
        obj_test_find_section(&object, ".data") != NULL || boot_magic == NULL ||
        boot_magic->section_file_index != boot_rodata->file_index || boot_magic->value != 0u ||
        boot_magic->size != 4u || boot_zero == NULL ||
        boot_zero->section_file_index != boot_data->file_index || boot_zero->value != 0u ||
        boot_zero->size != 4u || boot_value == NULL ||
        boot_value->section_file_index != boot_data->file_index || boot_value->value != 4u ||
        boot_value->size != 4u || boot_pointer == NULL ||
        boot_pointer->section_file_index != boot_ptr->file_index || boot_pointer->value != 0u ||
        boot_pointer->size != 4u || boot_entry == NULL ||
        boot_entry->section_file_index != start_text->file_index || boot_helper == NULL ||
        boot_helper->section_file_index != start_text->file_index ||
        boot_helper->value < boot_entry->value + boot_entry->size || ordinary_entry == NULL ||
        ordinary_entry->section_file_index != plain_text->file_index) {
        (void)fprintf(stderr, "section attribute ELF placement differs\n");
        for (index = 0u; index < object.section_count; index++) {
            const ctool_elf32_section_t *candidate = &object.sections[index];
            (void)fprintf(stderr, "section %u: %.*s type=%u flags=%u align=%u size=%u relocs=%u\n",
                          candidate->file_index, (int)candidate->name.size, candidate->name.data,
                          candidate->type, candidate->flags, candidate->alignment, candidate->size,
                          candidate->relocation_count);
        }
        for (index = 0u; index < object.symbol_count; index++) {
            const ctool_elf32_symbol_t *candidate = &object.symbols[index];
            (void)fprintf(stderr, "symbol %u: %.*s section=%u value=%u size=%u\n",
                          candidate->file_index, (int)candidate->name.size, candidate->name.data,
                          candidate->section_file_index, candidate->value, candidate->size);
        }
        goto cleanup;
    }
    for (index = 0u; index < object.relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object.relocations[index];
        if (relocation->target_section_file_index == boot_ptr->file_index) {
            const ctool_elf32_symbol_t *target =
                obj_test_find_symbol_file_index(&object, relocation->symbol_file_index);
            if (relocation->type != CTOOL_ELF32_R_386_32 || target != boot_value) {
                (void)fprintf(stderr, "custom data relocation differs\n");
                goto cleanup;
            }
            ptr_relocations++;
        } else if (relocation->target_section_file_index == start_text->file_index) {
            if (relocation->type != CTOOL_ELF32_R_386_32 &&
                relocation->type != CTOOL_ELF32_R_386_PC32) {
                (void)fprintf(stderr, "custom text relocation type differs\n");
                goto cleanup;
            }
            start_relocations++;
        }
    }
    if (ptr_relocations != 1u || start_relocations != 4u) {
        (void)fprintf(stderr, "custom section relocation ownership differs\n");
        goto cleanup;
    }

    if (!obj_test_expect_object_failure_preserves_unit(
            job, &incompatible_data_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SECTION,
            section_conflict_message, "writable and readonly section collision") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &incompatible_code_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SECTION,
            section_conflict_message, "code and data section collision") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    if (unit.binding_count != 0u &&
        sizeof(*invalid_bindings) > SIZE_MAX / (size_t)unit.binding_count) {
        goto cleanup;
    }
    invalid_bindings =
        (ctool_c_binding_t *)malloc((size_t)unit.binding_count * sizeof(*invalid_bindings));
    if (invalid_bindings == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_bindings, unit.bindings,
                 (size_t)unit.binding_count * sizeof(*invalid_bindings));
    invalid_unit = unit;
    invalid_unit.bindings = invalid_bindings;
    boot_value_binding = CTOOL_C_AST_NONE;
    for (index = 0u; index < unit.binding_count; index++) {
        if (obj_test_string_equal(unit.bindings[index].name, "boot_value") != 0) {
            boot_value_binding = index;
            break;
        }
    }
    if (boot_value_binding >= unit.binding_count) {
        goto cleanup;
    }
    invalid_bindings[boot_value_binding].attributes &= ~CTOOL_C_DECL_ATTR_SECTION;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "malformed public section metadata")) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_bindings);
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
        (void)puts("section-attributes: ok");
        return 0;
    }
    return 1;
}

int run_unused_attributes_object(const char *host_root) {
    static const char attributed_source[] =
        "typedef int scalar_t;\n"
        "static int quiet_value __attribute__((unused)) = 3;\n"
        "static int quiet_helper(void) __attribute__((unused));\n"
        "static int quiet_helper(void) { return quiet_value; }\n"
        "int ordinary_helper(void) { return quiet_helper(); }\n";
    static const char plain_source[] = "typedef int scalar_t;\n"
                                       "static int quiet_value = 3;\n"
                                       "static int quiet_helper(void);\n"
                                       "static int quiet_helper(void) { return quiet_value; }\n"
                                       "int ordinary_helper(void) { return quiet_helper(); }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *plain = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t plain_unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_binding_t *bindings = NULL;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_bytes_t plain_bytes;
    ctool_u32 scalar = CTOOL_C_AST_NONE;
    ctool_u32 quiet_helper = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/unused-attributes-object.c", attributed_source,
                                    CTOOL_TRUE, &unit) ||
        !obj_test_parse_source_mode(job, "/plain-unused-object.c", plain_source, CTOOL_TRUE,
                                    &plain_unit)) {
        goto cleanup;
    }
    for (index = 0u; index < unit.binding_count; index++) {
        if (obj_test_string_equal(unit.bindings[index].name, "scalar_t") != 0) {
            scalar = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "quiet_helper") != 0) {
            quiet_helper = index;
        }
    }
    if (scalar >= unit.binding_count || quiet_helper >= unit.binding_count ||
        unit.bindings[quiet_helper].attributes != CTOOL_C_DECL_ATTR_UNUSED) {
        (void)fprintf(stderr, "unused attribute object fixture metadata differs\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &plain);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "unused attribute object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first unused attribute object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat unused attribute object") ||
        !obj_test_expect_object_success_preserves_unit(job, &plain_unit, plain,
                                                       "plain comparison object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    plain_bytes = ctool_buffer_view(plain);
    if (first_bytes.size != second_bytes.size || first_bytes.size != plain_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        memcmp(first_bytes.data, plain_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "unused attribute changed or destabilized object code\n");
        goto cleanup;
    }
    if (unit.binding_count != 0u && sizeof(*bindings) > SIZE_MAX / (size_t)unit.binding_count) {
        goto cleanup;
    }
    bindings = (ctool_c_binding_t *)malloc((size_t)unit.binding_count * sizeof(*bindings));
    if (bindings == NULL) {
        goto cleanup;
    }
    mutant = unit;
    mutant.bindings = bindings;

    (void)memcpy(bindings, unit.bindings, (size_t)unit.binding_count * sizeof(*bindings));
    bindings[scalar].attributes |= CTOOL_C_DECL_ATTR_UNUSED;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "public unused attribute on a typedef")) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(bindings, unit.bindings, (size_t)unit.binding_count * sizeof(*bindings));
    bindings[quiet_helper].type = unit.graph.type_count;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "public unused entity with an invalid type")) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(bindings, unit.bindings, (size_t)unit.binding_count * sizeof(*bindings));
    bindings[quiet_helper].file_scope_visible = CTOOL_FALSE;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "public unused entity hidden from file scope")) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(bindings);
    if (failure != NULL) {
        ctool_buffer_close(failure);
    }
    if (plain != NULL) {
        ctool_buffer_close(plain);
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
        (void)puts("unused-attributes: ok");
        return 0;
    }
    return 1;
}

static int validate_generated_used_object(const char *host_root) {
    static const char generated_source[] =
        "/* Exact declaration shape emitted by tools/hostbuild.py mksyms. */\n"
        "const unsigned char\n"
        "__attribute__((section(\".ksyms\"), used, aligned(4)))\n"
        "ksym_blob[] = {\n"
        "  0x4b, 0x53, 0x59, 0x4d,\n"
        "};\n"
        "const unsigned int ksym_blob_size = sizeof(ksym_blob);\n";
    ctool_host_adapter_t adapter;
    ctool_limits_t limits = ctool_default_limits();
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_path_t path;
    ctool_source_t source;
    ctool_c_pp_include_root_t include_root;
    ctool_c_pp_request_t pp_request;
    ctool_c_pp_result_t tape;
    ctool_c_parse_request_t parse_request;
    ctool_c_translation_unit_t unit;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    const ctool_elf32_section_t *ksyms;
    const ctool_elf32_section_t *rodata;
    const ctool_elf32_symbol_t *blob_symbol;
    const ctool_elf32_symbol_t *size_symbol;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 blob_binding = CTOOL_C_AST_NONE;
    ctool_u32 size_binding = CTOOL_C_AST_NONE;
    ctool_u32 encoded_size;
    ctool_u32 index;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    int passed = 0;

    limits.arena_bytes = 256u * 1024u * 1024u;
    status = ctool_host_adapter_init(&adapter, host_root);
    if (!obj_test_check_status(status, CTOOL_OK, "generated symbol host setup")) {
        return 0;
    }
    config = ctool_host_job_config(&adapter, limits);
    status = ctool_job_open(&config, &job);
    if (!obj_test_check_status(status, CTOOL_OK, "generated symbol job setup")) {
        return 0;
    }
    path.text = ctool_string("/kernel/cpu/ksyms_data.cc");
    (void)memset(&source, 0, sizeof(source));
    source.path = path;
    source.contents = ctool_bytes(generated_source, (ctool_u32)(sizeof(generated_source) - 1u));
    (void)memset(&include_root, 0, sizeof(include_root));
    include_root.directory.text = ctool_string("/kernel/core");
    include_root.forms = CTOOL_C_PP_INCLUDE_QUOTED | CTOOL_C_PP_INCLUDE_ANGLE;
    (void)memset(&pp_request, 0, sizeof(pp_request));
    pp_request.mode = CTOOL_C_PP_MODE_C11;
    pp_request.gnu_extensions = CTOOL_TRUE;
    pp_request.hosted_environment = CTOOL_FALSE;
    pp_request.include_roots = &include_root;
    pp_request.include_root_count = 1u;
    diagnostic_count = ctool_job_diagnostic_count(job);
    (void)memset(&tape, 0xa5, sizeof(tape));
    status = ctool_c_preprocess(job, &source, &pp_request, &tape);
    if (!obj_test_check_status(status, CTOOL_OK, "preprocess generated symbol source") ||
        tape.tokens == NULL || tape.token_count == 0u ||
        ctool_job_diagnostic_count(job) != diagnostic_count) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    (void)memset(&parse_request, 0, sizeof(parse_request));
    parse_request.mode = CTOOL_C_PP_MODE_C11;
    parse_request.gnu_extensions = CTOOL_TRUE;
    (void)memset(&unit, 0xa5, sizeof(unit));
    status = ctool_c_parse(job, &tape, &parse_request, &unit);
    if (!obj_test_check_status(status, CTOOL_OK, "parse generated symbol source") ||
        ctool_job_diagnostic_count(job) != diagnostic_count) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    for (index = 0u; index < unit.binding_count; index++) {
        if (obj_test_string_equal(unit.bindings[index].name, "ksym_blob") != 0) {
            blob_binding = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "ksym_blob_size") != 0) {
            size_binding = index;
        }
    }
    if (blob_binding >= unit.binding_count || size_binding >= unit.binding_count ||
        unit.bindings[blob_binding].kind != CTOOL_C_BINDING_OBJECT ||
        unit.bindings[blob_binding].attributes !=
            (CTOOL_C_DECL_ATTR_SECTION | CTOOL_C_DECL_ATTR_USED) ||
        obj_test_string_equal(unit.bindings[blob_binding].section_name, ".ksyms") == 0 ||
        unit.bindings[blob_binding].minimum_alignment != 4u ||
        unit.bindings[size_binding].kind != CTOOL_C_BINDING_OBJECT ||
        unit.bindings[size_binding].attributes != 0u) {
        (void)fprintf(stderr, "generated symbol source metadata differs\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 4096u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 4096u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "generated symbol object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first generated symbol object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat generated symbol object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size == 0u || first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "generated symbol object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/kernel/cpu/ksyms_data.o");
    object_source.contents = first_bytes;
    (void)memset(&object, 0, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    ksyms = status == CTOOL_OK ? obj_test_find_section(&object, ".ksyms") : NULL;
    rodata = status == CTOOL_OK ? obj_test_find_section(&object, ".rodata") : NULL;
    blob_symbol = status == CTOOL_OK ? obj_test_find_symbol(&object, "ksym_blob") : NULL;
    size_symbol = status == CTOOL_OK ? obj_test_find_symbol(&object, "ksym_blob_size") : NULL;
    if (!obj_test_check_status(status, CTOOL_OK, "read generated symbol object") ||
        object.file_type != CTOOL_ELF32_ET_REL || ksyms == NULL || rodata == NULL ||
        blob_symbol == NULL || size_symbol == NULL ||
        obj_test_find_section(&object, ".text") != NULL || object.relocation_count != 0u ||
        ksyms->type != CTOOL_ELF32_SHT_PROGBITS || ksyms->flags != CTOOL_ELF32_SHF_ALLOC ||
        ksyms->alignment != 4u || ksyms->size == 0u || ksyms->contents.size != ksyms->size ||
        blob_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        blob_symbol->binding != CTOOL_ELF32_BIND_GLOBAL ||
        blob_symbol->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        blob_symbol->section_file_index != ksyms->file_index || blob_symbol->value != 0u ||
        blob_symbol->size != ksyms->size || size_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        size_symbol->binding != CTOOL_ELF32_BIND_GLOBAL ||
        size_symbol->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        size_symbol->section_file_index != rodata->file_index || size_symbol->size != 4u ||
        size_symbol->value > rodata->contents.size ||
        rodata->contents.size - size_symbol->value < 4u) {
        (void)fprintf(stderr, "generated symbol ELF structure differs\n");
        goto cleanup;
    }
    encoded_size = (ctool_u32)rodata->contents.data[size_symbol->value] |
                   ((ctool_u32)rodata->contents.data[size_symbol->value + 1u] << 8u) |
                   ((ctool_u32)rodata->contents.data[size_symbol->value + 2u] << 16u) |
                   ((ctool_u32)rodata->contents.data[size_symbol->value + 3u] << 24u);
    if (encoded_size != ksyms->size) {
        (void)fprintf(stderr, "generated symbol size object does not match its blob\n");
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
    return passed;
}

int run_used_attributes_object(const char *host_root) {
    static const char attributed_source[] =
        "typedef int scalar_t;\n"
        "static int kept_value __attribute__((used)) = 3;\n"
        "static int kept_helper(void) __attribute__((__used__));\n"
        "static int kept_helper(void) { return kept_value; }\n"
        "int ordinary_helper(void) { return 0; }\n";
    static const char plain_source[] = "typedef int scalar_t;\n"
                                       "static int kept_value = 3;\n"
                                       "static int kept_helper(void);\n"
                                       "static int kept_helper(void) { return kept_value; }\n"
                                       "int ordinary_helper(void) { return 0; }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *plain = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t plain_unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_binding_t *bindings = NULL;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    const ctool_elf32_symbol_t *kept_value_symbol;
    const ctool_elf32_symbol_t *kept_helper_symbol;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_bytes_t plain_bytes;
    ctool_u32 scalar = CTOOL_C_AST_NONE;
    ctool_u32 kept_value = CTOOL_C_AST_NONE;
    ctool_u32 kept_helper = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/used-attributes-object.c", attributed_source, CTOOL_TRUE,
                                    &unit) ||
        !obj_test_parse_source_mode(job, "/plain-used-object.c", plain_source, CTOOL_TRUE,
                                    &plain_unit)) {
        goto cleanup;
    }
    for (index = 0u; index < unit.binding_count; index++) {
        if (obj_test_string_equal(unit.bindings[index].name, "scalar_t") != 0) {
            scalar = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "kept_value") != 0) {
            kept_value = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "kept_helper") != 0) {
            kept_helper = index;
        }
    }
    if (scalar >= unit.binding_count || kept_value >= unit.binding_count ||
        kept_helper >= unit.binding_count ||
        unit.bindings[kept_value].attributes != CTOOL_C_DECL_ATTR_USED ||
        unit.bindings[kept_helper].attributes != CTOOL_C_DECL_ATTR_USED) {
        (void)fprintf(stderr, "used attribute object fixture metadata differs\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &plain);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "used attribute object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first used attribute object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat used attribute object") ||
        !obj_test_expect_object_success_preserves_unit(job, &plain_unit, plain,
                                                       "plain used comparison object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    plain_bytes = ctool_buffer_view(plain);
    if (first_bytes.size != second_bytes.size || first_bytes.size != plain_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        memcmp(first_bytes.data, plain_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "used attribute changed or destabilized object code\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/used-attributes-object.o");
    object_source.contents = first_bytes;
    (void)memset(&object, 0, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    kept_value_symbol = status == CTOOL_OK ? obj_test_find_symbol(&object, "kept_value") : NULL;
    kept_helper_symbol = status == CTOOL_OK ? obj_test_find_symbol(&object, "kept_helper") : NULL;
    if (!obj_test_check_status(status, CTOOL_OK, "read used attribute object") ||
        kept_value_symbol == NULL || kept_helper_symbol == NULL ||
        kept_value_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        kept_value_symbol->binding != CTOOL_ELF32_BIND_LOCAL ||
        kept_value_symbol->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        kept_helper_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        kept_helper_symbol->binding != CTOOL_ELF32_BIND_LOCAL ||
        kept_helper_symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION) {
        (void)fprintf(stderr, "used attribute did not retain local ELF definitions\n");
        goto cleanup;
    }
    if (unit.binding_count != 0u && sizeof(*bindings) > SIZE_MAX / (size_t)unit.binding_count) {
        goto cleanup;
    }
    bindings = (ctool_c_binding_t *)malloc((size_t)unit.binding_count * sizeof(*bindings));
    if (bindings == NULL) {
        goto cleanup;
    }
    mutant = unit;
    mutant.bindings = bindings;

    (void)memcpy(bindings, unit.bindings, (size_t)unit.binding_count * sizeof(*bindings));
    bindings[scalar].attributes |= CTOOL_C_DECL_ATTR_USED;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "public used attribute on a typedef")) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(bindings, unit.bindings, (size_t)unit.binding_count * sizeof(*bindings));
    bindings[kept_helper].type = unit.graph.type_count;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "public used entity with an invalid type")) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(bindings, unit.bindings, (size_t)unit.binding_count * sizeof(*bindings));
    bindings[kept_helper].file_scope_visible = CTOOL_FALSE;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "public used entity hidden from file scope")) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "used attribute same-job recovery") ||
        ctool_buffer_view(failure).size != first_bytes.size ||
        memcmp(ctool_buffer_view(failure).data, first_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "used attribute object recovery differs\n");
        goto cleanup;
    }
    if (!validate_generated_used_object(host_root)) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(bindings);
    if (failure != NULL) {
        ctool_buffer_close(failure);
    }
    if (plain != NULL) {
        ctool_buffer_close(plain);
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
        (void)puts("used-attributes: ok");
        return 0;
    }
    return 1;
}

int run_function_codegen_attributes_object(const char *host_root) {
    static const char attributed_source[] =
        "typedef int scalar_t;\n"
        "static int noinline_helper(void) "
        "__attribute__((noinline));\n"
        "static int noinline_helper(void) { return 7; }\n"
        "static void target_setup(void) "
        "__attribute__((target(\"general-regs-only\")));\n"
        "static void target_setup(void) { __asm__ volatile(\"fninit\"); }\n"
        "int entry(void) { target_setup(); return noinline_helper(); }\n";
    static const char plain_source[] =
        "typedef int scalar_t;\n"
        "static int noinline_helper(void);\n"
        "static int noinline_helper(void) { return 7; }\n"
        "static void target_setup(void);\n"
        "static void target_setup(void) { __asm__ volatile(\"fninit\"); }\n"
        "int entry(void) { target_setup(); return noinline_helper(); }\n";
    static const char floating_target_source[] = "static float bad_target(void) "
                                                 "__attribute__((target(\"general-regs-only\")));\n"
                                                 "static float bad_target(void) { return 1.0f; }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *plain = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t plain_unit;
    ctool_c_translation_unit_t floating_target_unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_binding_t *bindings = NULL;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    const ctool_elf32_section_t *text;
    const ctool_elf32_symbol_t *target_symbol;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_bytes_t plain_bytes;
    ctool_u32 scalar = CTOOL_C_AST_NONE;
    ctool_u32 noinline_helper = CTOOL_C_AST_NONE;
    ctool_u32 target_setup = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_u32 fninit_count = 0u;
    ctool_status_t status;
    int passed = 0;

    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/function-codegen-attributes-object.c", attributed_source,
                                    CTOOL_TRUE, &unit) ||
        !obj_test_parse_source_mode(job, "/plain-function-codegen-attributes-object.c",
                                    plain_source, CTOOL_TRUE, &plain_unit) ||
        !obj_test_parse_source_mode(job, "/floating-function-codegen-attributes-object.c",
                                    floating_target_source, CTOOL_TRUE, &floating_target_unit)) {
        goto cleanup;
    }
    for (index = 0u; index < unit.binding_count; index++) {
        if (obj_test_string_equal(unit.bindings[index].name, "scalar_t") != 0) {
            scalar = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "noinline_helper") != 0) {
            noinline_helper = index;
        } else if (obj_test_string_equal(unit.bindings[index].name, "target_setup") != 0) {
            target_setup = index;
        }
    }
    if (scalar >= unit.binding_count || noinline_helper >= unit.binding_count ||
        target_setup >= unit.binding_count ||
        unit.bindings[noinline_helper].attributes != CTOOL_C_DECL_ATTR_NOINLINE ||
        unit.bindings[target_setup].attributes != CTOOL_C_DECL_ATTR_TARGET_GENERAL_REGS_ONLY) {
        (void)fprintf(stderr, "function code-generation attribute object fixture differs\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &plain);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK,
                               "function code-generation attribute object buffers") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, first, "first function code-generation attribute object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, second, "repeat function code-generation attribute object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &plain_unit, plain, "plain function code-generation comparison object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    plain_bytes = ctool_buffer_view(plain);
    if (first_bytes.size == 0u || first_bytes.size != second_bytes.size ||
        first_bytes.size != plain_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        memcmp(first_bytes.data, plain_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "function code-generation attributes changed or destabilized "
                              "object bytes\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/function-codegen-attributes-object.o");
    object_source.contents = first_bytes;
    (void)memset(&object, 0, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    text = status == CTOOL_OK ? obj_test_find_section(&object, ".text") : NULL;
    target_symbol = status == CTOOL_OK ? obj_test_find_symbol(&object, "target_setup") : NULL;
    if (!obj_test_check_status(status, CTOOL_OK,
                               "read function code-generation attribute object") ||
        text == NULL || target_symbol == NULL ||
        target_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        target_symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        target_symbol->section_file_index != text->file_index ||
        target_symbol->value > text->contents.size ||
        target_symbol->size > text->contents.size - target_symbol->value) {
        (void)fprintf(stderr, "function code-generation attribute ELF structure differs\n");
        goto cleanup;
    }
    for (index = 0u; index + 1u < target_symbol->size; index++) {
        ctool_u32 offset = target_symbol->value + index;
        if (text->contents.data[offset] == 0xdbu && text->contents.data[offset + 1u] == 0xe3u) {
            fninit_count++;
        }
    }
    if (fninit_count != 1u) {
        (void)fprintf(stderr, "explicit FNINIT emission differs in the target function\n");
        goto cleanup;
    }
    if (unit.binding_count != 0u && sizeof(*bindings) > SIZE_MAX / (size_t)unit.binding_count) {
        goto cleanup;
    }
    bindings = (ctool_c_binding_t *)malloc((size_t)unit.binding_count * sizeof(*bindings));
    if (bindings == NULL) {
        goto cleanup;
    }
    mutant = unit;
    mutant.bindings = bindings;

    (void)memcpy(bindings, unit.bindings, (size_t)unit.binding_count * sizeof(*bindings));
    bindings[scalar].attributes |= CTOOL_C_DECL_ATTR_NOINLINE;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "public noinline attribute on a typedef")) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(bindings, unit.bindings, (size_t)unit.binding_count * sizeof(*bindings));
    bindings[scalar].attributes |= CTOOL_C_DECL_ATTR_TARGET_GENERAL_REGS_ONLY;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "public target attribute on a typedef")) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    (void)memcpy(bindings, unit.bindings, (size_t)unit.binding_count * sizeof(*bindings));
    bindings[target_setup].file_scope_visible = CTOOL_FALSE;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "public target function hidden from file scope")) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    if (!obj_test_expect_object_failure_preserves_unit(
            job, &floating_target_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "general-regs-only function cannot use compiler-generated "
            "floating code",
            "floating object work in a general-regs-only function")) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, failure, "function code-generation attribute same-job recovery") ||
        ctool_buffer_view(failure).size != first_bytes.size ||
        memcmp(ctool_buffer_view(failure).data, first_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "function code-generation attribute object recovery differs\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(bindings);
    if (failure != NULL) {
        ctool_buffer_close(failure);
    }
    if (plain != NULL) {
        ctool_buffer_close(plain);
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
        (void)puts("function-codegen-attributes: ok");
        return 0;
    }
    return 1;
}

int run_unsigned_rotate_leaves(const char *host_root) {
    static const char *folded[] = {"rotate_right", "rotate_left", "rotate_reversed", "rotate_long"};
    static const char *ordinary[] = {
        "different_values", "different_complement", "volatile_value", "volatile_count",
        "mixed_types",      "signed_value",         "signed_count",   "wide_value"};
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_binding_t *bindings = NULL;
    ctool_path_t path;
    ctool_source_t source;
    ctool_elf32_object_t object;
    const ctool_elf32_section_t *text;
    ctool_u32 index;
    int ok = 0;
    if (!obj_test_open_job(host_root, &adapter, &config, &job))
        return 1;
    path.text = ctool_string("/toolchain/tests/cupidc/runtime/cupidc_rotate_leaf_runtime.cc");
    if (ctool_job_load_source(job, &path, &source) != CTOOL_OK ||
        !obj_test_parse_source(job, path.text.data, (const char *)source.contents.data, &unit) ||
        ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first) != CTOOL_OK ||
        ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first, "unsigned rotate leaves"))
        goto cleanup;
    source.path.text = ctool_string("/rotate-leaves.o");
    source.contents = ctool_buffer_view(first);
    if (ctool_elf32_read(job, &source, &object) != CTOOL_OK)
        goto cleanup;
    text = obj_test_find_section(&object, ".text");
    if (text == NULL)
        goto cleanup;
    for (index = 0u; index < sizeof(folded) / sizeof(folded[0]); index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(&object, folded[index]);
        const ctool_u8 *code;
        if (symbol == NULL || symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            symbol->section_file_index != text->file_index || symbol->size != 19u ||
            symbol->value > text->contents.size ||
            symbol->size > text->contents.size - symbol->value)
            goto cleanup;
        code = text->contents.data + symbol->value;
        if (code[15] != 0xd3u || code[16] != (index == 1u ? 0xc0u : 0xc8u) || code[17] != 0xc9u ||
            code[18] != 0xc3u)
            goto cleanup;
        /* Reversed source parameters must reverse both cdecl frame loads. */
        if (code[5] != (index == 2u ? 12u : 8u) || code[11] != (index == 2u ? 8u : 12u)) {
            (void)fprintf(stderr, "rotate parameter offsets differ: %s\n", folded[index]);
            goto cleanup;
        }
    }
    for (index = 0u; index < sizeof(ordinary) / sizeof(ordinary[0]); index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(&object, ordinary[index]);
        if (symbol == NULL || symbol->size <= 19u)
            goto cleanup;
    }
    bindings = (ctool_c_binding_t *)malloc((size_t)unit.binding_count * sizeof(*bindings));
    if (bindings == NULL)
        goto cleanup;
    (void)memcpy(bindings, unit.bindings, (size_t)unit.binding_count * sizeof(*bindings));
    bindings[unit.function_definitions[0].binding].type = unit.graph.type_count;
    mutant = unit;
    mutant.bindings = bindings;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, second, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "invalid rotate function type") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "rotate emission after rejected unit") ||
        ctool_buffer_view(first).size != ctool_buffer_view(second).size ||
        memcmp(ctool_buffer_view(first).data, ctool_buffer_view(second).data,
               (size_t)ctool_buffer_view(first).size) != 0)
        goto cleanup;
    ok = 1;
cleanup:
    if (!ok) {
        (void)fprintf(stderr, "unsigned rotate leaf contract differs\n");
        (void)ctool_job_render_diagnostics(job);
    }
    free(bindings);
    ctool_job_close(job);
    if (ok)
        (void)puts("unsigned-rotate-leaves: ok");
    return ok ? 0 : 1;
}
