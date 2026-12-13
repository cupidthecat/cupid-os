/**
 * @file inline_asm.cc
 * @brief Verify inline operands, pointer outputs and atomic builtins.
 *
 * Inspect decoded operands and execute atomic operations on a model cell.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "validation.h"
#include "symbolic.h"

int inline_assembly_memory_uses_ebp(const ctool_x86_operand_t *operand) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_MEMORY &&
                   operand->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                   operand->as.memory.base.index == 5u
               ? 1
               : 0;
}

int inline_assembly_values_match(const ctool_x86_value_t *left, const ctool_x86_value_t *right) {
    return left != NULL && right != NULL && left->kind == right->kind &&
                   left->bits == right->bits && left->addend == right->addend &&
                   left->reference == right->reference
               ? 1
               : 0;
}

static int validate_inline_assembly_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                             const ctool_elf32_symbol_t *symbol,
                                             ctool_x86_mnemonic_t first_expected,
                                             ctool_x86_mnemonic_t second_expected,
                                             ctool_bool expect_ebx_output,
                                             ctool_bool expect_eax_input) {
    ctool_u32 cursor = 0u;
    ctool_u32 first_count = 0u;
    ctool_u32 second_count = 0u;
    ctool_x86_value_t saved_ebx_slot = {0};
    ctool_x86_value_t ebx_output_slot = {0};
    ctool_bool saved_ebx = CTOOL_FALSE;
    ctool_bool snapped_ebx_output = CTOOL_FALSE;
    ctool_bool restored_ebx = CTOOL_FALSE;
    ctool_bool prior_was_pop_eax = CTOOL_FALSE;
    if (job == NULL || text == NULL || symbol == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value) {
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
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
            inline_assembly_memory_uses_ebp(&instruction->operands[0]) &&
            instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER &&
            instruction->operands[1].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
            instruction->operands[1].as.reg.index == 3u) {
            if (first_count == 0u) {
                if (saved_ebx == CTOOL_TRUE) {
                    return 0;
                }
                saved_ebx_slot = instruction->operands[0].as.memory.displacement;
                saved_ebx = CTOOL_TRUE;
            } else if (restored_ebx == CTOOL_FALSE) {
                if (snapped_ebx_output == CTOOL_TRUE) {
                    return 0;
                }
                ebx_output_slot = instruction->operands[0].as.memory.displacement;
                snapped_ebx_output = CTOOL_TRUE;
            }
        }
        if (instruction->mnemonic == first_expected) {
            if (expect_eax_input == CTOOL_TRUE && prior_was_pop_eax == CTOOL_FALSE) {
                return 0;
            }
            first_count++;
            if (first_expected == CTOOL_X86_MN_RDRAND &&
                (instruction->operand_count != 1u ||
                 instruction->operands[0].kind != CTOOL_X86_OPERAND_REGISTER ||
                 instruction->operands[0].as.reg.class_id != CTOOL_X86_REG_GPR32 ||
                 instruction->operands[0].as.reg.index != 0u)) {
                return 0;
            }
        }
        if (second_expected != CTOOL_X86_MN_INVALID && instruction->mnemonic == second_expected) {
            second_count++;
            if (second_expected == CTOOL_X86_MN_SETB &&
                (instruction->operand_count != 1u ||
                 instruction->operands[0].kind != CTOOL_X86_OPERAND_REGISTER ||
                 instruction->operands[0].as.reg.class_id != CTOOL_X86_REG_GPR8 ||
                 instruction->operands[0].as.reg.index != 1u)) {
                return 0;
            }
        }
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
            instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
            instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
            instruction->operands[0].as.reg.index == 3u &&
            inline_assembly_memory_uses_ebp(&instruction->operands[1]) && first_count != 0u) {
            if (saved_ebx == CTOOL_FALSE || restored_ebx == CTOOL_TRUE ||
                inline_assembly_values_match(
                    &saved_ebx_slot, &instruction->operands[1].as.memory.displacement) == 0 ||
                (expect_ebx_output == CTOOL_TRUE &&
                 (snapped_ebx_output == CTOOL_FALSE ||
                  inline_assembly_values_match(&saved_ebx_slot, &ebx_output_slot) != 0))) {
                return 0;
            }
            restored_ebx = CTOOL_TRUE;
        }
        prior_was_pop_eax =
            instruction->mnemonic == CTOOL_X86_MN_POP && instruction->operand_count == 1u &&
                    instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                    instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                    instruction->operands[0].as.reg.index == 0u
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && first_count == 1u &&
                   (second_expected == CTOOL_X86_MN_INVALID ? second_count == 0u
                                                            : second_count == 1u) &&
                   saved_ebx == CTOOL_TRUE && restored_ebx == CTOOL_TRUE &&
                   snapped_ebx_output == expect_ebx_output
               ? 1
               : 0;
}

static int validate_inline_assembly_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u32 tied_inputs[] = {0u, 0x12345678u, 0xffffffffu};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *rdtsc = obj_test_find_symbol(object, "inline_rdtsc");
    const ctool_elf32_symbol_t *cpuid = obj_test_find_symbol(object, "inline_cpuid");
    const ctool_elf32_symbol_t *rdrand = obj_test_find_symbol(object, "inline_rdrand");
    const ctool_elf32_symbol_t *tied = obj_test_find_symbol(object, "inline_tied");
    ctool_u32 high;
    ctool_u32 index;
    ctool_u32 low;
    if (text == NULL || text->contents.data == NULL || object->relocation_count != 0u ||
        !validate_inline_assembly_function(job, text, rdtsc, CTOOL_X86_MN_RDTSC,
                                           CTOOL_X86_MN_INVALID, CTOOL_FALSE, CTOOL_FALSE) ||
        !validate_inline_assembly_function(job, text, cpuid, CTOOL_X86_MN_CPUID,
                                           CTOOL_X86_MN_INVALID, CTOOL_TRUE, CTOOL_TRUE) ||
        !validate_inline_assembly_function(job, text, rdrand, CTOOL_X86_MN_RDRAND,
                                           CTOOL_X86_MN_SETB, CTOOL_FALSE, CTOOL_FALSE) ||
        !validate_inline_assembly_function(job, text, tied, CTOOL_X86_MN_NOP, CTOOL_X86_MN_INVALID,
                                           CTOOL_TRUE, CTOOL_FALSE)) {
        (void)fprintf(stderr, "inline-assembly object differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(tied_inputs) / sizeof(tied_inputs[0])); index++) {
        if (!wide_oracle_execute(job, object, text, tied, tied_inputs[index], &low, &high) ||
            low != tied_inputs[index]) {
            (void)fprintf(stderr, "inline-assembly tied-input execution differs\n");
            return 0;
        }
    }
    return 1;
}

int run_inline_assembly_object(const char *host_root) {
    static const char source[] =
        "typedef unsigned char u8;\n"
        "typedef unsigned int u32;\n"
        "typedef unsigned long long u64;\n"
        "u64 inline_rdtsc(void) {\n"
        "  u32 lo = 0, hi = 0;\n"
        "  __asm__ __volatile__(\"rdtsc\" : \"=a\"(lo), \"=d\"(hi));\n"
        "  return ((u64)hi << 32) | (u64)lo;\n"
        "}\n"
        "u32 inline_cpuid(void) {\n"
        "  u32 eax = 1, ebx = 0, ecx = 0, edx = 0;\n"
        "  __asm__ __volatile__(\"cpuid\"\n"
        "      : \"=a\"(eax), \"=b\"(ebx), \"=c\"(ecx), \"=d\"(edx)\n"
        "      : \"a\"(eax));\n"
        "  return eax ^ ebx ^ ecx ^ edx;\n"
        "}\n"
        "u32 inline_rdrand(u8 *ok_out) {\n"
        "  u32 value = 0; u8 ok = 0;\n"
        "  __asm__ __volatile__(\"rdrand %0; setc %1\"\n"
        "      : \"=r\"(value), \"=qm\"(ok));\n"
        "  *ok_out = ok;\n"
        "  return value;\n"
        "}\n"
        "u32 inline_tied(u32 input) {\n"
        "  u32 output;\n"
        "  __asm__ __volatile__(\"nop\" : \"=b\"(output) : \"0\"(input));\n"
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
    ctool_c_assembly_t *mutant_assemblies = NULL;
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
        !obj_test_parse_source_mode(job, "/inline-assembly-object.c", source, CTOOL_TRUE, &unit) ||
        unit.function_definition_count != 4u || unit.assembly_count != 4u ||
        unit.assembly_operand_count != 11u || unit.assembly_operands == NULL ||
        !obj_test_string_equal(unit.assembly_operands[6].constraint, "a") ||
        unit.assembly_operands[6].matching_output != 0u ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "inline-assembly object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "inline-assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first inline-assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat inline-assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "inline-assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/inline-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read inline-assembly object") ||
        !validate_inline_assembly_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    mutant = unit;
    mutant_assemblies =
        (ctool_c_assembly_t *)malloc((size_t)unit.assembly_count * sizeof(*mutant_assemblies));
    if (mutant_assemblies == NULL) {
        goto cleanup;
    }
    (void)memcpy(mutant_assemblies, unit.assemblies,
                 (size_t)unit.assembly_count * sizeof(*mutant_assemblies));
    mutant_assemblies[0].template_text = ctool_string("hlt");
    mutant.assemblies = mutant_assemblies;
    if (!obj_test_expect_object_failure(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "unsupported inline-assembly template") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0].template_text = ctool_string(" \t");
    if (!obj_test_expect_object_failure(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "blank inline-assembly template") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "inline-assembly recovery")) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(mutant_assemblies);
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
        (void)puts("inline-assembly: ok");
        return 0;
    }
    return 1;
}

static int validate_pointer_output_assembly_function(ctool_job_t *job,
                                                     const ctool_elf32_section_t *text,
                                                     const ctool_elf32_symbol_t *symbol) {
    static const ctool_x86_mnemonic_t expected[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_SUB, CTOOL_X86_MN_LEA,
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV, CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP, CTOOL_X86_MN_LEAVE,
        CTOOL_X86_MN_RET};
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x0cu, 0x8du, 0x45u, 0xfcu, 0x50u, 0x89u, 0x9du, 0xf8u,
        0xffu, 0xffu, 0xffu, 0x65u, 0xa1u, 0x00u, 0x00u, 0x00u, 0x00u, 0x89u, 0x85u, 0xf4u, 0xffu,
        0xffu, 0xffu, 0x8bu, 0x9du, 0xf8u, 0xffu, 0xffu, 0xffu, 0x58u, 0x8bu, 0x8du, 0xf4u, 0xffu,
        0xffu, 0xffu, 0x89u, 0x08u, 0x8bu, 0x45u, 0xfcu, 0x50u, 0x58u, 0xc9u, 0xc3u};
    static const ctool_u8 target_bytes[] = {0x65u, 0xa1u, 0x00u, 0x00u, 0x00u, 0x00u};
    ctool_u32 cursor = 0u;
    ctool_u32 target_count = 0u;
    if (text == NULL || symbol == NULL || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value ||
        !obj_test_decode_function(job, text, symbol, expected,
                                  (ctool_u32)(sizeof(expected) / sizeof(expected[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes), NULL, 0u,
                                  "pointer output assembly function")) {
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
            decoded.instruction.operands[1].width_bits == 32u &&
            decoded.instruction.operands[1].as.memory.segment.class_id == CTOOL_X86_REG_SEGMENT &&
            decoded.instruction.operands[1].as.memory.segment.index == 5u) {
            const ctool_x86_memory_t *memory = &decoded.instruction.operands[1].as.memory;
            if (memory->base.class_id != CTOOL_X86_REG_NONE ||
                memory->index.class_id != CTOOL_X86_REG_NONE || memory->scale != 1u ||
                memory->displacement.kind != CTOOL_X86_VALUE_CONSTANT ||
                memory->displacement.bits != 0u ||
                decoded.consumed != (ctool_u32)sizeof(target_bytes) ||
                memcmp(remaining.data, target_bytes, sizeof(target_bytes)) != 0) {
                return 0;
            }
            target_count++;
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && target_count == 1u ? 1 : 0;
}

static int validate_pointer_output_assembly_object(ctool_job_t *job,
                                                   const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "read_current");
    const ctool_elf32_symbol_t *void_function = obj_test_find_symbol(object, "read_current_void");
    if (text == NULL || text->contents.data == NULL || object->relocation_count != 0u ||
        !validate_pointer_output_assembly_function(job, text, function) ||
        !validate_pointer_output_assembly_function(job, text, void_function)) {
        (void)fprintf(stderr, "pointer output assembly object differs\n");
        return 0;
    }
    return 1;
}

typedef struct {
    const char *name;
    ctool_x86_mnemonic_t mnemonic;
    ctool_u16 width_bits;
    ctool_u8 prefixes;
    const ctool_u8 *bytes;
    ctool_u32 byte_count;
    ctool_u32 expected_count;
    int load;
} atomic_object_case_t;

static int atomic_function_uses_callee_saved_register(const ctool_x86_instruction_t *instruction) {
    ctool_u32 index;
    for (index = 0u; index < instruction->operand_count; index++) {
        const ctool_x86_operand_t *operand = &instruction->operands[index];
        if (operand->kind == CTOOL_X86_OPERAND_REGISTER &&
            operand->as.reg.class_id != CTOOL_X86_REG_NONE &&
            (operand->as.reg.index == 3u || operand->as.reg.index == 6u ||
             operand->as.reg.index == 7u)) {
            return 1;
        }
        if (operand->kind == CTOOL_X86_OPERAND_MEMORY &&
            ((operand->as.memory.base.class_id != CTOOL_X86_REG_NONE &&
              (operand->as.memory.base.index == 3u || operand->as.memory.base.index == 6u ||
               operand->as.memory.base.index == 7u)) ||
             (operand->as.memory.index.class_id != CTOOL_X86_REG_NONE &&
              (operand->as.memory.index.index == 3u || operand->as.memory.index.index == 6u ||
               operand->as.memory.index.index == 7u)))) {
            return 1;
        }
    }
    return 0;
}

static int atomic_core_instruction_matches(const ctool_x86_instruction_t *instruction,
                                           const atomic_object_case_t *expected) {
    const ctool_x86_operand_t *memory;
    const ctool_x86_operand_t *reg;
    ctool_x86_reg_class_t expected_class = expected->load != 0           ? CTOOL_X86_REG_GPR32
                                           : expected->width_bits == 8u  ? CTOOL_X86_REG_GPR8
                                           : expected->width_bits == 16u ? CTOOL_X86_REG_GPR16
                                                                         : CTOOL_X86_REG_GPR32;
    if (instruction->mnemonic != expected->mnemonic ||
        instruction->operand_bits != (expected->load != 0 ? 32u : expected->width_bits) ||
        instruction->prefixes != expected->prefixes || instruction->operand_count != 2u) {
        return 0;
    }
    memory = expected->load != 0 ? &instruction->operands[1] : &instruction->operands[0];
    reg = expected->load != 0 ? &instruction->operands[0] : &instruction->operands[1];
    return memory->kind == CTOOL_X86_OPERAND_MEMORY && memory->width_bits == expected->width_bits &&
                   memory->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                   memory->as.memory.base.index == 0u &&
                   memory->as.memory.index.class_id == CTOOL_X86_REG_NONE &&
                   memory->as.memory.displacement.kind == CTOOL_X86_VALUE_CONSTANT &&
                   memory->as.memory.displacement.bits == 0u &&
                   reg->kind == CTOOL_X86_OPERAND_REGISTER &&
                   reg->as.reg.class_id == expected_class &&
                   reg->as.reg.index == (expected->load != 0 ? 0u : 1u)
               ? 1
               : 0;
}

static int validate_atomic_object_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                           const ctool_elf32_symbol_t *symbol,
                                           const atomic_object_case_t *expected) {
    ctool_u32 cursor;
    ctool_u32 end;
    ctool_u32 core_count = 0u;
    if (text == NULL || text->contents.data == NULL || symbol == NULL || symbol->size == 0u ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    cursor = symbol->value;
    end = symbol->value + symbol->size;
    while (cursor < end) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining = ctool_bytes(text->contents.data + cursor, end - cursor);
        ctool_status_t status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        int core;
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u || decoded.consumed > end - cursor ||
            atomic_function_uses_callee_saved_register(&decoded.instruction) != 0 ||
            decoded.instruction.mnemonic == CTOOL_X86_MN_CALL) {
            return 0;
        }
        core = atomic_core_instruction_matches(&decoded.instruction, expected);
        if (core != 0) {
            if (decoded.consumed != expected->byte_count ||
                memcmp(remaining.data, expected->bytes, (size_t)expected->byte_count) != 0) {
                return 0;
            }
            core_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_XCHG ||
                   decoded.instruction.mnemonic == CTOOL_X86_MN_XADD ||
                   (decoded.instruction.prefixes & CTOOL_X86_PREFIX_LOCK) != 0u) {
            return 0;
        }
        cursor += decoded.consumed;
    }
    return cursor == end && core_count == expected->expected_count ? 1 : 0;
}

static int atomic_register_operand_matches(const ctool_x86_operand_t *operand,
                                           ctool_x86_reg_class_t class_id, ctool_u8 index) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                   operand->as.reg.class_id == class_id && operand->as.reg.index == index
               ? 1
               : 0;
}

static int atomic_edx_memory_operand_matches(const ctool_x86_operand_t *operand,
                                             ctool_u16 width_bits) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_MEMORY &&
                   operand->width_bits == width_bits &&
                   operand->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                   operand->as.memory.base.index == NARROW_ORACLE_EDX &&
                   operand->as.memory.index.class_id == CTOOL_X86_REG_NONE &&
                   operand->as.memory.displacement.kind == CTOOL_X86_VALUE_CONSTANT &&
                   operand->as.memory.displacement.bits == 0u &&
                   operand->as.memory.displacement.addend == 0
               ? 1
               : 0;
}

static int validate_atomic_fetch_or_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                             const ctool_elf32_symbol_t *symbol,
                                             ctool_u16 width_bits, int is_signed) {
    static const ctool_u8 byte_loop[] = {0x89u, 0xc3u, 0x08u, 0xcbu, 0xf0u, 0x0fu, 0xb0u,
                                         0x1au, 0x0fu, 0x85u, 0xf2u, 0xffu, 0xffu, 0xffu};
    static const ctool_u8 word_loop[] = {0x89u, 0xc3u, 0x66u, 0x09u, 0xcbu, 0xf0u, 0x66u, 0x0fu,
                                         0xb1u, 0x1au, 0x0fu, 0x85u, 0xf0u, 0xffu, 0xffu, 0xffu};
    static const ctool_u8 dword_loop[] = {0x89u, 0xc3u, 0x09u, 0xcbu, 0xf0u, 0x0fu, 0xb1u,
                                          0x1au, 0x0fu, 0x85u, 0xf2u, 0xffu, 0xffu, 0xffu};
    const ctool_x86_reg_class_t lane_class = width_bits == 8u    ? CTOOL_X86_REG_GPR8
                                             : width_bits == 16u ? CTOOL_X86_REG_GPR16
                                                                 : CTOOL_X86_REG_GPR32;
    const ctool_u8 *expected_loop = width_bits == 8u    ? byte_loop
                                    : width_bits == 16u ? word_loop
                                                        : dword_loop;
    const ctool_u32 expected_loop_size = width_bits == 8u    ? (ctool_u32)sizeof(byte_loop)
                                         : width_bits == 16u ? (ctool_u32)sizeof(word_loop)
                                                             : (ctool_u32)sizeof(dword_loop);
    ctool_u32 cursor = 0u;
    ctool_u32 load_at = CTOOL_C_AST_NONE;
    ctool_u32 loop_at = CTOOL_C_AST_NONE;
    ctool_u32 or_at = CTOOL_C_AST_NONE;
    ctool_u32 cmpxchg_at = CTOOL_C_AST_NONE;
    ctool_u32 branch_at = CTOOL_C_AST_NONE;
    ctool_u32 branch_target = CTOOL_C_AST_NONE;
    ctool_u32 push_at = CTOOL_C_AST_NONE;
    ctool_u32 pop_at = CTOOL_C_AST_NONE;
    if (job == NULL || text == NULL || text->contents.data == NULL || symbol == NULL ||
        symbol->size == 0u || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value ||
        (width_bits != 8u && width_bits != 16u && width_bits != 32u)) {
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
            decoded.consumed == 0u || decoded.consumed > symbol->size - cursor) {
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_CALL ||
            instruction->mnemonic == CTOOL_X86_MN_XADD ||
            instruction->mnemonic == CTOOL_X86_MN_XCHG ||
            ((instruction->prefixes & CTOOL_X86_PREFIX_LOCK) != 0u &&
             instruction->mnemonic != CTOOL_X86_MN_CMPXCHG)) {
            return 0;
        }
        if ((instruction->mnemonic == CTOOL_X86_MN_MOV ||
             instruction->mnemonic == CTOOL_X86_MN_MOVSX ||
             instruction->mnemonic == CTOOL_X86_MN_MOVZX) &&
            instruction->operand_count == 2u &&
            atomic_register_operand_matches(&instruction->operands[0], CTOOL_X86_REG_GPR32,
                                            NARROW_ORACLE_EAX) &&
            atomic_edx_memory_operand_matches(&instruction->operands[1], width_bits)) {
            const ctool_x86_mnemonic_t expected = width_bits == 32u ? CTOOL_X86_MN_MOV
                                                  : is_signed != 0  ? CTOOL_X86_MN_MOVSX
                                                                    : CTOOL_X86_MN_MOVZX;
            if (instruction->mnemonic != expected || load_at != CTOOL_C_AST_NONE) {
                return 0;
            }
            load_at = cursor;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_bits == 32u &&
            instruction->operand_count == 2u &&
            atomic_register_operand_matches(&instruction->operands[0], CTOOL_X86_REG_GPR32,
                                            NARROW_ORACLE_EBX) &&
            atomic_register_operand_matches(&instruction->operands[1], CTOOL_X86_REG_GPR32,
                                            NARROW_ORACLE_EAX)) {
            if (loop_at != CTOOL_C_AST_NONE) {
                return 0;
            }
            loop_at = cursor;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_OR && instruction->operand_bits == width_bits &&
            instruction->operand_count == 2u &&
            atomic_register_operand_matches(&instruction->operands[0], lane_class,
                                            NARROW_ORACLE_EBX) &&
            atomic_register_operand_matches(&instruction->operands[1], lane_class,
                                            NARROW_ORACLE_ECX)) {
            if (or_at != CTOOL_C_AST_NONE) {
                return 0;
            }
            or_at = cursor;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_CMPXCHG) {
            if (instruction->prefixes != CTOOL_X86_PREFIX_LOCK ||
                instruction->operand_bits != width_bits || instruction->operand_count != 2u ||
                !atomic_edx_memory_operand_matches(&instruction->operands[0], width_bits) ||
                !atomic_register_operand_matches(&instruction->operands[1], lane_class,
                                                 NARROW_ORACLE_EBX) ||
                cmpxchg_at != CTOOL_C_AST_NONE) {
                return 0;
            }
            cmpxchg_at = cursor;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_JNE) {
            if (branch_at != CTOOL_C_AST_NONE ||
                !call_alignment_branch_target(&decoded, cursor, symbol->size, &branch_target)) {
                return 0;
            }
            branch_at = cursor;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_PUSH && instruction->operand_count == 1u &&
            atomic_register_operand_matches(&instruction->operands[0], CTOOL_X86_REG_GPR32,
                                            NARROW_ORACLE_EBX)) {
            if (push_at != CTOOL_C_AST_NONE) {
                return 0;
            }
            push_at = cursor;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_POP && instruction->operand_count == 1u &&
            atomic_register_operand_matches(&instruction->operands[0], CTOOL_X86_REG_GPR32,
                                            NARROW_ORACLE_EBX)) {
            if (pop_at != CTOOL_C_AST_NONE) {
                return 0;
            }
            pop_at = cursor;
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && push_at != CTOOL_C_AST_NONE && load_at != CTOOL_C_AST_NONE &&
                   loop_at != CTOOL_C_AST_NONE && or_at != CTOOL_C_AST_NONE &&
                   cmpxchg_at != CTOOL_C_AST_NONE && branch_at != CTOOL_C_AST_NONE &&
                   pop_at != CTOOL_C_AST_NONE && push_at < load_at && load_at < loop_at &&
                   loop_at < or_at && or_at < cmpxchg_at && cmpxchg_at < branch_at &&
                   branch_at < pop_at && branch_target == loop_at &&
                   expected_loop_size <= symbol->size - loop_at &&
                   memcmp(text->contents.data + symbol->value + loop_at, expected_loop,
                          (size_t)expected_loop_size) == 0
               ? 1
               : 0;
}

static int validate_atomic_builtin_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 load_byte[] = {0x0fu, 0xb6u, 0x00u};
    static const ctool_u8 store_byte[] = {0x88u, 0x08u};
    static const ctool_u8 exchange_byte[] = {0x86u, 0x08u};
    static const ctool_u8 exchange_word[] = {0x66u, 0x87u, 0x08u};
    static const ctool_u8 exchange_dword[] = {0x87u, 0x08u};
    static const ctool_u8 fetch_byte[] = {0xf0u, 0x0fu, 0xc0u, 0x08u};
    static const ctool_u8 fetch_dword[] = {0xf0u, 0x0fu, 0xc1u, 0x08u};
    static const ctool_u8 load_dword[] = {0x8bu, 0x00u};
    static const atomic_object_case_t cases[] = {
        {"atomic_load_byte", CTOOL_X86_MN_MOVZX, 8u, 0u, load_byte, (ctool_u32)sizeof(load_byte),
         1u, 1},
        {"atomic_load_consume", CTOOL_X86_MN_MOVZX, 8u, 0u, load_byte, (ctool_u32)sizeof(load_byte),
         1u, 1},
        {"atomic_store_byte", CTOOL_X86_MN_MOV, 8u, 0u, store_byte, (ctool_u32)sizeof(store_byte),
         1u, 0},
        {"atomic_store_seq_word", CTOOL_X86_MN_XCHG, 16u, 0u, exchange_word,
         (ctool_u32)sizeof(exchange_word), 1u, 0},
        {"atomic_exchange_byte", CTOOL_X86_MN_XCHG, 8u, 0u, exchange_byte,
         (ctool_u32)sizeof(exchange_byte), 1u, 0},
        {"atomic_exchange_signed_byte", CTOOL_X86_MN_XCHG, 8u, 0u, exchange_byte,
         (ctool_u32)sizeof(exchange_byte), 1u, 0},
        {"atomic_exchange_dword", CTOOL_X86_MN_XCHG, 32u, 0u, exchange_dword,
         (ctool_u32)sizeof(exchange_dword), 1u, 0},
        {"atomic_fetch_byte", CTOOL_X86_MN_XADD, 8u, CTOOL_X86_PREFIX_LOCK, fetch_byte,
         (ctool_u32)sizeof(fetch_byte), 1u, 0},
        {"atomic_fetch_signed_byte", CTOOL_X86_MN_XADD, 8u, CTOOL_X86_PREFIX_LOCK, fetch_byte,
         (ctool_u32)sizeof(fetch_byte), 1u, 0},
        {"atomic_fetch_dword", CTOOL_X86_MN_XADD, 32u, CTOOL_X86_PREFIX_LOCK, fetch_dword,
         (ctool_u32)sizeof(fetch_dword), 1u, 0},
        {"atomic_load_dword", CTOOL_X86_MN_MOV, 32u, 0u, load_dword, (ctool_u32)sizeof(load_dword),
         1u, 1},
        {"atomic_side_effect", CTOOL_X86_MN_XADD, 32u, CTOOL_X86_PREFIX_LOCK, fetch_dword,
         (ctool_u32)sizeof(fetch_dword), 1u, 0}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 index;
    if (text == NULL || object->relocation_count != 0u) {
        (void)fprintf(stderr, "atomic object section or relocation differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cases) / sizeof(cases[0])); index++) {
        if (!validate_atomic_object_function(
                job, text, obj_test_find_symbol(object, cases[index].name), &cases[index])) {
            (void)fprintf(stderr, "atomic object function %s differs\n", cases[index].name);
            return 0;
        }
    }
    if (!validate_atomic_fetch_or_function(
            job, text, obj_test_find_symbol(object, "atomic_fetch_or_byte"), 8u, 0) ||
        !validate_atomic_fetch_or_function(
            job, text, obj_test_find_symbol(object, "atomic_fetch_or_signed_byte"), 8u, 1) ||
        !validate_atomic_fetch_or_function(
            job, text, obj_test_find_symbol(object, "atomic_fetch_or_word"), 16u, 0) ||
        !validate_atomic_fetch_or_function(
            job, text, obj_test_find_symbol(object, "atomic_fetch_or_signed_word"), 16u, 1) ||
        !validate_atomic_fetch_or_function(
            job, text, obj_test_find_symbol(object, "atomic_fetch_or_dword"), 32u, 0) ||
        !validate_atomic_fetch_or_function(
            job, text, obj_test_find_symbol(object, "atomic_or_side_effect"), 32u, 0)) {
        (void)fprintf(stderr, "atomic fetch-or CAS loop differs\n");
        return 0;
    }
    return 1;
}

typedef struct {
    ctool_u32 address;
    ctool_u16 width_bits;
    ctool_u32 value;
} atomic_oracle_cell_t;

static int atomic_oracle_execute(ctool_job_t *job, const ctool_elf32_section_t *text,
                                 const ctool_elf32_symbol_t *symbol, const ctool_u32 *arguments,
                                 ctool_u32 argument_count, const atomic_oracle_cell_t *cells,
                                 ctool_u32 cell_count, int force_cmpxchg_contention,
                                 ctool_u32 contention_value, narrow_oracle_machine_t *machine_out) {
    static const ctool_u32 return_address = 0x13579bdfu;
    static const ctool_u32 saved_ebp = 0x55667788u;
    static const ctool_u32 saved_ebx = 0xb3b3b3b3u;
    static const ctool_u32 saved_esi = 0xe6e6e6e6u;
    static const ctool_u32 saved_edi = 0xd7d7d7d7u;
    narrow_oracle_machine_t machine;
    ctool_u32 cursor = 0u;
    ctool_u32 observed;
    ctool_u32 index;
    ctool_u32 steps = 0u;
    int contention_injected = 0;
    ctool_bool returned = CTOOL_FALSE;
    if (job == NULL || text == NULL || symbol == NULL || machine_out == NULL ||
        (argument_count != 0u && arguments == NULL) || (cell_count != 0u && cells == NULL) ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value ||
        argument_count > (NARROW_ORACLE_MEMORY_SIZE - NARROW_ORACLE_INITIAL_ESP) / 4u - 1u) {
        return 0;
    }
    (void)memset(&machine, 0xa5, sizeof(machine));
    machine.x87_depth = 0u;
    machine.registers[NARROW_ORACLE_EAX] = 0xa0a0a0a0u;
    machine.registers[NARROW_ORACLE_ECX] = 0xc1c1c1c1u;
    machine.registers[NARROW_ORACLE_EDX] = 0xd2d2d2d2u;
    machine.registers[NARROW_ORACLE_EBX] = saved_ebx;
    machine.registers[NARROW_ORACLE_ESP] = NARROW_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = saved_ebp;
    machine.registers[NARROW_ORACLE_ESI] = saved_esi;
    machine.registers[NARROW_ORACLE_EDI] = saved_edi;
    for (index = 0u; index < cell_count; index++) {
        if (!narrow_oracle_write_memory(&machine, cells[index].address, cells[index].width_bits,
                                        cells[index].value)) {
            return 0;
        }
    }
    if (!narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, return_address)) {
        return 0;
    }
    for (index = 0u; index < argument_count; index++) {
        if (!narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u + index * 4u, 32u,
                                        arguments[index])) {
            return 0;
        }
    }
    while (cursor < symbol->size && returned == CTOOL_FALSE) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u || decoded.consumed > symbol->size - cursor || ++steps > 1024u) {
            (void)fprintf(stderr, "atomic execution oracle stopped at %u on %s\n",
                          (unsigned int)cursor,
                          status == CTOOL_OK && decoded.kind == CTOOL_X86_DECODE_KNOWN
                              ? ctool_x86_mnemonic_name(decoded.instruction.mnemonic).data
                              : "invalid instruction");
            return 0;
        }
        if (force_cmpxchg_contention != 0 && contention_injected == 0 &&
            decoded.instruction.mnemonic == CTOOL_X86_MN_CMPXCHG) {
            if (decoded.instruction.operand_count != 2u ||
                !narrow_oracle_write_operand(&machine, &decoded.instruction.operands[0],
                                             contention_value)) {
                return 0;
            }
            contention_injected = 1;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_JNE) {
            ctool_u32 target;
            if (!call_alignment_branch_target(&decoded, cursor, symbol->size, &target)) {
                return 0;
            }
            cursor = machine.zero_flag == CTOOL_TRUE ? cursor + decoded.consumed : target;
            continue;
        }
        if (!narrow_oracle_step(&machine, &decoded.instruction, &returned)) {
            (void)fprintf(stderr, "atomic execution oracle stopped at %u on %s\n",
                          (unsigned int)cursor,
                          ctool_x86_mnemonic_name(decoded.instruction.mnemonic).data);
            return 0;
        }
        cursor += decoded.consumed;
    }
    if (returned == CTOOL_FALSE || cursor != symbol->size ||
        (force_cmpxchg_contention != 0 && contention_injected == 0) ||
        machine.registers[NARROW_ORACLE_ESP] != NARROW_ORACLE_INITIAL_ESP ||
        machine.registers[NARROW_ORACLE_EBP] != saved_ebp ||
        machine.registers[NARROW_ORACLE_EBX] != saved_ebx ||
        machine.registers[NARROW_ORACLE_ESI] != saved_esi ||
        machine.registers[NARROW_ORACLE_EDI] != saved_edi ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, &observed) ||
        observed != return_address) {
        return 0;
    }
    for (index = 0u; index < argument_count; index++) {
        if (!narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u + index * 4u, 32u,
                                       &observed) ||
            observed != arguments[index]) {
            return 0;
        }
    }
    *machine_out = machine;
    return 1;
}

static int validate_atomic_builtin_execution(ctool_job_t *job, const ctool_elf32_object_t *object) {
    typedef struct {
        const char *name;
        ctool_u16 width_bits;
        ctool_u32 initial_value;
        ctool_u32 argument_value;
        ctool_u32 expected_result;
        ctool_u32 expected_value;
        int has_value;
        int check_result;
        int force_contention;
        ctool_u32 contention_value;
    } atomic_execution_case_t;

    static const atomic_execution_case_t cases[] = {
        {"atomic_load_byte", 8u, 0xfeu, 0u, 0xfeu, 0xfeu, 0, 1, 0, 0u},
        {"atomic_load_consume", 8u, 0x80u, 0u, 0x80u, 0x80u, 0, 1, 0, 0u},
        {"atomic_store_byte", 8u, 0x11u, 0xaau, 0u, 0xaau, 1, 0, 0, 0u},
        {"atomic_store_seq_word", 16u, 0x1234u, 0xbeefu, 0u, 0xbeefu, 1, 0, 0, 0u},
        {"atomic_exchange_byte", 8u, 0xffu, 0x12u, 0xffu, 0x12u, 1, 1, 0, 0u},
        {"atomic_exchange_signed_byte", 8u, 0x80u, 0x7fu, 0xffffff80u, 0x7fu, 1, 1, 0, 0u},
        {"atomic_exchange_dword", 32u, 0xdeadbeefu, 0x01020304u, 0xdeadbeefu, 0x01020304u, 1, 1, 0,
         0u},
        {"atomic_fetch_byte", 8u, 0xffu, 1u, 0xffu, 0u, 1, 1, 0, 0u},
        {"atomic_fetch_signed_byte", 8u, 0x80u, 0xffu, 0xffffff80u, 0x7fu, 1, 1, 0, 0u},
        {"atomic_fetch_dword", 32u, 0xffffffffu, 1u, 0xffffffffu, 0u, 1, 1, 0, 0u},
        {"atomic_fetch_or_byte", 8u, 0x12u, 0x80u, 0x12u, 0x92u, 1, 1, 0, 0u},
        {"atomic_fetch_or_signed_byte", 8u, 0x80u, 0x01u, 0xffffff80u, 0x81u, 1, 1, 0, 0u},
        {"atomic_fetch_or_signed_byte", 8u, 0x80u, 0x02u, 0x40u, 0x42u, 1, 1, 1, 0x40u},
        {"atomic_fetch_or_word", 16u, 0x1234u, 0x8000u, 0x1234u, 0x9234u, 1, 1, 0, 0u},
        {"atomic_fetch_or_signed_word", 16u, 0x8001u, 0x0100u, 0xffff8001u, 0x8101u, 1, 1, 0, 0u},
        {"atomic_fetch_or_dword", 32u, 0x01020304u, 0x80000001u, 0x01020304u, 0x81020305u, 1, 1, 0,
         0u},
        {"atomic_fetch_or_dword", 32u, 0x10u, 0x04u, 0x20u, 0x24u, 1, 1, 1, 0x20u},
        {"atomic_load_dword", 32u, 0x89abcdefu, 0u, 0x89abcdefu, 0x89abcdefu, 0, 1, 0, 0u}};
    static const ctool_u32 object_address = 32u;
    static const ctool_u32 guard = 0xa5a5a5a5u;
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 index;
    if (text == NULL) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cases) / sizeof(cases[0])); index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, cases[index].name);
        atomic_oracle_cell_t cell = {object_address, cases[index].width_bits,
                                     cases[index].initial_value};
        narrow_oracle_machine_t machine;
        ctool_u32 arguments[2] = {object_address, cases[index].argument_value};
        ctool_u32 observed_result;
        ctool_u32 observed_value;
        ctool_u32 lower_guard;
        ctool_u32 upper_guard;
        if (function == NULL ||
            !atomic_oracle_execute(
                job, text, function, arguments, cases[index].has_value != 0 ? 2u : 1u, &cell, 1u,
                cases[index].force_contention, cases[index].contention_value, &machine) ||
            !narrow_oracle_read_memory(&machine, object_address, cases[index].width_bits,
                                       &observed_value) ||
            !narrow_oracle_read_memory(&machine, object_address - 4u, 32u, &lower_guard) ||
            !narrow_oracle_read_memory(&machine, object_address + 4u, 32u, &upper_guard)) {
            (void)fprintf(stderr, "atomic execution setup %s differs\n", cases[index].name);
            return 0;
        }
        observed_result = machine.registers[NARROW_ORACLE_EAX];
        if ((cases[index].check_result != 0 && observed_result != cases[index].expected_result) ||
            observed_value != cases[index].expected_value || lower_guard != guard ||
            upper_guard != guard) {
            (void)fprintf(stderr,
                          "atomic execution %s differs: eax=%08x value=%08x "
                          "guards=%08x/%08x\n",
                          cases[index].name, (unsigned int)observed_result,
                          (unsigned int)observed_value, (unsigned int)lower_guard,
                          (unsigned int)upper_guard);
            return 0;
        }
    }
    {
        static const ctool_u32 base_address = 32u;
        static const ctool_u32 step_address = 48u;
        static const ctool_u32 arguments[] = {base_address, step_address};
        static const atomic_oracle_cell_t cells[] = {
            {base_address, 32u, 10u}, {base_address + 4u, 32u, 20u}, {step_address, 32u, 0u}};
        static const char *const function_names[] = {"atomic_side_effect", "atomic_or_side_effect"};
        ctool_u32 function_index;
        for (function_index = 0u;
             function_index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
             function_index++) {
            const ctool_elf32_symbol_t *function =
                obj_test_find_symbol(object, function_names[function_index]);
            narrow_oracle_machine_t machine = {0};
            ctool_u32 first = 0u;
            ctool_u32 second = 0u;
            ctool_u32 step = 0u;
            ctool_u32 lower_guard = 0u;
            ctool_u32 upper_guard = 0u;
            if (function == NULL ||
                !atomic_oracle_execute(job, text, function, arguments,
                                       (ctool_u32)(sizeof(arguments) / sizeof(arguments[0])), cells,
                                       (ctool_u32)(sizeof(cells) / sizeof(cells[0])), 0, 0u,
                                       &machine) ||
                !narrow_oracle_read_memory(&machine, base_address, 32u, &first) ||
                !narrow_oracle_read_memory(&machine, base_address + 4u, 32u, &second) ||
                !narrow_oracle_read_memory(&machine, step_address, 32u, &step) ||
                !narrow_oracle_read_memory(&machine, base_address - 4u, 32u, &lower_guard) ||
                !narrow_oracle_read_memory(&machine, base_address + 8u, 32u, &upper_guard) ||
                machine.registers[NARROW_ORACLE_EAX] != 10u || first != 11u || second != 20u ||
                step != 2u || lower_guard != guard || upper_guard != guard) {
                (void)fprintf(stderr,
                              "atomic pointer/value evaluation %s differs: "
                              "eax=%08x base=%08x/%08x step=%08x "
                              "guards=%08x/%08x\n",
                              function_names[function_index],
                              (unsigned int)machine.registers[NARROW_ORACLE_EAX],
                              (unsigned int)first, (unsigned int)second, (unsigned int)step,
                              (unsigned int)lower_guard, (unsigned int)upper_guard);
                return 0;
            }
        }
    }
    return 1;
}

int run_atomic_builtin_object(const char *host_root) {
    static const char source[] =
        "unsigned char atomic_load_byte(volatile unsigned char *p) { return "
        "__atomic_load_n(p, __ATOMIC_ACQUIRE); }\n"
        "unsigned char atomic_load_consume(volatile unsigned char *p) { return "
        "__atomic_load_n(p, __ATOMIC_CONSUME); }\n"
        "void atomic_store_byte(volatile unsigned char *p, unsigned char v) { "
        "__atomic_store_n(p, v, __ATOMIC_RELEASE); }\n"
        "void atomic_store_seq_word(volatile unsigned short *p, unsigned short "
        "v) { __atomic_store_n(p, v, __ATOMIC_SEQ_CST); }\n"
        "unsigned char atomic_exchange_byte(volatile unsigned char *p, "
        "unsigned char v) { return __atomic_exchange_n(p, v, "
        "__ATOMIC_ACQ_REL); }\n"
        "signed char atomic_exchange_signed_byte(volatile signed char *p, "
        "signed char v) { return __atomic_exchange_n(p, v, "
        "__ATOMIC_ACQ_REL); }\n"
        "unsigned atomic_exchange_dword(volatile unsigned *p, unsigned v) { "
        "return __atomic_exchange_n(p, v, __ATOMIC_RELAXED); }\n"
        "unsigned char atomic_fetch_byte(volatile unsigned char *p, unsigned "
        "char v) { return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); }\n"
        "signed char atomic_fetch_signed_byte(volatile signed char *p, signed "
        "char v) { return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); }\n"
        "unsigned atomic_fetch_dword(volatile unsigned *p, unsigned v) { "
        "return __atomic_fetch_add(p, v, __ATOMIC_RELEASE); }\n"
        "unsigned char atomic_fetch_or_byte(volatile unsigned char *p, "
        "unsigned char v) { return __atomic_fetch_or(p, v, "
        "__ATOMIC_RELEASE); }\n"
        "signed char atomic_fetch_or_signed_byte(volatile signed char *p, "
        "signed char v) { return __atomic_fetch_or(p, v, "
        "__ATOMIC_ACQUIRE); }\n"
        "unsigned short atomic_fetch_or_word(volatile unsigned short *p, "
        "unsigned short v) { return __atomic_fetch_or(p, v, "
        "__ATOMIC_ACQ_REL); }\n"
        "signed short atomic_fetch_or_signed_word(volatile signed short *p, "
        "signed short v) { return __atomic_fetch_or(p, v, "
        "__ATOMIC_SEQ_CST); }\n"
        "unsigned atomic_fetch_or_dword(volatile unsigned *p, unsigned v) { "
        "return __atomic_fetch_or(p, v, __ATOMIC_RELEASE); }\n"
        "unsigned atomic_load_dword(volatile unsigned *p) { return "
        "__atomic_load_n(p, __ATOMIC_SEQ_CST); }\n"
        "unsigned atomic_side_effect(volatile unsigned *base, unsigned *step) { "
        "return __atomic_fetch_add(base + (*step)++, (*step)++, "
        "__ATOMIC_RELAXED); }\n"
        "unsigned atomic_or_side_effect(volatile unsigned *base, "
        "unsigned *step) { return __atomic_fetch_or(base + (*step)++, "
        "(*step)++, __ATOMIC_RELAXED); }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_expression_t *expressions = NULL;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 atomic_expression = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/atomic-builtins-object.c", source, CTOOL_TRUE, &unit) ||
        unit.function_definition_count != 18u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "atomic builtin object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 2048u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 2048u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 2048u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "atomic builtin buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first atomic builtin object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat atomic builtin object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "atomic builtin object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/atomic-builtins-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read atomic builtin object") ||
        !validate_atomic_builtin_object(job, &object) ||
        !validate_atomic_builtin_execution(job, &object)) {
        (void)fprintf(stderr, "atomic builtin object validation failed\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expressions =
        (ctool_c_expression_t *)malloc((size_t)unit.expression_count * sizeof(*expressions));
    if (expressions == NULL) {
        (void)fprintf(stderr, "atomic builtin mutation allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*expressions));
    for (index = 0u; index < unit.expression_count; index++) {
        if (expressions[index].kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_OR) {
            atomic_expression = index;
            break;
        }
    }
    if (atomic_expression == CTOOL_C_AST_NONE) {
        (void)fprintf(stderr, "atomic builtin expression is absent\n");
        goto cleanup;
    }
    expressions[atomic_expression].integer_bits = 6u;
    mutant = unit;
    mutant.expressions = expressions;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "atomic fetch-or invalid order") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "atomic builtin recovery")) {
        (void)fprintf(stderr, "atomic builtin rollback or recovery failed\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(expressions);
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
        (void)puts("atomic-builtins: ok");
        return 0;
    }
    return 1;
}

int run_pointer_output_assembly_object(const char *host_root) {
    static const char source[] = "struct cpu_state { unsigned id; };\n"
                                 "struct cpu_state *read_current(void) {\n"
                                 "  struct cpu_state *value;\n"
                                 "  __asm__ volatile(\"mov %%gs:0, %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n"
                                 "void *read_current_void(void) {\n"
                                 "  void *value;\n"
                                 "  __asm__ volatile(\"mov %%gs:0, %0\" : \"=r\"(value));\n"
                                 "  return value;\n"
                                 "}\n";
    static const char *const invalid_templates[] = {
        "mov %%gs:4, %0", "mov %%fs:0, %0",      "mov %%gs:0, %1",     "mov %%gs:0, %0; rdtsc",
        "rdrand %0",      "mov %%gs:0, %0; nop", "nop; mov %%gs:0, %0"};
    static const char *const invalid_contexts[] = {
        "pointer output nonzero segment offset", "pointer output wrong segment",
        "pointer output wrong operand",          "pointer output partial template failure",
        "pointer output unrelated instruction",  "pointer output trailing instruction",
        "pointer output leading instruction"};
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assemblies[2];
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
        !obj_test_parse_source_mode(job, "/pointer-output-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 2u || unit.assembly_count != 2u ||
        unit.assembly_operand_count != 2u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "pointer output assembly object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "pointer output assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first pointer output assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat pointer output assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "pointer output assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/pointer-output-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read pointer output assembly object") ||
        !validate_pointer_output_assembly_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    mutant = unit;
    (void)memcpy(mutant_assemblies, unit.assemblies, sizeof(mutant_assemblies));
    mutant.assemblies = mutant_assemblies;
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
    if (!obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "pointer output assembly recovery")) {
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
        (void)puts("pointer-output-assembly: ok");
        return 0;
    }
    return 1;
}
