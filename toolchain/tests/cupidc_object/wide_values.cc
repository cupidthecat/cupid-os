/**
 * @file wide_values.cc
 * @brief Compare wide values and execution results.
 *
 * Read register pairs and storage after running the decoded instructions.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "symbolic.h"

static const char wide_value_object_source[] =
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "typedef struct { ctool_u32 tag; ctool_u64 value; } wide_holder_t;\n"
    "static ctool_u64 tsc_freq = 0x1122334455667788ull;\n"
    "ctool_u64 get_cpu_freq(void) { return tsc_freq; }\n"
    "ctool_u64 load_pointer(ctool_u64 *source) { return *source; }\n"
    "ctool_u64 local_round_trip(ctool_u64 *source) {\n"
    "  ctool_u64 local = *source;\n"
    "  return local;\n"
    "}\n"
    "ctool_u64 assign_pointer(ctool_u64 *destination, ctool_u64 *source) {\n"
    "  return *destination = *source;\n"
    "}\n"
    "ctool_u64 chain_pointer(ctool_u64 *first, ctool_u64 *second,\n"
    "                        ctool_u64 *source) {\n"
    "  return *first = *second = *source;\n"
    "}\n"
    "ctool_u64 load_member(wide_holder_t *record) {\n"
    "  return record->value;\n"
    "}\n"
    "ctool_u64 aggregate_round_trip(ctool_u64 *source) {\n"
    "  wide_holder_t local = {7u, *source};\n"
    "  return local.value;\n"
    "}\n"
    "ctool_u64 load_index(ctool_u64 *values, ctool_u32 index) {\n"
    "  return values[index];\n"
    "}\n"
    "ctool_u64 block_static(void) {\n"
    "  static ctool_u64 value = 0xaabbccddeeff0011ull;\n"
    "  return value;\n"
    "}\n"
    "ctool_u64 volatile_round_trip(volatile ctool_u64 *destination,\n"
    "                                ctool_u64 *source) {\n"
    "  *destination = *source;\n"
    "  return *destination;\n"
    "}\n"
    "void discard_pointer(ctool_u64 *source) { (void)*source; }\n";

static const char wide_atomic_object_source[] = "typedef unsigned long long ctool_u64;\n"
                                                "_Atomic ctool_u64 shared;\n"
                                                "ctool_u64 load_atomic(void) { return shared; }\n";

static int wide_memory_base_is(const ctool_x86_operand_t *operand, ctool_u32 register_index,
                               ctool_i32 displacement) {
    return operand != NULL && operand->kind == CTOOL_X86_OPERAND_MEMORY &&
                   operand->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                   operand->as.memory.base.index == register_index &&
                   operand->as.memory.displacement.kind == CTOOL_X86_VALUE_CONSTANT &&
                   (ctool_i32)operand->as.memory.displacement.bits == displacement
               ? 1
               : 0;
}

int validate_wide_snapshot_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                    const ctool_elf32_symbol_t *function,
                                    ctool_u32 minimum_eax_stores, ctool_u32 minimum_edx_stores,
                                    ctool_u32 expected_return_pairs, int require_literal_words,
                                    const char *context) {
    ctool_u32 cursor = 0u;
    ctool_u32 eax_stores = 0u;
    ctool_u32 edx_stores = 0u;
    ctool_u32 eax_return_loads = 0u;
    ctool_u32 edx_return_loads = 0u;
    ctool_u32 literal_low = 0u;
    ctool_u32 literal_high = 0u;
    ctool_x86_mnemonic_t last = CTOOL_X86_MN_INVALID;
    if (job == NULL || text == NULL || function == NULL || context == NULL ||
        function->size == 0u || function->value > text->contents.size ||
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
            (void)fprintf(stderr, "%s: decode failed at %u\n", context, (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        last = instruction->mnemonic;
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u) {
            const ctool_x86_operand_t *left = &instruction->operands[0];
            const ctool_x86_operand_t *right = &instruction->operands[1];
            if (left->kind == CTOOL_X86_OPERAND_MEMORY &&
                left->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                left->as.memory.base.index == NARROW_ORACLE_EBP &&
                left->as.memory.displacement.kind == CTOOL_X86_VALUE_CONSTANT &&
                (ctool_i32)left->as.memory.displacement.bits < 0 &&
                right->kind == CTOOL_X86_OPERAND_REGISTER &&
                aggregate_register_is(right->as.reg, NARROW_ORACLE_EAX) != 0) {
                eax_stores++;
            } else if (left->kind == CTOOL_X86_OPERAND_MEMORY &&
                       left->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                       left->as.memory.base.index == NARROW_ORACLE_EBP &&
                       left->as.memory.displacement.kind == CTOOL_X86_VALUE_CONSTANT &&
                       (ctool_i32)left->as.memory.displacement.bits < 0 &&
                       right->kind == CTOOL_X86_OPERAND_REGISTER &&
                       aggregate_register_is(right->as.reg, NARROW_ORACLE_EDX) != 0) {
                edx_stores++;
            }
            if (left->kind == CTOOL_X86_OPERAND_REGISTER &&
                aggregate_register_is(left->as.reg, NARROW_ORACLE_EAX) != 0 &&
                wide_memory_base_is(right, NARROW_ORACLE_ECX, 0) != 0) {
                eax_return_loads++;
            }
            if (left->kind == CTOOL_X86_OPERAND_REGISTER &&
                aggregate_register_is(left->as.reg, NARROW_ORACLE_EDX) != 0 &&
                wide_memory_base_is(right, NARROW_ORACLE_ECX, 4) != 0) {
                edx_return_loads++;
            }
            if (left->kind == CTOOL_X86_OPERAND_REGISTER &&
                aggregate_register_is(left->as.reg, NARROW_ORACLE_EAX) != 0 &&
                right->kind == CTOOL_X86_OPERAND_IMMEDIATE &&
                right->as.value.kind == CTOOL_X86_VALUE_CONSTANT) {
                if (right->as.value.bits == 0x55667788u) {
                    literal_low++;
                } else if (right->as.value.bits == 0x11223344u) {
                    literal_high++;
                }
            }
        }
        cursor += decoded.consumed;
    }
    if (cursor != function->size || last != CTOOL_X86_MN_RET || eax_stores < minimum_eax_stores ||
        edx_stores < minimum_edx_stores || eax_return_loads != expected_return_pairs ||
        edx_return_loads != expected_return_pairs ||
        (require_literal_words != 0 && (literal_low != 1u || literal_high != 1u))) {
        (void)fprintf(stderr,
                      "%s: wide snapshot inventory differs: eax-store=%u "
                      "edx-store=%u eax-load=%u edx-load=%u low=%u high=%u\n",
                      context, (unsigned int)eax_stores, (unsigned int)edx_stores,
                      (unsigned int)eax_return_loads, (unsigned int)edx_return_loads,
                      (unsigned int)literal_low, (unsigned int)literal_high);
        return 0;
    }
    return 1;
}

int wide_function_symbol_is_valid(const ctool_elf32_object_t *object,
                                  const ctool_elf32_section_t *text,
                                  const ctool_elf32_symbol_t *symbol) {
    return object != NULL && text != NULL && symbol != NULL &&
                   symbol->type == CTOOL_ELF32_SYMBOL_FUNCTION &&
                   symbol->placement == CTOOL_ELF32_SYMBOL_DEFINED &&
                   symbol->section_file_index == text->file_index && symbol->size != 0u &&
                   symbol->value <= text->contents.size &&
                   symbol->size <= text->contents.size - symbol->value
               ? 1
               : 0;
}

static int wide_value_oracle_run(ctool_job_t *job, ctool_bytes_t text,
                                 const ctool_elf32_symbol_t *symbol,
                                 narrow_oracle_machine_t *machine, ctool_u32 expected_copies) {
    ctool_u32 cursor = 0u;
    ctool_u32 copy_count = 0u;
    ctool_bool returned = CTOOL_FALSE;
    ctool_bool cld_ready = CTOOL_FALSE;
    if (job == NULL || text.data == NULL || symbol == NULL || machine == NULL ||
        symbol->value > text.size || symbol->size > text.size - symbol->value) {
        return 0;
    }
    while (cursor < symbol->size && returned == CTOOL_FALSE) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_bytes_t remaining =
            ctool_bytes(text.data + symbol->value + cursor, symbol->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_CLD) {
            cld_ready = CTOOL_TRUE;
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOVSB) {
            ctool_u32 count = machine->registers[1u];
            ctool_u32 source = machine->registers[6u];
            ctool_u32 destination = machine->registers[7u];
            ctool_u32 index;
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP || cld_ready == CTOOL_FALSE ||
                count != 8u || !narrow_oracle_memory_range(source, count) ||
                !narrow_oracle_memory_range(destination, count)) {
                return 0;
            }
            for (index = 0u; index < count; index++) {
                machine->memory[destination + index] = machine->memory[source + index];
            }
            machine->registers[1u] = 0u;
            machine->registers[6u] = source + count;
            machine->registers[7u] = destination + count;
            cld_ready = CTOOL_FALSE;
            copy_count++;
        } else if (!narrow_oracle_step(machine, instruction, &returned)) {
            (void)fprintf(stderr, "wide object oracle stopped at %u on %s\n", (unsigned int)cursor,
                          ctool_x86_mnemonic_name(instruction->mnemonic).data);
            return 0;
        }
        cursor += decoded.consumed;
    }
    return returned == CTOOL_TRUE && cursor == symbol->size && copy_count == expected_copies ? 1
                                                                                             : 0;
}

static int wide_value_oracle_execute(ctool_job_t *job, const ctool_elf32_section_t *text,
                                     const ctool_elf32_symbol_t *symbol, ctool_bool chained,
                                     ctool_u32 expected_copies, ctool_u32 source_low,
                                     ctool_u32 source_high) {
    narrow_oracle_machine_t machine;
    const ctool_u32 first_address = 32u;
    const ctool_u32 second_address = 48u;
    const ctool_u32 source_address = 64u;
    ctool_u32 observed;
    if (job == NULL || text == NULL || symbol == NULL || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    (void)memset(&machine, 0xcd, sizeof(machine));
    machine.registers[NARROW_ORACLE_ESP] = NARROW_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = 96u;
    if (!narrow_oracle_write_memory(&machine, first_address, 32u, 0xdeadbeefu) ||
        !narrow_oracle_write_memory(&machine, first_address + 4u, 32u, 0xcafebabeu) ||
        !narrow_oracle_write_memory(&machine, second_address, 32u, 0x01020304u) ||
        !narrow_oracle_write_memory(&machine, second_address + 4u, 32u, 0x05060708u) ||
        !narrow_oracle_write_memory(&machine, source_address, 32u, source_low) ||
        !narrow_oracle_write_memory(&machine, source_address + 4u, 32u, source_high) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, 0x13579bdfu) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 4u, 32u, first_address) ||
        !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 8u, 32u,
                                    chained == CTOOL_TRUE ? second_address : source_address) ||
        (chained == CTOOL_TRUE &&
         !narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP + 12u, 32u,
                                     source_address))) {
        return 0;
    }
    if (!wide_value_oracle_run(job, text->contents, symbol, &machine, expected_copies) ||
        machine.registers[NARROW_ORACLE_ESP] != NARROW_ORACLE_INITIAL_ESP ||
        machine.registers[NARROW_ORACLE_EBP] != 96u ||
        machine.registers[NARROW_ORACLE_EAX] != source_low ||
        machine.registers[NARROW_ORACLE_EDX] != source_high ||
        !narrow_oracle_read_memory(&machine, first_address, 32u, &observed) ||
        observed != source_low ||
        !narrow_oracle_read_memory(&machine, first_address + 4u, 32u, &observed) ||
        observed != source_high ||
        !narrow_oracle_read_memory(&machine, second_address, 32u, &observed) ||
        observed != (chained == CTOOL_TRUE ? source_low : 0x01020304u) ||
        !narrow_oracle_read_memory(&machine, second_address + 4u, 32u, &observed) ||
        observed != (chained == CTOOL_TRUE ? source_high : 0x05060708u) ||
        !narrow_oracle_read_memory(&machine, source_address, 32u, &observed) ||
        observed != source_low ||
        !narrow_oracle_read_memory(&machine, source_address + 4u, 32u, &observed) ||
        observed != source_high ||
        !narrow_oracle_read_memory(&machine, first_address - 4u, 32u, &observed) ||
        observed != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, first_address + 8u, 32u, &observed) ||
        observed != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, &observed) ||
        observed != 0x13579bdfu) {
        return 0;
    }
    return 1;
}

static int wide_file_value_oracle_execute(ctool_job_t *job, const ctool_elf32_object_t *object,
                                          const ctool_elf32_section_t *text,
                                          const ctool_elf32_section_t *data,
                                          const ctool_elf32_symbol_t *symbol,
                                          ctool_u32 expected_low, ctool_u32 expected_high) {
    const ctool_u32 data_base = 32u;
    ctool_u8 relocated_text[WIDE_ORACLE_TEXT_LIMIT];
    narrow_oracle_machine_t machine;
    ctool_u32 observed;
    if (job == NULL || object == NULL || text == NULL || data == NULL || symbol == NULL ||
        text->contents.size > WIDE_ORACLE_TEXT_LIMIT || data->contents.data == NULL ||
        data->contents.size > NARROW_ORACLE_MEMORY_SIZE - data_base ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value ||
        !wide_oracle_relocate_text_with_data(object, text, data, data_base, relocated_text,
                                             WIDE_ORACLE_TEXT_LIMIT)) {
        return 0;
    }
    (void)memset(&machine, 0xcd, sizeof(machine));
    (void)memcpy(machine.memory + data_base, data->contents.data, data->contents.size);
    machine.registers[NARROW_ORACLE_ESP] = NARROW_ORACLE_INITIAL_ESP;
    machine.registers[NARROW_ORACLE_EBP] = 96u;
    if (!narrow_oracle_write_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u,
                                    WIDE_ORACLE_RETURN_SENTINEL) ||
        !wide_value_oracle_run(job, ctool_bytes(relocated_text, text->contents.size), symbol,
                               &machine, 1u) ||
        machine.registers[NARROW_ORACLE_ESP] != NARROW_ORACLE_INITIAL_ESP ||
        machine.registers[NARROW_ORACLE_EBP] != 96u ||
        machine.registers[NARROW_ORACLE_EAX] != expected_low ||
        machine.registers[NARROW_ORACLE_EDX] != expected_high ||
        !narrow_oracle_read_memory(&machine, NARROW_ORACLE_INITIAL_ESP, 32u, &observed) ||
        observed != WIDE_ORACLE_RETURN_SENTINEL ||
        memcmp(machine.memory + data_base, data->contents.data, data->contents.size) != 0 ||
        !narrow_oracle_read_memory(&machine, data_base - 4u, 32u, &observed) ||
        observed != 0xcdcdcdcdu ||
        !narrow_oracle_read_memory(&machine, data_base + data->contents.size, 32u, &observed) ||
        observed != 0xcdcdcdcdu) {
        return 0;
    }
    return 1;
}

int validate_wide_value_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                 const ctool_elf32_symbol_t *symbol, ctool_u32 expected_copies,
                                 ctool_u32 expected_zeroes) {
    ctool_u32 cursor = 0u;
    ctool_u32 copies = 0u;
    ctool_u32 zeroes = 0u;
    ctool_u32 clears = 0u;
    ctool_u32 returns = 0u;
    if (job == NULL || text == NULL || symbol == NULL || symbol->size == 0u ||
        symbol->value > text->contents.size || symbol->size > text->contents.size - symbol->value) {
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
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_MOVSB) {
            if (decoded.instruction.prefixes != CTOOL_X86_PREFIX_REP) {
                return 0;
            }
            copies++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_STOSB) {
            if (decoded.instruction.prefixes != CTOOL_X86_PREFIX_REP) {
                return 0;
            }
            zeroes++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_CLD) {
            clears++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            returns++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != symbol->size || copies != expected_copies || zeroes != expected_zeroes ||
        clears != expected_copies + expected_zeroes || returns != 1u) {
        (void)fprintf(stderr,
                      "wide value function inventory differs: copies=%u/%u "
                      "zeroes=%u/%u clears=%u returns=%u cursor=%u/%u\n",
                      (unsigned int)copies, (unsigned int)expected_copies, (unsigned int)zeroes,
                      (unsigned int)expected_zeroes, (unsigned int)clears, (unsigned int)returns,
                      (unsigned int)cursor, (unsigned int)symbol->size);
        return 0;
    }
    return 1;
}

static int validate_wide_value_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const struct {
        const char *name;
        ctool_u32 copies;
        ctool_u32 zeroes;
    } expected[] = {
        {"get_cpu_freq", 1u, 0u},         {"load_pointer", 1u, 0u},   {"local_round_trip", 3u, 0u},
        {"assign_pointer", 2u, 0u},       {"chain_pointer", 3u, 0u},  {"load_member", 1u, 0u},
        {"aggregate_round_trip", 3u, 1u}, {"load_index", 1u, 0u},     {"block_static", 1u, 0u},
        {"volatile_round_trip", 3u, 0u},  {"discard_pointer", 1u, 0u}};

    static const ctool_u8 expected_data[] = {0x88u, 0x77u, 0x66u, 0x55u, 0x44u, 0x33u,
                                             0x22u, 0x11u, 0x11u, 0x00u, 0xffu, 0xeeu,
                                             0xddu, 0xccu, 0xbbu, 0xaau};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *frequency = obj_test_find_symbol(object, "tsc_freq");
    const ctool_elf32_symbol_t *block_value = obj_test_find_symbol(object, ".LBS2.value");
    const ctool_elf32_symbol_t *functions[sizeof(expected) / sizeof(expected[0])];
    ctool_u32 frequency_relocations = 0u;
    ctool_u32 block_relocations = 0u;
    ctool_u32 index;
    for (index = 0u; index < (ctool_u32)(sizeof(functions) / sizeof(functions[0])); index++) {
        functions[index] = obj_test_find_symbol(object, expected[index].name);
        if (!wide_function_symbol_is_valid(object, text, functions[index])) {
            (void)fprintf(stderr, "wide value function %s differs\n", expected[index].name);
            return 0;
        }
    }
    if (text == NULL || data == NULL || rel_text == NULL || frequency == NULL ||
        block_value == NULL || data->contents.data == NULL ||
        data->contents.size != sizeof(expected_data) ||
        memcmp(data->contents.data, expected_data, sizeof(expected_data)) != 0 ||
        text->contents.size != 819u || structure_text_fingerprint(text->contents) != 0x34748692u ||
        object->symbol_count != 14u || object->symbols == NULL ||
        !obj_test_symbol_matches(frequency, frequency->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 data->file_index, 0u, 8u) ||
        !obj_test_symbol_matches(block_value, block_value->file_index, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 data->file_index, 8u, 8u) ||
        text->relocation_count != 2u || object->relocation_count != 2u) {
        (void)fprintf(stderr,
                      "wide value object inventory differs: text=%u fingerprint=%08x "
                      "symbols=%u block=%u\n",
                      text == NULL ? 0u : (unsigned int)text->contents.size,
                      text == NULL ? 0u : (unsigned int)structure_text_fingerprint(text->contents),
                      (unsigned int)object->symbol_count, block_value == NULL ? 0u : 1u);
        return 0;
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        const ctool_elf32_symbol_t *target =
            obj_test_find_symbol_file_index(object, relocation->symbol_file_index);
        if (relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->type != CTOOL_ELF32_R_386_32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != 0 || target == NULL ||
            target->type != CTOOL_ELF32_SYMBOL_OBJECT ||
            target->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            target->section_file_index != data->file_index || target->size != 8u) {
            return 0;
        }
        if (target->file_index == frequency->file_index) {
            ctool_u32 relative;
            if (relocation->offset < functions[0]->value) {
                return 0;
            }
            relative = relocation->offset - functions[0]->value;
            if (relative > functions[0]->size || 4u > functions[0]->size - relative) {
                return 0;
            }
            frequency_relocations++;
        } else if (target->file_index == block_value->file_index) {
            ctool_u32 relative;
            if (relocation->offset < functions[8]->value) {
                return 0;
            }
            relative = relocation->offset - functions[8]->value;
            if (relative > functions[8]->size || 4u > functions[8]->size - relative) {
                return 0;
            }
            block_relocations++;
        } else {
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(functions) / sizeof(functions[0])); index++) {
        if (!validate_wide_value_function(job, text, functions[index], expected[index].copies,
                                          expected[index].zeroes)) {
            (void)fprintf(stderr, "wide value decoder %s differs\n", expected[index].name);
            return 0;
        }
    }
    return frequency_relocations == 1u && block_relocations == 1u &&
                   wide_file_value_oracle_execute(job, object, text, data, functions[0],
                                                  0x55667788u, 0x11223344u) &&
                   wide_file_value_oracle_execute(job, object, text, data, functions[8],
                                                  0xeeff0011u, 0xaabbccddu) &&
                   wide_value_oracle_execute(job, text, functions[3], CTOOL_FALSE, 2u, 0x89abcdefu,
                                             0x01234567u) &&
                   wide_value_oracle_execute(job, text, functions[4], CTOOL_TRUE, 3u, 0x76543210u,
                                             0xfedcba98u)
               ? 1
               : 0;
}

int run_wide_value_object(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *failure = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t atomic_unit;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&atomic_unit, 0, sizeof(atomic_unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_object_sources_are_unchanged(job) ||
        !obj_test_parse_source(job, "/wide-value-object.c", wide_value_object_source, &unit) ||
        !obj_test_parse_source(job, "/wide-atomic-object.c", wide_atomic_object_source,
                               &atomic_unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "wide value object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first wide value object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat wide value object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "wide value objects are not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/wide-value-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read wide value object") ||
        !validate_wide_value_object(job, &object) ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &atomic_unit, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type", "wide atomic object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    if (failure != (ctool_buffer_t *)0) {
        ctool_buffer_close(failure);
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
        (void)puts("wide-objects: ok");
        return 0;
    }
    return 1;
}

int validate_wide_parameter_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u32 relocation_callers[] = {2u, 3u, 4u, 6u, 8u};
    static const ctool_u32 relocation_targets[] = {0u, 1u, 1u, 5u, 7u};
    static const ctool_elf32_relocation_type_t relocation_types[] = {
        CTOOL_ELF32_R_386_PC32, CTOOL_ELF32_R_386_PC32, CTOOL_ELF32_R_386_32,
        CTOOL_ELF32_R_386_PC32, CTOOL_ELF32_R_386_PC32};
    static const int relocation_addends[] = {-4, -4, 0, -4, -4};

    static const struct {
        const char *name;
        ctool_u32 copies;
        ctool_u32 zeroes;
        ctool_u32 calls;
    } expected[] = {{"pass_wide", 1u, 0u, 0u},           {"choose_wide", 2u, 0u, 0u},
                    {"call_wide", 2u, 1u, 1u},           {"call_mixed", 4u, 1u, 1u},
                    {"call_indirect", 4u, 1u, 1u},       {"variadic_named", 1u, 0u, 0u},
                    {"call_variadic_named", 2u, 1u, 1u}, {"read_after_wide", 0u, 0u, 0u},
                    {"call_read_after_wide", 2u, 1u, 1u}};

    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *functions[sizeof(expected) / sizeof(expected[0])];
    const ctool_u32 first_low = 0x55667788u;
    const ctool_u32 first_high = 0x11223344u;
    const ctool_u32 second_low = 0xeeff0011u;
    const ctool_u32 second_high = 0xaabbccddu;
    const ctool_u32 pass_arguments[] = {first_low, first_high};
    const ctool_u32 choose_first_arguments[] = {0u,          first_low,  first_high,
                                                0x12345678u, second_low, second_high};
    const ctool_u32 choose_second_arguments[] = {1u,          first_low,  first_high,
                                                 0x87654321u, second_low, second_high};
    const ctool_u32 mixed_arguments[] = {first_low, first_high, second_low, second_high};
    const ctool_u32 indirect_first_arguments[] = {0u, first_low, first_high, second_low,
                                                  second_high};
    const ctool_u32 indirect_second_arguments[] = {1u, first_low, first_high, second_low,
                                                   second_high};
    const ctool_u32 variadic_named_arguments[] = {first_low, first_high, 0x2468ace0u};
    ctool_u32 low;
    ctool_u32 high;
    ctool_u32 index;
    if (job == NULL || object == NULL || text == NULL || rel_text == NULL ||
        text->contents.data == NULL || text->contents.size == 0u || object->symbol_count != 10u ||
        object->symbols == NULL || object->relocation_count != 5u || object->relocations == NULL ||
        text->relocation_count != 5u) {
        (void)fprintf(stderr, "wide parameter object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(expected) / sizeof(expected[0])); index++) {
        functions[index] = obj_test_find_symbol(object, expected[index].name);
        if (!wide_function_symbol_is_valid(object, text, functions[index]) ||
            !validate_wide_value_function(job, text, functions[index], expected[index].copies,
                                          expected[index].zeroes) ||
            !validate_call_alignment_function(job, text, functions[index], expected[index].calls,
                                              0u, 0u, 0u, 0u, expected[index].name)) {
            (void)fprintf(stderr, "wide parameter function %s differs\n", expected[index].name);
            return 0;
        }
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        const ctool_elf32_symbol_t *caller = functions[relocation_callers[index]];
        const ctool_elf32_symbol_t *expected_target = functions[relocation_targets[index]];
        const ctool_elf32_symbol_t *target =
            obj_test_find_symbol_file_index(object, relocation->symbol_file_index);
        if (relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->entry_index != index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->addend_known != CTOOL_TRUE || caller->size < 4u ||
            relocation->offset < caller->value ||
            relocation->offset - caller->value > caller->size - 4u || target == NULL ||
            target->file_index != expected_target->file_index ||
            target->section_file_index != text->file_index ||
            target->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            relocation->type != (ctool_u32)relocation_types[index] ||
            relocation->addend != relocation_addends[index]) {
            (void)fprintf(stderr, "wide parameter relocation %u caller/target differs\n",
                          (unsigned int)index);
            return 0;
        }
    }
    return wide_oracle_execute_arguments(
               job, object, text, functions[0], pass_arguments,
               (ctool_u32)(sizeof(pass_arguments) / sizeof(pass_arguments[0])), &low, &high) &&
                   low == first_low && high == first_high &&
                   wide_oracle_execute_arguments(job, object, text, functions[7],
                                                 variadic_named_arguments,
                                                 (ctool_u32)(sizeof(variadic_named_arguments) /
                                                             sizeof(variadic_named_arguments[0])),
                                                 &low, &high) &&
                   low == 0x2468ace0u &&
                   wide_oracle_execute_arguments(
                       job, object, text, functions[8], pass_arguments,
                       (ctool_u32)(sizeof(pass_arguments) / sizeof(pass_arguments[0])), &low,
                       &high) &&
                   low == 0x13579bdfu &&
                   wide_oracle_execute_arguments(job, object, text, functions[1],
                                                 choose_first_arguments,
                                                 (ctool_u32)(sizeof(choose_first_arguments) /
                                                             sizeof(choose_first_arguments[0])),
                                                 &low, &high) &&
                   low == first_low && high == first_high &&
                   wide_oracle_execute_arguments(job, object, text, functions[1],
                                                 choose_second_arguments,
                                                 (ctool_u32)(sizeof(choose_second_arguments) /
                                                             sizeof(choose_second_arguments[0])),
                                                 &low, &high) &&
                   low == second_low && high == second_high &&
                   wide_oracle_execute_arguments(job, object, text, functions[5],
                                                 variadic_named_arguments,
                                                 (ctool_u32)(sizeof(variadic_named_arguments) /
                                                             sizeof(variadic_named_arguments[0])),
                                                 &low, &high) &&
                   low == first_low && high == first_high &&
                   wide_oracle_execute_arguments(
                       job, object, text, functions[6], pass_arguments,
                       (ctool_u32)(sizeof(pass_arguments) / sizeof(pass_arguments[0])), &low,
                       &high) &&
                   low == first_low && high == first_high &&
                   wide_oracle_execute_arguments(
                       job, object, text, functions[2], pass_arguments,
                       (ctool_u32)(sizeof(pass_arguments) / sizeof(pass_arguments[0])), &low,
                       &high) &&
                   low == first_low && high == first_high &&
                   wide_oracle_execute_arguments(
                       job, object, text, functions[3], mixed_arguments,
                       (ctool_u32)(sizeof(mixed_arguments) / sizeof(mixed_arguments[0])), &low,
                       &high) &&
                   low == second_low && high == second_high &&
                   wide_oracle_execute_arguments(job, object, text, functions[4],
                                                 indirect_first_arguments,
                                                 (ctool_u32)(sizeof(indirect_first_arguments) /
                                                             sizeof(indirect_first_arguments[0])),
                                                 &low, &high) &&
                   low == first_low && high == first_high &&
                   wide_oracle_execute_arguments(job, object, text, functions[4],
                                                 indirect_second_arguments,
                                                 (ctool_u32)(sizeof(indirect_second_arguments) /
                                                             sizeof(indirect_second_arguments[0])),
                                                 &low, &high) &&
                   low == second_low && high == second_high
               ? 1
               : 0;
}

int expect_wide_oracle_result(ctool_job_t *job, const ctool_elf32_object_t *object,
                              const ctool_elf32_section_t *text, const char *symbol_name,
                              const ctool_u32 *arguments, ctool_u32 argument_count,
                              ctool_u32 expected_low, ctool_u32 expected_high,
                              const char *context) {
    const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, symbol_name);
    ctool_u32 low;
    ctool_u32 high;
    if (!wide_function_symbol_is_valid(object, text, symbol) ||
        !wide_oracle_execute_arguments(job, object, text, symbol, arguments, argument_count, &low,
                                       &high) ||
        low != expected_low || high != expected_high) {
        (void)fprintf(stderr, "%s: wide execution result differs\n", context);
        return 0;
    }
    return 1;
}

int expect_wide_oracle_low_result(ctool_job_t *job, const ctool_elf32_object_t *object,
                                  const ctool_elf32_section_t *text, const char *symbol_name,
                                  const ctool_u32 *arguments, ctool_u32 argument_count,
                                  ctool_u32 expected_low, const char *context) {
    const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, symbol_name);
    ctool_u32 low = 0u;
    ctool_u32 ignored_high = 0u;
    ctool_bool executed =
        wide_function_symbol_is_valid(object, text, symbol) &&
                wide_oracle_execute_arguments(job, object, text, symbol, arguments, argument_count,
                                              &low, &ignored_high)
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    if (executed == CTOOL_FALSE || low != expected_low) {
        (void)fprintf(stderr, "%s: scalar execution result differs: %u/%08x/%08x\n", context,
                      (unsigned int)executed, (unsigned int)low, (unsigned int)expected_low);
        return 0;
    }
    return 1;
}
