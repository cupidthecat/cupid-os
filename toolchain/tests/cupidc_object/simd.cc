/**
 * @file simd.cc
 * @brief Verify state saves, control loads and SIMD operands.
 *
 * Decode the emitted instructions and verify the selected memory addresses.
 */

#include "contract.h"
#include "modes.h"

static int validate_fxsave_assembly_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                             const ctool_elf32_symbol_t *symbol) {
    static const ctool_u8 function_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u,
                                              0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x0fu,
                                              0xaeu, 0x00u, 0xc9u, 0xc3u};
    static const ctool_u8 fxsave_bytes[] = {0x0fu, 0xaeu, 0x00u};
    ctool_u32 cursor = 0u;
    ctool_u32 fxsave_count = 0u;
    if (job == NULL || text == NULL || symbol == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value ||
        symbol->size != (ctool_u32)sizeof(function_bytes) ||
        memcmp(text->contents.data + symbol->value, function_bytes, sizeof(function_bytes)) != 0) {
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
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_FXSAVE) {
            const ctool_x86_operand_t *operand;
            const ctool_x86_memory_t *memory;
            if (decoded.instruction.operand_count != 1u ||
                decoded.instruction.operands[0].kind != CTOOL_X86_OPERAND_MEMORY ||
                decoded.consumed != (ctool_u32)sizeof(fxsave_bytes) ||
                memcmp(remaining.data, fxsave_bytes, sizeof(fxsave_bytes)) != 0) {
                return 0;
            }
            operand = &decoded.instruction.operands[0];
            memory = &operand->as.memory;
            if (memory->address_bits != 32u || memory->segment.class_id != CTOOL_X86_REG_NONE ||
                memory->base.class_id != CTOOL_X86_REG_GPR32 || memory->base.index != 0u ||
                memory->index.class_id != CTOOL_X86_REG_NONE || memory->scale != 1u ||
                memory->displacement.kind != CTOOL_X86_VALUE_CONSTANT ||
                memory->displacement.bits != 0u) {
                return 0;
            }
            fxsave_count++;
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && fxsave_count == 1u ? 1 : 0;
}

static int validate_fxsave_assembly_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    if (text == NULL || text->contents.data == NULL || object->relocation_count != 0u ||
        !validate_fxsave_assembly_function(job, text, obj_test_find_symbol(object, "save_bytes")) ||
        !validate_fxsave_assembly_function(job, text, obj_test_find_symbol(object, "save_void"))) {
        (void)fprintf(stderr, "FXSAVE assembly object differs\n");
        return 0;
    }
    return 1;
}

int run_fxsave_assembly_object(const char *host_root) {
    static const char source[] = "typedef unsigned char u8;\n"
                                 "void save_bytes(u8 *state) {\n"
                                 "  __asm__ volatile(\"fxsave (%0)\" : : \"r\"(state) : "
                                 "\"memory\");\n"
                                 "}\n"
                                 "void save_void(void *state) {\n"
                                 "  __asm__ volatile(\"fxsave (%0)\" : : \"r\"(state) : "
                                 "\"memory\");\n"
                                 "}\n";
    static const char *const invalid_templates[] = {"fxsave 4(%0)",     "fxsave (%1)",
                                                    "fxrstor (%0)",     "fxsave (%0); nop",
                                                    "nop; fxsave (%0)", "fxsave (%0) "};
    static const char *const invalid_contexts[] = {
        "FXSAVE nonzero displacement", "FXSAVE unavailable operand", "FXRSTOR in the FXSAVE path",
        "FXSAVE trailing instruction", "FXSAVE leading instruction", "FXSAVE trailing whitespace"};
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assemblies[2];
    ctool_c_assembly_operand_t mutant_operands[2];
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/fxsave-assembly-object.c", source, CTOOL_TRUE, &unit) ||
        unit.function_definition_count != 2u || unit.assembly_count != 2u ||
        unit.assembly_operand_count != 2u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "FXSAVE assembly object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "FXSAVE assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first FXSAVE assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat FXSAVE assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "FXSAVE assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/fxsave-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read FXSAVE assembly object") ||
        !validate_fxsave_assembly_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (second_bytes.size != 388u ||
        obj_test_find_section(&object, ".text")->contents.size != 32u ||
        object.section_count != 5u || object.symbol_count != 3u || object.relocation_count != 0u) {
        (void)fprintf(stderr,
                      "fxsave-assembly: object metrics differ: object=%u text=%u "
                      "sections=%u symbols=%u relocations=%u\n",
                      (unsigned int)second_bytes.size,
                      (unsigned int)obj_test_find_section(&object, ".text")->contents.size,
                      (unsigned int)object.section_count, (unsigned int)object.symbol_count,
                      (unsigned int)object.relocation_count);
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.assemblies, sizeof(mutant_assemblies));
    (void)memcpy(mutant_operands, unit.assembly_operands, sizeof(mutant_operands));
    mutant = unit;
    mutant.assemblies = mutant_assemblies;
    mutant.assembly_operands = mutant_operands;
    for (index = 0u; index < (ctool_u32)(sizeof(invalid_templates) / sizeof(invalid_templates[0]));
         index++) {
        mutant_assemblies[0].template_text = ctool_string(invalid_templates[index]);
        if (!obj_test_expect_object_failure(
                job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                "GNU inline assembly template is outside this i386 emission "
                "slice",
                invalid_contexts[index]) ||
            obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
            ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
            goto cleanup;
        }
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags &= ~CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "FXSAVE missing memory clobber") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_operands[0].constraint = ctool_string("d");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "FXSAVE forged fixed-register input") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "FXSAVE assembly recovery")) {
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
        (void)puts("fxsave-assembly: ok");
        return 0;
    }
    return 1;
}

static int validate_control_memory_input_function(
    ctool_job_t *job, const ctool_elf32_section_t *text, const ctool_elf32_symbol_t *symbol,
    ctool_x86_mnemonic_t mnemonic, ctool_u16 width_bits, ctool_bytes_t function_bytes,
    ctool_bytes_t instruction_bytes) {
    ctool_u32 cursor = 0u;
    ctool_u32 instruction_count = 0u;
    if (job == NULL || text == NULL || symbol == NULL || function_bytes.data == NULL ||
        instruction_bytes.data == NULL || function_bytes.size == 0u ||
        instruction_bytes.size == 0u || symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value || symbol->size != function_bytes.size ||
        memcmp(text->contents.data + symbol->value, function_bytes.data,
               (size_t)function_bytes.size) != 0) {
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
        if (decoded.instruction.mnemonic == mnemonic) {
            const ctool_x86_operand_t *operand;
            const ctool_x86_memory_t *memory;
            if (decoded.instruction.operand_count != 1u ||
                decoded.instruction.operands[0].kind != CTOOL_X86_OPERAND_MEMORY ||
                decoded.instruction.operands[0].width_bits != width_bits ||
                decoded.consumed != instruction_bytes.size ||
                memcmp(remaining.data, instruction_bytes.data, (size_t)instruction_bytes.size) !=
                    0) {
                return 0;
            }
            operand = &decoded.instruction.operands[0];
            memory = &operand->as.memory;
            if (memory->address_bits != 32u || memory->segment.class_id != CTOOL_X86_REG_NONE ||
                memory->base.class_id != CTOOL_X86_REG_GPR32 || memory->base.index != 0u ||
                memory->index.class_id != CTOOL_X86_REG_NONE || memory->scale != 1u ||
                memory->displacement.kind != CTOOL_X86_VALUE_CONSTANT ||
                memory->displacement.bits != 0u || memory->displacement.addend != 0) {
                return 0;
            }
            instruction_count++;
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && instruction_count == 1u ? 1 : 0;
}

static int validate_control_memory_input_object(ctool_job_t *job,
                                                const ctool_elf32_object_t *object) {
    static const ctool_u8 ldmxcsr_function_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u,
                                                      0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x0fu,
                                                      0xaeu, 0x10u, 0xc9u, 0xc3u};
    static const ctool_u8 fldcw_function_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u,
                                                    0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
                                                    0x58u, 0xd9u, 0x28u, 0xc9u, 0xc3u};
    static const ctool_u8 ldmxcsr_bytes[] = {0x0fu, 0xaeu, 0x10u};
    static const ctool_u8 fldcw_bytes[] = {0xd9u, 0x28u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    if (text == NULL || text->contents.data == NULL || object->relocation_count != 0u ||
        !validate_control_memory_input_function(
            job, text, obj_test_find_symbol(object, "load_const"), CTOOL_X86_MN_LDMXCSR, 32u,
            ctool_bytes(ldmxcsr_function_bytes, (ctool_u32)sizeof(ldmxcsr_function_bytes)),
            ctool_bytes(ldmxcsr_bytes, (ctool_u32)sizeof(ldmxcsr_bytes))) ||
        !validate_control_memory_input_function(
            job, text, obj_test_find_symbol(object, "load_volatile"), CTOOL_X86_MN_LDMXCSR, 32u,
            ctool_bytes(ldmxcsr_function_bytes, (ctool_u32)sizeof(ldmxcsr_function_bytes)),
            ctool_bytes(ldmxcsr_bytes, (ctool_u32)sizeof(ldmxcsr_bytes))) ||
        !validate_control_memory_input_function(
            job, text, obj_test_find_symbol(object, "load_control_word"), CTOOL_X86_MN_FLDCW, 16u,
            ctool_bytes(fldcw_function_bytes, (ctool_u32)sizeof(fldcw_function_bytes)),
            ctool_bytes(fldcw_bytes, (ctool_u32)sizeof(fldcw_bytes)))) {
        (void)fprintf(stderr, "control memory-input object differs\n");
        return 0;
    }
    return 1;
}

int run_ldmxcsr_memory_input_object(const char *host_root) {
    static const char source[] = "typedef unsigned int u32;\n"
                                 "typedef unsigned short uint16_t;\n"
                                 "void load_const(const u32 *state) {\n"
                                 "  __asm__ volatile(\"ldmxcsr %0\" : : \"m\"(*state));\n"
                                 "}\n"
                                 "void load_volatile(volatile u32 *state) {\n"
                                 "  __asm__ volatile(\"ldmxcsr %0\" : : \"m\"(*state));\n"
                                 "}\n"
                                 "void load_control_word(const uint16_t *control) {\n"
                                 "  __asm__ volatile(\"fldcw %0\" : : \"m\"(*control));\n"
                                 "}\n";
    static const char invalid_message[] = "CupidC IR lowering received an invalid translation unit";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assemblies[3];
    ctool_c_assembly_operand_t mutant_operands[3];
    ctool_c_type_layout_t *mutant_layouts = NULL;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_bytes_t recovered_bytes;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/ldmxcsr-memory-input-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 3u || unit.assembly_count != 3u ||
        unit.assembly_operand_count != 3u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "control memory-input object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "control memory-input buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first control memory-input object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat control memory-input object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "control memory-input object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/ldmxcsr-memory-input-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read control memory-input object") ||
        !validate_control_memory_input_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (second_bytes.size != 444u ||
        obj_test_find_section(&object, ".text")->contents.size != 47u ||
        object.section_count != 5u || object.symbol_count != 4u || object.relocation_count != 0u) {
        (void)fprintf(stderr,
                      "control-memory-input: object metrics differ: object=%u text=%u "
                      "sections=%u symbols=%u relocations=%u\n",
                      (unsigned int)second_bytes.size,
                      (unsigned int)obj_test_find_section(&object, ".text")->contents.size,
                      (unsigned int)object.section_count, (unsigned int)object.symbol_count,
                      (unsigned int)object.relocation_count);
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.assemblies, sizeof(mutant_assemblies));
    (void)memcpy(mutant_operands, unit.assembly_operands, sizeof(mutant_operands));
    mutant = unit;
    mutant.assemblies = mutant_assemblies;
    mutant.assembly_operands = mutant_operands;

    mutant_assemblies[0].template_text = ctool_string("ldmxcsr 4(%0)");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged LDMXCSR displacement") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged LDMXCSR clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[2].template_text = ctool_string("fldcw 2(%0)");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged FLDCW displacement") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[2] = unit.assemblies[2];

    mutant_assemblies[2].flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged FLDCW clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[2] = unit.assemblies[2];

    mutant_operands[0].constraint = ctool_string("r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged LDMXCSR register input") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_operands[2].matching_output = 0u;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged FLDCW matching input") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[2] = unit.assembly_operands[2];

    if (unit.layout.type_count != 0u &&
        sizeof(*mutant_layouts) > SIZE_MAX / (size_t)unit.layout.type_count) {
        goto cleanup;
    }
    mutant_layouts =
        (ctool_c_type_layout_t *)malloc((size_t)unit.layout.type_count * sizeof(*mutant_layouts));
    if (mutant_layouts == NULL) {
        goto cleanup;
    }
    (void)memcpy(mutant_layouts, unit.layout.types,
                 (size_t)unit.layout.type_count * sizeof(*mutant_layouts));
    mutant_layouts[unit.assembly_operands[0].type].size = 2u;
    mutant.layout.types = mutant_layouts;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged LDMXCSR input layout") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_layouts[unit.assembly_operands[0].type] =
        unit.layout.types[unit.assembly_operands[0].type];

    mutant_layouts[unit.assembly_operands[2].type].size = 4u;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged FLDCW input layout") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant.layout.types = unit.layout.types;

    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "control memory-input recovery")) {
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(failure);
    if (recovered_bytes.size != first_bytes.size ||
        memcmp(recovered_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "control memory-input recovery object differs\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(mutant_layouts);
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
        (void)puts("ldmxcsr-memory-input: ok");
        return 0;
    }
    return 1;
}

static int validate_movss_memory_operand(const ctool_x86_operand_t *operand, ctool_bool memory) {
    if (operand == NULL) {
        return 0;
    }
    if (memory == CTOOL_FALSE) {
        return operand->kind == CTOOL_X86_OPERAND_REGISTER && operand->width_bits == 0u &&
                       operand->as.reg.class_id == CTOOL_X86_REG_XMM && operand->as.reg.index == 0u
                   ? 1
                   : 0;
    }
    if (operand->kind != CTOOL_X86_OPERAND_MEMORY || operand->width_bits != 32u ||
        operand->as.memory.address_bits != 32u ||
        operand->as.memory.segment.class_id != CTOOL_X86_REG_NONE ||
        operand->as.memory.base.class_id != CTOOL_X86_REG_GPR32 ||
        operand->as.memory.base.index != 0u ||
        operand->as.memory.index.class_id != CTOOL_X86_REG_NONE || operand->as.memory.scale != 1u ||
        operand->as.memory.displacement.kind != CTOOL_X86_VALUE_CONSTANT ||
        operand->as.memory.displacement.bits != 0u) {
        return 0;
    }
    return 1;
}

static int validate_movss_memory_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                          const ctool_elf32_symbol_t *symbol,
                                          const ctool_u8 *expected, ctool_u32 expected_size,
                                          ctool_u32 expected_loads, ctool_u32 expected_stores) {
    static const ctool_u8 load_bytes[] = {0xf3u, 0x0fu, 0x10u, 0x00u};
    static const ctool_u8 store_bytes[] = {0xf3u, 0x0fu, 0x11u, 0x00u};
    ctool_u32 cursor = 0u;
    ctool_u32 loads = 0u;
    ctool_u32 stores = 0u;
    if (job == NULL || text == NULL || symbol == NULL || expected == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value || symbol->size != expected_size ||
        memcmp(text->contents.data + symbol->value, expected, (size_t)expected_size) != 0) {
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
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_MOVSS) {
            if (decoded.instruction.operand_count != 2u) {
                return 0;
            }
            if (validate_movss_memory_operand(&decoded.instruction.operands[0], CTOOL_FALSE) &&
                validate_movss_memory_operand(&decoded.instruction.operands[1], CTOOL_TRUE)) {
                if (decoded.consumed != (ctool_u32)sizeof(load_bytes) ||
                    memcmp(remaining.data, load_bytes, sizeof(load_bytes)) != 0) {
                    return 0;
                }
                loads++;
            } else if (validate_movss_memory_operand(&decoded.instruction.operands[0],
                                                     CTOOL_TRUE) &&
                       validate_movss_memory_operand(&decoded.instruction.operands[1],
                                                     CTOOL_FALSE)) {
                if (decoded.consumed != (ctool_u32)sizeof(store_bytes) ||
                    memcmp(remaining.data, store_bytes, sizeof(store_bytes)) != 0) {
                    return 0;
                }
                stores++;
            } else {
                return 0;
            }
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && loads == expected_loads && stores == expected_stores ? 1 : 0;
}

static int validate_movss_memory_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 round_trip[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
                                          0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u,
                                          0x50u, 0x58u, 0xf3u, 0x0fu, 0x10u, 0x00u, 0x58u, 0xf3u,
                                          0x0fu, 0x11u, 0x00u, 0xc9u, 0xc3u};
    static const ctool_u8 load_xmm0[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u,
                                         0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0xf3u,
                                         0x0fu, 0x10u, 0x00u, 0xc9u, 0xc3u};
    static const ctool_u8 store_xmm0[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u,
                                          0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0xf3u,
                                          0x0fu, 0x11u, 0x00u, 0xc9u, 0xc3u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    if (text == NULL || text->contents.data == NULL || object->relocation_count != 0u ||
        !validate_movss_memory_function(job, text, obj_test_find_symbol(object, "round_trip"),
                                        round_trip, (ctool_u32)sizeof(round_trip), 1u, 1u) ||
        !validate_movss_memory_function(job, text, obj_test_find_symbol(object, "load_xmm0"),
                                        load_xmm0, (ctool_u32)sizeof(load_xmm0), 1u, 0u) ||
        !validate_movss_memory_function(job, text, obj_test_find_symbol(object, "store_xmm0"),
                                        store_xmm0, (ctool_u32)sizeof(store_xmm0), 0u, 1u)) {
        (void)fprintf(stderr, "MOVSS memory assembly object differs\n");
        return 0;
    }
    return 1;
}

int run_movss_memory_assembly_object(const char *host_root) {
    static const char source[] = "void round_trip(float *out, const float *in) {\n"
                                 "  __asm__ volatile(\"movss %1, %%xmm0\\n\\t\" "
                                 "\"movss %%xmm0, %0\\n\\t\" : \"=m\"(*out) : \"m\"(*in) : "
                                 "\"xmm0\");\n"
                                 "}\n"
                                 "void load_xmm0(const volatile float *in) {\n"
                                 "  __asm__ volatile(\"movss %0, %%xmm0\" : : \"m\"(*in) : "
                                 "\"xmm0\");\n"
                                 "}\n"
                                 "void store_xmm0(volatile float *out) {\n"
                                 "  __asm__ volatile(\"movss %%xmm0, %0\" : \"=m\"(*out) : : "
                                 "\"xmm0\");\n"
                                 "}\n";
    static const char invalid_message[] = "CupidC IR lowering received an invalid translation unit";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_buffer_t *limited = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assemblies[3];
    ctool_c_assembly_operand_t mutant_operands[4];
    ctool_c_type_layout_t *mutant_layouts = NULL;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_bytes_t recovered_bytes;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/movss-memory-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 3u || unit.assembly_count != 3u ||
        unit.assembly_operand_count != 4u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "MOVSS memory assembly object setup failed\n");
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
    if (!obj_test_check_status(status, CTOOL_OK, "MOVSS memory assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first MOVSS memory assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat MOVSS memory assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "MOVSS memory assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/movss-memory-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read MOVSS memory assembly object") ||
        !validate_movss_memory_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (second_bytes.size != 448u ||
        obj_test_find_section(&object, ".text")->contents.size != 63u ||
        object.section_count != 5u || object.symbol_count != 4u || object.relocation_count != 0u) {
        (void)fprintf(stderr,
                      "movss-memory-assembly: object metrics differ: object=%u text=%u "
                      "sections=%u symbols=%u relocations=%u\n",
                      (unsigned int)second_bytes.size,
                      (unsigned int)obj_test_find_section(&object, ".text")->contents.size,
                      (unsigned int)object.section_count, (unsigned int)object.symbol_count,
                      (unsigned int)object.relocation_count);
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.assemblies, sizeof(mutant_assemblies));
    (void)memcpy(mutant_operands, unit.assembly_operands, sizeof(mutant_operands));
    mutant = unit;
    mutant.assemblies = mutant_assemblies;
    mutant.assembly_operands = mutant_operands;

    mutant_assemblies[0].template_text =
        ctool_string("movss 4(%1), %%xmm0\n\tmovss %%xmm0, %0\n\t");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged MOVSS displacement") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags &= ~CTOOL_C_ASSEMBLY_XMM0_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged MOVSS clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags &= ~CTOOL_C_ASSEMBLY_VOLATILE;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged MOVSS volatile flag") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_operands[0].constraint = ctool_string("=r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged MOVSS register output") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_operands[1].constraint = ctool_string("r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged MOVSS register input") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[1] = unit.assembly_operands[1];

    mutant_layouts =
        (ctool_c_type_layout_t *)malloc((size_t)unit.layout.type_count * sizeof(*mutant_layouts));
    if (mutant_layouts == NULL) {
        goto cleanup;
    }
    (void)memcpy(mutant_layouts, unit.layout.types,
                 (size_t)unit.layout.type_count * sizeof(*mutant_layouts));
    mutant_layouts[unit.assembly_operands[0].type].size = 8u;
    mutant.layout.types = mutant_layouts;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged MOVSS operand layout") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant.layout.types = unit.layout.types;

    if (!obj_test_expect_object_failure(job, &unit, limited, CTOOL_ERR_LIMIT,
                                        CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                        "limited MOVSS memory assembly object") ||
        ctool_buffer_rewind(limited, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "MOVSS memory assembly recovery")) {
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(failure);
    if (recovered_bytes.size != first_bytes.size ||
        memcmp(recovered_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "MOVSS memory assembly recovery object differs\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(mutant_layouts);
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
        (void)puts("movss-memory-assembly: ok");
        return 0;
    }
    return 1;
}

static int validate_kernel_simd_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                         const ctool_elf32_symbol_t *symbol,
                                         const ctool_u8 *expected, ctool_u32 expected_size) {
    ctool_u32 cursor = 0u;
    if (job == NULL || text == NULL || symbol == NULL || expected == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value || symbol->size != expected_size ||
        memcmp(text->contents.data + symbol->value, expected, (size_t)expected_size) != 0) {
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
        cursor += decoded.consumed;
    }
    return cursor == symbol->size ? 1 : 0;
}

static int validate_kernel_simd_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 copy64[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u,
        0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x5au, 0x58u, 0xf3u, 0x0fu, 0x6fu, 0x02u, 0xf3u,
        0x0fu, 0x6fu, 0x4au, 0x10u, 0xf3u, 0x0fu, 0x6fu, 0x52u, 0x20u, 0xf3u, 0x0fu, 0x6fu,
        0x5au, 0x30u, 0x66u, 0x0fu, 0xe7u, 0x00u, 0x66u, 0x0fu, 0xe7u, 0x48u, 0x10u, 0x66u,
        0x0fu, 0xe7u, 0x50u, 0x20u, 0x66u, 0x0fu, 0xe7u, 0x58u, 0x30u, 0xc9u, 0xc3u};
    static const ctool_u8 copy16[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
                                      0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u,
                                      0x50u, 0x5au, 0x58u, 0xf3u, 0x0fu, 0x6fu, 0x02u, 0x66u,
                                      0x0fu, 0xe7u, 0x00u, 0xc9u, 0xc3u};
    static const ctool_u8 broadcast[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
                                         0x00u, 0x50u, 0x58u, 0x66u, 0x0fu, 0x6eu, 0xc0u, 0x66u,
                                         0x0fu, 0x70u, 0xc0u, 0x00u, 0xc9u, 0xc3u};
    static const ctool_u8 store16[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u,
                                       0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x66u,
                                       0x0fu, 0xe7u, 0x00u, 0xc9u, 0xc3u};
    static const ctool_u8 blend16[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x10u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u,
        0x14u, 0x00u, 0x00u, 0x00u, 0x50u, 0x68u, 0x80u, 0x00u, 0x00u, 0x00u, 0x66u, 0x0fu, 0x6eu,
        0x3cu, 0x24u, 0x66u, 0x0fu, 0x6eu, 0x74u, 0x24u, 0x04u, 0x66u, 0x0fu, 0x6eu, 0x6cu, 0x24u,
        0x08u, 0x83u, 0xc4u, 0x0cu, 0x5au, 0x58u, 0x66u, 0x0fu, 0x61u, 0xedu, 0x66u, 0x0fu, 0x61u,
        0xf6u, 0x66u, 0x0fu, 0x61u, 0xffu, 0x66u, 0x0fu, 0x70u, 0xedu, 0x00u, 0x66u, 0x0fu, 0x70u,
        0xf6u, 0x00u, 0x66u, 0x0fu, 0x70u, 0xffu, 0x00u, 0x66u, 0x0fu, 0xefu, 0xe4u, 0xf3u, 0x0fu,
        0x6fu, 0x02u, 0xf3u, 0x0fu, 0x6fu, 0x08u, 0x66u, 0x0fu, 0x6fu, 0xd0u, 0x66u, 0x0fu, 0x60u,
        0xd4u, 0x66u, 0x0fu, 0x6fu, 0xd9u, 0x66u, 0x0fu, 0x60u, 0xdcu, 0x66u, 0x0fu, 0xd5u, 0xd5u,
        0x66u, 0x0fu, 0xd5u, 0xdeu, 0x66u, 0x0fu, 0xfdu, 0xd3u, 0x66u, 0x0fu, 0xfdu, 0xd7u, 0x66u,
        0x0fu, 0x71u, 0xd2u, 0x08u, 0x66u, 0x0fu, 0x68u, 0xc4u, 0x66u, 0x0fu, 0x68u, 0xccu, 0x66u,
        0x0fu, 0xd5u, 0xc5u, 0x66u, 0x0fu, 0xd5u, 0xceu, 0x66u, 0x0fu, 0xfdu, 0xc1u, 0x66u, 0x0fu,
        0xfdu, 0xc7u, 0x66u, 0x0fu, 0x71u, 0xd0u, 0x08u, 0x66u, 0x0fu, 0x67u, 0xd0u, 0xf3u, 0x0fu,
        0x7fu, 0x10u, 0xc9u, 0xc3u};
    static const ctool_u8 add16[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x50u, 0x5au, 0x58u, 0xf3u, 0x0fu, 0x6fu, 0x02u, 0xf3u, 0x0fu, 0x6fu,
        0x08u, 0x66u, 0x0fu, 0xdcu, 0xc8u, 0xf3u, 0x0fu, 0x7fu, 0x08u, 0xc9u, 0xc3u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    if (text == NULL || text->contents.data == NULL || text->contents.size != 337u ||
        object->relocation_count != 0u ||
        !validate_kernel_simd_function(job, text,
                                       obj_test_find_symbol(object, "kernel_simd_copy64"), copy64,
                                       (ctool_u32)sizeof(copy64)) ||
        !validate_kernel_simd_function(job, text,
                                       obj_test_find_symbol(object, "kernel_simd_copy16"), copy16,
                                       (ctool_u32)sizeof(copy16)) ||
        !validate_kernel_simd_function(job, text,
                                       obj_test_find_symbol(object, "kernel_simd_broadcast"),
                                       broadcast, (ctool_u32)sizeof(broadcast)) ||
        !validate_kernel_simd_function(job, text,
                                       obj_test_find_symbol(object, "kernel_simd_store16"), store16,
                                       (ctool_u32)sizeof(store16)) ||
        !validate_kernel_simd_function(job, text,
                                       obj_test_find_symbol(object, "kernel_simd_blend16"), blend16,
                                       (ctool_u32)sizeof(blend16)) ||
        !validate_kernel_simd_function(job, text, obj_test_find_symbol(object, "kernel_simd_add16"),
                                       add16, (ctool_u32)sizeof(add16))) {
        (void)fprintf(stderr, "kernel SIMD assembly object differs\n");
        return 0;
    }
    return 1;
}

int run_kernel_simd_assembly_object(const char *host_root) {
    static const char source[] = "#include \"/toolchain/tests/cupidc_kernel_simd_fixture.h\"\n";
    static const char invalid_message[] = "CupidC IR lowering received an invalid translation unit";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_buffer_t *limited = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assemblies[6];
    ctool_c_assembly_operand_t mutant_operands[13];
    ctool_c_type_layout_t *mutant_layouts = NULL;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_bytes_t recovered_bytes;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/kernel-simd-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 6u || unit.assembly_count != 6u ||
        unit.assembly_operand_count != 13u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "kernel SIMD assembly object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 2048u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 2048u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 2048u, config.limits.output_bytes, &failure);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "kernel SIMD assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first kernel SIMD assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat kernel SIMD assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "kernel SIMD assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/kernel-simd-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read kernel SIMD assembly object") ||
        !validate_kernel_simd_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (object.section_count != 5u || object.symbol_count != 7u || object.relocation_count != 0u) {
        (void)fprintf(stderr,
                      "kernel-simd-assembly: object metrics differ: object=%u text=%u "
                      "sections=%u symbols=%u relocations=%u\n",
                      (unsigned int)second_bytes.size,
                      (unsigned int)obj_test_find_section(&object, ".text")->contents.size,
                      (unsigned int)object.section_count, (unsigned int)object.symbol_count,
                      (unsigned int)object.relocation_count);
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.assemblies, sizeof(mutant_assemblies));
    (void)memcpy(mutant_operands, unit.assembly_operands, sizeof(mutant_operands));
    mutant = unit;
    mutant.assemblies = mutant_assemblies;
    mutant.assembly_operands = mutant_operands;

    mutant_assemblies[0].template_text = ctool_string("movdqu 4(%1), %%xmm0\n\t"
                                                      "movntdq %%xmm0, (%0)\n\t");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged kernel SIMD template") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags &= ~CTOOL_C_ASSEMBLY_XMM3_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged kernel SIMD clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_operands[0].constraint = ctool_string("c");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged kernel SIMD pointer constraint") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_layouts =
        (ctool_c_type_layout_t *)malloc((size_t)unit.layout.type_count * sizeof(*mutant_layouts));
    if (mutant_layouts == NULL) {
        goto cleanup;
    }
    (void)memcpy(mutant_layouts, unit.layout.types,
                 (size_t)unit.layout.type_count * sizeof(*mutant_layouts));
    mutant_layouts[unit.assembly_operands[0].type].size = 8u;
    mutant.layout.types = mutant_layouts;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged kernel SIMD pointer layout") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant.layout.types = unit.layout.types;

    if (!obj_test_expect_object_failure(job, &unit, limited, CTOOL_ERR_LIMIT,
                                        CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                        "limited kernel SIMD assembly object") ||
        ctool_buffer_rewind(limited, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "kernel SIMD assembly recovery")) {
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(failure);
    if (recovered_bytes.size != first_bytes.size ||
        memcmp(recovered_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "kernel SIMD assembly recovery object differs\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(mutant_layouts);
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
        (void)puts("kernel-simd-assembly: ok");
        return 0;
    }
    return 1;
}
