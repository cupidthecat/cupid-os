/**
 * @file execution.cc
 * @brief Execute decoded instructions against a small register and memory model.
 *
 * Arithmetic and floating tests share the same memory image and call stack.
 */

#include "contract.h"
#include "machine.h"
#include "symbolic.h"

typedef struct {
    ctool_u8 parent;
    ctool_u8 shift;
    ctool_u16 width_bits;
    ctool_u32 mask;
} narrow_oracle_register_lane_t;

int narrow_oracle_memory_range(ctool_u32 address, ctool_u32 width) {
    return address <= NARROW_ORACLE_MEMORY_SIZE && width <= NARROW_ORACLE_MEMORY_SIZE - address ? 1
                                                                                                : 0;
}

int narrow_oracle_read_memory(const narrow_oracle_machine_t *machine, ctool_u32 address,
                              ctool_u16 width_bits, ctool_u32 *value) {
    ctool_u32 width = (ctool_u32)width_bits / 8u;
    ctool_u32 result = 0u;
    ctool_u32 index;
    if (machine == NULL || value == NULL ||
        (width_bits != 8u && width_bits != 16u && width_bits != 32u) ||
        !narrow_oracle_memory_range(address, width)) {
        return 0;
    }
    for (index = 0u; index < width; index++) {
        result |= (ctool_u32)machine->memory[address + index] << (index * 8u);
    }
    *value = result;
    return 1;
}

int narrow_oracle_write_memory(narrow_oracle_machine_t *machine, ctool_u32 address,
                               ctool_u16 width_bits, ctool_u32 value) {
    ctool_u32 width = (ctool_u32)width_bits / 8u;
    ctool_u32 index;
    if (machine == NULL || (width_bits != 8u && width_bits != 16u && width_bits != 32u) ||
        !narrow_oracle_memory_range(address, width)) {
        return 0;
    }
    for (index = 0u; index < width; index++) {
        machine->memory[address + index] = (ctool_u8)(value >> (index * 8u));
    }
    return 1;
}

static int narrow_oracle_register_lane(ctool_x86_reg_t reg, narrow_oracle_register_lane_t *lane) {
    if (lane == NULL || reg.index >= 8u) {
        return 0;
    }
    lane->parent = reg.index;
    lane->shift = 0u;
    if (reg.class_id == CTOOL_X86_REG_GPR32) {
        lane->width_bits = 32u;
        lane->mask = 0xffffffffu;
        return 1;
    }
    if (reg.class_id == CTOOL_X86_REG_GPR16) {
        lane->width_bits = 16u;
        lane->mask = 0xffffu;
        return 1;
    }
    if (reg.class_id == CTOOL_X86_REG_GPR8) {
        lane->width_bits = 8u;
        lane->mask = 0xffu;
        if (reg.index >= 4u) {
            lane->parent = (ctool_u8)(reg.index - 4u);
            lane->shift = 8u;
        }
        return 1;
    }
    return 0;
}

static int narrow_oracle_read_register(const narrow_oracle_machine_t *machine, ctool_x86_reg_t reg,
                                       ctool_u32 *value) {
    narrow_oracle_register_lane_t lane;
    if (machine == NULL || value == NULL || !narrow_oracle_register_lane(reg, &lane)) {
        return 0;
    }
    *value = (machine->registers[lane.parent] >> lane.shift) & lane.mask;
    return 1;
}

static int narrow_oracle_write_register(narrow_oracle_machine_t *machine, ctool_x86_reg_t reg,
                                        ctool_u32 value) {
    narrow_oracle_register_lane_t lane;
    ctool_u32 shifted_mask;
    if (machine == NULL || !narrow_oracle_register_lane(reg, &lane)) {
        return 0;
    }
    shifted_mask = lane.mask << lane.shift;
    machine->registers[lane.parent] =
        (machine->registers[lane.parent] & ~shifted_mask) | ((value & lane.mask) << lane.shift);
    return 1;
}

int narrow_oracle_memory_address(const narrow_oracle_machine_t *machine,
                                 const ctool_x86_memory_t *memory, ctool_u32 *address) {
    ctool_u32 result;
    ctool_u32 register_value;
    if (machine == NULL || memory == NULL || address == NULL || memory->address_bits != 32u ||
        memory->segment.class_id != CTOOL_X86_REG_NONE ||
        memory->displacement.kind != CTOOL_X86_VALUE_CONSTANT) {
        return 0;
    }
    result = memory->displacement.bits + (ctool_u32)memory->displacement.addend;
    if (memory->base.class_id != CTOOL_X86_REG_NONE) {
        if (memory->base.class_id != CTOOL_X86_REG_GPR32 ||
            !narrow_oracle_read_register(machine, memory->base, &register_value)) {
            return 0;
        }
        result += register_value;
    }
    if (memory->index.class_id != CTOOL_X86_REG_NONE) {
        if (memory->index.class_id != CTOOL_X86_REG_GPR32 ||
            !narrow_oracle_read_register(machine, memory->index, &register_value) ||
            (memory->scale != 1u && memory->scale != 2u && memory->scale != 4u &&
             memory->scale != 8u)) {
            return 0;
        }
        result += register_value * (ctool_u32)memory->scale;
    }
    *address = result;
    return 1;
}

static ctool_u16 narrow_oracle_operand_width(const ctool_x86_operand_t *operand) {
    if (operand == NULL) {
        return 0u;
    }
    if (operand->kind == CTOOL_X86_OPERAND_REGISTER) {
        narrow_oracle_register_lane_t lane;
        return narrow_oracle_register_lane(operand->as.reg, &lane) ? lane.width_bits : 0u;
    }
    return operand->width_bits;
}

int narrow_oracle_read_operand(const narrow_oracle_machine_t *machine,
                               const ctool_x86_operand_t *operand, ctool_u32 *value) {
    ctool_u32 address;
    if (machine == NULL || operand == NULL || value == NULL) {
        return 0;
    }
    if (operand->kind == CTOOL_X86_OPERAND_REGISTER) {
        return narrow_oracle_read_register(machine, operand->as.reg, value);
    }
    if (operand->kind == CTOOL_X86_OPERAND_IMMEDIATE &&
        operand->as.value.kind == CTOOL_X86_VALUE_CONSTANT) {
        *value = operand->as.value.bits + (ctool_u32)operand->as.value.addend;
        return 1;
    }
    if (operand->kind == CTOOL_X86_OPERAND_MEMORY &&
        narrow_oracle_memory_address(machine, &operand->as.memory, &address)) {
        return narrow_oracle_read_memory(machine, address, operand->width_bits, value);
    }
    return 0;
}

int narrow_oracle_write_operand(narrow_oracle_machine_t *machine,
                                const ctool_x86_operand_t *operand, ctool_u32 value) {
    ctool_u32 address;
    if (machine == NULL || operand == NULL) {
        return 0;
    }
    if (operand->kind == CTOOL_X86_OPERAND_REGISTER) {
        return narrow_oracle_write_register(machine, operand->as.reg, value);
    }
    if (operand->kind == CTOOL_X86_OPERAND_MEMORY &&
        narrow_oracle_memory_address(machine, &operand->as.memory, &address)) {
        return narrow_oracle_write_memory(machine, address, operand->width_bits, value);
    }
    return 0;
}

static ctool_u32 narrow_oracle_extend(ctool_u32 value, ctool_u16 source_width,
                                      ctool_bool is_signed) {
    if (source_width == 8u) {
        value &= 0xffu;
        if (is_signed == CTOOL_TRUE && (value & 0x80u) != 0u) {
            value |= 0xffffff00u;
        }
    } else if (source_width == 16u) {
        value &= 0xffffu;
        if (is_signed == CTOOL_TRUE && (value & 0x8000u) != 0u) {
            value |= 0xffff0000u;
        }
    }
    return value;
}

int narrow_oracle_step(narrow_oracle_machine_t *machine, const ctool_x86_instruction_t *instruction,
                       ctool_bool *returned) {
    const ctool_x86_operand_t *left;
    const ctool_x86_operand_t *right;
    ctool_u32 left_value;
    ctool_u32 right_value;
    ctool_u32 address;
    ctool_u32 stack_pointer;
    ctool_u16 width;
    if (machine == NULL || instruction == NULL || returned == NULL) {
        return 0;
    }
    *returned = CTOOL_FALSE;
    if (instruction->mnemonic == CTOOL_X86_MN_NOP && instruction->operand_count == 0u) {
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_RET && instruction->operand_count == 0u) {
        *returned = CTOOL_TRUE;
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_CDQ && instruction->operand_count == 0u) {
        machine->registers[NARROW_ORACLE_EDX] =
            (machine->registers[NARROW_ORACLE_EAX] & 0x80000000u) != 0u ? 0xffffffffu : 0u;
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_LEAVE && instruction->operand_count == 0u) {
        machine->registers[NARROW_ORACLE_ESP] = machine->registers[NARROW_ORACLE_EBP];
        stack_pointer = machine->registers[NARROW_ORACLE_ESP];
        if (!narrow_oracle_read_memory(machine, stack_pointer, 32u,
                                       &machine->registers[NARROW_ORACLE_EBP])) {
            return 0;
        }
        machine->registers[NARROW_ORACLE_ESP] = stack_pointer + 4u;
        return 1;
    }
    if (instruction->operand_count != 1u && instruction->operand_count != 2u) {
        return 0;
    }
    left = &instruction->operands[0];
    right = instruction->operand_count == 2u ? &instruction->operands[1] : NULL;
    if (instruction->mnemonic == CTOOL_X86_MN_PUSH && right == NULL &&
        narrow_oracle_read_operand(machine, left, &left_value)) {
        stack_pointer = machine->registers[NARROW_ORACLE_ESP] - 4u;
        if (!narrow_oracle_write_memory(machine, stack_pointer, 32u, left_value)) {
            return 0;
        }
        machine->registers[NARROW_ORACLE_ESP] = stack_pointer;
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_POP && right == NULL) {
        stack_pointer = machine->registers[NARROW_ORACLE_ESP];
        if (!narrow_oracle_read_memory(machine, stack_pointer, 32u, &left_value) ||
            !narrow_oracle_write_operand(machine, left, left_value)) {
            return 0;
        }
        machine->registers[NARROW_ORACLE_ESP] = stack_pointer + 4u;
        return 1;
    }
    if ((instruction->mnemonic == CTOOL_X86_MN_DIV || instruction->mnemonic == CTOOL_X86_MN_IDIV) &&
        right == NULL && narrow_oracle_read_operand(machine, left, &left_value)) {
        if (left_value == 0u) {
            return 0;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_DIV) {
            uint64_t dividend = ((uint64_t)machine->registers[NARROW_ORACLE_EDX] << 32u) |
                                machine->registers[NARROW_ORACLE_EAX];
            uint64_t quotient = dividend / left_value;
            if (quotient > 0xffffffffu) {
                return 0;
            }
            machine->registers[NARROW_ORACLE_EAX] = (ctool_u32)quotient;
            machine->registers[NARROW_ORACLE_EDX] = (ctool_u32)(dividend % left_value);
        } else {
            int64_t dividend =
                (int64_t)(int32_t)machine->registers[NARROW_ORACLE_EDX] * INT64_C(4294967296) +
                machine->registers[NARROW_ORACLE_EAX];
            int64_t divisor = (int64_t)(int32_t)left_value;
            int64_t quotient;
            if (divisor == 0) {
                return 0;
            }
            quotient = dividend / divisor;
            if (quotient < INT64_C(-2147483647) - 1 || quotient > INT64_C(2147483647)) {
                return 0;
            }
            machine->registers[NARROW_ORACLE_EAX] = (ctool_u32)(int32_t)quotient;
            machine->registers[NARROW_ORACLE_EDX] = (ctool_u32)(int32_t)(dividend % divisor);
        }
        return 1;
    }
    if (right == NULL) {
        return 0;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_LEA && right->kind == CTOOL_X86_OPERAND_MEMORY &&
        narrow_oracle_memory_address(machine, &right->as.memory, &address)) {
        return narrow_oracle_write_operand(machine, left, address);
    }
    if (!narrow_oracle_read_operand(machine, right, &right_value)) {
        return 0;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_MOV) {
        return narrow_oracle_write_operand(machine, left, right_value);
    }
    if (instruction->mnemonic == CTOOL_X86_MN_MOVSX ||
        instruction->mnemonic == CTOOL_X86_MN_MOVZX) {
        width = narrow_oracle_operand_width(right);
        if (width != 8u && width != 16u) {
            return 0;
        }
        return narrow_oracle_write_operand(
            machine, left,
            narrow_oracle_extend(right_value, width,
                                 instruction->mnemonic == CTOOL_X86_MN_MOVSX ? CTOOL_TRUE
                                                                             : CTOOL_FALSE));
    }
    if (!narrow_oracle_read_operand(machine, left, &left_value)) {
        return 0;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_XCHG) {
        return narrow_oracle_write_operand(machine, left, right_value) &&
                       narrow_oracle_write_operand(machine, right, left_value)
                   ? 1
                   : 0;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_XADD) {
        if (!narrow_oracle_write_operand(machine, left, left_value + right_value) ||
            !narrow_oracle_write_operand(machine, right, left_value)) {
            return 0;
        }
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_CMPXCHG) {
        ctool_x86_reg_t accumulator;
        ctool_u32 accumulator_value;
        if (right->kind != CTOOL_X86_OPERAND_REGISTER ||
            narrow_oracle_operand_width(left) != narrow_oracle_operand_width(right)) {
            return 0;
        }
        accumulator = right->as.reg;
        accumulator.index = 0u;
        if (!narrow_oracle_read_register(machine, accumulator, &accumulator_value)) {
            return 0;
        }
        if (accumulator_value == left_value) {
            if (!narrow_oracle_write_operand(machine, left, right_value)) {
                return 0;
            }
            machine->zero_flag = CTOOL_TRUE;
        } else {
            if (!narrow_oracle_write_register(machine, accumulator, left_value)) {
                return 0;
            }
            machine->zero_flag = CTOOL_FALSE;
        }
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_ADD) {
        left_value += right_value;
    } else if (instruction->mnemonic == CTOOL_X86_MN_SUB) {
        left_value -= right_value;
    } else if (instruction->mnemonic == CTOOL_X86_MN_IMUL) {
        left_value = (ctool_u32)((uint64_t)left_value * (uint64_t)right_value);
    } else if (instruction->mnemonic == CTOOL_X86_MN_AND) {
        left_value &= right_value;
    } else if (instruction->mnemonic == CTOOL_X86_MN_OR) {
        left_value |= right_value;
    } else if (instruction->mnemonic == CTOOL_X86_MN_XOR) {
        left_value ^= right_value;
    } else if (instruction->mnemonic == CTOOL_X86_MN_SHL) {
        right_value &= 31u;
        left_value = right_value == 0u ? left_value : left_value << right_value;
    } else if (instruction->mnemonic == CTOOL_X86_MN_SHR) {
        right_value &= 31u;
        left_value = right_value == 0u ? left_value : left_value >> right_value;
    } else if (instruction->mnemonic == CTOOL_X86_MN_SAR) {
        right_value &= 31u;
        if (right_value != 0u) {
            left_value =
                (left_value >> right_value) |
                ((left_value & 0x80000000u) != 0u ? 0xffffffffu << (32u - right_value) : 0u);
        }
    } else {
        return 0;
    }
    return narrow_oracle_write_operand(machine, left, left_value);
}

int narrow_oracle_execute(ctool_job_t *job, const ctool_elf32_section_t *text,
                          const ctool_elf32_symbol_t *symbol, ctool_u32 input,
                          ctool_u16 stored_width_bits, ctool_u32 *result, ctool_u32 *stored_slot) {
    narrow_oracle_machine_t machine;
    ctool_u32 cursor = 0u;
    ctool_u32 initial_slot;
    ctool_bool returned = CTOOL_FALSE;
    if (job == NULL || text == NULL || symbol == NULL || result == NULL || stored_slot == NULL ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value ||
        (stored_width_bits != 8u && stored_width_bits != 16u)) {
        return 0;
    }
    (void)memset(&machine, 0xcd, sizeof(machine));
    machine.registers[NARROW_ORACLE_ESP] = NARROW_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = 64u;
    initial_slot =
        stored_width_bits == 8u ? 0xa5b6c700u | (input & 0xffu) : 0xa5b60000u | (input & 0xffffu);
    if (!narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, 0x13579bdfu) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u, 32u, initial_slot)) {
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
            (void)fprintf(stderr, "narrow mutation oracle stopped at %u on %s\n",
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
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, &initial_slot) ||
        initial_slot != 0x13579bdfu ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u, 32u, stored_slot)) {
        return 0;
    }
    *result = machine.registers[NARROW_ORACLE_EAX];
    return 1;
}

int wide_oracle_relocate_text_with_data(const ctool_elf32_object_t *object,
                                        const ctool_elf32_section_t *text,
                                        const ctool_elf32_section_t *data, ctool_u32 data_base,
                                        ctool_u8 *relocated, ctool_u32 relocated_capacity) {
    ctool_u32 index;
    if (object == NULL || text == NULL || relocated == NULL || text->contents.data == NULL ||
        text->contents.size > relocated_capacity) {
        return 0;
    }
    (void)memcpy(relocated, text->contents.data, text->contents.size);
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        const ctool_elf32_symbol_t *target;
        int64_t target_value;
        int64_t relocated_value;
        ctool_u32 encoded;
        if (relocation->target_section_file_index != text->file_index) {
            continue;
        }
        target = obj_test_find_symbol_file_index(object, relocation->symbol_file_index);
        if (target == NULL || target->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            relocation->addend_known != CTOOL_TRUE || relocation->offset > text->contents.size ||
            4u > text->contents.size - relocation->offset) {
            return 0;
        }
        if (target->section_file_index == text->file_index) {
            target_value = (int64_t)target->value;
        } else if (data != NULL && target->section_file_index == data->file_index &&
                   target->value <= data->size && target->size <= data->size - target->value &&
                   target->value <= 0xffffffffu - data_base) {
            target_value = (int64_t)(data_base + target->value);
        } else {
            return 0;
        }
        if (relocation->type == CTOOL_ELF32_R_386_PC32) {
            relocated_value = target_value + relocation->addend - (int64_t)relocation->offset;
        } else if (relocation->type == CTOOL_ELF32_R_386_32) {
            relocated_value = target_value + relocation->addend;
        } else {
            return 0;
        }
        encoded = (ctool_u32)(uint64_t)relocated_value;
        relocated[relocation->offset] = (ctool_u8)(encoded & 0xffu);
        relocated[relocation->offset + 1u] = (ctool_u8)((encoded >> 8u) & 0xffu);
        relocated[relocation->offset + 2u] = (ctool_u8)((encoded >> 16u) & 0xffu);
        relocated[relocation->offset + 3u] = (ctool_u8)((encoded >> 24u) & 0xffu);
    }
    return 1;
}

static int wide_oracle_relocate_text(const ctool_elf32_object_t *object,
                                     const ctool_elf32_section_t *text, ctool_u8 *relocated,
                                     ctool_u32 relocated_capacity) {
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    return wide_oracle_relocate_text_with_data(object, text, bss, WIDE_ORACLE_BSS_BASE, relocated,
                                               relocated_capacity);
}

int wide_oracle_add_subtract_step(narrow_oracle_machine_t *machine,
                                  const ctool_x86_instruction_t *instruction,
                                  ctool_bool *carry_flag, ctool_bool *handled) {
    ctool_u32 left;
    ctool_u32 right;
    uint64_t result;
    if (machine == NULL || instruction == NULL || carry_flag == NULL || handled == NULL) {
        return 0;
    }
    *handled = CTOOL_FALSE;
    if (instruction->mnemonic != CTOOL_X86_MN_ADD && instruction->mnemonic != CTOOL_X86_MN_ADC &&
        instruction->mnemonic != CTOOL_X86_MN_SUB && instruction->mnemonic != CTOOL_X86_MN_SBB) {
        return 1;
    }
    if (instruction->operand_count != 2u ||
        !narrow_oracle_read_operand(machine, &instruction->operands[0], &left) ||
        !narrow_oracle_read_operand(machine, &instruction->operands[1], &right)) {
        return 0;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_ADD || instruction->mnemonic == CTOOL_X86_MN_ADC) {
        result = (uint64_t)left + (uint64_t)right;
        if (instruction->mnemonic == CTOOL_X86_MN_ADC && *carry_flag == CTOOL_TRUE) {
            result++;
        }
        *carry_flag = result > UINT64_C(0xffffffff) ? CTOOL_TRUE : CTOOL_FALSE;
    } else {
        uint64_t subtrahend = (uint64_t)right;
        if (instruction->mnemonic == CTOOL_X86_MN_SBB && *carry_flag == CTOOL_TRUE) {
            subtrahend++;
        }
        result = (uint64_t)left - subtrahend;
        *carry_flag = (uint64_t)left < subtrahend ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (!narrow_oracle_write_operand(machine, &instruction->operands[0], (ctool_u32)result)) {
        return 0;
    }
    *handled = CTOOL_TRUE;
    return 1;
}

static int wide_oracle_unary_step(narrow_oracle_machine_t *machine,
                                  const ctool_x86_instruction_t *instruction,
                                  ctool_bool *carry_flag, ctool_bool *handled) {
    ctool_u32 value;
    if (machine == NULL || instruction == NULL || carry_flag == NULL || handled == NULL) {
        return 0;
    }
    *handled = CTOOL_FALSE;
    if (instruction->mnemonic != CTOOL_X86_MN_NEG && instruction->mnemonic != CTOOL_X86_MN_NOT) {
        return 1;
    }
    if (instruction->operand_count != 1u ||
        !narrow_oracle_read_operand(machine, &instruction->operands[0], &value)) {
        return 0;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_NEG) {
        *carry_flag = value == 0u ? CTOOL_FALSE : CTOOL_TRUE;
        value = 0u - value;
    } else {
        value = ~value;
    }
    if (!narrow_oracle_write_operand(machine, &instruction->operands[0], value)) {
        return 0;
    }
    *handled = CTOOL_TRUE;
    return 1;
}

static int wide_oracle_multiply_step(narrow_oracle_machine_t *machine,
                                     const ctool_x86_instruction_t *instruction,
                                     ctool_bool *handled) {
    ctool_u32 right;
    uint64_t product;
    if (machine == NULL || instruction == NULL || handled == NULL) {
        return 0;
    }
    *handled = CTOOL_FALSE;
    if (instruction->mnemonic != CTOOL_X86_MN_MUL) {
        return 1;
    }
    if (instruction->operand_count != 1u || instruction->operands[0].width_bits != 32u ||
        !narrow_oracle_read_operand(machine, &instruction->operands[0], &right)) {
        return 0;
    }
    product = (uint64_t)machine->registers[NARROW_ORACLE_EAX] * (uint64_t)right;
    machine->registers[NARROW_ORACLE_EAX] = (ctool_u32)product;
    machine->registers[NARROW_ORACLE_EDX] = (ctool_u32)(product >> 32u);
    *handled = CTOOL_TRUE;
    return 1;
}

static int wide_oracle_shift_step(narrow_oracle_machine_t *machine,
                                  const ctool_x86_instruction_t *instruction,
                                  ctool_bool *carry_flag, ctool_bool *handled) {
    ctool_u32 value;
    ctool_u32 count;
    ctool_u32 step;
    if (machine == NULL || instruction == NULL || carry_flag == NULL || handled == NULL) {
        return 0;
    }
    *handled = CTOOL_FALSE;
    if (instruction->mnemonic != CTOOL_X86_MN_SHL && instruction->mnemonic != CTOOL_X86_MN_SHR &&
        instruction->mnemonic != CTOOL_X86_MN_SAR && instruction->mnemonic != CTOOL_X86_MN_RCL &&
        instruction->mnemonic != CTOOL_X86_MN_RCR) {
        return 1;
    }
    if (instruction->operand_count != 2u ||
        !narrow_oracle_read_operand(machine, &instruction->operands[0], &value) ||
        !narrow_oracle_read_operand(machine, &instruction->operands[1], &count)) {
        return 0;
    }
    count &= 31u;
    for (step = 0u; step < count; step++) {
        ctool_bool next_carry;
        if (instruction->mnemonic == CTOOL_X86_MN_SHL) {
            next_carry = (value & 0x80000000u) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
            value <<= 1u;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SHR) {
            next_carry = (value & 1u) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
            value >>= 1u;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SAR) {
            ctool_u32 sign = value & 0x80000000u;
            next_carry = (value & 1u) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
            value = (value >> 1u) | sign;
        } else if (instruction->mnemonic == CTOOL_X86_MN_RCL) {
            next_carry = (value & 0x80000000u) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
            value = (value << 1u) | (*carry_flag == CTOOL_TRUE ? 1u : 0u);
        } else {
            next_carry = (value & 1u) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
            value = (value >> 1u) | (*carry_flag == CTOOL_TRUE ? 0x80000000u : 0u);
        }
        *carry_flag = next_carry;
    }
    if (!narrow_oracle_write_operand(machine, &instruction->operands[0], value)) {
        return 0;
    }
    *handled = CTOOL_TRUE;
    return 1;
}

int wide_oracle_flag_step(narrow_oracle_machine_t *machine,
                          const ctool_x86_instruction_t *instruction, ctool_bool *zero_flag,
                          ctool_bool *carry_flag, ctool_bool *sign_flag, ctool_bool *overflow_flag,
                          ctool_bool *handled) {
    ctool_u32 left;
    ctool_u32 right;
    ctool_u32 result;
    if (machine == NULL || instruction == NULL || zero_flag == NULL || carry_flag == NULL ||
        sign_flag == NULL || overflow_flag == NULL || handled == NULL) {
        return 0;
    }
    *handled = CTOOL_FALSE;
    if ((instruction->mnemonic == CTOOL_X86_MN_DEC || instruction->mnemonic == CTOOL_X86_MN_INC) &&
        instruction->operand_count == 1u &&
        narrow_oracle_read_operand(machine, &instruction->operands[0], &left)) {
        right = left;
        if (instruction->mnemonic == CTOOL_X86_MN_DEC) {
            left--;
        } else {
            left++;
        }
        if (!narrow_oracle_write_operand(machine, &instruction->operands[0], left)) {
            return 0;
        }
        *zero_flag = left == 0u ? CTOOL_TRUE : CTOOL_FALSE;
        *sign_flag = (left & 0x80000000u) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
        *overflow_flag = (instruction->mnemonic == CTOOL_X86_MN_DEC && right == 0x80000000u) ||
                                 (instruction->mnemonic == CTOOL_X86_MN_INC && right == 0x7fffffffu)
                             ? CTOOL_TRUE
                             : CTOOL_FALSE;
        *handled = CTOOL_TRUE;
        return 1;
    }
    if ((instruction->mnemonic == CTOOL_X86_MN_CMP || instruction->mnemonic == CTOOL_X86_MN_TEST) &&
        instruction->operand_count == 2u) {
        if (!narrow_oracle_read_operand(machine, &instruction->operands[0], &left) ||
            !narrow_oracle_read_operand(machine, &instruction->operands[1], &right)) {
            return 0;
        }
        result = instruction->mnemonic == CTOOL_X86_MN_CMP ? left - right : left & right;
        *zero_flag = result == 0u ? CTOOL_TRUE : CTOOL_FALSE;
        *sign_flag = (result & 0x80000000u) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
        if (instruction->mnemonic == CTOOL_X86_MN_CMP) {
            *carry_flag = left < right ? CTOOL_TRUE : CTOOL_FALSE;
            *overflow_flag =
                (((left ^ right) & (left ^ result) & 0x80000000u) != 0u) ? CTOOL_TRUE : CTOOL_FALSE;
        } else {
            *carry_flag = CTOOL_FALSE;
            *overflow_flag = CTOOL_FALSE;
        }
        *handled = CTOOL_TRUE;
        return 1;
    }
    if ((instruction->mnemonic == CTOOL_X86_MN_SETE ||
         instruction->mnemonic == CTOOL_X86_MN_SETNE ||
         instruction->mnemonic == CTOOL_X86_MN_SETB ||
         instruction->mnemonic == CTOOL_X86_MN_SETBE ||
         instruction->mnemonic == CTOOL_X86_MN_SETA ||
         instruction->mnemonic == CTOOL_X86_MN_SETAE ||
         instruction->mnemonic == CTOOL_X86_MN_SETL ||
         instruction->mnemonic == CTOOL_X86_MN_SETLE ||
         instruction->mnemonic == CTOOL_X86_MN_SETG ||
         instruction->mnemonic == CTOOL_X86_MN_SETGE) &&
        instruction->operand_count == 1u) {
        ctool_bool predicate = CTOOL_FALSE;
        if (instruction->mnemonic == CTOOL_X86_MN_SETE) {
            predicate = *zero_flag;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETNE) {
            predicate = *zero_flag == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETB) {
            predicate = *carry_flag;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETBE) {
            predicate =
                *carry_flag == CTOOL_TRUE || *zero_flag == CTOOL_TRUE ? CTOOL_TRUE : CTOOL_FALSE;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETA) {
            predicate =
                *carry_flag == CTOOL_FALSE && *zero_flag == CTOOL_FALSE ? CTOOL_TRUE : CTOOL_FALSE;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETAE) {
            predicate = *carry_flag == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETL) {
            predicate = *sign_flag != *overflow_flag ? CTOOL_TRUE : CTOOL_FALSE;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETLE) {
            predicate =
                *zero_flag == CTOOL_TRUE || *sign_flag != *overflow_flag ? CTOOL_TRUE : CTOOL_FALSE;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SETG) {
            predicate = *zero_flag == CTOOL_FALSE && *sign_flag == *overflow_flag ? CTOOL_TRUE
                                                                                  : CTOOL_FALSE;
        } else {
            predicate = *sign_flag == *overflow_flag ? CTOOL_TRUE : CTOOL_FALSE;
        }
        if (!narrow_oracle_write_operand(machine, &instruction->operands[0],
                                         predicate == CTOOL_TRUE ? 1u : 0u)) {
            return 0;
        }
        *handled = CTOOL_TRUE;
    }
    return 1;
}

static ctool_u64 floating_oracle_widen_float(ctool_u32 bits) {
    ctool_u64 sign = (ctool_u64)(bits & 0x80000000u) << 32u;
    ctool_u32 exponent = (bits >> 23u) & 0xffu;
    ctool_u32 fraction = bits & 0x007fffffu;
    ctool_u32 widened_exponent;
    if (exponent == 0u) {
        ctool_i32 unbiased = -126;
        if (fraction == 0u) {
            return sign;
        }
        while ((fraction & 0x00800000u) == 0u) {
            fraction <<= 1u;
            unbiased--;
        }
        fraction &= 0x007fffffu;
        widened_exponent = (ctool_u32)(unbiased + 1023);
    } else if (exponent == 0xffu) {
        widened_exponent = 0x7ffu;
    } else {
        widened_exponent = exponent + (1023u - 127u);
    }
    return sign | ((ctool_u64)widened_exponent << 52u) | ((ctool_u64)fraction << 29u);
}

static int floating_sse_read_bits(const narrow_oracle_machine_t *machine,
                                  const ctool_x86_operand_t *operand, ctool_u16 width_bits,
                                  ctool_u64 *bits) {
    ctool_u32 address;
    ctool_u32 low;
    ctool_u32 high = 0u;
    if (machine == NULL || operand == NULL || bits == NULL ||
        (width_bits != 32u && width_bits != 64u)) {
        return 0;
    }
    if (operand->kind == CTOOL_X86_OPERAND_REGISTER &&
        operand->as.reg.class_id == CTOOL_X86_REG_XMM && operand->as.reg.index < 8u) {
        *bits = machine->xmm_bits[operand->as.reg.index];
        if (width_bits == 32u) {
            *bits &= UINT64_C(0xffffffff);
        }
        return 1;
    }
    if (operand->kind != CTOOL_X86_OPERAND_MEMORY || operand->width_bits != width_bits ||
        !narrow_oracle_memory_address(machine, &operand->as.memory, &address) ||
        !narrow_oracle_read_memory(machine, address, 32u, &low) ||
        (width_bits == 64u && !narrow_oracle_read_memory(machine, address + 4u, 32u, &high))) {
        return 0;
    }
    *bits = (ctool_u64)low | ((ctool_u64)high << 32u);
    return 1;
}

static int floating_sse_write_bits(narrow_oracle_machine_t *machine,
                                   const ctool_x86_operand_t *operand, ctool_u16 width_bits,
                                   ctool_u64 bits) {
    ctool_u32 address;
    if (machine == NULL || operand == NULL || (width_bits != 32u && width_bits != 64u)) {
        return 0;
    }
    if (operand->kind == CTOOL_X86_OPERAND_REGISTER &&
        operand->as.reg.class_id == CTOOL_X86_REG_XMM && operand->as.reg.index < 8u) {
        if (width_bits == 32u) {
            machine->xmm_bits[operand->as.reg.index] =
                (machine->xmm_bits[operand->as.reg.index] & UINT64_C(0xffffffff00000000)) |
                (bits & UINT64_C(0xffffffff));
        } else {
            machine->xmm_bits[operand->as.reg.index] = bits;
        }
        return 1;
    }
    if (operand->kind != CTOOL_X86_OPERAND_MEMORY || operand->width_bits != width_bits ||
        !narrow_oracle_memory_address(machine, &operand->as.memory, &address) ||
        !narrow_oracle_write_memory(machine, address, 32u, (ctool_u32)bits) ||
        (width_bits == 64u &&
         !narrow_oracle_write_memory(machine, address + 4u, 32u, (ctool_u32)(bits >> 32u)))) {
        return 0;
    }
    return 1;
}

static int floating_sse_oracle_step(narrow_oracle_machine_t *machine,
                                    const ctool_x86_instruction_t *instruction,
                                    ctool_bool *zero_flag, ctool_bool *carry_flag,
                                    ctool_bool *parity_flag, ctool_bool *handled) {
    const ctool_x86_operand_t *left;
    const ctool_x86_operand_t *right;
    ctool_u64 left_bits;
    ctool_u64 right_bits;
    ctool_u32 integer_bits;
    ctool_i32 integer_value;
    if (machine == NULL || instruction == NULL || zero_flag == NULL || carry_flag == NULL ||
        parity_flag == NULL || handled == NULL) {
        return 0;
    }
    *handled = CTOOL_FALSE;
    if ((instruction->mnemonic == CTOOL_X86_MN_UCOMISS ||
         instruction->mnemonic == CTOOL_X86_MN_UCOMISD) &&
        instruction->operand_count == 2u) {
        ctool_u16 width_bits = instruction->mnemonic == CTOOL_X86_MN_UCOMISS ? 32u : 64u;
        ctool_bool unordered;
        left = &instruction->operands[0];
        right = &instruction->operands[1];
        if (!floating_sse_read_bits(machine, left, width_bits, &left_bits) ||
            !floating_sse_read_bits(machine, right, width_bits, &right_bits)) {
            return 0;
        }
        if (width_bits == 32u) {
            unordered = ((((ctool_u32)left_bits & 0x7f800000u) == 0x7f800000u &&
                          ((ctool_u32)left_bits & 0x007fffffu) != 0u) ||
                         (((ctool_u32)right_bits & 0x7f800000u) == 0x7f800000u &&
                          ((ctool_u32)right_bits & 0x007fffffu) != 0u))
                            ? CTOOL_TRUE
                            : CTOOL_FALSE;
        } else {
            unordered =
                (((left_bits & UINT64_C(0x7ff0000000000000)) == UINT64_C(0x7ff0000000000000) &&
                  (left_bits & UINT64_C(0x000fffffffffffff)) != 0u) ||
                 ((right_bits & UINT64_C(0x7ff0000000000000)) == UINT64_C(0x7ff0000000000000) &&
                  (right_bits & UINT64_C(0x000fffffffffffff)) != 0u))
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
        }
        if (unordered == CTOOL_TRUE) {
            *zero_flag = CTOOL_TRUE;
            *carry_flag = CTOOL_TRUE;
            *parity_flag = CTOOL_TRUE;
        } else if (width_bits == 32u) {
            float left_value;
            float right_value;
            ctool_u32 left_narrow_bits = (ctool_u32)left_bits;
            ctool_u32 right_narrow_bits = (ctool_u32)right_bits;
            (void)memcpy(&left_value, &left_narrow_bits, sizeof(left_value));
            (void)memcpy(&right_value, &right_narrow_bits, sizeof(right_value));
            *zero_flag = left_value == right_value ? CTOOL_TRUE : CTOOL_FALSE;
            *carry_flag = left_value < right_value ? CTOOL_TRUE : CTOOL_FALSE;
            *parity_flag = CTOOL_FALSE;
        } else {
            double left_value;
            double right_value;
            (void)memcpy(&left_value, &left_bits, sizeof(left_value));
            (void)memcpy(&right_value, &right_bits, sizeof(right_value));
            *zero_flag = left_value == right_value ? CTOOL_TRUE : CTOOL_FALSE;
            *carry_flag = left_value < right_value ? CTOOL_TRUE : CTOOL_FALSE;
            *parity_flag = CTOOL_FALSE;
        }
        *handled = CTOOL_TRUE;
        return 1;
    }
    if ((instruction->mnemonic == CTOOL_X86_MN_MOVSS ||
         instruction->mnemonic == CTOOL_X86_MN_MOVSD) &&
        instruction->operand_count == 2u) {
        ctool_u16 width_bits = instruction->mnemonic == CTOOL_X86_MN_MOVSS ? 32u : 64u;
        left = &instruction->operands[0];
        right = &instruction->operands[1];
        if ((left->kind != CTOOL_X86_OPERAND_REGISTER ||
             left->as.reg.class_id != CTOOL_X86_REG_XMM) &&
            (right->kind != CTOOL_X86_OPERAND_REGISTER ||
             right->as.reg.class_id != CTOOL_X86_REG_XMM)) {
            return 1;
        }
        if (!floating_sse_read_bits(machine, right, width_bits, &right_bits) ||
            !floating_sse_write_bits(machine, left, width_bits, right_bits)) {
            return 0;
        }
        *handled = CTOOL_TRUE;
        return 1;
    }
    if ((instruction->mnemonic == CTOOL_X86_MN_CVTSI2SS ||
         instruction->mnemonic == CTOOL_X86_MN_CVTSI2SD) &&
        instruction->operand_count == 2u) {
        float narrow_value;
        double wide_value;
        ctool_u32 narrow_bits;
        ctool_u64 wide_bits;
        left = &instruction->operands[0];
        right = &instruction->operands[1];
        if (!narrow_oracle_read_operand(machine, right, &integer_bits)) {
            return 0;
        }
        (void)memcpy(&integer_value, &integer_bits, sizeof(integer_value));
        if (instruction->mnemonic == CTOOL_X86_MN_CVTSI2SS) {
            narrow_value = (float)integer_value;
            (void)memcpy(&narrow_bits, &narrow_value, sizeof(narrow_bits));
            right_bits = narrow_bits;
            if (!floating_sse_write_bits(machine, left, 32u, right_bits)) {
                return 0;
            }
        } else {
            wide_value = (double)integer_value;
            (void)memcpy(&wide_bits, &wide_value, sizeof(wide_bits));
            if (!floating_sse_write_bits(machine, left, 64u, wide_bits)) {
                return 0;
            }
        }
        *handled = CTOOL_TRUE;
        return 1;
    }
    if ((instruction->mnemonic == CTOOL_X86_MN_CVTTSS2SI ||
         instruction->mnemonic == CTOOL_X86_MN_CVTTSD2SI) &&
        instruction->operand_count == 2u) {
        float narrow_value;
        double wide_value;
        ctool_u32 result_bits;
        left = &instruction->operands[0];
        right = &instruction->operands[1];
        if (instruction->mnemonic == CTOOL_X86_MN_CVTTSS2SI) {
            ctool_u32 narrow_bits;
            if (!floating_sse_read_bits(machine, right, 32u, &right_bits)) {
                return 0;
            }
            narrow_bits = (ctool_u32)right_bits;
            (void)memcpy(&narrow_value, &narrow_bits, sizeof(narrow_value));
            integer_value = (ctool_i32)narrow_value;
        } else {
            if (!floating_sse_read_bits(machine, right, 64u, &right_bits)) {
                return 0;
            }
            (void)memcpy(&wide_value, &right_bits, sizeof(wide_value));
            integer_value = (ctool_i32)wide_value;
        }
        (void)memcpy(&result_bits, &integer_value, sizeof(result_bits));
        if (!narrow_oracle_write_operand(machine, left, result_bits)) {
            return 0;
        }
        *handled = CTOOL_TRUE;
        return 1;
    }
    if ((instruction->mnemonic == CTOOL_X86_MN_CVTSS2SD ||
         instruction->mnemonic == CTOOL_X86_MN_CVTSD2SS) &&
        instruction->operand_count == 2u) {
        float narrow_value;
        double wide_value;
        ctool_u32 narrow_bits;
        ctool_u64 wide_bits;
        left = &instruction->operands[0];
        right = &instruction->operands[1];
        if (instruction->mnemonic == CTOOL_X86_MN_CVTSS2SD) {
            if (!floating_sse_read_bits(machine, right, 32u, &right_bits)) {
                return 0;
            }
            narrow_bits = (ctool_u32)right_bits;
            (void)memcpy(&narrow_value, &narrow_bits, sizeof(narrow_value));
            wide_value = (double)narrow_value;
            (void)memcpy(&wide_bits, &wide_value, sizeof(wide_bits));
            if (!floating_sse_write_bits(machine, left, 64u, wide_bits)) {
                return 0;
            }
        } else {
            if (!floating_sse_read_bits(machine, right, 64u, &right_bits)) {
                return 0;
            }
            (void)memcpy(&wide_value, &right_bits, sizeof(wide_value));
            narrow_value = (float)wide_value;
            (void)memcpy(&narrow_bits, &narrow_value, sizeof(narrow_bits));
            if (!floating_sse_write_bits(machine, left, 32u, narrow_bits)) {
                return 0;
            }
        }
        *handled = CTOOL_TRUE;
        return 1;
    }
    if ((instruction->mnemonic == CTOOL_X86_MN_ADDSS ||
         instruction->mnemonic == CTOOL_X86_MN_ADDSD ||
         instruction->mnemonic == CTOOL_X86_MN_SUBSD ||
         instruction->mnemonic == CTOOL_X86_MN_MULSD ||
         instruction->mnemonic == CTOOL_X86_MN_DIVSD) &&
        instruction->operand_count == 2u) {
        float left_narrow;
        float right_narrow;
        double left_wide;
        double right_wide;
        left = &instruction->operands[0];
        right = &instruction->operands[1];
        if (instruction->mnemonic == CTOOL_X86_MN_ADDSS) {
            ctool_u32 result_bits;
            ctool_u32 left_narrow_bits;
            ctool_u32 right_narrow_bits;
            if (!floating_sse_read_bits(machine, left, 32u, &left_bits) ||
                !floating_sse_read_bits(machine, right, 32u, &right_bits)) {
                return 0;
            }
            left_narrow_bits = (ctool_u32)left_bits;
            right_narrow_bits = (ctool_u32)right_bits;
            (void)memcpy(&left_narrow, &left_narrow_bits, sizeof(left_narrow));
            (void)memcpy(&right_narrow, &right_narrow_bits, sizeof(right_narrow));
            left_narrow += right_narrow;
            (void)memcpy(&result_bits, &left_narrow, sizeof(result_bits));
            if (!floating_sse_write_bits(machine, left, 32u, result_bits)) {
                return 0;
            }
        } else {
            ctool_u64 result_bits;
            if (!floating_sse_read_bits(machine, left, 64u, &left_bits) ||
                !floating_sse_read_bits(machine, right, 64u, &right_bits)) {
                return 0;
            }
            (void)memcpy(&left_wide, &left_bits, sizeof(left_wide));
            (void)memcpy(&right_wide, &right_bits, sizeof(right_wide));
            if (instruction->mnemonic == CTOOL_X86_MN_ADDSD) {
                left_wide += right_wide;
            } else if (instruction->mnemonic == CTOOL_X86_MN_SUBSD) {
                left_wide -= right_wide;
            } else if (instruction->mnemonic == CTOOL_X86_MN_MULSD) {
                left_wide *= right_wide;
            } else {
                left_wide /= right_wide;
            }
            (void)memcpy(&result_bits, &left_wide, sizeof(result_bits));
            if (!floating_sse_write_bits(machine, left, 64u, result_bits)) {
                return 0;
            }
        }
        *handled = CTOOL_TRUE;
    }
    return 1;
}

int floating_oracle_step(narrow_oracle_machine_t *machine,
                         const ctool_x86_instruction_t *instruction, ctool_bool *handled) {
    const ctool_x86_operand_t *operand;
    ctool_u32 address;
    ctool_u32 low;
    ctool_u32 high = 0u;
    ctool_u64 stored_bits;
    ctool_u8 index;
    if (machine == NULL || instruction == NULL || handled == NULL) {
        return 0;
    }
    *handled = CTOOL_FALSE;
    if (instruction->mnemonic == CTOOL_X86_MN_FSIN) {
        if (instruction->operand_count != 0u || machine->x87_depth == 0u ||
            machine->x87_bits_valid[0] == CTOOL_FALSE || machine->x87_width_bits[0] != 64u ||
            (machine->x87_bits[0] & UINT64_C(0x7fffffffffffffff)) != 0u) {
            return 0;
        }
        *handled = CTOOL_TRUE;
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_FCHS) {
        if (instruction->operand_count != 0u || machine->x87_depth == 0u) {
            return 0;
        }
        machine->x87_values[0] = -machine->x87_values[0];
        if (machine->x87_bits_valid[0] == CTOOL_TRUE) {
            if (machine->x87_width_bits[0] == 32u) {
                machine->x87_bits[0] ^= 0x80000000u;
            } else if (machine->x87_width_bits[0] == 64u) {
                machine->x87_bits[0] ^= UINT64_C(0x8000000000000000);
            } else {
                return 0;
            }
        }
        *handled = CTOOL_TRUE;
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_FNSTCW ||
        instruction->mnemonic == CTOOL_X86_MN_FLDCW) {
        if (instruction->operand_count != 1u ||
            instruction->operands[0].kind != CTOOL_X86_OPERAND_MEMORY ||
            instruction->operands[0].width_bits != 16u ||
            !narrow_oracle_memory_address(machine, &instruction->operands[0].as.memory, &address)) {
            return 0;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_FNSTCW) {
            if (!narrow_oracle_write_memory(machine, address, 16u, 0x037fu)) {
                return 0;
            }
        } else if (!narrow_oracle_read_memory(machine, address, 16u, &low)) {
            return 0;
        }
        *handled = CTOOL_TRUE;
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_FLD && instruction->operand_count == 1u &&
        instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
        instruction->operands[0].as.reg.class_id == CTOOL_X86_REG_X87) {
        ctool_u8 source_index = instruction->operands[0].as.reg.index;
        long double source_value;
        ctool_u64 source_bits;
        ctool_u16 source_width;
        ctool_bool source_bits_valid;
        if (source_index >= machine->x87_depth || machine->x87_depth >= FLOATING_ORACLE_X87_DEPTH) {
            return 0;
        }
        source_value = machine->x87_values[source_index];
        source_bits = machine->x87_bits[source_index];
        source_width = machine->x87_width_bits[source_index];
        source_bits_valid = machine->x87_bits_valid[source_index];
        for (index = machine->x87_depth; index != 0u; index--) {
            machine->x87_values[index] = machine->x87_values[index - 1u];
            machine->x87_bits[index] = machine->x87_bits[index - 1u];
            machine->x87_width_bits[index] = machine->x87_width_bits[index - 1u];
            machine->x87_bits_valid[index] = machine->x87_bits_valid[index - 1u];
        }
        machine->x87_values[0] = source_value;
        machine->x87_bits[0] = source_bits;
        machine->x87_width_bits[0] = source_width;
        machine->x87_bits_valid[0] = source_bits_valid;
        machine->x87_depth++;
        *handled = CTOOL_TRUE;
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_FADDP ||
        instruction->mnemonic == CTOOL_X86_MN_FSUBP ||
        instruction->mnemonic == CTOOL_X86_MN_FMULP ||
        instruction->mnemonic == CTOOL_X86_MN_FDIVP) {
        long double result;
        if (instruction->operand_count != 1u ||
            instruction->operands[0].kind != CTOOL_X86_OPERAND_REGISTER ||
            instruction->operands[0].as.reg.class_id != CTOOL_X86_REG_X87 ||
            instruction->operands[0].as.reg.index != 1u || machine->x87_depth < 2u) {
            return 0;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_FADDP) {
            result = machine->x87_values[1] + machine->x87_values[0];
        } else if (instruction->mnemonic == CTOOL_X86_MN_FSUBP) {
            result = machine->x87_values[1] - machine->x87_values[0];
        } else if (instruction->mnemonic == CTOOL_X86_MN_FMULP) {
            result = machine->x87_values[1] * machine->x87_values[0];
        } else {
            result = machine->x87_values[1] / machine->x87_values[0];
        }
        machine->x87_values[1] = result;
        machine->x87_bits[1] = 0u;
        machine->x87_width_bits[1] = 0u;
        machine->x87_bits_valid[1] = CTOOL_FALSE;
        for (index = 0u; index + 1u < machine->x87_depth; index++) {
            machine->x87_values[index] = machine->x87_values[index + 1u];
            machine->x87_bits[index] = machine->x87_bits[index + 1u];
            machine->x87_width_bits[index] = machine->x87_width_bits[index + 1u];
            machine->x87_bits_valid[index] = machine->x87_bits_valid[index + 1u];
        }
        machine->x87_depth--;
        *handled = CTOOL_TRUE;
        return 1;
    }
    if (instruction->mnemonic != CTOOL_X86_MN_FILD && instruction->mnemonic != CTOOL_X86_MN_FLD &&
        instruction->mnemonic != CTOOL_X86_MN_FSTP && instruction->mnemonic != CTOOL_X86_MN_FISTP) {
        return 1;
    }
    if (instruction->operand_count != 1u) {
        return 0;
    }
    operand = &instruction->operands[0];
    if (operand->kind != CTOOL_X86_OPERAND_MEMORY ||
        (operand->width_bits != 32u && operand->width_bits != 64u && operand->width_bits != 80u) ||
        (instruction->mnemonic == CTOOL_X86_MN_FILD && operand->width_bits == 80u) ||
        (instruction->mnemonic == CTOOL_X86_MN_FISTP && operand->width_bits != 64u) ||
        !narrow_oracle_memory_address(machine, &operand->as.memory, &address)) {
        return 0;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_FISTP) {
        int64_t integer_value;
        ctool_u64 integer_bits;
        if (machine->x87_depth == 0u) {
            return 0;
        }
        integer_value = (int64_t)machine->x87_values[0];
        (void)memcpy(&integer_bits, &integer_value, sizeof(integer_bits));
        if (!narrow_oracle_write_memory(machine, address, 32u, (ctool_u32)integer_bits) ||
            !narrow_oracle_write_memory(machine, address + 4u, 32u,
                                        (ctool_u32)(integer_bits >> 32u))) {
            return 0;
        }
        for (index = 0u; index + 1u < machine->x87_depth; index++) {
            machine->x87_values[index] = machine->x87_values[index + 1u];
            machine->x87_bits[index] = machine->x87_bits[index + 1u];
            machine->x87_width_bits[index] = machine->x87_width_bits[index + 1u];
            machine->x87_bits_valid[index] = machine->x87_bits_valid[index + 1u];
        }
        machine->x87_depth--;
    } else if (instruction->mnemonic == CTOOL_X86_MN_FILD) {
        int64_t integer_value;
        if (machine->x87_depth >= FLOATING_ORACLE_X87_DEPTH ||
            !narrow_oracle_read_memory(machine, address, 32u, &low) ||
            (operand->width_bits == 64u &&
             !narrow_oracle_read_memory(machine, address + 4u, 32u, &high))) {
            return 0;
        }
        for (index = machine->x87_depth; index != 0u; index--) {
            machine->x87_values[index] = machine->x87_values[index - 1u];
            machine->x87_bits[index] = machine->x87_bits[index - 1u];
            machine->x87_width_bits[index] = machine->x87_width_bits[index - 1u];
            machine->x87_bits_valid[index] = machine->x87_bits_valid[index - 1u];
        }
        integer_value = operand->width_bits == 32u
                            ? (int64_t)(int32_t)low
                            : (int64_t)((uint64_t)low | ((uint64_t)high << 32u));
        machine->x87_values[0] = (long double)integer_value;
        machine->x87_bits[0] = 0u;
        machine->x87_width_bits[0] = 0u;
        machine->x87_bits_valid[0] = CTOOL_FALSE;
        machine->x87_depth++;
    } else if (instruction->mnemonic == CTOOL_X86_MN_FLD) {
        float narrow_value;
        double wide_value;
        ctool_u32 top = 0u;
        if (machine->x87_depth >= FLOATING_ORACLE_X87_DEPTH ||
            !narrow_oracle_read_memory(machine, address, 32u, &low) ||
            (operand->width_bits >= 64u &&
             !narrow_oracle_read_memory(machine, address + 4u, 32u, &high)) ||
            (operand->width_bits == 80u &&
             !narrow_oracle_read_memory(machine, address + 8u, 16u, &top))) {
            return 0;
        }
        for (index = machine->x87_depth; index != 0u; index--) {
            machine->x87_values[index] = machine->x87_values[index - 1u];
            machine->x87_bits[index] = machine->x87_bits[index - 1u];
            machine->x87_width_bits[index] = machine->x87_width_bits[index - 1u];
            machine->x87_bits_valid[index] = machine->x87_bits_valid[index - 1u];
        }
        stored_bits = (ctool_u64)low | ((ctool_u64)high << 32u);
        machine->x87_bits[0] = stored_bits;
        machine->x87_width_bits[0] = operand->width_bits;
        machine->x87_bits_valid[0] = operand->width_bits == 80u ? CTOOL_FALSE : CTOOL_TRUE;
        if (operand->width_bits == 32u) {
            (void)memcpy(&narrow_value, &low, sizeof(narrow_value));
            machine->x87_values[0] = (long double)narrow_value;
        } else if (operand->width_bits == 64u) {
            (void)memcpy(&wide_value, &stored_bits, sizeof(wide_value));
            machine->x87_values[0] = (long double)wide_value;
        } else {
            ctool_u32 biased_exponent = top & 0x7fffu;
            ctool_i32 exponent =
                biased_exponent == 0u ? 1 - 16383 - 63 : (ctool_i32)biased_exponent - 16383 - 63;
            long double value = (long double)stored_bits;
            ctool_u32 shift_count;
            if (biased_exponent == 0x7fffu) {
                return 0;
            }
            for (shift_count = 0u; exponent > 0; exponent--, shift_count++) {
                if (shift_count >= 16448u) {
                    return 0;
                }
                value *= 2.0L;
            }
            for (shift_count = 0u; exponent < 0; exponent++, shift_count++) {
                if (shift_count >= 16448u) {
                    return 0;
                }
                value /= 2.0L;
            }
            machine->x87_values[0] = (top & 0x8000u) != 0u ? -value : value;
        }
        machine->x87_depth++;
    } else {
        if (machine->x87_depth == 0u) {
            return 0;
        }
        if (operand->width_bits == 80u) {
            long double value = machine->x87_values[0];
            long double magnitude = value < 0.0L ? -value : value;
            ctool_i32 exponent = 0;
            ctool_u32 biased_exponent;
            ctool_u32 shift_count = 0u;
            ctool_u32 top;
            if (value != value) {
                return 0;
            }
            if (magnitude == 0.0L) {
                stored_bits = 0u;
                biased_exponent = 0u;
            } else {
                while (magnitude >= 2.0L) {
                    if (shift_count++ >= 16448u) {
                        return 0;
                    }
                    magnitude /= 2.0L;
                    exponent++;
                }
                while (magnitude < 1.0L) {
                    if (shift_count++ >= 16448u) {
                        return 0;
                    }
                    magnitude *= 2.0L;
                    exponent--;
                }
                if (exponent < -16382 || exponent > 16383) {
                    return 0;
                }
                for (shift_count = 0u; shift_count < 63u; shift_count++) {
                    magnitude *= 2.0L;
                }
                stored_bits = (ctool_u64)magnitude;
                biased_exponent = (ctool_u32)(exponent + 16383);
            }
            top = biased_exponent | (value < 0.0L ? 0x8000u : 0u);
            if (!narrow_oracle_write_memory(machine, address, 32u, (ctool_u32)stored_bits) ||
                !narrow_oracle_write_memory(machine, address + 4u, 32u,
                                            (ctool_u32)(stored_bits >> 32u)) ||
                !narrow_oracle_write_memory(machine, address + 8u, 16u, top)) {
                return 0;
            }
        } else if (machine->x87_bits_valid[0] == CTOOL_TRUE &&
                   machine->x87_width_bits[0] == operand->width_bits) {
            stored_bits = machine->x87_bits[0];
        } else if (machine->x87_bits_valid[0] == CTOOL_TRUE && machine->x87_width_bits[0] == 32u &&
                   operand->width_bits == 64u) {
            stored_bits = floating_oracle_widen_float((ctool_u32)machine->x87_bits[0]);
        } else if (operand->width_bits == 32u) {
            float rounded = (float)machine->x87_values[0];
            ctool_u32 rounded_bits;
            (void)memcpy(&rounded_bits, &rounded, sizeof(rounded_bits));
            stored_bits = rounded_bits;
        } else {
            double rounded = (double)machine->x87_values[0];
            (void)memcpy(&stored_bits, &rounded, sizeof(stored_bits));
        }
        if (operand->width_bits != 80u &&
            (!narrow_oracle_write_memory(machine, address, 32u, (ctool_u32)stored_bits) ||
             (operand->width_bits == 64u &&
              !narrow_oracle_write_memory(machine, address + 4u, 32u,
                                          (ctool_u32)(stored_bits >> 32u))))) {
            return 0;
        }
        for (index = 0u; index + 1u < machine->x87_depth; index++) {
            machine->x87_values[index] = machine->x87_values[index + 1u];
            machine->x87_bits[index] = machine->x87_bits[index + 1u];
            machine->x87_width_bits[index] = machine->x87_width_bits[index + 1u];
            machine->x87_bits_valid[index] = machine->x87_bits_valid[index + 1u];
        }
        machine->x87_depth--;
    }
    *handled = CTOOL_TRUE;
    return 1;
}

int wide_oracle_execute_arguments(ctool_job_t *job, const ctool_elf32_object_t *object,
                                  const ctool_elf32_section_t *text,
                                  const ctool_elf32_symbol_t *symbol, const ctool_u32 *arguments,
                                  ctool_u32 argument_count, ctool_u32 *low_out,
                                  ctool_u32 *high_out) {
    ctool_u8 relocated_text[WIDE_ORACLE_TEXT_LIMIT];
    narrow_oracle_machine_t machine;
    ctool_u32 pc;
    ctool_u32 call_depth = 0u;
    ctool_u32 step_count = 0u;
    ctool_u32 preserved;
    ctool_u32 stack_pointer;
    ctool_u32 argument;
    ctool_bool zero_flag = CTOOL_FALSE;
    ctool_bool carry_flag = CTOOL_FALSE;
    ctool_bool parity_flag = CTOOL_FALSE;
    ctool_bool sign_flag = CTOOL_FALSE;
    ctool_bool overflow_flag = CTOOL_FALSE;
    ctool_bool direction_clear = CTOOL_FALSE;
    ctool_bool returned = CTOOL_FALSE;
    if (job == NULL || object == NULL || text == NULL || symbol == NULL || low_out == NULL ||
        high_out == NULL || (argument_count != 0u && arguments == NULL) ||
        argument_count > (NARROW_ORACLE_MEMORY_SIZE - WIDE_ORACLE_INITIAL_ESP - 4u) / 4u ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value ||
        !wide_oracle_relocate_text(object, text, relocated_text, WIDE_ORACLE_TEXT_LIMIT)) {
        return 0;
    }
    (void)memset(&machine, 0, sizeof(machine));
    machine.registers[NARROW_ORACLE_ESP] = WIDE_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = 64u;
    machine.registers[NARROW_ORACLE_EBX] = WIDE_ORACLE_EBX_SENTINEL;
    machine.registers[NARROW_ORACLE_ESI] = WIDE_ORACLE_ESI_SENTINEL;
    machine.registers[NARROW_ORACLE_EDI] = WIDE_ORACLE_EDI_SENTINEL;
    if (!narrow_oracle_write_memory(&machine, WIDE_ORACLE_INITIAL_ESP, 32u,
                                    WIDE_ORACLE_RETURN_SENTINEL)) {
        return 0;
    }
    for (argument = 0u; argument < argument_count; argument++) {
        if (!narrow_oracle_write_memory(&machine, WIDE_ORACLE_INITIAL_ESP + 4u + argument * 4u, 32u,
                                        arguments[argument])) {
            return 0;
        }
    }
    pc = symbol->value;
    while (pc < text->contents.size && returned == CTOOL_FALSE &&
           step_count < WIDE_ORACLE_STEP_LIMIT) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_bytes_t remaining = ctool_bytes(relocated_text + pc, text->contents.size - pc);
        ctool_u32 next_pc;
        ctool_u32 target;
        ctool_bool handled;
        ctool_status_t status;
        ctool_bool leaf_return = CTOOL_FALSE;
        step_count++;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u || decoded.consumed > text->contents.size - pc) {
            (void)fprintf(stderr, "wide return oracle decode stopped at %u\n", (unsigned int)pc);
            return 0;
        }
        instruction = &decoded.instruction;
        next_pc = pc + decoded.consumed;
        if (instruction->mnemonic == CTOOL_X86_MN_CALL) {
            if (call_depth >= WIDE_ORACLE_CALL_LIMIT || instruction->operand_count != 1u ||
                (machine.registers[NARROW_ORACLE_ESP] & 15u) != 0u) {
                return 0;
            }
            if (instruction->operands[0].kind == CTOOL_X86_OPERAND_RELATIVE) {
                if (!call_alignment_branch_target(&decoded, pc, text->contents.size, &target)) {
                    return 0;
                }
            } else if (!narrow_oracle_read_operand(&machine, &instruction->operands[0], &target) ||
                       target >= text->contents.size) {
                return 0;
            }
            stack_pointer = machine.registers[NARROW_ORACLE_ESP] - 4u;
            if (!narrow_oracle_write_memory(&machine, stack_pointer, 32u, next_pc)) {
                return 0;
            }
            machine.registers[NARROW_ORACLE_ESP] = stack_pointer;
            call_depth++;
            pc = target;
            continue;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_RET &&
            (instruction->operand_count == 0u ||
             (instruction->operand_count == 1u &&
              instruction->operands[0].kind == CTOOL_X86_OPERAND_IMMEDIATE &&
              instruction->operands[0].as.value.kind == CTOOL_X86_VALUE_CONSTANT &&
              instruction->operands[0].as.value.bits <= 0xffffu))) {
            ctool_u32 cleanup = instruction->operand_count == 0u
                                    ? 0u
                                    : (ctool_u32)instruction->operands[0].as.value.bits;
            stack_pointer = machine.registers[NARROW_ORACLE_ESP];
            if (!narrow_oracle_read_memory(&machine, stack_pointer, 32u, &target) ||
                cleanup > NARROW_ORACLE_MEMORY_SIZE - stack_pointer - 4u) {
                return 0;
            }
            machine.registers[NARROW_ORACLE_ESP] = stack_pointer + 4u + cleanup;
            if (call_depth == 0u) {
                if (target != WIDE_ORACLE_RETURN_SENTINEL) {
                    return 0;
                }
                returned = CTOOL_TRUE;
            } else {
                call_depth--;
                if (target >= text->contents.size) {
                    return 0;
                }
                pc = target;
            }
            continue;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_JMP || instruction->mnemonic == CTOOL_X86_MN_JA ||
            instruction->mnemonic == CTOOL_X86_MN_JB || instruction->mnemonic == CTOOL_X86_MN_JE ||
            instruction->mnemonic == CTOOL_X86_MN_JNE ||
            instruction->mnemonic == CTOOL_X86_MN_JNS || instruction->mnemonic == CTOOL_X86_MN_JP ||
            instruction->mnemonic == CTOOL_X86_MN_JNP) {
            if (!call_alignment_branch_target(&decoded, pc, text->contents.size, &target)) {
                return 0;
            }
            pc = instruction->mnemonic == CTOOL_X86_MN_JMP ||
                         (instruction->mnemonic == CTOOL_X86_MN_JA && carry_flag == CTOOL_FALSE &&
                          zero_flag == CTOOL_FALSE) ||
                         (instruction->mnemonic == CTOOL_X86_MN_JB && carry_flag == CTOOL_TRUE) ||
                         (instruction->mnemonic == CTOOL_X86_MN_JE && zero_flag == CTOOL_TRUE) ||
                         (instruction->mnemonic == CTOOL_X86_MN_JNE && zero_flag == CTOOL_FALSE) ||
                         (instruction->mnemonic == CTOOL_X86_MN_JNS && sign_flag == CTOOL_FALSE) ||
                         (instruction->mnemonic == CTOOL_X86_MN_JP && parity_flag == CTOOL_TRUE) ||
                         (instruction->mnemonic == CTOOL_X86_MN_JNP && parity_flag == CTOOL_FALSE)
                     ? target
                     : next_pc;
            continue;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_CLD) {
            direction_clear = CTOOL_TRUE;
            pc = next_pc;
            continue;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_MOVSB) {
            ctool_u32 count = machine.registers[1u];
            ctool_u32 source = machine.registers[6u];
            ctool_u32 destination = machine.registers[7u];
            ctool_u32 byte;
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP || direction_clear == CTOOL_FALSE ||
                !narrow_oracle_memory_range(source, count) ||
                !narrow_oracle_memory_range(destination, count)) {
                return 0;
            }
            for (byte = 0u; byte < count; byte++) {
                machine.memory[destination + byte] = machine.memory[source + byte];
            }
            machine.registers[1u] = 0u;
            machine.registers[6u] = source + count;
            machine.registers[7u] = destination + count;
            pc = next_pc;
            continue;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_STOSB) {
            ctool_u32 count = machine.registers[1u];
            ctool_u32 destination = machine.registers[7u];
            ctool_u32 byte;
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP || direction_clear == CTOOL_FALSE ||
                !narrow_oracle_memory_range(destination, count)) {
                return 0;
            }
            for (byte = 0u; byte < count; byte++) {
                machine.memory[destination + byte] =
                    (ctool_u8)(machine.registers[NARROW_ORACLE_EAX] & 0xffu);
            }
            machine.registers[1u] = 0u;
            machine.registers[7u] = destination + count;
            pc = next_pc;
            continue;
        }
        if (!wide_oracle_add_subtract_step(&machine, instruction, &carry_flag, &handled) ||
            (handled == CTOOL_FALSE &&
             !wide_oracle_unary_step(&machine, instruction, &carry_flag, &handled)) ||
            (handled == CTOOL_FALSE &&
             !wide_oracle_multiply_step(&machine, instruction, &handled)) ||
            (handled == CTOOL_FALSE &&
             !wide_oracle_shift_step(&machine, instruction, &carry_flag, &handled)) ||
            (handled == CTOOL_FALSE &&
             !wide_oracle_flag_step(&machine, instruction, &zero_flag, &carry_flag, &sign_flag,
                                    &overflow_flag, &handled)) ||
            (handled == CTOOL_FALSE &&
             !floating_sse_oracle_step(&machine, instruction, &zero_flag, &carry_flag, &parity_flag,
                                       &handled)) ||
            (handled == CTOOL_FALSE && !floating_oracle_step(&machine, instruction, &handled)) ||
            (handled == CTOOL_FALSE && !narrow_oracle_step(&machine, instruction, &leaf_return)) ||
            leaf_return != CTOOL_FALSE) {
            (void)fprintf(stderr, "wide return oracle stopped at %u on %s\n", (unsigned int)pc,
                          ctool_x86_mnemonic_name(instruction->mnemonic).data);
            return 0;
        }
        pc = next_pc;
    }
    if (returned == CTOOL_FALSE || call_depth != 0u || step_count >= WIDE_ORACLE_STEP_LIMIT ||
        machine.x87_depth != 0u ||
        machine.registers[NARROW_ORACLE_ESP] != WIDE_ORACLE_INITIAL_ESP + 4u ||
        machine.registers[NARROW_ORACLE_EBP] != 64u ||
        machine.registers[NARROW_ORACLE_EBX] != WIDE_ORACLE_EBX_SENTINEL ||
        machine.registers[NARROW_ORACLE_ESI] != WIDE_ORACLE_ESI_SENTINEL ||
        machine.registers[NARROW_ORACLE_EDI] != WIDE_ORACLE_EDI_SENTINEL ||
        !narrow_oracle_read_memory(&machine, WIDE_ORACLE_INITIAL_ESP, 32u, &preserved) ||
        preserved != WIDE_ORACLE_RETURN_SENTINEL) {
        (void)fprintf(stderr,
                      "wide return oracle final state differs: returned=%u calls=%u "
                      "steps=%u x87=%u esp=%u ebp=%u\n",
                      (unsigned int)returned, (unsigned int)call_depth, (unsigned int)step_count,
                      (unsigned int)machine.x87_depth,
                      (unsigned int)machine.registers[NARROW_ORACLE_ESP],
                      (unsigned int)machine.registers[NARROW_ORACLE_EBP]);
        return 0;
    }
    for (argument = 0u; argument < argument_count; argument++) {
        if (!narrow_oracle_read_memory(&machine, WIDE_ORACLE_INITIAL_ESP + 4u + argument * 4u, 32u,
                                       &preserved) ||
            preserved != arguments[argument]) {
            (void)fprintf(stderr, "wide return oracle changed argument %u: %08x/%08x\n",
                          (unsigned int)argument, (unsigned int)preserved,
                          (unsigned int)arguments[argument]);
            return 0;
        }
    }
    *low_out = machine.registers[NARROW_ORACLE_EAX];
    *high_out = machine.registers[NARROW_ORACLE_EDX];
    return 1;
}

int wide_oracle_execute(ctool_job_t *job, const ctool_elf32_object_t *object,
                        const ctool_elf32_section_t *text, const ctool_elf32_symbol_t *symbol,
                        ctool_u32 input, ctool_u32 *low_out, ctool_u32 *high_out) {
    return wide_oracle_execute_arguments(job, object, text, symbol, &input, 1u, low_out, high_out);
}
