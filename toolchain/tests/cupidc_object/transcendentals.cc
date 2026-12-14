/**
 * @file transcendentals.cc
 * @brief Check square root, angle, exponential and rounding instructions.
 *
 * Match register and memory operations and execute the rounding sequence.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "validation.h"

static int validate_sqrtsd_direct_instruction(const ctool_x86_instruction_t *instruction,
                                              ctool_u32 index) {
    if (instruction == NULL || index >= 5u) {
        return 0;
    }
    if (index == 0u || index == 3u) {
        return instruction->mnemonic == CTOOL_X86_MN_POP && instruction->operand_count == 1u &&
                       validate_x87_register_operand(&instruction->operands[0], CTOOL_X86_REG_GPR32,
                                                     NARROW_ORACLE_EAX)
                   ? 1
                   : 0;
    }
    if (index == 2u) {
        return instruction->mnemonic == CTOOL_X86_MN_SQRTSD && instruction->operand_count == 2u &&
                       validate_x87_register_operand(&instruction->operands[0], CTOOL_X86_REG_XMM,
                                                     0u) &&
                       validate_x87_register_operand(&instruction->operands[1], CTOOL_X86_REG_XMM,
                                                     0u)
                   ? 1
                   : 0;
    }
    if (instruction->mnemonic != CTOOL_X86_MN_MOVSD || instruction->operand_count != 2u) {
        return 0;
    }
    if (index == 1u) {
        return validate_x87_register_operand(&instruction->operands[0], CTOOL_X86_REG_XMM, 0u) &&
                       validate_x87_memory_operand(&instruction->operands[1], 64u,
                                                   NARROW_ORACLE_EAX, 0)
                   ? 1
                   : 0;
    }
    return validate_x87_memory_operand(&instruction->operands[0], 64u, NARROW_ORACLE_EAX, 0) &&
                   validate_x87_register_operand(&instruction->operands[1], CTOOL_X86_REG_XMM, 0u)
               ? 1
               : 0;
}

static int validate_sqrtsd_register_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                             const ctool_elf32_symbol_t *symbol) {
    static const ctool_u8 expected[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x08u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u,
        0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x5au, 0x8du, 0x45u, 0xf8u,
        0x56u, 0x57u, 0x89u, 0xd6u, 0x89u, 0xc7u, 0xb9u, 0x08u, 0x00u, 0x00u, 0x00u, 0xfcu,
        0xf3u, 0xa4u, 0x5fu, 0x5eu, 0x50u, 0x58u, 0xf2u, 0x0fu, 0x10u, 0x00u, 0xf2u, 0x0fu,
        0x51u, 0xc0u, 0x58u, 0xf2u, 0x0fu, 0x11u, 0x00u, 0xc9u, 0xc3u};
    static const ctool_u8 direct[] = {0x58u, 0xf2u, 0x0fu, 0x10u, 0x00u, 0xf2u, 0x0fu,
                                      0x51u, 0xc0u, 0x58u, 0xf2u, 0x0fu, 0x11u, 0x00u};
    static const ctool_u32 direct_sizes[] = {1u, 4u, 4u, 1u, 4u};
    ctool_u32 cursor = 0u;
    ctool_u32 direct_cursor = 41u;
    ctool_u32 direct_index = 0u;
    if (job == NULL || text == NULL || symbol == NULL || text->contents.data == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value ||
        symbol->size != (ctool_u32)sizeof(expected) ||
        memcmp(text->contents.data + symbol->value, expected, sizeof(expected)) != 0 ||
        memcmp(text->contents.data + symbol->value + direct_cursor, direct, sizeof(direct)) != 0) {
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
        if (cursor == direct_cursor && direct_index < 5u) {
            if (decoded.consumed != direct_sizes[direct_index] ||
                !validate_sqrtsd_direct_instruction(&decoded.instruction, direct_index)) {
                return 0;
            }
            direct_cursor += decoded.consumed;
            direct_index++;
        } else if (cursor > 41u && cursor < 55u) {
            return 0;
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && direct_cursor == 55u && direct_index == 5u ? 1 : 0;
}

static int validate_sqrtsd_register_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, "sqrt_store");
    if (object == NULL || text == NULL || text->contents.data == NULL || symbol == NULL ||
        object->relocation_count != 0u || text->contents.size != 57u ||
        !validate_sqrtsd_register_function(job, text, symbol)) {
        (void)fprintf(stderr, "SQRTSD assembly object differs\n");
        return 0;
    }
    return 1;
}

int run_sqrtsd_register_assembly_object(const char *host_root) {
    static const char source[] = "void sqrt_store(volatile double *out,"
                                 " const volatile double *input) {\n"
                                 "  __asm__ __volatile__(\"sqrtsd %1, %0\""
                                 " : \"=x\" (*out) : \"x\" (*input));\n"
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
    ctool_c_assembly_t mutant_assemblies[1];
    ctool_c_assembly_operand_t mutant_operands[2];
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
        !obj_test_parse_source_mode(job, "/sqrtsd-register-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 1u || unit.assembly_count != 1u ||
        unit.assembly_operand_count != 2u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "SQRTSD assembly object setup failed\n");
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
    if (!obj_test_check_status(status, CTOOL_OK, "SQRTSD assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first SQRTSD assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat SQRTSD assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "SQRTSD assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/sqrtsd-register-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read SQRTSD assembly object") ||
        !validate_sqrtsd_register_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.assemblies, sizeof(mutant_assemblies));
    (void)memcpy(mutant_operands, unit.assembly_operands, sizeof(mutant_operands));
    mutant = unit;
    mutant.assemblies = mutant_assemblies;
    mutant.assembly_operands = mutant_operands;

    mutant_assemblies[0].template_text = ctool_string("sqrtsd %1,%0");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged SQRTSD template") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged SQRTSD memory clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags |= CTOOL_C_ASSEMBLY_XMM0_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged SQRTSD xmm0 clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].output_count = 0u;
    mutant_assemblies[0].input_count = 2u;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged SQRTSD operand counts") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_operands[0].constraint = ctool_string("=r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged SQRTSD output constraint") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_operands[1].constraint = ctool_string("r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged SQRTSD input constraint") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[1] = unit.assembly_operands[1];

    mutant_operands[1].matching_output = 0u;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged SQRTSD matching input") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[1] = unit.assembly_operands[1];

    mutant_operands[1].type = CTOOL_C_TYPE_NONE;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged SQRTSD input type") ||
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
    mutant_layouts[unit.assembly_operands[0].type].size = 4u;
    mutant.layout.types = mutant_layouts;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged SQRTSD double layout") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant.layout.types = unit.layout.types;

    if (!obj_test_expect_object_failure(job, &unit, limited, CTOOL_ERR_LIMIT,
                                        CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                        "limited SQRTSD assembly object") ||
        ctool_buffer_rewind(limited, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "SQRTSD assembly recovery")) {
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(failure);
    if (recovered_bytes.size != first_bytes.size ||
        memcmp(recovered_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "SQRTSD assembly recovery object differs\n");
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
        (void)puts("sqrtsd-register-assembly: ok");
        return 0;
    }
    return 1;
}

static int validate_x87_atan2_direct_instruction(const ctool_x86_instruction_t *instruction,
                                                 ctool_u32 index) {
    if (instruction == NULL || index >= 8u) {
        return 0;
    }
    if (index == 0u) {
        return instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
                       validate_x87_register_operand(&instruction->operands[0], CTOOL_X86_REG_GPR32,
                                                     NARROW_ORACLE_EAX) &&
                       validate_x87_memory_operand(&instruction->operands[1], 32u,
                                                   NARROW_ORACLE_ESP, 4)
                   ? 1
                   : 0;
    }
    if (index == 1u || index == 3u) {
        return instruction->mnemonic == CTOOL_X86_MN_FLD && instruction->operand_count == 1u &&
                       validate_x87_memory_operand(&instruction->operands[0], 64u,
                                                   NARROW_ORACLE_EAX, 0)
                   ? 1
                   : 0;
    }
    if (index == 2u || index == 5u || index == 6u) {
        return instruction->mnemonic == CTOOL_X86_MN_POP && instruction->operand_count == 1u &&
                       validate_x87_register_operand(&instruction->operands[0], CTOOL_X86_REG_GPR32,
                                                     NARROW_ORACLE_EAX)
                   ? 1
                   : 0;
    }
    if (index == 4u) {
        return instruction->mnemonic == CTOOL_X86_MN_FPATAN && instruction->operand_count == 0u ? 1
                                                                                                : 0;
    }
    return instruction->mnemonic == CTOOL_X86_MN_FSTP && instruction->operand_count == 1u &&
                   validate_x87_memory_operand(&instruction->operands[0], 64u, NARROW_ORACLE_EAX, 0)
               ? 1
               : 0;
}

static int validate_x87_atan2_memory_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                              const ctool_elf32_symbol_t *symbol) {
    static const ctool_u8 expected[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu,
        0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x10u, 0x00u, 0x00u,
        0x00u, 0x50u, 0x8bu, 0x44u, 0x24u, 0x04u, 0xddu, 0x00u, 0x58u, 0xddu, 0x00u,
        0xd9u, 0xf3u, 0x58u, 0x58u, 0xddu, 0x18u, 0xc9u, 0xc3u};
    static const ctool_u8 direct[] = {0x8bu, 0x44u, 0x24u, 0x04u, 0xddu, 0x00u, 0x58u, 0xddu,
                                      0x00u, 0xd9u, 0xf3u, 0x58u, 0x58u, 0xddu, 0x18u};
    static const ctool_u32 direct_sizes[] = {4u, 2u, 1u, 2u, 2u, 1u, 1u, 2u};
    ctool_u32 cursor = 0u;
    ctool_u32 direct_cursor = 24u;
    ctool_u32 direct_index = 0u;
    ctool_u32 x87_depth = 0u;
    if (job == NULL || text == NULL || symbol == NULL || text->contents.data == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value ||
        symbol->size != (ctool_u32)sizeof(expected) ||
        memcmp(text->contents.data + symbol->value, expected, sizeof(expected)) != 0 ||
        memcmp(text->contents.data + symbol->value + direct_cursor, direct, sizeof(direct)) != 0) {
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
        if (cursor == direct_cursor && direct_index < 8u) {
            if (decoded.consumed != direct_sizes[direct_index] ||
                !validate_x87_atan2_direct_instruction(&decoded.instruction, direct_index)) {
                return 0;
            }
            if (direct_index == 1u || direct_index == 3u) {
                x87_depth++;
            } else if (direct_index == 4u) {
                if (x87_depth != 2u) {
                    return 0;
                }
                x87_depth--;
            } else if (direct_index == 7u) {
                if (x87_depth != 1u) {
                    return 0;
                }
                x87_depth--;
            }
            direct_cursor += decoded.consumed;
            direct_index++;
        } else if (cursor > 24u && cursor < 39u) {
            return 0;
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && direct_cursor == 39u && direct_index == 8u && x87_depth == 0u
               ? 1
               : 0;
}

static int validate_x87_atan2_memory_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, "atan2_store");
    if (object == NULL || text == NULL || text->contents.data == NULL || symbol == NULL ||
        object->relocation_count != 0u || text->contents.size != 41u ||
        !validate_x87_atan2_memory_function(job, text, symbol)) {
        (void)fprintf(stderr, "x87 atan2 assembly object differs\n");
        return 0;
    }
    return 1;
}

int run_x87_atan2_memory_assembly_object(const char *host_root) {
    static const char source[] = "void atan2_store(volatile double *out,"
                                 " const volatile double *y, const volatile double *x) {\n"
                                 "  __asm__ __volatile__(\"fldl  %[y]\\n\\t\""
                                 " \"fldl  %[x]\\n\\t\" \"fpatan\\n\\t\" \"fstpl %[out]\\n\\t\""
                                 " : [out] \"=m\" (*out)"
                                 " : [y] \"m\" (*y), [x] \"m\" (*x) : \"memory\");\n"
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
    ctool_c_assembly_t mutant_assemblies[1];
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
        !obj_test_parse_source_mode(job, "/x87-atan2-memory-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 1u || unit.assembly_count != 1u ||
        unit.assembly_operand_count != 3u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "x87 atan2 assembly object setup failed\n");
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
    if (!obj_test_check_status(status, CTOOL_OK, "x87 atan2 assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first x87 atan2 assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat x87 atan2 assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "x87 atan2 assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/x87-atan2-memory-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read x87 atan2 assembly object") ||
        !validate_x87_atan2_memory_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.assemblies, sizeof(mutant_assemblies));
    (void)memcpy(mutant_operands, unit.assembly_operands, sizeof(mutant_operands));
    mutant = unit;
    mutant.assemblies = mutant_assemblies;
    mutant.assembly_operands = mutant_operands;

    mutant_assemblies[0].template_text =
        ctool_string("fldl %1\n\tfldl  %2\n\tfpatan\n\tfstpl %0\n\t");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 atan2 template") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags &= ~CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 atan2 missing memory clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags |= CTOOL_C_ASSEMBLY_AX_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 atan2 forged ax clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].output_count = 0u;
    mutant_assemblies[0].input_count = 3u;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 atan2 forged operand counts") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_operands[0].constraint = ctool_string("=r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 atan2 forged output constraint") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_operands[1].constraint = ctool_string("r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 atan2 forged input constraint") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[1] = unit.assembly_operands[1];

    mutant_operands[2].matching_output = 0u;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 atan2 forged matching input") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[2] = unit.assembly_operands[2];

    mutant_operands[0].type = CTOOL_C_TYPE_NONE;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 atan2 forged output type") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_operands[2].type = CTOOL_C_TYPE_NONE;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 atan2 forged input type") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[2] = unit.assembly_operands[2];

    mutant_layouts =
        (ctool_c_type_layout_t *)malloc((size_t)unit.layout.type_count * sizeof(*mutant_layouts));
    if (mutant_layouts == NULL) {
        goto cleanup;
    }
    (void)memcpy(mutant_layouts, unit.layout.types,
                 (size_t)unit.layout.type_count * sizeof(*mutant_layouts));
    mutant_layouts[unit.assembly_operands[0].type].size = 4u;
    mutant.layout.types = mutant_layouts;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 atan2 forged double layout") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant.layout.types = unit.layout.types;

    if (!obj_test_expect_object_failure(job, &unit, limited, CTOOL_ERR_LIMIT,
                                        CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                        "limited x87 atan2 assembly object") ||
        ctool_buffer_rewind(limited, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "x87 atan2 assembly recovery")) {
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(failure);
    if (recovered_bytes.size != first_bytes.size ||
        memcmp(recovered_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "x87 atan2 assembly recovery object differs\n");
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
        (void)puts("x87-atan2-memory-assembly: ok");
        return 0;
    }
    return 1;
}

static int validate_x87_exp_direct_instruction(const ctool_x86_instruction_t *instruction,
                                               ctool_u32 index) {
    static const ctool_x86_mnemonic_t expected[] = {
        CTOOL_X86_MN_MOV,    CTOOL_X86_MN_FLD,   CTOOL_X86_MN_POP,     CTOOL_X86_MN_FLD,
        CTOOL_X86_MN_FMULP,  CTOOL_X86_MN_FLD,   CTOOL_X86_MN_FRNDINT, CTOOL_X86_MN_FSUB,
        CTOOL_X86_MN_FXCH,   CTOOL_X86_MN_F2XM1, CTOOL_X86_MN_FLD1,    CTOOL_X86_MN_FADDP,
        CTOOL_X86_MN_FSCALE, CTOOL_X86_MN_FSTP,  CTOOL_X86_MN_POP,     CTOOL_X86_MN_POP,
        CTOOL_X86_MN_FSTP};
    if (instruction == NULL || index >= (ctool_u32)(sizeof(expected) / sizeof(expected[0])) ||
        instruction->mnemonic != expected[index]) {
        return 0;
    }
    if (index == 0u) {
        return instruction->operand_count == 2u &&
                       validate_x87_register_operand(&instruction->operands[0], CTOOL_X86_REG_GPR32,
                                                     NARROW_ORACLE_EAX) &&
                       validate_x87_memory_operand(&instruction->operands[1], 32u,
                                                   NARROW_ORACLE_ESP, 4)
                   ? 1
                   : 0;
    }
    if (index == 1u || index == 3u) {
        return instruction->operand_count == 1u &&
                       validate_x87_memory_operand(&instruction->operands[0], 64u,
                                                   NARROW_ORACLE_EAX, 0)
                   ? 1
                   : 0;
    }
    if (index == 2u || index == 14u || index == 15u) {
        return instruction->operand_count == 1u &&
                       validate_x87_register_operand(&instruction->operands[0], CTOOL_X86_REG_GPR32,
                                                     NARROW_ORACLE_EAX)
                   ? 1
                   : 0;
    }
    if (index == 5u) {
        return instruction->operand_count == 1u &&
                       validate_x87_register_operand(&instruction->operands[0], CTOOL_X86_REG_X87,
                                                     0u)
                   ? 1
                   : 0;
    }
    if (index == 4u || index == 8u || index == 11u || index == 13u) {
        return instruction->operand_count == 1u &&
                       validate_x87_register_operand(&instruction->operands[0], CTOOL_X86_REG_X87,
                                                     1u)
                   ? 1
                   : 0;
    }
    if (index == 7u) {
        return instruction->operand_count == 2u &&
                       validate_x87_register_operand(&instruction->operands[0], CTOOL_X86_REG_X87,
                                                     1u) &&
                       validate_x87_register_operand(&instruction->operands[1], CTOOL_X86_REG_X87,
                                                     0u)
                   ? 1
                   : 0;
    }
    if (index == 16u) {
        return instruction->operand_count == 1u &&
                       validate_x87_memory_operand(&instruction->operands[0], 64u,
                                                   NARROW_ORACLE_EAX, 0)
                   ? 1
                   : 0;
    }
    return instruction->operand_count == 0u ? 1 : 0;
}

static int x87_exp_depth_step(ctool_u32 instruction_index, ctool_u32 *depth_io) {
    ctool_i32 change = 0;
    if (depth_io == NULL) {
        return 0;
    }
    if (instruction_index == 1u || instruction_index == 3u || instruction_index == 5u ||
        instruction_index == 10u) {
        change = 1;
    } else if (instruction_index == 4u || instruction_index == 11u || instruction_index == 13u ||
               instruction_index == 16u) {
        change = -1;
    }
    if ((change < 0 && *depth_io < (ctool_u32)(-change)) ||
        (change > 0 && *depth_io > 8u - (ctool_u32)change)) {
        return 0;
    }
    if (change < 0) {
        *depth_io -= (ctool_u32)(-change);
    } else {
        *depth_io += (ctool_u32)change;
    }
    return 1;
}

static int validate_x87_exp_memory_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                            const ctool_elf32_symbol_t *symbol) {
    static const ctool_u8 expected[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u,
        0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x10u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x8bu, 0x44u, 0x24u, 0x04u, 0xddu, 0x00u, 0x58u, 0xddu, 0x00u, 0xdeu, 0xc9u, 0xd9u,
        0xc0u, 0xd9u, 0xfcu, 0xdcu, 0xe9u, 0xd9u, 0xc9u, 0xd9u, 0xf0u, 0xd9u, 0xe8u, 0xdeu,
        0xc1u, 0xd9u, 0xfdu, 0xddu, 0xd9u, 0x58u, 0x58u, 0xddu, 0x18u, 0xc9u, 0xc3u};
    static const ctool_u8 direct[] = {0x8bu, 0x44u, 0x24u, 0x04u, 0xddu, 0x00u, 0x58u, 0xddu, 0x00u,
                                      0xdeu, 0xc9u, 0xd9u, 0xc0u, 0xd9u, 0xfcu, 0xdcu, 0xe9u, 0xd9u,
                                      0xc9u, 0xd9u, 0xf0u, 0xd9u, 0xe8u, 0xdeu, 0xc1u, 0xd9u, 0xfdu,
                                      0xddu, 0xd9u, 0x58u, 0x58u, 0xddu, 0x18u};
    static const ctool_u32 direct_sizes[] = {4u, 2u, 1u, 2u, 2u, 2u, 2u, 2u, 2u,
                                             2u, 2u, 2u, 2u, 2u, 1u, 1u, 2u};
    ctool_u32 cursor = 0u;
    ctool_u32 direct_cursor = 24u;
    ctool_u32 direct_index = 0u;
    ctool_u32 x87_depth = 0u;
    ctool_u32 x87_max_depth = 0u;
    if (job == NULL || text == NULL || symbol == NULL || text->contents.data == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value ||
        symbol->size != (ctool_u32)sizeof(expected) ||
        memcmp(text->contents.data + symbol->value, expected, sizeof(expected)) != 0 ||
        memcmp(text->contents.data + symbol->value + direct_cursor, direct, sizeof(direct)) != 0) {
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
        if (cursor == direct_cursor && direct_index < 17u) {
            if (decoded.consumed != direct_sizes[direct_index] ||
                !validate_x87_exp_direct_instruction(&decoded.instruction, direct_index) ||
                !x87_exp_depth_step(direct_index, &x87_depth)) {
                return 0;
            }
            if (x87_depth > x87_max_depth) {
                x87_max_depth = x87_depth;
            }
            direct_cursor += decoded.consumed;
            direct_index++;
        } else if (cursor > 24u && cursor < 57u) {
            return 0;
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && direct_cursor == 57u && direct_index == 17u &&
                   x87_depth == 0u && x87_max_depth == 3u
               ? 1
               : 0;
}

static int validate_x87_exp_memory_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, "exp_store");
    if (object == NULL || text == NULL || text->contents.data == NULL || symbol == NULL ||
        object->relocation_count != 0u || text->contents.size != 59u ||
        !validate_x87_exp_memory_function(job, text, symbol)) {
        (void)fprintf(stderr, "x87 exp assembly object differs\n");
        return 0;
    }
    return 1;
}

int run_x87_exp_memory_assembly_object(const char *host_root) {
    static const char source[] = "void exp_store(volatile double *out,"
                                 " const volatile double *x, const double *log2e) {\n"
                                 "  __asm__ __volatile__(\"fldl   %[x]\\n\\t\""
                                 " \"fldl   %[log2e]\\n\\t\" \"fmulp\\n\\t\""
                                 " \"fld    %%st(0)\\n\\t\" \"frndint\\n\\t\""
                                 " \"fsubr  %%st, %%st(1)\\n\\t\" \"fxch\\n\\t\""
                                 " \"f2xm1\\n\\t\" \"fld1\\n\\t\" \"faddp\\n\\t\""
                                 " \"fscale\\n\\t\" \"fstp   %%st(1)\\n\\t\""
                                 " \"fstpl  %[out]\\n\\t\""
                                 " : [out] \"=m\" (*out)"
                                 " : [x] \"m\" (*x), [log2e] \"m\" (*log2e) : \"memory\");\n"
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
    ctool_c_assembly_t mutant_assemblies[1];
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
        !obj_test_parse_source_mode(job, "/x87-exp-memory-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 1u || unit.assembly_count != 1u ||
        unit.assembly_operand_count != 3u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "x87 exp assembly object setup failed\n");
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
    if (!obj_test_check_status(status, CTOOL_OK, "x87 exp assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first x87 exp assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat x87 exp assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "x87 exp assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/x87-exp-memory-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read x87 exp assembly object") ||
        !validate_x87_exp_memory_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.assemblies, sizeof(mutant_assemblies));
    (void)memcpy(mutant_operands, unit.assembly_operands, sizeof(mutant_operands));
    mutant = unit;
    mutant.assemblies = mutant_assemblies;
    mutant.assembly_operands = mutant_operands;

    mutant_assemblies[0].template_text =
        ctool_string("fldl %1\n\tfldl   %2\n\tfmulp\n\t"
                     "fld    %%st(0)\n\tfrndint\n\t"
                     "fsubr  %%st, %%st(1)\n\tfxch\n\tf2xm1\n\t"
                     "fld1\n\tfaddp\n\tfscale\n\tfstp   %%st(1)\n\t"
                     "fstpl  %0\n\t");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 exp template") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags &= ~CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 exp missing memory clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags |= CTOOL_C_ASSEMBLY_AX_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 exp forged ax clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].output_count = 0u;
    mutant_assemblies[0].input_count = 3u;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 exp forged operand counts") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_operands[0].constraint = ctool_string("=r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 exp forged output constraint") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_operands[2].constraint = ctool_string("r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 exp forged input constraint") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[2] = unit.assembly_operands[2];

    mutant_operands[1].matching_output = 0u;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 exp forged matching input") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[1] = unit.assembly_operands[1];

    mutant_operands[0].type = CTOOL_C_TYPE_NONE;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 exp forged output type") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_operands[2].type = CTOOL_C_TYPE_NONE;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 exp forged input type") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[2] = unit.assembly_operands[2];

    mutant_layouts =
        (ctool_c_type_layout_t *)malloc((size_t)unit.layout.type_count * sizeof(*mutant_layouts));
    if (mutant_layouts == NULL) {
        goto cleanup;
    }
    (void)memcpy(mutant_layouts, unit.layout.types,
                 (size_t)unit.layout.type_count * sizeof(*mutant_layouts));
    mutant_layouts[unit.assembly_operands[0].type].size = 4u;
    mutant.layout.types = mutant_layouts;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "x87 exp forged double layout") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant.layout.types = unit.layout.types;

    if (!obj_test_expect_object_failure(job, &unit, limited, CTOOL_ERR_LIMIT,
                                        CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                        "limited x87 exp assembly object") ||
        ctool_buffer_rewind(limited, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "x87 exp assembly recovery")) {
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(failure);
    if (recovered_bytes.size != first_bytes.size ||
        memcmp(recovered_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "x87 exp assembly recovery object differs\n");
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
        (void)puts("x87-exp-memory-assembly: ok");
        return 0;
    }
    return 1;
}

int validate_x87_round_down_memory_operand(const ctool_x86_operand_t *operand, ctool_u16 width_bits,
                                           ctool_u8 base_register, ctool_i32 displacement) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_MEMORY &&
                   operand->width_bits == width_bits && operand->as.memory.address_bits == 32u &&
                   operand->as.memory.segment.class_id == CTOOL_X86_REG_NONE &&
                   operand->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                   operand->as.memory.base.index == base_register &&
                   operand->as.memory.index.class_id == CTOOL_X86_REG_NONE &&
                   operand->as.memory.scale == 1u &&
                   operand->as.memory.displacement.kind == CTOOL_X86_VALUE_CONSTANT &&
                   operand->as.memory.displacement.bits == (ctool_u32)displacement &&
                   operand->as.memory.displacement.addend == 0
               ? 1
               : 0;
}

int validate_x87_round_down_register_operand(const ctool_x86_operand_t *operand,
                                             ctool_x86_reg_class_t class_id, ctool_u8 index) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                   operand->as.reg.class_id == class_id && operand->as.reg.index == index
               ? 1
               : 0;
}

int validate_x87_round_down_immediate_operand(const ctool_x86_operand_t *operand,
                                              ctool_u16 width_bits, ctool_u32 bits) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_IMMEDIATE &&
                   operand->width_bits == width_bits && operand->encoding_bits == width_bits &&
                   operand->as.value.kind == CTOOL_X86_VALUE_CONSTANT &&
                   operand->as.value.bits == bits && operand->as.value.addend == 0
               ? 1
               : 0;
}

static int validate_x87_round_down_decoded_instruction(const ctool_x86_instruction_t *instruction,
                                                       ctool_u32 index) {
    if (instruction == NULL) {
        return 0;
    }
    switch (index) {
        case 0u:
        case 10u:
            return instruction->mnemonic == CTOOL_X86_MN_POP && instruction->operand_bits == 32u &&
                           instruction->operand_count == 1u &&
                           validate_x87_round_down_register_operand(
                               &instruction->operands[0], CTOOL_X86_REG_GPR32, NARROW_ORACLE_EAX)
                       ? 1
                       : 0;
        case 1u:
            return instruction->mnemonic == CTOOL_X86_MN_FLD && instruction->operand_count == 1u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 64u,
                                                                  NARROW_ORACLE_EAX, 0)
                       ? 1
                       : 0;
        case 2u:
            return instruction->mnemonic == CTOOL_X86_MN_FNSTCW &&
                           instruction->operand_count == 1u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 16u,
                                                                  NARROW_ORACLE_ESP, -2)
                       ? 1
                       : 0;
        case 3u:
            return instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_bits == 16u &&
                           instruction->operand_count == 2u &&
                           validate_x87_round_down_register_operand(
                               &instruction->operands[0], CTOOL_X86_REG_GPR16, NARROW_ORACLE_EAX) &&
                           validate_x87_round_down_memory_operand(&instruction->operands[1], 16u,
                                                                  NARROW_ORACLE_ESP, -2)
                       ? 1
                       : 0;
        case 4u:
            return instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_bits == 16u &&
                           instruction->operand_count == 2u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 16u,
                                                                  NARROW_ORACLE_ESP, -4) &&
                           validate_x87_round_down_register_operand(
                               &instruction->operands[1], CTOOL_X86_REG_GPR16, NARROW_ORACLE_EAX)
                       ? 1
                       : 0;
        case 5u:
            return instruction->mnemonic == CTOOL_X86_MN_AND && instruction->operand_bits == 16u &&
                           instruction->operand_count == 2u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 16u,
                                                                  NARROW_ORACLE_ESP, -4) &&
                           validate_x87_round_down_immediate_operand(&instruction->operands[1], 16u,
                                                                     0xf3ffu)
                       ? 1
                       : 0;
        case 6u:
            return instruction->mnemonic == CTOOL_X86_MN_OR && instruction->operand_bits == 16u &&
                           instruction->operand_count == 2u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 16u,
                                                                  NARROW_ORACLE_ESP, -4) &&
                           validate_x87_round_down_immediate_operand(&instruction->operands[1], 16u,
                                                                     0x0400u)
                       ? 1
                       : 0;
        case 7u:
            return instruction->mnemonic == CTOOL_X86_MN_FLDCW &&
                           instruction->operand_count == 1u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 16u,
                                                                  NARROW_ORACLE_ESP, -4)
                       ? 1
                       : 0;
        case 8u:
            return instruction->mnemonic == CTOOL_X86_MN_FRNDINT && instruction->operand_count == 0u
                       ? 1
                       : 0;
        case 9u:
            return instruction->mnemonic == CTOOL_X86_MN_FLDCW &&
                           instruction->operand_count == 1u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 16u,
                                                                  NARROW_ORACLE_ESP, -2)
                       ? 1
                       : 0;
        case 11u:
            return instruction->mnemonic == CTOOL_X86_MN_FSTP && instruction->operand_count == 1u &&
                           validate_x87_round_down_memory_operand(&instruction->operands[0], 64u,
                                                                  NARROW_ORACLE_EAX, 0)
                       ? 1
                       : 0;
        default:
            return 0;
    }
}

static int validate_x87_round_down_memory_function(ctool_job_t *job,
                                                   const ctool_elf32_section_t *text,
                                                   const ctool_elf32_symbol_t *symbol) {
    static const ctool_u8 expected[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x8bu, 0x85u, 0x0cu,
        0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0xddu, 0x00u, 0xd9u, 0x7cu, 0x24u, 0xfeu, 0x66u, 0x8bu,
        0x44u, 0x24u, 0xfeu, 0x66u, 0x89u, 0x44u, 0x24u, 0xfcu, 0x66u, 0x81u, 0x64u, 0x24u, 0xfcu,
        0xffu, 0xf3u, 0x66u, 0x81u, 0x4cu, 0x24u, 0xfcu, 0x00u, 0x04u, 0xd9u, 0x6cu, 0x24u, 0xfcu,
        0xd9u, 0xfcu, 0xd9u, 0x6cu, 0x24u, 0xfeu, 0x58u, 0xddu, 0x18u, 0xc9u, 0xc3u};
    static const ctool_u8 direct[] = {0x58u, 0xddu, 0x00u, 0xd9u, 0x7cu, 0x24u, 0xfeu, 0x66u, 0x8bu,
                                      0x44u, 0x24u, 0xfeu, 0x66u, 0x89u, 0x44u, 0x24u, 0xfcu, 0x66u,
                                      0x81u, 0x64u, 0x24u, 0xfcu, 0xffu, 0xf3u, 0x66u, 0x81u, 0x4cu,
                                      0x24u, 0xfcu, 0x00u, 0x04u, 0xd9u, 0x6cu, 0x24u, 0xfcu, 0xd9u,
                                      0xfcu, 0xd9u, 0x6cu, 0x24u, 0xfeu, 0x58u, 0xddu, 0x18u};
    static const ctool_u32 instruction_sizes[] = {1u, 2u, 4u, 5u, 5u, 7u, 7u, 4u, 2u, 4u, 1u, 2u};
    ctool_u32 cursor = 0u;
    ctool_u32 instruction = 0u;
    ctool_u32 instruction_count =
        (ctool_u32)(sizeof(instruction_sizes) / sizeof(instruction_sizes[0]));
    if (job == NULL || text == NULL || symbol == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value ||
        symbol->size != (ctool_u32)sizeof(expected) ||
        memcmp(text->contents.data + symbol->value, expected, sizeof(expected)) != 0) {
        return 0;
    }
    while (cursor < (ctool_u32)sizeof(direct) && instruction < instruction_count) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining = ctool_bytes(direct + cursor, (ctool_u32)sizeof(direct) - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed != instruction_sizes[instruction] ||
            !validate_x87_round_down_decoded_instruction(&decoded.instruction, instruction)) {
            return 0;
        }
        cursor += decoded.consumed;
        instruction++;
    }
    return cursor == (ctool_u32)sizeof(direct) && instruction == instruction_count ? 1 : 0;
}

static int x87_round_down_oracle_step(narrow_oracle_machine_t *machine,
                                      const ctool_x86_instruction_t *instruction,
                                      ctool_u16 *control_word, ctool_bool *handled) {
    static const struct {
        ctool_u64 input;
        ctool_u64 output;
    } cases[] = {{UINT64_C(0x0000000000000000), UINT64_C(0x0000000000000000)},
                 {UINT64_C(0x8000000000000000), UINT64_C(0x8000000000000000)},
                 {UINT64_C(0x3ffc000000000000), UINT64_C(0x3ff0000000000000)},
                 {UINT64_C(0xbff4000000000000), UINT64_C(0xc000000000000000)},
                 {UINT64_C(0x3fe8000000000000), UINT64_C(0x0000000000000000)},
                 {UINT64_C(0xbfd0000000000000), UINT64_C(0xbff0000000000000)},
                 {UINT64_C(0x4000000000000000), UINT64_C(0x4000000000000000)},
                 {UINT64_C(0xc000000000000000), UINT64_C(0xc000000000000000)}};

    const ctool_x86_operand_t *operand;
    ctool_u32 address;
    ctool_u32 value;
    ctool_u32 index;
    if (machine == NULL || instruction == NULL || control_word == NULL || handled == NULL) {
        return 0;
    }
    *handled = CTOOL_FALSE;
    if (instruction->mnemonic == CTOOL_X86_MN_FNSTCW ||
        instruction->mnemonic == CTOOL_X86_MN_FLDCW) {
        if (instruction->operand_count != 1u) {
            return 0;
        }
        operand = &instruction->operands[0];
        if (operand->kind != CTOOL_X86_OPERAND_MEMORY || operand->width_bits != 16u ||
            !narrow_oracle_memory_address(machine, &operand->as.memory, &address)) {
            return 0;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_FNSTCW) {
            if (!narrow_oracle_write_memory(machine, address, 16u, *control_word)) {
                return 0;
            }
        } else {
            if (!narrow_oracle_read_memory(machine, address, 16u, &value)) {
                return 0;
            }
            *control_word = (ctool_u16)value;
        }
        *handled = CTOOL_TRUE;
        return 1;
    }
    if (instruction->mnemonic != CTOOL_X86_MN_FRNDINT) {
        return 1;
    }
    if (instruction->operand_count != 0u || machine->x87_depth != 1u ||
        machine->x87_bits_valid[0] == CTOOL_FALSE || machine->x87_width_bits[0] != 64u ||
        ((*control_word >> 10u) & 3u) != 1u) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cases) / sizeof(cases[0])); index++) {
        if (machine->x87_bits[0] == cases[index].input) {
            double output;
            machine->x87_bits[0] = cases[index].output;
            (void)memcpy(&output, &cases[index].output, sizeof(output));
            machine->x87_values[0] = (long double)output;
            *handled = CTOOL_TRUE;
            return 1;
        }
    }
    return 0;
}

static int validate_x87_round_down_execution_oracle(ctool_job_t *job) {
    static const ctool_u8 sequence[] = {
        0x58u, 0xddu, 0x00u, 0xd9u, 0x7cu, 0x24u, 0xfeu, 0x66u, 0x8bu, 0x44u, 0x24u,
        0xfeu, 0x66u, 0x89u, 0x44u, 0x24u, 0xfcu, 0x66u, 0x81u, 0x64u, 0x24u, 0xfcu,
        0xffu, 0xf3u, 0x66u, 0x81u, 0x4cu, 0x24u, 0xfcu, 0x00u, 0x04u, 0xd9u, 0x6cu,
        0x24u, 0xfcu, 0xd9u, 0xfcu, 0xd9u, 0x6cu, 0x24u, 0xfeu, 0x58u, 0xddu, 0x18u};

    static const struct {
        ctool_u64 input;
        ctool_u64 output;
    } cases[] = {{UINT64_C(0x0000000000000000), UINT64_C(0x0000000000000000)},
                 {UINT64_C(0x8000000000000000), UINT64_C(0x8000000000000000)},
                 {UINT64_C(0x3ffc000000000000), UINT64_C(0x3ff0000000000000)},
                 {UINT64_C(0xbff4000000000000), UINT64_C(0xc000000000000000)},
                 {UINT64_C(0x3fe8000000000000), UINT64_C(0x0000000000000000)},
                 {UINT64_C(0xbfd0000000000000), UINT64_C(0xbff0000000000000)},
                 {UINT64_C(0x4000000000000000), UINT64_C(0x4000000000000000)},
                 {UINT64_C(0xc000000000000000), UINT64_C(0xc000000000000000)}};

    static const ctool_u16 original_control_words[] = {0x037fu, 0x077fu, 0x0b7fu, 0x0f7fu};
    const ctool_u32 input_address = 32u;
    const ctool_u32 output_address = 64u;
    const ctool_u32 stack_address = 160u;
    const ctool_u32 register_sentinels[] = {0xa0a0a0a0u, 0xc1c1c1c1u, 0xd2d2d2d2u, 0xb3b3b3b3u,
                                            0u,          0xe5e5e5e5u, 0xe6e6e6e6u, 0xd7d7d7d7u};
    ctool_u32 case_index;
    ctool_u32 control_index;
    if (job == NULL) {
        return 0;
    }
    for (case_index = 0u; case_index < (ctool_u32)(sizeof(cases) / sizeof(cases[0]));
         case_index++) {
        for (control_index = 0u; control_index < (ctool_u32)(sizeof(original_control_words) /
                                                             sizeof(original_control_words[0]));
             control_index++) {
            narrow_oracle_machine_t machine;
            ctool_u16 control_word = original_control_words[control_index];
            ctool_u16 temporary_control_word = (ctool_u16)((control_word & 0xf3ffu) | 0x0400u);
            ctool_u32 cursor = 0u;
            ctool_u32 observed;
            ctool_u32 register_index;
            (void)memset(&machine, 0xa5, sizeof(machine));
            machine.x87_depth = 0u;
            for (register_index = 0u; register_index < 8u; register_index++) {
                machine.registers[register_index] = register_sentinels[register_index];
            }
            machine.registers[NARROW_ORACLE_ESP] = stack_address;
            if (!narrow_oracle_write_memory(&machine, input_address, 32u,
                                            (ctool_u32)cases[case_index].input) ||
                !narrow_oracle_write_memory(&machine, input_address + 4u, 32u,
                                            (ctool_u32)(cases[case_index].input >> 32u)) ||
                !narrow_oracle_write_memory(&machine, output_address, 32u, 0xdeadbeefu) ||
                !narrow_oracle_write_memory(&machine, output_address + 4u, 32u, 0xcafebabeu) ||
                !narrow_oracle_write_memory(&machine, stack_address, 32u, input_address) ||
                !narrow_oracle_write_memory(&machine, stack_address + 4u, 32u, output_address)) {
                return 0;
            }
            while (cursor < (ctool_u32)sizeof(sequence)) {
                ctool_x86_decoded_t decoded;
                ctool_bytes_t remaining =
                    ctool_bytes(sequence + cursor, (ctool_u32)sizeof(sequence) - cursor);
                ctool_bool handled = CTOOL_FALSE;
                ctool_bool returned = CTOOL_FALSE;
                ctool_status_t status;
                (void)memset(&decoded, 0xa5, sizeof(decoded));
                status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
                if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
                    decoded.consumed == 0u ||
                    !x87_round_down_oracle_step(&machine, &decoded.instruction, &control_word,
                                                &handled) ||
                    (handled == CTOOL_FALSE &&
                     !floating_oracle_step(&machine, &decoded.instruction, &handled)) ||
                    (handled == CTOOL_FALSE &&
                     !narrow_oracle_step(&machine, &decoded.instruction, &returned)) ||
                    returned != CTOOL_FALSE) {
                    return 0;
                }
                cursor += decoded.consumed;
            }
            if (cursor != (ctool_u32)sizeof(sequence) || machine.x87_depth != 0u ||
                control_word != original_control_words[control_index] ||
                machine.registers[NARROW_ORACLE_ESP] != stack_address + 8u ||
                machine.registers[NARROW_ORACLE_EAX] != output_address) {
                return 0;
            }
            for (register_index = NARROW_ORACLE_ECX; register_index < 8u; register_index++) {
                if (register_index != NARROW_ORACLE_ESP &&
                    machine.registers[register_index] != register_sentinels[register_index]) {
                    return 0;
                }
            }
            if (!narrow_oracle_read_memory(&machine, output_address, 32u, &observed) ||
                observed != (ctool_u32)cases[case_index].output ||
                !narrow_oracle_read_memory(&machine, output_address + 4u, 32u, &observed) ||
                observed != (ctool_u32)(cases[case_index].output >> 32u) ||
                !narrow_oracle_read_memory(&machine, input_address, 32u, &observed) ||
                observed != (ctool_u32)cases[case_index].input ||
                !narrow_oracle_read_memory(&machine, input_address + 4u, 32u, &observed) ||
                observed != (ctool_u32)(cases[case_index].input >> 32u) ||
                !narrow_oracle_read_memory(&machine, stack_address, 32u, &observed) ||
                observed != (((ctool_u32)original_control_words[control_index] << 16u) |
                             temporary_control_word) ||
                !narrow_oracle_read_memory(&machine, stack_address + 4u, 32u, &observed) ||
                observed != output_address ||
                !narrow_oracle_read_memory(&machine, stack_address - 4u, 32u, &observed) ||
                observed != 0xa5a5a5a5u ||
                !narrow_oracle_read_memory(&machine, stack_address + 8u, 32u, &observed) ||
                observed != 0xa5a5a5a5u ||
                !narrow_oracle_read_memory(&machine, output_address - 4u, 32u, &observed) ||
                observed != 0xa5a5a5a5u ||
                !narrow_oracle_read_memory(&machine, output_address + 8u, 32u, &observed) ||
                observed != 0xa5a5a5a5u) {
                return 0;
            }
        }
    }
    return 1;
}

static int validate_x87_round_down_memory_object(ctool_job_t *job,
                                                 const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    if (text == NULL || text->contents.data == NULL || object->relocation_count != 0u ||
        !validate_x87_round_down_memory_function(
            job, text, obj_test_find_symbol(object, "round_down_store")) ||
        !validate_x87_round_down_memory_function(
            job, text, obj_test_find_symbol(object, "round_down_store_qualified")) ||
        !validate_x87_round_down_execution_oracle(job)) {
        (void)fprintf(stderr, "x87 round-down memory assembly object differs\n");
        return 0;
    }
    return 1;
}

int run_x87_round_down_memory_assembly_object(const char *host_root) {
    static const char source[] = "void round_down_store(double *out, const double *in) {\n"
                                 "  __asm__ volatile("
                                 "\"fldl %1\\n\\t\""
                                 "\"fnstcw -2(%%esp)\\n\\t\""
                                 "\"movw  -2(%%esp), %%ax\\n\\t\""
                                 "\"movw  %%ax, -4(%%esp)\\n\\t\""
                                 "\"andw  $0xF3FF, -4(%%esp)\\n\\t\""
                                 "\"orw   $0x0400, -4(%%esp)\\n\\t\""
                                 "\"fldcw -4(%%esp)\\n\\t\""
                                 "\"frndint\\n\\t\""
                                 "\"fldcw -2(%%esp)\\n\\t\""
                                 "\"fstpl %0\\n\\t\""
                                 " : \"=m\"(*out) : \"m\"(*in) : \"ax\", \"memory\");\n"
                                 "}\n"
                                 "void round_down_store_qualified(volatile double *out,\n"
                                 "                                const volatile double *in) {\n"
                                 "  __asm__ volatile("
                                 "\"fldl %1\\n\\t\""
                                 "\"fnstcw -2(%%esp)\\n\\t\""
                                 "\"movw  -2(%%esp), %%ax\\n\\t\""
                                 "\"movw  %%ax, -4(%%esp)\\n\\t\""
                                 "\"andw  $0xF3FF, -4(%%esp)\\n\\t\""
                                 "\"orw   $0x0400, -4(%%esp)\\n\\t\""
                                 "\"fldcw -4(%%esp)\\n\\t\""
                                 "\"frndint\\n\\t\""
                                 "\"fldcw -2(%%esp)\\n\\t\""
                                 "\"fstpl %0\\n\\t\""
                                 " : \"=m\"(*out) : \"m\"(*in) : \"memory\", \"ax\");\n"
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
    ctool_c_assembly_t mutant_assemblies[2];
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
        !obj_test_parse_source_mode(job, "/x87-round-down-memory-assembly-object.c", source,
                                    CTOOL_TRUE, &unit) ||
        unit.function_definition_count != 2u || unit.assembly_count != 2u ||
        unit.assembly_operand_count != 4u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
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
    if (!obj_test_check_status(status, CTOOL_OK, "x87 round-down memory assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, first, "first x87 round-down memory assembly object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, second, "repeat x87 round-down memory assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "x87 round-down memory assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/x87-round-down-memory-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read x87 round-down memory assembly object") ||
        !validate_x87_round_down_memory_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (second_bytes.size != 508u ||
        obj_test_find_section(&object, ".text")->contents.size != 126u ||
        object.section_count != 5u || object.symbol_count != 3u || object.relocation_count != 0u) {
        (void)fprintf(stderr,
                      "x87-round-down-memory-assembly: object metrics differ: object=%u "
                      "text=%u sections=%u symbols=%u relocations=%u\n",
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

    mutant_assemblies[0].template_text = ctool_string("fldl %1\n\t"
                                                      "fnstcw -2(%%esp)\n\t"
                                                      "movw  -2(%%esp), %%ax\n\t"
                                                      "movw  %%ax, -4(%%esp)\n\t"
                                                      "andw  $0xF7FF, -4(%%esp)\n\t"
                                                      "orw   $0x0400, -4(%%esp)\n\t"
                                                      "fldcw -4(%%esp)\n\t"
                                                      "frndint\n\t"
                                                      "fldcw -2(%%esp)\n\t"
                                                      "fstpl %0\n\t");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 round-down control mask") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags &= ~CTOOL_C_ASSEMBLY_AX_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 round-down missing ax clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags &= ~CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 round-down missing memory clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags |= CTOOL_C_ASSEMBLY_XMM0_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 round-down extra xmm0 clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].flags &= ~CTOOL_C_ASSEMBLY_VOLATILE;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 round-down volatile flag") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[0].output_count = 0u;
    mutant_assemblies[0].input_count = 2u;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 round-down operand counts") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_operands[0].constraint = ctool_string("=r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 round-down register output") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[0] = unit.assembly_operands[0];

    mutant_operands[1].constraint = ctool_string("r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 round-down register input") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[1] = unit.assembly_operands[1];

    mutant_operands[1].matching_output = 0u;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 round-down matching input") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[1] = unit.assembly_operands[1];

    mutant_operands[0].type = unit.assembly_operands[1].type;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 round-down output type") ||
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
    mutant_layouts[unit.assembly_operands[0].type].size = 4u;
    mutant.layout.types = mutant_layouts;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged x87 round-down operand layout") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant.layout.types = unit.layout.types;

    if (!obj_test_expect_object_failure(job, &unit, limited, CTOOL_ERR_LIMIT,
                                        CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                        "limited x87 round-down memory assembly object") ||
        ctool_buffer_rewind(limited, 0u) != CTOOL_OK) {
        goto cleanup;
    }

    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "x87 round-down memory assembly recovery")) {
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(failure);
    if (recovered_bytes.size != first_bytes.size ||
        memcmp(recovered_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "x87 round-down memory assembly recovery object differs\n");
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
        (void)puts("x87-round-down-memory-assembly: ok");
        return 0;
    }
    return 1;
}
