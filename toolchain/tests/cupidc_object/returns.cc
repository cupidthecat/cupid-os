/**
 * @file returns.cc
 * @brief Check register spills and execution across a second return.
 *
 * Model the second return to check that live values survive a nonlocal jump.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "symbolic.h"

static int validate_returns_twice_call_object(const ctool_elf32_object_t *object) {
    static const ctool_u8 direct_tail[] = {0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu,
                                           0x83u, 0xc4u, 0x08u, 0x50u};
    static const ctool_u8 assignment_spill[] = {
        0x8bu, 0x44u, 0x24u, 0x04u, 0x89u, 0x85u, 0xf8u, 0xffu, 0xffu, 0xffu, 0x59u,
        0x83u, 0xecu, 0x08u, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u,
        0x0cu, 0x8bu, 0x8du, 0xf8u, 0xffu, 0xffu, 0xffu, 0x89u, 0x0cu, 0x24u, 0x50u};
    static const ctool_u8 addition_spill[] = {
        0x8bu, 0x44u, 0x24u, 0x04u, 0x89u, 0x85u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x59u,
        0x83u, 0xecu, 0x0cu, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u,
        0x10u, 0x8bu, 0x8du, 0xfcu, 0xffu, 0xffu, 0xffu, 0x89u, 0x0cu, 0x24u, 0x50u};
    static const ctool_u8 first_call_spill[] = {
        0x8bu, 0x44u, 0x24u, 0x04u, 0x89u, 0x85u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x59u,
        0x83u, 0xecu, 0x08u, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u,
        0x0cu, 0x8bu, 0x8du, 0xfcu, 0xffu, 0xffu, 0xffu, 0x89u, 0x0cu, 0x24u, 0x50u};
    static const ctool_u8 second_call_spill[] = {
        0x8bu, 0x44u, 0x24u, 0x04u, 0x89u, 0x85u, 0xf8u, 0xffu, 0xffu, 0xffu, 0x59u,
        0x83u, 0xecu, 0x08u, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u,
        0x0cu, 0x8bu, 0x8du, 0xf8u, 0xffu, 0xffu, 0xffu, 0x89u, 0x0cu, 0x24u, 0x50u};
    static const ctool_u32 relocation_offsets[] = {16u, 60u, 124u, 199u, 252u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *restart = obj_test_find_symbol(object, "restart");
    const ctool_elf32_symbol_t *direct = obj_test_find_symbol(object, "direct_restart");
    const ctool_elf32_symbol_t *assignment = obj_test_find_symbol(object, "assign_restart");
    const ctool_elf32_symbol_t *addition = obj_test_find_symbol(object, "add_restart");
    const ctool_elf32_symbol_t *twice = obj_test_find_symbol(object, "two_restarts");
    ctool_u32 index;
    ctool_u32 fingerprint =
        text == (const ctool_elf32_section_t *)0 ? 0u : structure_text_fingerprint(text->contents);
    if (text == (const ctool_elf32_section_t *)0 || rel_text == (const ctool_elf32_section_t *)0 ||
        text->contents.data == (const ctool_u8 *)0 || text->contents.size != 277u ||
        fingerprint != 0x3a1bab31u || text->relocation_first != 0u ||
        text->relocation_count != 5u || object->symbol_count != 6u ||
        object->relocation_count != 5u ||
        object->relocations == (const ctool_elf32_relocation_t *)0 ||
        !obj_test_symbol_matches(restart, 1u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(direct, 2u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u, 27u) ||
        !obj_test_symbol_matches(assignment, 3u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, 27u, 61u) ||
        !obj_test_symbol_matches(addition, 4u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 88u, 61u) ||
        !obj_test_symbol_matches(twice, 5u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 149u, 128u)) {
        (void)fprintf(stderr,
                      "returns_twice call inventory differs: text=%u fingerprint=%08x "
                      "symbols=%u relocations=%u\n",
                      text == (const ctool_elf32_section_t *)0 ? 0u
                                                               : (unsigned int)text->contents.size,
                      (unsigned int)fingerprint, (unsigned int)object->symbol_count,
                      (unsigned int)object->relocation_count);
        if (direct != (const ctool_elf32_symbol_t *)0) {
            (void)fprintf(stderr, "  direct_restart value=%u size=%u\n",
                          (unsigned int)direct->value, (unsigned int)direct->size);
        }
        if (assignment != (const ctool_elf32_symbol_t *)0) {
            (void)fprintf(stderr, "  assign_restart value=%u size=%u\n",
                          (unsigned int)assignment->value, (unsigned int)assignment->size);
        }
        if (addition != (const ctool_elf32_symbol_t *)0) {
            (void)fprintf(stderr, "  add_restart value=%u size=%u\n", (unsigned int)addition->value,
                          (unsigned int)addition->size);
        }
        if (twice != (const ctool_elf32_symbol_t *)0) {
            (void)fprintf(stderr, "  two_restarts value=%u size=%u\n", (unsigned int)twice->value,
                          (unsigned int)twice->size);
        }
        for (index = 0u; index < object->relocation_count; index++) {
            (void)fprintf(stderr, "  relocation %u offset=%u\n", (unsigned int)index,
                          (unsigned int)object->relocations[index].offset);
        }
        return 0;
    }
    for (index = 0u;
         index < (ctool_u32)(sizeof(relocation_offsets) / sizeof(relocation_offsets[0])); index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        if (relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->entry_index != index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->offset != relocation_offsets[index] ||
            relocation->symbol_file_index != restart->file_index ||
            relocation->type != CTOOL_ELF32_R_386_PC32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != -4) {
            (void)fprintf(stderr, "returns_twice relocation %u differs\n", (unsigned int)index);
            return 0;
        }
    }
    if (!obj_test_symbol_bytes_contain(text, direct, direct_tail, (ctool_u32)sizeof(direct_tail)) ||
        !obj_test_symbol_bytes_contain(text, assignment, assignment_spill,
                                       (ctool_u32)sizeof(assignment_spill)) ||
        !obj_test_symbol_bytes_contain(text, addition, addition_spill,
                                       (ctool_u32)sizeof(addition_spill)) ||
        !obj_test_symbol_bytes_contain(text, twice, first_call_spill,
                                       (ctool_u32)sizeof(first_call_spill)) ||
        !obj_test_symbol_bytes_contain(text, twice, second_call_spill,
                                       (ctool_u32)sizeof(second_call_spill))) {
        (void)fprintf(stderr, "returns_twice spill or restore sequence differs\n");
        if (twice != (const ctool_elf32_symbol_t *)0 && twice->value <= text->contents.size &&
            twice->size <= text->contents.size - twice->value) {
            for (index = 0u; index < twice->size; index++) {
                (void)fprintf(stderr, "%02x%s",
                              (unsigned int)text->contents.data[twice->value + index],
                              (index + 1u) % 16u == 0u || index + 1u == twice->size ? "\n" : " ");
            }
        }
        return 0;
    }
    return 1;
}

static int returns_twice_frame_memory_operand(const ctool_x86_operand_t *operand) {
    return operand != (const ctool_x86_operand_t *)0 && operand->kind == CTOOL_X86_OPERAND_MEMORY &&
                   operand->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                   operand->as.memory.base.index == NARROW_ORACLE_EBP &&
                   operand->as.memory.index.class_id == CTOOL_X86_REG_NONE
               ? 1
               : 0;
}

static int validate_returns_twice_spill_function(ctool_job_t *job,
                                                 const ctool_elf32_section_t *text,
                                                 const ctool_elf32_symbol_t *function,
                                                 ctool_u32 expected_calls,
                                                 ctool_u32 expected_spills, const char *context) {
    ctool_i32 store_offsets[64];
    ctool_u32 cursor = 0u;
    ctool_u32 calls = 0u;
    ctool_u32 stores = 0u;
    ctool_u32 restores = 0u;
    if (job == (ctool_job_t *)0 || text == (const ctool_elf32_section_t *)0 ||
        function == (const ctool_elf32_symbol_t *)0 || context == (const char *)0 ||
        function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        function->section_file_index != text->file_index || function->value > text->contents.size ||
        function->size > text->contents.size - function->value) {
        return 0;
    }
    while (cursor < function->size) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + function->value + cursor, function->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "%s: instruction decode failed at %u\n", context,
                          (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_CALL) {
            calls++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
                   returns_twice_frame_memory_operand(&instruction->operands[0]) != 0 &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[1].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                   instruction->operands[1].as.reg.index == NARROW_ORACLE_EAX) {
            const ctool_x86_memory_t *memory = &instruction->operands[0].as.memory;
            if (memory->displacement.kind != CTOOL_X86_VALUE_CONSTANT ||
                memory->displacement.addend != 0 ||
                stores >= (ctool_u32)(sizeof(store_offsets) / sizeof(store_offsets[0]))) {
                (void)fprintf(stderr, "%s: frame-store inventory overflow\n", context);
                return 0;
            }
            store_offsets[stores] = (ctool_i32)memory->displacement.bits;
            stores++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                   instruction->operands[0].as.reg.index == NARROW_ORACLE_ECX &&
                   returns_twice_frame_memory_operand(&instruction->operands[1]) != 0) {
            const ctool_x86_memory_t *memory = &instruction->operands[1].as.memory;
            ctool_i32 restore_offset;
            ctool_u32 store_index;
            ctool_bool matched = CTOOL_FALSE;
            if (memory->displacement.kind != CTOOL_X86_VALUE_CONSTANT ||
                memory->displacement.addend != 0) {
                (void)fprintf(stderr, "%s: frame restore is not local\n", context);
                return 0;
            }
            restore_offset = (ctool_i32)memory->displacement.bits;
            for (store_index = 0u; store_index < stores; store_index++) {
                if (store_offsets[store_index] == restore_offset) {
                    matched = CTOOL_TRUE;
                    break;
                }
            }
            if (matched == CTOOL_FALSE) {
                (void)fprintf(stderr, "%s: frame restore has no matching store\n", context);
                return 0;
            }
            restores++;
        }
        cursor += decoded.consumed;
    }
    if (calls != expected_calls || restores != expected_spills) {
        (void)fprintf(stderr,
                      "%s: call/spill inventory differs: calls=%u "
                      "stores=%u restores=%u\n",
                      context, (unsigned int)calls, (unsigned int)stores, (unsigned int)restores);
        return 0;
    }
    return 1;
}

static int validate_returns_twice_propagation_object(ctool_job_t *job,
                                                     const ctool_elf32_object_t *object) {
    static const char *const names[] = {"call_late_restart", "call_block_restart",
                                        "call_defined_restart"};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 index;
    if (text == (const ctool_elf32_section_t *)0 || text->contents.data == (const ctool_u8 *)0) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(names) / sizeof(names[0])); index++) {
        if (!validate_returns_twice_spill_function(
                job, text, obj_test_find_symbol(object, names[index]), 1u, 1u, names[index])) {
            return 0;
        }
    }
    return 1;
}

static int validate_returns_twice_shape_object(ctool_job_t *job,
                                               const ctool_elf32_object_t *object) {
    static const ctool_u8 zero_argument_sequence[] = {
        0x8bu, 0x04u, 0x24u, 0x89u, 0x85u, 0xfcu, 0xffu, 0xffu, 0xffu, 0xe8u, 0xfcu, 0xffu,
        0xffu, 0xffu, 0x8bu, 0x8du, 0xfcu, 0xffu, 0xffu, 0xffu, 0x89u, 0x0cu, 0x24u, 0x50u};
    static const ctool_u8 many_argument_sequence[] = {
        0x8bu, 0x44u, 0x24u, 0x0cu, 0x89u, 0x85u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x8bu, 0x4cu,
        0x24u, 0x08u, 0x8bu, 0x14u, 0x24u, 0x89u, 0x54u, 0x24u, 0x08u, 0x89u, 0x0cu, 0x24u,
        0x83u, 0xecu, 0x04u, 0x8bu, 0x4cu, 0x24u, 0x04u, 0x89u, 0x0cu, 0x24u, 0x8bu, 0x4cu,
        0x24u, 0x08u, 0x89u, 0x4cu, 0x24u, 0x04u, 0x8bu, 0x4cu, 0x24u, 0x0cu, 0x89u, 0x4cu,
        0x24u, 0x08u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x10u, 0x8bu, 0x8du,
        0xfcu, 0xffu, 0xffu, 0xffu, 0x89u, 0x0cu, 0x24u, 0x50u};
    static const ctool_u8 void_sequence[] = {
        0x8bu, 0x44u, 0x24u, 0x04u, 0x89u, 0x85u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x59u, 0x83u, 0xecu,
        0x0cu, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x10u, 0x8bu, 0x8du, 0xfcu,
        0xffu, 0xffu, 0xffu, 0x89u, 0x0cu, 0x24u, 0x68u, 0x01u, 0x00u, 0x00u, 0x00u};
    static const ctool_u8 wide_sequence[] = {
        0x8bu, 0x44u, 0x24u, 0x04u, 0x89u, 0x85u, 0xe4u, 0xffu, 0xffu, 0xffu, 0x59u, 0x83u,
        0xecu, 0x04u, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x08u, 0x8bu,
        0x8du, 0xe4u, 0xffu, 0xffu, 0xffu, 0x89u, 0x0cu, 0x24u, 0x89u, 0x85u, 0xf0u, 0xffu,
        0xffu, 0xffu, 0x89u, 0x95u, 0xf4u, 0xffu, 0xffu, 0xffu, 0x8du, 0x45u, 0xf0u, 0x50u};
    static const ctool_u8 double_sequence[] = {
        0x8bu, 0x44u, 0x24u, 0x04u, 0x89u, 0x85u, 0xe4u, 0xffu, 0xffu, 0xffu, 0x59u, 0x83u, 0xecu,
        0x04u, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x08u, 0x8bu, 0x8du, 0xe4u,
        0xffu, 0xffu, 0xffu, 0x89u, 0x0cu, 0x24u, 0xddu, 0x5du, 0xf0u, 0x8du, 0x45u, 0xf0u, 0x50u};
    static const char *const spill_names[] = {"zero_argument_restart", "many_argument_restart",
                                              "void_restart", "wide_restart", "double_restart"};
    static const ctool_u8 *const sequences[] = {zero_argument_sequence, many_argument_sequence,
                                                void_sequence, wide_sequence, double_sequence};
    static const ctool_u32 sequence_sizes[] = {
        (ctool_u32)sizeof(zero_argument_sequence), (ctool_u32)sizeof(many_argument_sequence),
        (ctool_u32)sizeof(void_sequence), (ctool_u32)sizeof(wide_sequence),
        (ctool_u32)sizeof(double_sequence)};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *repeated;
    const ctool_elf32_symbol_t *scaled;
    ctool_u32 index;
    if (text == (const ctool_elf32_section_t *)0 || text->contents.data == (const ctool_u8 *)0) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(spill_names) / sizeof(spill_names[0])); index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, spill_names[index]);
        if (!validate_returns_twice_spill_function(job, text, symbol, 1u, 1u, spill_names[index]) ||
            !obj_test_symbol_bytes_contain(text, symbol, sequences[index], sequence_sizes[index])) {
            (void)fprintf(stderr, "%s: exact call choreography differs\n", spill_names[index]);
            return 0;
        }
    }
    repeated = obj_test_find_symbol(object, "repeated_without_live_operands");
    scaled = obj_test_find_symbol(object, "scaled_branch_restarts");
    return validate_returns_twice_spill_function(job, text, repeated, 1u, 0u,
                                                 "repeated_without_live_operands") &&
                   validate_returns_twice_spill_function(job, text, scaled, 64u, 64u,
                                                         "scaled_branch_restarts")
               ? 1
               : 0;
}

static int execute_returns_twice_second_return(ctool_job_t *job, const ctool_elf32_section_t *text,
                                               const ctool_elf32_symbol_t *function,
                                               ctool_u32 transfer_value,
                                               ctool_u32 expected_result) {
    static const ctool_u32 env_address = 32u;
    static const ctool_u32 left_value = 0x11223344u;
    static const ctool_u32 return_sentinel = 0x13579bdfu;
    static const ctool_u32 ebp_sentinel = 64u;
    static const ctool_u32 ebx_sentinel = 0xc3d2e1f0u;
    static const ctool_u32 esi_sentinel = 0x4b5a6978u;
    static const ctool_u32 edi_sentinel = 0x8796a5b4u;
    narrow_oracle_machine_t machine;
    ctool_u32 cursor = 0u;
    ctool_u32 continuation = 0u;
    ctool_u32 checkpoint_esp = 0u;
    ctool_u32 checkpoint_ebp = 0u;
    ctool_u32 checkpoint_ebx = 0u;
    ctool_u32 checkpoint_esi = 0u;
    ctool_u32 checkpoint_edi = 0u;
    ctool_u32 calls = 0u;
    ctool_u32 steps = 0u;
    ctool_u32 observed;
    ctool_bool zero_flag = CTOOL_FALSE;
    ctool_bool carry_flag = CTOOL_FALSE;
    ctool_bool sign_flag = CTOOL_FALSE;
    ctool_bool overflow_flag = CTOOL_FALSE;
    ctool_bool returned = CTOOL_FALSE;
    if (job == (ctool_job_t *)0 || text == (const ctool_elf32_section_t *)0 ||
        function == (const ctool_elf32_symbol_t *)0 ||
        function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        function->section_file_index != text->file_index || function->value > text->contents.size ||
        function->size > text->contents.size - function->value) {
        return 0;
    }
    (void)memset(&machine, 0, sizeof(machine));
    machine.registers[NARROW_ORACLE_ESP] = WIDE_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = ebp_sentinel;
    machine.registers[NARROW_ORACLE_EBX] = ebx_sentinel;
    machine.registers[NARROW_ORACLE_ESI] = esi_sentinel;
    machine.registers[NARROW_ORACLE_EDI] = edi_sentinel;
    if (!narrow_oracle_write_memory(&machine, WIDE_ORACLE_INITIAL_ESP, 32u, return_sentinel) ||
        !narrow_oracle_write_memory(&machine, WIDE_ORACLE_INITIAL_ESP + 4u, 32u, env_address) ||
        !narrow_oracle_write_memory(&machine, WIDE_ORACLE_INITIAL_ESP + 8u, 32u, left_value)) {
        return 0;
    }
    while (cursor < function->size && returned == CTOOL_FALSE && steps < 1024u) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + function->value + cursor, function->size - cursor);
        ctool_u32 next_cursor;
        ctool_u32 target;
        ctool_bool handled = CTOOL_FALSE;
        ctool_bool leaf_return = CTOOL_FALSE;
        ctool_status_t status;
        steps++;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            return 0;
        }
        instruction = &decoded.instruction;
        next_cursor = cursor + decoded.consumed;
        if (instruction->mnemonic == CTOOL_X86_MN_CALL) {
            ctool_u32 stack_pointer = machine.registers[NARROW_ORACLE_ESP];
            ctool_u32 env_argument;
            if (instruction->operand_count != 1u ||
                instruction->operands[0].kind != CTOOL_X86_OPERAND_RELATIVE ||
                (stack_pointer & 15u) != 0u ||
                !narrow_oracle_read_memory(&machine, stack_pointer, 32u, &env_argument) ||
                env_argument != env_address) {
                return 0;
            }
            if (calls == 0u) {
                continuation = next_cursor;
                checkpoint_esp = stack_pointer;
                checkpoint_ebp = machine.registers[NARROW_ORACLE_EBP];
                checkpoint_ebx = machine.registers[NARROW_ORACLE_EBX];
                checkpoint_esi = machine.registers[NARROW_ORACLE_ESI];
                checkpoint_edi = machine.registers[NARROW_ORACLE_EDI];
                machine.registers[NARROW_ORACLE_EAX] = 0u;
                machine.registers[NARROW_ORACLE_ECX] = 0xdeadbeefu;
                machine.registers[NARROW_ORACLE_EDX] = 0xcafebabeu;
                cursor = next_cursor;
            } else if (calls == 1u) {
                ctool_u32 value_argument;
                if (!narrow_oracle_read_memory(&machine, stack_pointer + 4u, 32u,
                                               &value_argument) ||
                    value_argument != transfer_value || continuation == 0u ||
                    checkpoint_esp == 0u) {
                    return 0;
                }
                machine.registers[NARROW_ORACLE_ESP] = checkpoint_esp;
                machine.registers[NARROW_ORACLE_EBP] = checkpoint_ebp;
                machine.registers[NARROW_ORACLE_EBX] = checkpoint_ebx;
                machine.registers[NARROW_ORACLE_ESI] = checkpoint_esi;
                machine.registers[NARROW_ORACLE_EDI] = checkpoint_edi;
                machine.registers[NARROW_ORACLE_EAX] = transfer_value == 0u ? 1u : transfer_value;
                machine.registers[NARROW_ORACLE_ECX] = 0xa5a5a5a5u;
                machine.registers[NARROW_ORACLE_EDX] = 0x5a5a5a5au;
                cursor = continuation;
            } else {
                return 0;
            }
            calls++;
            continue;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_JMP || instruction->mnemonic == CTOOL_X86_MN_JE ||
            instruction->mnemonic == CTOOL_X86_MN_JNE) {
            if (!call_alignment_branch_target(&decoded, cursor, function->size, &target)) {
                return 0;
            }
            cursor =
                instruction->mnemonic == CTOOL_X86_MN_JMP ||
                        (instruction->mnemonic == CTOOL_X86_MN_JE && zero_flag == CTOOL_TRUE) ||
                        (instruction->mnemonic == CTOOL_X86_MN_JNE && zero_flag == CTOOL_FALSE)
                    ? target
                    : next_cursor;
            continue;
        }
        if (!wide_oracle_add_subtract_step(&machine, instruction, &carry_flag, &handled) ||
            (handled == CTOOL_FALSE &&
             !wide_oracle_flag_step(&machine, instruction, &zero_flag, &carry_flag, &sign_flag,
                                    &overflow_flag, &handled)) ||
            (handled == CTOOL_FALSE && !narrow_oracle_step(&machine, instruction, &leaf_return))) {
            (void)fprintf(stderr, "returns_twice execution stopped at %u on %s\n",
                          (unsigned int)cursor,
                          ctool_x86_mnemonic_name(instruction->mnemonic).data);
            return 0;
        }
        if (leaf_return == CTOOL_TRUE) {
            returned = CTOOL_TRUE;
        }
        cursor = next_cursor;
    }
    if (returned == CTOOL_FALSE || cursor != function->size || calls != 2u || steps >= 1024u ||
        machine.registers[NARROW_ORACLE_EAX] != expected_result ||
        machine.registers[NARROW_ORACLE_ESP] != WIDE_ORACLE_INITIAL_ESP ||
        machine.registers[NARROW_ORACLE_EBP] != ebp_sentinel ||
        machine.registers[NARROW_ORACLE_EBX] != ebx_sentinel ||
        machine.registers[NARROW_ORACLE_ESI] != esi_sentinel ||
        machine.registers[NARROW_ORACLE_EDI] != edi_sentinel ||
        !narrow_oracle_read_memory(&machine, WIDE_ORACLE_INITIAL_ESP, 32u, &observed) ||
        observed != return_sentinel ||
        !narrow_oracle_read_memory(&machine, WIDE_ORACLE_INITIAL_ESP + 4u, 32u, &observed) ||
        observed != env_address ||
        !narrow_oracle_read_memory(&machine, WIDE_ORACLE_INITIAL_ESP + 8u, 32u, &observed) ||
        observed != left_value) {
        return 0;
    }
    return 1;
}

static int validate_returns_twice_execution_object(ctool_job_t *job,
                                                   const ctool_elf32_object_t *object) {
    static const ctool_u32 left_value = 0x11223344u;
    static const ctool_u32 relative_offsets[] = {45u, 132u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *restart = obj_test_find_symbol(object, "runtime_restart");
    const ctool_elf32_symbol_t *resume = obj_test_find_symbol(object, "runtime_resume");
    const ctool_elf32_symbol_t *functions[2];
    ctool_u32 function_index;
    functions[0] = obj_test_find_symbol(object, "resume_zero");
    functions[1] = obj_test_find_symbol(object, "resume_seven");
    if (text == (const ctool_elf32_section_t *)0 || rel_text == (const ctool_elf32_section_t *)0 ||
        text->contents.data == (const ctool_u8 *)0 ||
        object->relocations == (const ctool_elf32_relocation_t *)0 ||
        object->relocation_count != 4u || text->relocation_first != 0u ||
        text->relocation_count != 4u || restart == (const ctool_elf32_symbol_t *)0 ||
        restart->binding != CTOOL_ELF32_BIND_GLOBAL ||
        restart->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        restart->placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        resume == (const ctool_elf32_symbol_t *)0 || resume->binding != CTOOL_ELF32_BIND_GLOBAL ||
        resume->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        resume->placement != CTOOL_ELF32_SYMBOL_UNDEFINED) {
        return 0;
    }
    for (function_index = 0u; function_index < 2u; function_index++) {
        ctool_u32 call_index;
        const ctool_elf32_symbol_t *function = functions[function_index];
        if (function == (const ctool_elf32_symbol_t *)0 ||
            function->binding != CTOOL_ELF32_BIND_GLOBAL ||
            function->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            function->section_file_index != text->file_index ||
            function->size < relative_offsets[1] + 4u) {
            return 0;
        }
        for (call_index = 0u; call_index < 2u; call_index++) {
            ctool_u32 relocation_index = function_index * 2u + call_index;
            const ctool_elf32_relocation_t *relocation = &object->relocations[relocation_index];
            const ctool_elf32_symbol_t *target = call_index == 0u ? restart : resume;
            if (relocation->relocation_section_file_index != rel_text->file_index ||
                relocation->entry_index != relocation_index ||
                relocation->target_section_file_index != text->file_index ||
                relocation->offset != function->value + relative_offsets[call_index] ||
                relocation->symbol_file_index != target->file_index ||
                relocation->type != CTOOL_ELF32_R_386_PC32 ||
                relocation->addend_known != CTOOL_TRUE || relocation->addend != -4) {
                (void)fprintf(stderr, "returns_twice execution relocation %u differs\n",
                              (unsigned int)relocation_index);
                return 0;
            }
        }
    }
    return execute_returns_twice_second_return(
               job, text, obj_test_find_symbol(object, "resume_zero"), 0u, left_value + 1u) &&
                   execute_returns_twice_second_return(
                       job, text, obj_test_find_symbol(object, "resume_seven"), 7u, left_value + 7u)
               ? 1
               : 0;
}

int run_returns_twice_call_object(const char *host_root) {
    static const char source[] = "extern int restart(unsigned int env[6]) "
                                 "__attribute__((returns_twice));\n"
                                 "int direct_restart(unsigned int env[6]) {\n"
                                 "  return restart(env);\n"
                                 "}\n"
                                 "int assign_restart(unsigned int env[6]) {\n"
                                 "  int result = restart(env);\n"
                                 "  return result;\n"
                                 "}\n"
                                 "int add_restart(unsigned int env[6], int left) {\n"
                                 "  return left + restart(env);\n"
                                 "}\n"
                                 "int two_restarts(unsigned int first[6], unsigned int second[6], "
                                 "int use_first) {\n"
                                 "  if (use_first) return 1 + restart(first);\n"
                                 "  return 2 + restart(second);\n"
                                 "}\n";
    static const char propagation_source[] =
        "extern int late_restart(unsigned int env[6]);\n"
        "int call_late_restart(unsigned int env[6], int left) {\n"
        "  return left + late_restart(env);\n"
        "}\n"
        "extern int late_restart(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "extern int block_restart(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "int call_block_restart(unsigned int env[6], int left) {\n"
        "  extern int block_restart(unsigned int env[6]);\n"
        "  return left + block_restart(env);\n"
        "}\n"
        "int defined_restart(unsigned int env[6]) "
        "__attribute__((returns_twice)) { return (int)env[0]; }\n"
        "int call_defined_restart(unsigned int env[6], int left) {\n"
        "  return left + defined_restart(env);\n"
        "}\n";
    static const char shape_source[] =
        "extern int restart_zero(void) __attribute__((returns_twice));\n"
        "extern int restart_many(unsigned int env[6], int first, int second) "
        "__attribute__((returns_twice));\n"
        "extern void restart_void(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "extern long long restart_wide(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "extern double restart_double(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "int zero_argument_restart(int left) {\n"
        "  return left + restart_zero();\n"
        "}\n"
        "int many_argument_restart(unsigned int env[6], int left) {\n"
        "  return left + restart_many(env, 3, 4);\n"
        "}\n"
        "int void_restart(unsigned int env[6], int left) {\n"
        "  return left + (restart_void(env), 1);\n"
        "}\n"
        "long long wide_restart(unsigned int env[6], long long left) {\n"
        "  return left + restart_wide(env);\n"
        "}\n"
        "double double_restart(unsigned int env[6], double left) {\n"
        "  return left + restart_double(env);\n"
        "}\n"
        "int repeated_without_live_operands(unsigned int env[6], int count) {\n"
        "  while (count > 0) { restart_void(env); count--; }\n"
        "  return count;\n"
        "}\n"
        "extern int restart_scale(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "#define SCALE_CASE(value) "
        "case value: result = restart_scale(env); break;\n"
        "int scaled_branch_restarts(unsigned int env[6], int selector) {\n"
        "  int result = selector;\n"
        "  switch (selector) {\n"
        "    SCALE_CASE(0)\n"
        "    SCALE_CASE(1)\n"
        "    SCALE_CASE(2)\n"
        "    SCALE_CASE(3)\n"
        "    SCALE_CASE(4)\n"
        "    SCALE_CASE(5)\n"
        "    SCALE_CASE(6)\n"
        "    SCALE_CASE(7)\n"
        "    SCALE_CASE(8)\n"
        "    SCALE_CASE(9)\n"
        "    SCALE_CASE(10)\n"
        "    SCALE_CASE(11)\n"
        "    SCALE_CASE(12)\n"
        "    SCALE_CASE(13)\n"
        "    SCALE_CASE(14)\n"
        "    SCALE_CASE(15)\n"
        "    SCALE_CASE(16)\n"
        "    SCALE_CASE(17)\n"
        "    SCALE_CASE(18)\n"
        "    SCALE_CASE(19)\n"
        "    SCALE_CASE(20)\n"
        "    SCALE_CASE(21)\n"
        "    SCALE_CASE(22)\n"
        "    SCALE_CASE(23)\n"
        "    SCALE_CASE(24)\n"
        "    SCALE_CASE(25)\n"
        "    SCALE_CASE(26)\n"
        "    SCALE_CASE(27)\n"
        "    SCALE_CASE(28)\n"
        "    SCALE_CASE(29)\n"
        "    SCALE_CASE(30)\n"
        "    SCALE_CASE(31)\n"
        "    SCALE_CASE(32)\n"
        "    SCALE_CASE(33)\n"
        "    SCALE_CASE(34)\n"
        "    SCALE_CASE(35)\n"
        "    SCALE_CASE(36)\n"
        "    SCALE_CASE(37)\n"
        "    SCALE_CASE(38)\n"
        "    SCALE_CASE(39)\n"
        "    SCALE_CASE(40)\n"
        "    SCALE_CASE(41)\n"
        "    SCALE_CASE(42)\n"
        "    SCALE_CASE(43)\n"
        "    SCALE_CASE(44)\n"
        "    SCALE_CASE(45)\n"
        "    SCALE_CASE(46)\n"
        "    SCALE_CASE(47)\n"
        "    SCALE_CASE(48)\n"
        "    SCALE_CASE(49)\n"
        "    SCALE_CASE(50)\n"
        "    SCALE_CASE(51)\n"
        "    SCALE_CASE(52)\n"
        "    SCALE_CASE(53)\n"
        "    SCALE_CASE(54)\n"
        "    SCALE_CASE(55)\n"
        "    SCALE_CASE(56)\n"
        "    SCALE_CASE(57)\n"
        "    SCALE_CASE(58)\n"
        "    SCALE_CASE(59)\n"
        "    SCALE_CASE(60)\n"
        "    SCALE_CASE(61)\n"
        "    SCALE_CASE(62)\n"
        "    SCALE_CASE(63)\n"
        "    default: break;\n"
        "  }\n"
        "  return result;\n"
        "}\n"
        "#undef SCALE_CASE\n";
    static const char cyclic_source[] = "extern int restart(unsigned int env[6]) "
                                        "__attribute__((returns_twice));\n"
                                        "int cyclic_restart(unsigned int env[6], int *result) {\n"
                                        "  do { *result = restart(env); } while (*result);\n"
                                        "  return *result;\n"
                                        "}\n";
    static const char checkpoint_reentry_source[] =
        "extern int restart(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "int sequential_restarts(unsigned int first[6], "
        "unsigned int second[6]) {\n"
        "  return (1 + restart(first)) + (2 + restart(second));\n"
        "}\n";
    static const char automatic_pointer_source[] =
        "extern int restart(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "int indirect_restart(unsigned int env[6], int left) {\n"
        "  int (*saved)(unsigned int env[6]) = restart;\n"
        "  return left + saved(env);\n"
        "}\n";
    static const char static_pointer_source[] =
        "extern int restart(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "static int (*saved_restart)(unsigned int env[6]) = restart;\n"
        "int static_indirect_restart(unsigned int env[6]) {\n"
        "  return saved_restart(env);\n"
        "}\n";
    static const char late_static_pointer_source[] =
        "extern int late_restart(unsigned int env[6]);\n"
        "static int (*saved_late_restart)(unsigned int env[6]) = "
        "late_restart;\n"
        "extern int late_restart(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "int static_late_indirect_restart(unsigned int env[6]) {\n"
        "  return saved_late_restart(env);\n"
        "}\n";
    static const char execution_source[] =
        "extern int runtime_restart(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "extern void runtime_resume(unsigned int env[6], int value) "
        "__attribute__((noreturn));\n"
        "int resume_zero(unsigned int env[6], int left) {\n"
        "  int result = left + runtime_restart(env);\n"
        "  if (result == left) runtime_resume(env, 0);\n"
        "  return result;\n"
        "}\n"
        "int resume_seven(unsigned int env[6], int left) {\n"
        "  int result = left + runtime_restart(env);\n"
        "  if (result == left) runtime_resume(env, 7);\n"
        "  return result;\n"
        "}\n";
    static const char aggregate_argument_source[] =
        "typedef struct { unsigned int first; unsigned int second; } pair_t;\n"
        "extern int restart_pair(pair_t value) "
        "__attribute__((returns_twice));\n"
        "int bad_restart(pair_t value) { return restart_pair(value); }\n";
    static const char aggregate_result_source[] =
        "typedef struct { unsigned int first; unsigned int second; } pair_t;\n"
        "extern pair_t restart_result(unsigned int env[6]) "
        "__attribute__((returns_twice));\n"
        "pair_t bad_restart_result(unsigned int env[6]) {\n"
        "  return restart_result(env);\n"
        "}\n";
    static const char wide_argument_source[] = "extern int restart_wide_argument(long long value) "
                                               "__attribute__((returns_twice));\n"
                                               "int bad_wide_argument(long long value) {\n"
                                               "  return restart_wide_argument(value);\n"
                                               "}\n";
    static const char double_argument_source[] = "extern int restart_double_argument(double value) "
                                                 "__attribute__((returns_twice));\n"
                                                 "int bad_double_argument(double value) {\n"
                                                 "  return restart_double_argument(value);\n"
                                                 "}\n";
    static const char unsupported_message[] =
        "returns_twice calls currently require four-byte cdecl arguments "
        "and a non-aggregate result";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *propagation = (ctool_buffer_t *)0;
    ctool_buffer_t *shapes = (ctool_buffer_t *)0;
    ctool_buffer_t *execution = (ctool_buffer_t *)0;
    ctool_buffer_t *failure = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t propagation_unit;
    ctool_c_translation_unit_t shape_unit;
    ctool_c_translation_unit_t execution_unit;
    ctool_c_translation_unit_t cyclic_unit;
    ctool_c_translation_unit_t checkpoint_reentry_unit;
    ctool_c_translation_unit_t automatic_pointer_unit;
    ctool_c_translation_unit_t static_pointer_unit;
    ctool_c_translation_unit_t late_static_pointer_unit;
    ctool_c_translation_unit_t aggregate_argument_unit;
    ctool_c_translation_unit_t aggregate_result_unit;
    ctool_c_translation_unit_t wide_argument_unit;
    ctool_c_translation_unit_t double_argument_unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&propagation_unit, 0, sizeof(propagation_unit));
    (void)memset(&shape_unit, 0, sizeof(shape_unit));
    (void)memset(&execution_unit, 0, sizeof(execution_unit));
    (void)memset(&cyclic_unit, 0, sizeof(cyclic_unit));
    (void)memset(&checkpoint_reentry_unit, 0, sizeof(checkpoint_reentry_unit));
    (void)memset(&automatic_pointer_unit, 0, sizeof(automatic_pointer_unit));
    (void)memset(&static_pointer_unit, 0, sizeof(static_pointer_unit));
    (void)memset(&late_static_pointer_unit, 0, sizeof(late_static_pointer_unit));
    (void)memset(&aggregate_argument_unit, 0, sizeof(aggregate_argument_unit));
    (void)memset(&aggregate_result_unit, 0, sizeof(aggregate_result_unit));
    (void)memset(&wide_argument_unit, 0, sizeof(wide_argument_unit));
    (void)memset(&double_argument_unit, 0, sizeof(double_argument_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/returns-twice-calls.c", source, CTOOL_TRUE, &unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-propagation.c", propagation_source,
                                    CTOOL_TRUE, &propagation_unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-shapes.c", shape_source, CTOOL_TRUE,
                                    &shape_unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-execution.c", execution_source, CTOOL_TRUE,
                                    &execution_unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-cyclic.c", cyclic_source, CTOOL_TRUE,
                                    &cyclic_unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-checkpoint-reentry.c",
                                    checkpoint_reentry_source, CTOOL_TRUE,
                                    &checkpoint_reentry_unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-automatic-pointer.c",
                                    automatic_pointer_source, CTOOL_TRUE,
                                    &automatic_pointer_unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-static-pointer.c", static_pointer_source,
                                    CTOOL_TRUE, &static_pointer_unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-late-static-pointer.c",
                                    late_static_pointer_source, CTOOL_TRUE,
                                    &late_static_pointer_unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-aggregate-argument.c",
                                    aggregate_argument_source, CTOOL_TRUE,
                                    &aggregate_argument_unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-aggregate-result.c",
                                    aggregate_result_source, CTOOL_TRUE, &aggregate_result_unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-wide-argument.c", wide_argument_source,
                                    CTOOL_TRUE, &wide_argument_unit) ||
        !obj_test_parse_source_mode(job, "/returns-twice-double-argument.c", double_argument_source,
                                    CTOOL_TRUE, &double_argument_unit) ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "returns_twice call setup failed\n");
        if (job != (ctool_job_t *)0) {
            (void)ctool_job_render_diagnostics(job);
        }
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &propagation);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &shapes);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &execution);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "returns_twice call buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first returns_twice call object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat returns_twice call object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "returns_twice call object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/returns-twice-calls.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read returns_twice call object") ||
        !validate_returns_twice_call_object(&object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (!obj_test_expect_object_success_preserves_unit(
            job, &propagation_unit, propagation,
            "returns_twice redeclaration propagation object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/returns-twice-propagation.o");
    object_source.contents = ctool_buffer_view(propagation);
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read returns_twice propagation object") ||
        !validate_returns_twice_propagation_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (!obj_test_expect_object_success_preserves_unit(job, &shape_unit, shapes,
                                                       "returns_twice call-shape object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/returns-twice-shapes.o");
    object_source.contents = ctool_buffer_view(shapes);
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read returns_twice call-shape object") ||
        !validate_returns_twice_shape_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (!obj_test_expect_object_success_preserves_unit(
            job, &execution_unit, execution, "returns_twice second-return execution object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/returns-twice-execution.o");
    object_source.contents = ctool_buffer_view(execution);
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read returns_twice execution object") ||
        !validate_returns_twice_execution_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &cyclic_unit, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "returns_twice calls with live expression operands must not be "
            "reachable again after a returns_twice checkpoint",
            "cyclic returns_twice call with live operands") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &checkpoint_reentry_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            "returns_twice calls with live expression operands must not be "
            "reachable again after a returns_twice checkpoint",
            "returns_twice call reentered by an earlier checkpoint") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &automatic_pointer_unit, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_ABI,
            "CupidC requires returns_twice functions to be called directly "
            "instead of converted to a function pointer",
            "automatic returns_twice function pointer") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &static_pointer_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_EMIT_DIAG_INITIALIZER,
            "CupidC requires returns_twice functions to be called directly "
            "instead of stored in a function pointer",
            "static returns_twice function pointer") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &late_static_pointer_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_EMIT_DIAG_INITIALIZER,
            "CupidC requires returns_twice functions to be called directly "
            "instead of stored in a function pointer",
            "static pointer before returns_twice redeclaration") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &aggregate_argument_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_EMIT_DIAG_UNSUPPORTED, unsupported_message,
            "returns_twice aggregate argument") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &aggregate_result_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_EMIT_DIAG_UNSUPPORTED, unsupported_message, "returns_twice aggregate result") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &wide_argument_unit, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
            unsupported_message, "returns_twice wide argument") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &double_argument_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_EMIT_DIAG_UNSUPPORTED, unsupported_message, "returns_twice double argument") ||
        !obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, (const char *)0,
                                                       "limited returns_twice call object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "returns_twice call recovery") ||
        ctool_buffer_view(failure).size != first_bytes.size ||
        memcmp(ctool_buffer_view(failure).data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    obj_test_dispose_unit_snapshot(&snapshot);
    if (limited != (ctool_buffer_t *)0) {
        ctool_buffer_close(limited);
    }
    if (failure != (ctool_buffer_t *)0) {
        ctool_buffer_close(failure);
    }
    if (execution != (ctool_buffer_t *)0) {
        ctool_buffer_close(execution);
    }
    if (shapes != (ctool_buffer_t *)0) {
        ctool_buffer_close(shapes);
    }
    if (propagation != (ctool_buffer_t *)0) {
        ctool_buffer_close(propagation);
    }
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
        (void)puts("returns-twice-calls: ok");
        return 0;
    }
    return 1;
}
