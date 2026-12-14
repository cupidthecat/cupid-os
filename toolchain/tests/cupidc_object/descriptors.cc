/**
 * @file descriptors.cc
 * @brief Decode control register, descriptor and state operations.
 *
 * Check instruction operands against the register and memory constraints.
 */

#include "contract.h"
#include "modes.h"
#include "symbolic.h"

typedef struct {
    ctool_x86_instruction_t instruction;
    ctool_u32 offset;
    ctool_u32 size;
} privileged_decoded_instruction_t;

static int privileged_register_operand_matches(const ctool_x86_operand_t *operand,
                                               ctool_x86_reg_class_t class_id, ctool_u8 index) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_REGISTER &&
                   (operand->width_bits == 0u || operand->width_bits == 32u) &&
                   operand->as.reg.class_id == class_id && operand->as.reg.index == index
               ? 1
               : 0;
}

static int privileged_memory_operand_uses(const ctool_x86_operand_t *operand, ctool_u8 base) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_MEMORY &&
                   operand->width_bits == 32u &&
                   operand->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                   operand->as.memory.base.index == base &&
                   operand->as.memory.index.class_id == CTOOL_X86_REG_NONE &&
                   operand->as.memory.displacement.kind == CTOOL_X86_VALUE_CONSTANT &&
                   operand->as.memory.displacement.bits == 0u &&
                   operand->as.memory.displacement.addend == 0
               ? 1
               : 0;
}

static int privileged_instruction_uses_ebx(const ctool_x86_instruction_t *instruction) {
    ctool_u32 operand_index;
    for (operand_index = 0u; operand_index < instruction->operand_count; operand_index++) {
        const ctool_x86_operand_t *operand = &instruction->operands[operand_index];
        if ((operand->kind == CTOOL_X86_OPERAND_REGISTER &&
             (operand->as.reg.class_id == CTOOL_X86_REG_GPR8 ||
              operand->as.reg.class_id == CTOOL_X86_REG_GPR16 ||
              operand->as.reg.class_id == CTOOL_X86_REG_GPR32) &&
             operand->as.reg.index == 3u) ||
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

static int decode_privileged_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                      const ctool_elf32_symbol_t *symbol,
                                      privileged_decoded_instruction_t decoded[128],
                                      ctool_u32 *count_out) {
    ctool_u32 cursor = 0u;
    ctool_u32 count = 0u;
    if (job == NULL || text == NULL || symbol == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    while (cursor < symbol->size && count < 128u) {
        ctool_x86_decoded_t instruction;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&instruction, 0xa5, sizeof(instruction));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &instruction);
        if (status != CTOOL_OK || instruction.kind != CTOOL_X86_DECODE_KNOWN ||
            instruction.consumed == 0u ||
            privileged_instruction_uses_ebx(&instruction.instruction)) {
            return 0;
        }
        decoded[count].instruction = instruction.instruction;
        decoded[count].offset = cursor;
        decoded[count].size = instruction.consumed;
        cursor += instruction.consumed;
        count++;
    }
    if (cursor != symbol->size || count == 0u || count == 128u) {
        return 0;
    }
    *count_out = count;
    return 1;
}

static int validate_control_register_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                              const ctool_elf32_symbol_t *symbol,
                                              ctool_u8 control_register, int read,
                                              const ctool_u8 *target_bytes, ctool_u32 target_size) {
    privileged_decoded_instruction_t decoded[128];
    ctool_u32 decoded_count = 0u;
    ctool_u32 target = CTOOL_C_AST_NONE;
    ctool_u32 index;
    if (!decode_privileged_function(job, text, symbol, decoded, &decoded_count)) {
        return 0;
    }
    for (index = 0u; index < decoded_count; index++) {
        const ctool_x86_instruction_t *instruction = &decoded[index].instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
            ((instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
              instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_CONTROL) ||
             (instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER &&
              instruction->operands[1].as.reg.class_id == CTOOL_X86_REG_CONTROL))) {
            if (target != CTOOL_C_AST_NONE || decoded[index].size != target_size ||
                memcmp(text->contents.data + symbol->value + decoded[index].offset, target_bytes,
                       (size_t)target_size) != 0) {
                return 0;
            }
            target = index;
        }
    }
    if (target == CTOOL_C_AST_NONE) {
        return 0;
    }
    if (read != 0) {
        return target + 2u < decoded_count &&
                       privileged_register_operand_matches(&decoded[target].instruction.operands[0],
                                                           CTOOL_X86_REG_GPR32, 1u) &&
                       privileged_register_operand_matches(&decoded[target].instruction.operands[1],
                                                           CTOOL_X86_REG_CONTROL,
                                                           control_register) &&
                       decoded[target + 1u].instruction.mnemonic == CTOOL_X86_MN_POP &&
                       privileged_register_operand_matches(
                           &decoded[target + 1u].instruction.operands[0], CTOOL_X86_REG_GPR32,
                           0u) &&
                       decoded[target + 2u].instruction.mnemonic == CTOOL_X86_MN_MOV &&
                       privileged_memory_operand_uses(&decoded[target + 2u].instruction.operands[0],
                                                      0u) &&
                       privileged_register_operand_matches(
                           &decoded[target + 2u].instruction.operands[1], CTOOL_X86_REG_GPR32, 1u)
                   ? 1
                   : 0;
    }
    return target != 0u && decoded[target - 1u].instruction.mnemonic == CTOOL_X86_MN_POP &&
                   privileged_register_operand_matches(
                       &decoded[target - 1u].instruction.operands[0], CTOOL_X86_REG_GPR32, 0u) &&
                   privileged_register_operand_matches(&decoded[target].instruction.operands[0],
                                                       CTOOL_X86_REG_CONTROL, control_register) &&
                   privileged_register_operand_matches(&decoded[target].instruction.operands[1],
                                                       CTOOL_X86_REG_GPR32, 0u)
               ? 1
               : 0;
}

static int validate_rdmsr_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                   const ctool_elf32_symbol_t *symbol) {
    static const ctool_u8 target_bytes[] = {0x0fu, 0x32u};
    privileged_decoded_instruction_t decoded[128];
    ctool_u32 decoded_count = 0u;
    ctool_u32 target = CTOOL_C_AST_NONE;
    ctool_u32 index;
    if (!decode_privileged_function(job, text, symbol, decoded, &decoded_count)) {
        return 0;
    }
    for (index = 0u; index < decoded_count; index++) {
        if (decoded[index].instruction.mnemonic == CTOOL_X86_MN_RDMSR) {
            if (target != CTOOL_C_AST_NONE || decoded[index].instruction.operand_count != 0u ||
                decoded[index].size != (ctool_u32)sizeof(target_bytes) ||
                memcmp(text->contents.data + symbol->value + decoded[index].offset, target_bytes,
                       sizeof(target_bytes)) != 0) {
                return 0;
            }
            target = index;
        }
    }
    return target != CTOOL_C_AST_NONE && target != 0u && target + 4u < decoded_count &&
                   decoded[target - 1u].instruction.mnemonic == CTOOL_X86_MN_POP &&
                   privileged_register_operand_matches(
                       &decoded[target - 1u].instruction.operands[0], CTOOL_X86_REG_GPR32, 1u) &&
                   decoded[target + 1u].instruction.mnemonic == CTOOL_X86_MN_POP &&
                   privileged_register_operand_matches(
                       &decoded[target + 1u].instruction.operands[0], CTOOL_X86_REG_GPR32, 1u) &&
                   decoded[target + 2u].instruction.mnemonic == CTOOL_X86_MN_MOV &&
                   privileged_memory_operand_uses(&decoded[target + 2u].instruction.operands[0],
                                                  1u) &&
                   privileged_register_operand_matches(
                       &decoded[target + 2u].instruction.operands[1], CTOOL_X86_REG_GPR32, 2u) &&
                   decoded[target + 3u].instruction.mnemonic == CTOOL_X86_MN_POP &&
                   privileged_register_operand_matches(
                       &decoded[target + 3u].instruction.operands[0], CTOOL_X86_REG_GPR32, 1u) &&
                   decoded[target + 4u].instruction.mnemonic == CTOOL_X86_MN_MOV &&
                   privileged_memory_operand_uses(&decoded[target + 4u].instruction.operands[0],
                                                  1u) &&
                   privileged_register_operand_matches(
                       &decoded[target + 4u].instruction.operands[1], CTOOL_X86_REG_GPR32, 0u)
               ? 1
               : 0;
}

static int validate_privileged_register_assembly_object(ctool_job_t *job,
                                                        const ctool_elf32_object_t *object) {
    static const ctool_u8 read_cr0[] = {0x0fu, 0x20u, 0xc1u};
    static const ctool_u8 read_cr2[] = {0x0fu, 0x20u, 0xd1u};
    static const ctool_u8 read_cr4[] = {0x0fu, 0x20u, 0xe1u};
    static const ctool_u8 write_cr0[] = {0x0fu, 0x22u, 0xc0u};
    static const ctool_u8 write_cr3[] = {0x0fu, 0x22u, 0xd8u};
    static const ctool_u8 write_cr4[] = {0x0fu, 0x22u, 0xe0u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    if (text == NULL || text->contents.data == NULL || object->relocation_count != 0u) {
        (void)fprintf(stderr, "privileged assembly object container differs\n");
        return 0;
    }
#define VALIDATE_CONTROL_SYMBOL(name, control, is_read, bytes)                                     \
    do {                                                                                           \
        if (!validate_control_register_function(job, text, obj_test_find_symbol(object, name),     \
                                                control, is_read, bytes,                           \
                                                (ctool_u32)sizeof(bytes))) {                       \
            (void)fprintf(stderr, "%s privileged decode differs\n", name);                         \
            return 0;                                                                              \
        }                                                                                          \
    } while (0)
    VALIDATE_CONTROL_SYMBOL("read_cr0", 0u, 1, read_cr0);
    VALIDATE_CONTROL_SYMBOL("read_cr2", 2u, 1, read_cr2);
    VALIDATE_CONTROL_SYMBOL("read_cr4", 4u, 1, read_cr4);
    VALIDATE_CONTROL_SYMBOL("write_cr0", 0u, 0, write_cr0);
    VALIDATE_CONTROL_SYMBOL("write_cr3", 3u, 0, write_cr3);
    VALIDATE_CONTROL_SYMBOL("write_cr4", 4u, 0, write_cr4);
#undef VALIDATE_CONTROL_SYMBOL
    if (!validate_rdmsr_function(job, text, obj_test_find_symbol(object, "read_msr"))) {
        (void)fprintf(stderr, "read_msr privileged decode differs\n");
        return 0;
    }
    return 1;
}

int run_privileged_register_assembly_object(const char *host_root) {
    static const char source[] =
        "typedef unsigned u32;\n"
        "u32 read_cr0(void) { u32 value; __asm__ volatile(\"mov %%cr0, %0\" : \"=r\"(value)); "
        "return value; }\n"
        "u32 read_cr2(void) { u32 value; __asm__ volatile(\"mov %%cr2, %0\" : \"=r\"(value)); "
        "return value; }\n"
        "u32 read_cr4(void) { u32 value; __asm__ volatile(\"mov %%cr4, %0\" : \"=r\"(value)); "
        "return value; }\n"
        "void write_cr0(u32 value) { __asm__ volatile(\"mov %0, %%cr0\" : : \"r\"(value)); }\n"
        "void write_cr3(const u32 *value) { __asm__ volatile(\"mov %0, %%cr3\" : : \"r\"(value)); "
        "}\n"
        "void write_cr4(u32 value) { __asm__ volatile(\"mov %0, %%cr4\" : : \"r\"(value) : "
        "\"memory\"); }\n"
        "u32 read_msr(u32 msr) { u32 lo, hi; __asm__ volatile(\"rdmsr\" : \"=a\"(lo), \"=d\"(hi) : "
        "\"c\"(msr)); return lo ^ hi; }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t mutant_assemblies[7];
    ctool_c_assembly_operand_t mutant_operands[9];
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
        !obj_test_parse_source_mode(job, "/privileged-register-assembly-object.c", source,
                                    CTOOL_TRUE, &unit) ||
        unit.function_definition_count != 7u || unit.assembly_count != 7u ||
        unit.assembly_operand_count != 9u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "privileged register assembly object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "privileged register assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, first, "first privileged register assembly object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, second, "repeat privileged register assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "privileged register assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/privileged-register-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read privileged register assembly object") ||
        !validate_privileged_register_assembly_object(job, &object)) {
        (void)fprintf(stderr, "privileged register assembly object validation failed\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (second_bytes.size != 644u ||
        obj_test_find_section(&object, ".text")->contents.size != 163u ||
        object.section_count != 5u || object.symbol_count != 8u || object.relocation_count != 0u ||
        structure_text_fingerprint(obj_test_find_section(&object, ".text")->contents) !=
            0x1193bfefu) {
        (void)fprintf(stderr,
                      "privileged-register-assembly: object metrics differ: "
                      "object=%u text=%u sections=%u symbols=%u relocations=%u "
                      "fingerprint=%08x\n",
                      (unsigned int)second_bytes.size,
                      (unsigned int)obj_test_find_section(&object, ".text")->contents.size,
                      (unsigned int)object.section_count, (unsigned int)object.symbol_count,
                      (unsigned int)object.relocation_count,
                      (unsigned int)structure_text_fingerprint(
                          obj_test_find_section(&object, ".text")->contents));
        goto cleanup;
    }

    (void)memcpy(mutant_assemblies, unit.assemblies, sizeof(mutant_assemblies));
    (void)memcpy(mutant_operands, unit.assembly_operands, sizeof(mutant_operands));
    mutant = unit;
    mutant.assemblies = mutant_assemblies;
    mutant.assembly_operands = mutant_operands;

    mutant_assemblies[0].template_text = ctool_string("mov %%cr1, %0");
    if (!obj_test_expect_object_failure(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "reserved control register read") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_assemblies[3].template_text = ctool_string("mov %0, %%cr2");
    if (!obj_test_expect_object_failure(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "unsupported control register write") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[3] = unit.assemblies[3];

    mutant_assemblies[0].flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    if (!obj_test_expect_object_failure(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "control register read memory clobber") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_assemblies[0] = unit.assemblies[0];

    mutant_operands[8].constraint = ctool_string("r");
    if (!obj_test_expect_object_failure(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "RDMSR wrong input register") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[8] = unit.assembly_operands[8];

    mutant_operands[6].constraint = ctool_string("=d");
    mutant_operands[7].constraint = ctool_string("=a");
    if (!obj_test_expect_object_failure(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "GNU inline assembly template is outside this i386 emission slice",
            "RDMSR swapped outputs") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[6] = unit.assembly_operands[6];
    mutant_operands[7] = unit.assembly_operands[7];

    mutant_operands[3].constraint = ctool_string("q");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "unsupported byte register input") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant_operands[3] = unit.assembly_operands[3];

    mutant_operands[8].expression = unit.assembly_operands[4].expression;
    mutant_operands[8].type = unit.assembly_operands[4].type;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "pointer ECX input metadata") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "privileged register assembly recovery")) {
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
        (void)puts("privileged-register-assembly: ok");
        return 0;
    }
    return 1;
}

static int validate_descriptor_table_instruction_shapes(
    ctool_job_t *job, const ctool_elf32_section_t *text, const ctool_elf32_symbol_t *symbol,
    ctool_u32 expected_segments, ctool_u32 expected_lgdt, ctool_u32 expected_retf,
    ctool_u32 expected_ax_immediate) {
    ctool_u32 cursor = 0u;
    ctool_u32 segments = 0u;
    ctool_u32 lgdt_count = 0u;
    ctool_u32 retf_count = 0u;
    ctool_u32 ax_immediate_count = 0u;
    ctool_u32 call_count = 0u;
    ctool_u32 jump_count = 0u;
    ctool_u32 call_target = CTOOL_C_AST_NONE;
    ctool_u32 jump_target = CTOOL_C_AST_NONE;
    ctool_u32 retf_offset = CTOOL_C_AST_NONE;
    if (job == NULL || text == NULL || symbol == NULL ||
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
            decoded.consumed == 0u) {
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_LGDT) {
            const ctool_x86_operand_t *operand;
            const ctool_x86_memory_t *memory;
            if (decoded.instruction.operand_count != 1u ||
                decoded.instruction.operands[0].kind != CTOOL_X86_OPERAND_MEMORY) {
                return 0;
            }
            operand = &decoded.instruction.operands[0];
            memory = &operand->as.memory;
            if (operand->width_bits != 48u || memory->address_bits != 32u ||
                memory->segment.class_id != CTOOL_X86_REG_NONE ||
                memory->base.class_id != CTOOL_X86_REG_GPR32 || memory->base.index != 0u ||
                memory->index.class_id != CTOOL_X86_REG_NONE || memory->scale != 1u ||
                memory->displacement.kind != CTOOL_X86_VALUE_CONSTANT ||
                memory->displacement.bits != 0u) {
                return 0;
            }
            lgdt_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL ||
                   decoded.instruction.mnemonic == CTOOL_X86_MN_JMP) {
            const ctool_x86_operand_t *operand;
            int64_t target;
            int32_t displacement;
            if (decoded.instruction.operand_count != 1u ||
                decoded.instruction.operands[0].kind != CTOOL_X86_OPERAND_RELATIVE ||
                decoded.encoding.field_count != 1u ||
                decoded.encoding.fields[0].kind != CTOOL_X86_FIELD_RELATIVE ||
                decoded.encoding.fields[0].byte_width != 4u) {
                return 0;
            }
            operand = &decoded.instruction.operands[0];
            if (operand->as.value.kind != CTOOL_X86_VALUE_CONSTANT) {
                return 0;
            }
            displacement = (int32_t)operand->as.value.bits;
            target = (int64_t)cursor + (int64_t)decoded.consumed + (int64_t)displacement;
            if (target < 0 || target > (int64_t)symbol->size ||
                decoded.encoding.fields[0].encoded_addend != displacement) {
                return 0;
            }
            if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL) {
                if (call_count != 0u) {
                    return 0;
                }
                call_target = (ctool_u32)target;
                call_count++;
            } else {
                if (jump_count != 0u) {
                    return 0;
                }
                jump_target = (ctool_u32)target;
                jump_count++;
            }
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_RETF) {
            if (decoded.instruction.operand_count != 0u || retf_offset != CTOOL_C_AST_NONE) {
                return 0;
            }
            retf_offset = cursor;
            retf_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_MOV &&
                   decoded.instruction.operand_count == 2u &&
                   decoded.instruction.operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   decoded.instruction.operands[0].as.reg.class_id == CTOOL_X86_REG_SEGMENT) {
            const ctool_x86_operand_t *source = &decoded.instruction.operands[1];
            ctool_u32 segment = decoded.instruction.operands[0].as.reg.index;
            if (segment >= 6u || source->kind != CTOOL_X86_OPERAND_REGISTER ||
                source->as.reg.class_id != CTOOL_X86_REG_GPR16 || source->as.reg.index != 0u ||
                source->width_bits != 16u || (segments & (1u << segment)) != 0u) {
                return 0;
            }
            segments |= 1u << segment;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_MOV &&
                   decoded.instruction.operand_count == 2u &&
                   decoded.instruction.operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   decoded.instruction.operands[0].as.reg.class_id == CTOOL_X86_REG_GPR16 &&
                   decoded.instruction.operands[0].as.reg.index == 0u &&
                   decoded.instruction.operands[1].kind == CTOOL_X86_OPERAND_IMMEDIATE) {
            const ctool_x86_operand_t *immediate = &decoded.instruction.operands[1];
            if (immediate->width_bits != 16u ||
                immediate->as.value.kind != CTOOL_X86_VALUE_CONSTANT ||
                immediate->as.value.bits != 0x10u) {
                return 0;
            }
            ax_immediate_count++;
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && segments == expected_segments && lgdt_count == expected_lgdt &&
                   retf_count == expected_retf && ax_immediate_count == expected_ax_immediate &&
                   (expected_retf == 0u
                        ? call_count == 0u && jump_count == 0u
                        : expected_retf == 1u && call_count == 1u && jump_count == 1u &&
                              call_target == retf_offset && jump_target == retf_offset + 1u)
               ? 1
               : 0;
}

static int validate_descriptor_table_assembly_object(ctool_job_t *job,
                                                     const ctool_elf32_object_t *object) {
    static const ctool_u8 load_data_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x0fu, 0x01u,
        0x10u, 0x66u, 0xb8u, 0x10u, 0x00u, 0x8eu, 0xd8u, 0x8eu, 0xc0u, 0x8eu, 0xd0u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t load_data_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LGDT, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET,
    };
    static const ctool_u8 reload_code_bytes[] = {0x55u, 0x89u, 0xe5u, 0x68u, 0x08u, 0x00u, 0x00u,
                                                 0x00u, 0xe8u, 0x05u, 0x00u, 0x00u, 0x00u, 0xe9u,
                                                 0x01u, 0x00u, 0x00u, 0x00u, 0xcbu, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t reload_code_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_CALL,
        CTOOL_X86_MN_JMP,  CTOOL_X86_MN_RETF, CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    static const ctool_u32 reload_code_targets[] = {19u};
    static const ctool_u8 load_all_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u,
        0x0fu, 0x01u, 0x10u, 0x66u, 0xb8u, 0x10u, 0x00u, 0x8eu, 0xd8u, 0x8eu, 0xc0u,
        0x8eu, 0xd0u, 0x68u, 0x08u, 0x00u, 0x00u, 0x00u, 0xe8u, 0x05u, 0x00u, 0x00u,
        0x00u, 0xe9u, 0x01u, 0x00u, 0x00u, 0x00u, 0xcbu, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t load_all_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_LGDT, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_MOV,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_CALL,
        CTOOL_X86_MN_JMP,  CTOOL_X86_MN_RETF, CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET,
    };
    static const ctool_u32 load_all_targets[] = {40u};
    static const ctool_u8 load_gs_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8du, 0x85u, 0x08u, 0x00u,
                                             0x00u, 0x00u, 0x50u, 0x58u, 0x0fu, 0xb7u, 0x00u,
                                             0x50u, 0x58u, 0x8eu, 0xe8u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t load_gs_instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,   CTOOL_X86_MN_LEA,  CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOVZX, CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *load_data = obj_test_find_symbol(object, "load_data");
    const ctool_elf32_symbol_t *reload_code = obj_test_find_symbol(object, "reload_code");
    const ctool_elf32_symbol_t *load_all = obj_test_find_symbol(object, "load_all");
    const ctool_elf32_symbol_t *load_gs = obj_test_find_symbol(object, "load_gs");
    if (text == NULL || text->contents.data == NULL || object->relocation_count != 0u ||
        !obj_test_decode_function(
            job, text, load_data, load_data_instructions,
            (ctool_u32)(sizeof(load_data_instructions) / sizeof(load_data_instructions[0])),
            load_data_bytes, (ctool_u32)sizeof(load_data_bytes), NULL, 0u,
            "descriptor-table load data") ||
        !obj_test_decode_function(
            job, text, reload_code, reload_code_instructions,
            (ctool_u32)(sizeof(reload_code_instructions) / sizeof(reload_code_instructions[0])),
            reload_code_bytes, (ctool_u32)sizeof(reload_code_bytes), reload_code_targets, 1u,
            "descriptor-table reload code") ||
        !obj_test_decode_function(
            job, text, load_all, load_all_instructions,
            (ctool_u32)(sizeof(load_all_instructions) / sizeof(load_all_instructions[0])),
            load_all_bytes, (ctool_u32)sizeof(load_all_bytes), load_all_targets, 1u,
            "descriptor-table load all") ||
        !obj_test_decode_function(
            job, text, load_gs, load_gs_instructions,
            (ctool_u32)(sizeof(load_gs_instructions) / sizeof(load_gs_instructions[0])),
            load_gs_bytes, (ctool_u32)sizeof(load_gs_bytes), NULL, 0u,
            "descriptor-table load gs") ||
        !validate_descriptor_table_instruction_shapes(
            job, text, load_data, (1u << 0u) | (1u << 2u) | (1u << 3u), 1u, 0u, 1u) ||
        !validate_descriptor_table_instruction_shapes(job, text, reload_code, 0u, 0u, 1u, 0u) ||
        !validate_descriptor_table_instruction_shapes(
            job, text, load_all, (1u << 0u) | (1u << 2u) | (1u << 3u), 1u, 1u, 1u) ||
        !validate_descriptor_table_instruction_shapes(job, text, load_gs, 1u << 5u, 0u, 0u, 0u)) {
        (void)fprintf(stderr, "descriptor-table assembly object differs\n");
        return 0;
    }
    return 1;
}

int run_descriptor_table_assembly_object(const char *host_root) {
    static const char source[] = "typedef unsigned short u16;\n"
                                 "typedef unsigned int u32;\n"
                                 "typedef struct __attribute__((packed)) { u16 limit; u32 base; } "
                                 "gdtr_t;\n"
                                 "void load_data(gdtr_t *gdtr) {\n"
                                 "  __asm__ volatile(\"lgdt %0\\nmov $0x10, %%ax\\nmov %%ax, "
                                 "%%ds\\nmov %%ax, %%es\\nmov %%ax, %%ss\\n\" : : "
                                 "\"m\"(*gdtr) : \"ax\", \"memory\");\n"
                                 "}\n"
                                 "void reload_code(void) {\n"
                                 "  __asm__ volatile(\"pushl $0x08\\npushl $1f\\nlretl\\n1:\\n\" "
                                 ": : : \"memory\");\n"
                                 "}\n"
                                 "void load_all(gdtr_t *gdtr) {\n"
                                 "  __asm__ volatile(\"lgdt %0\\nmov $0x10, %%ax\\nmov %%ax, "
                                 "%%ds\\nmov %%ax, %%es\\nmov %%ax, %%ss\\nljmp $0x08, "
                                 "$1f\\n1:\\n\" : : \"m\"(*gdtr) : \"ax\", \"memory\");\n"
                                 "}\n"
                                 "void load_gs(u16 selector) {\n"
                                 "  __asm__ volatile(\"mov %0, %%gs\" : : \"r\"(selector));\n"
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
    ctool_c_assembly_t assemblies[4];
    ctool_c_assembly_operand_t operands[3];
    ctool_c_type_layout_t *layouts = NULL;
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
        !obj_test_parse_source_mode(job, "/descriptor-table-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 4u || unit.assembly_count != 4u ||
        unit.assembly_operand_count != 3u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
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
    if (!obj_test_check_status(status, CTOOL_OK, "descriptor-table assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first descriptor-table assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat descriptor-table assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "descriptor-table assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/descriptor-table-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read descriptor-table assembly object") ||
        !validate_descriptor_table_assembly_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (second_bytes.size != 520u || obj_test_find_section(&object, ".text") == NULL ||
        obj_test_find_section(&object, ".text")->contents.size != 109u ||
        object.section_count != 5u || object.symbol_count != 5u || object.relocation_count != 0u) {
        (void)fprintf(stderr,
                      "descriptor-table metrics differ: object=%u text=%u sections=%u "
                      "symbols=%u relocations=%u\n",
                      (unsigned int)second_bytes.size,
                      (unsigned int)(obj_test_find_section(&object, ".text") == NULL
                                         ? 0u
                                         : obj_test_find_section(&object, ".text")->contents.size),
                      (unsigned int)object.section_count, (unsigned int)object.symbol_count,
                      (unsigned int)object.relocation_count);
        goto cleanup;
    }

    (void)memcpy(assemblies, unit.assemblies, sizeof(assemblies));
    (void)memcpy(operands, unit.assembly_operands, sizeof(operands));
    mutant = unit;
    mutant.assemblies = assemblies;
    mutant.assembly_operands = operands;

    assemblies[0].flags &= ~CTOOL_C_ASSEMBLY_AX_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged descriptor-table missing ax clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    assemblies[0] = unit.assemblies[0];

    assemblies[1].flags &= ~CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged descriptor-table reload clobber") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    assemblies[1] = unit.assemblies[1];

    assemblies[0].first_operand = unit.assembly_operand_count;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged descriptor-table operand slice") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    assemblies[0] = unit.assemblies[0];

    operands[0].expression = unit.assembly_operands[2].expression;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged descriptor-table expression type") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    operands[0] = unit.assembly_operands[0];

    operands[0].constraint = ctool_string("r");
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged descriptor-table register GDTR") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    operands[0] = unit.assembly_operands[0];

    layouts = (ctool_c_type_layout_t *)malloc((size_t)unit.layout.type_count * sizeof(*layouts));
    if (layouts == NULL) {
        goto cleanup;
    }
    (void)memcpy(layouts, unit.layout.types, (size_t)unit.layout.type_count * sizeof(*layouts));
    mutant.layout.types = layouts;
    layouts[unit.assembly_operands[2].type].size = 4u;
    if (!obj_test_expect_object_failure(job, &mutant, failure, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT, invalid_message,
                                        "forged descriptor-table selector width") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mutant.layout.types = unit.layout.types;

    if (!obj_test_expect_object_failure(job, &unit, limited, CTOOL_ERR_LIMIT,
                                        CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                        "limited descriptor-table assembly object") ||
        ctool_buffer_rewind(limited, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "descriptor-table assembly recovery")) {
        goto cleanup;
    }
    recovered_bytes = ctool_buffer_view(failure);
    if (recovered_bytes.size != first_bytes.size ||
        memcmp(recovered_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "descriptor-table assembly recovery object differs\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(layouts);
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
        (void)puts("descriptor-table-assembly: ok");
        return 0;
    }
    return 1;
}

static int validate_state_memory_assembly_function(
    ctool_job_t *job, const ctool_elf32_section_t *text, const ctool_elf32_symbol_t *symbol,
    ctool_x86_mnemonic_t expected_mnemonic, ctool_u16 expected_width,
    const ctool_u8 *expected_bytes, ctool_u32 expected_size) {
    ctool_u32 cursor = 0u;
    ctool_u32 target_count = 0u;
    if (job == NULL || text == NULL || symbol == NULL || expected_bytes == NULL ||
        expected_size == 0u || symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value || symbol->size != expected_size ||
        memcmp(text->contents.data + symbol->value, expected_bytes, (size_t)expected_size) != 0) {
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
        if (decoded.instruction.mnemonic == expected_mnemonic) {
            const ctool_x86_operand_t *operand;
            const ctool_x86_memory_t *memory;
            if (decoded.instruction.operand_count != 1u ||
                decoded.instruction.operands[0].kind != CTOOL_X86_OPERAND_MEMORY) {
                return 0;
            }
            operand = &decoded.instruction.operands[0];
            memory = &operand->as.memory;
            if (operand->width_bits != expected_width || memory->address_bits != 32u ||
                memory->segment.class_id != CTOOL_X86_REG_NONE ||
                memory->base.class_id != CTOOL_X86_REG_GPR32 || memory->base.index != 0u ||
                memory->index.class_id != CTOOL_X86_REG_NONE || memory->scale != 1u ||
                memory->displacement.kind != CTOOL_X86_VALUE_CONSTANT ||
                memory->displacement.bits != 0u) {
                return 0;
            }
            target_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_FNSTSW ||
                   decoded.instruction.mnemonic == CTOOL_X86_MN_FNSTCW ||
                   decoded.instruction.mnemonic == CTOOL_X86_MN_STMXCSR) {
            return 0;
        }
        cursor += decoded.consumed;
    }
    return cursor == symbol->size && target_count == 1u ? 1 : 0;
}

static int validate_state_memory_assembly_object(ctool_job_t *job,
                                                 const ctool_elf32_object_t *object) {
    static const ctool_u8 status_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
                                            0x00u, 0x50u, 0x58u, 0xddu, 0x38u, 0xc9u, 0xc3u};
    static const ctool_u8 control_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
                                             0x00u, 0x50u, 0x58u, 0xd9u, 0x38u, 0xc9u, 0xc3u};
    static const ctool_u8 mxcsr_bytes[] = {0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
                                           0x00u, 0x50u, 0x58u, 0x0fu, 0xaeu, 0x18u, 0xc9u, 0xc3u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    if (text == NULL || text->contents.data == NULL || object->relocation_count != 0u ||
        !validate_state_memory_assembly_function(
            job, text, obj_test_find_symbol(object, "save_status"), CTOOL_X86_MN_FNSTSW, 16u,
            status_bytes, (ctool_u32)sizeof(status_bytes)) ||
        !validate_state_memory_assembly_function(
            job, text, obj_test_find_symbol(object, "save_control"), CTOOL_X86_MN_FNSTCW, 16u,
            control_bytes, (ctool_u32)sizeof(control_bytes)) ||
        !validate_state_memory_assembly_function(
            job, text, obj_test_find_symbol(object, "save_mxcsr"), CTOOL_X86_MN_STMXCSR, 32u,
            mxcsr_bytes, (ctool_u32)sizeof(mxcsr_bytes))) {
        static const char *const names[] = {"save_status", "save_control", "save_mxcsr"};
        ctool_u32 name_index;
        (void)fprintf(stderr, "state-memory assembly object differs\n");
        if (text != NULL && text->contents.data != NULL) {
            for (name_index = 0u; name_index < 3u; name_index++) {
                const ctool_elf32_symbol_t *symbol =
                    obj_test_find_symbol(object, names[name_index]);
                ctool_u32 byte_index;
                if (symbol == NULL || symbol->value > text->contents.size ||
                    symbol->size > text->contents.size - symbol->value) {
                    continue;
                }
                (void)fprintf(stderr, "%s size=%u bytes=", names[name_index],
                              (unsigned int)symbol->size);
                for (byte_index = 0u; byte_index < symbol->size; byte_index++) {
                    (void)fprintf(stderr, "%02x", text->contents.data[symbol->value + byte_index]);
                }
                (void)fprintf(stderr, "\n");
            }
        }
        return 0;
    }
    return 1;
}

int run_state_memory_assembly_object(const char *host_root) {
    static const char active_source[] = "    __asm__ volatile(\"fnstsw %0\" : \"=m\"(fsw));\n"
                                        "    __asm__ volatile(\"fnstcw %0\" : \"=m\"(fcw));\n"
                                        "    __asm__ volatile(\"stmxcsr %0\" : \"=m\"(mxcsr));";
    static const char active_source_crlf[] =
        "    __asm__ volatile(\"fnstsw %0\" : \"=m\"(fsw));\r\n"
        "    __asm__ volatile(\"fnstcw %0\" : \"=m\"(fcw));\r\n"
        "    __asm__ volatile(\"stmxcsr %0\" : \"=m\"(mxcsr));";
    static const char source[] = "typedef unsigned short u16;\n"
                                 "typedef unsigned int u32;\n"
                                 "void save_status(u16 *value) {\n"
                                 "  __asm__ volatile(\"fnstsw %0\" : \"=m\"(*value));\n"
                                 "}\n"
                                 "void save_control(u16 *value) {\n"
                                 "  __asm__ volatile(\"fnstcw %0\" : \"=m\"(*value));\n"
                                 "}\n"
                                 "void save_mxcsr(u32 *value) {\n"
                                 "  __asm__ volatile(\"stmxcsr %0\" : \"=m\"(*value));\n"
                                 "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_assembly_t assemblies[3];
    ctool_c_assembly_operand_t operands[3];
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
        !obj_test_active_source_contains(
            job, "/kernel/core/panic.cc", "load active machine-state snapshot source",
            "the active machine-state snapshots changed", active_source, active_source_crlf) ||
        !obj_test_parse_source_mode(job, "/state-memory-assembly-object.c", source, CTOOL_TRUE,
                                    &unit) ||
        unit.function_definition_count != 3u || unit.assembly_count != 3u ||
        unit.assembly_operand_count != 3u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "state-memory assembly object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "state-memory assembly buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first state-memory assembly object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat state-memory assembly object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "state-memory assembly object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/state-memory-assembly-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read state-memory assembly object") ||
        !validate_state_memory_assembly_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (second_bytes.size != 436u || obj_test_find_section(&object, ".text") == NULL ||
        obj_test_find_section(&object, ".text")->contents.size != 46u ||
        object.section_count != 5u || object.symbol_count != 4u || object.relocation_count != 0u) {
        (void)fprintf(stderr,
                      "state-memory metrics differ: object=%u text=%u sections=%u "
                      "symbols=%u relocations=%u\n",
                      (unsigned int)second_bytes.size,
                      (unsigned int)(obj_test_find_section(&object, ".text") == NULL
                                         ? 0u
                                         : obj_test_find_section(&object, ".text")->contents.size),
                      (unsigned int)object.section_count, (unsigned int)object.symbol_count,
                      (unsigned int)object.relocation_count);
        goto cleanup;
    }

    (void)memcpy(assemblies, unit.assemblies, sizeof(assemblies));
    (void)memcpy(operands, unit.assembly_operands, sizeof(operands));
    mutant = unit;
    mutant.assemblies = assemblies;
    mutant.assembly_operands = operands;

    assemblies[0].template_text = ctool_string("fnstsw %0 ");
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "state-memory trailing template input") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    assemblies[0] = unit.assemblies[0];

    operands[0].constraint = ctool_string("=r");
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "state-memory forged register output") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "state-memory assembly recovery")) {
        goto cleanup;
    }
    if (ctool_buffer_view(failure).size != first_bytes.size ||
        memcmp(ctool_buffer_view(failure).data, first_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "state-memory assembly recovery object differs\n");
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
        (void)puts("state-memory-assembly: ok");
        return 0;
    }
    return 1;
}
