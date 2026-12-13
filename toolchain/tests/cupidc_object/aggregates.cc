/**
 * @file aggregates.cc
 * @brief Check initializer stores and runtime string copies.
 *
 * Track register and stack writes so each initializer lands in its expected
 * slot.
 */

#include "contract.h"
#include "modes.h"
#include "symbolic.h"

static const char active_zero_record_initializer[] = "  ctool_c_type_node_t node = {0};";

static const char active_serial_hex_initializer[] = "    const char hex[] = \"0123456789abcdef\";";

typedef struct {
    ctool_i32 relative_offset;
    aggregate_symbolic_kind_t value_kind;
    ctool_u32 value_bits;
} aggregate_expected_store_t;

aggregate_symbolic_value_t aggregate_unknown_value(void) {
    aggregate_symbolic_value_t value;
    (void)memset(&value, 0, sizeof(value));
    value.kind = AGGREGATE_SYMBOLIC_UNKNOWN;
    return value;
}

int aggregate_gpr_index(ctool_x86_reg_t reg, ctool_u32 *index_out) {
    if (reg.class_id != CTOOL_X86_REG_GPR32 || reg.index >= 8u) {
        return 0;
    }
    *index_out = reg.index;
    return 1;
}

int aggregate_register_is(ctool_x86_reg_t reg, ctool_u32 index) {
    return reg.class_id == CTOOL_X86_REG_GPR32 && reg.index == index ? 1 : 0;
}

int aggregate_memory_frame_offset(const ctool_x86_memory_t *memory,
                                  const aggregate_symbolic_value_t registers[8],
                                  ctool_i32 *offset_out) {
    int64_t offset;
    ctool_u32 base_index;
    if (memory == NULL || memory->address_bits != 32u ||
        memory->index.class_id != CTOOL_X86_REG_NONE ||
        memory->displacement.kind != CTOOL_X86_VALUE_CONSTANT) {
        return 0;
    }
    if (aggregate_register_is(memory->base, 5u)) {
        offset = 0;
    } else if (aggregate_gpr_index(memory->base, &base_index) != 0 &&
               registers[base_index].kind == AGGREGATE_SYMBOLIC_FRAME_ADDRESS) {
        offset = registers[base_index].frame_offset;
    } else {
        return 0;
    }
    offset += (ctool_i32)memory->displacement.bits;
    if (offset < INT32_MIN || offset > INT32_MAX) {
        return 0;
    }
    *offset_out = (ctool_i32)offset;
    return 1;
}

aggregate_symbolic_value_t aggregate_read_operand(const ctool_x86_operand_t *operand,
                                                  const aggregate_symbolic_value_t registers[8]) {
    aggregate_symbolic_value_t value = aggregate_unknown_value();
    ctool_u32 index;
    if (operand == NULL) {
        return value;
    }
    if (operand->kind == CTOOL_X86_OPERAND_REGISTER &&
        aggregate_gpr_index(operand->as.reg, &index) != 0) {
        return registers[index];
    }
    if (operand->kind == CTOOL_X86_OPERAND_IMMEDIATE &&
        operand->as.value.kind == CTOOL_X86_VALUE_CONSTANT) {
        value.kind = AGGREGATE_SYMBOLIC_CONSTANT;
        value.bits = operand->as.value.bits;
    }
    return value;
}

int aggregate_adjust_symbolic_value(aggregate_symbolic_value_t *value, ctool_i32 amount) {
    int64_t adjusted;
    if (value->kind == AGGREGATE_SYMBOLIC_FRAME_ADDRESS) {
        adjusted = (int64_t)value->frame_offset + (int64_t)amount;
        if (adjusted < INT32_MIN || adjusted > INT32_MAX) {
            return 0;
        }
        value->frame_offset = (ctool_i32)adjusted;
        return 1;
    }
    if (value->kind == AGGREGATE_SYMBOLIC_CONSTANT) {
        value->bits += (ctool_u32)amount;
        return 1;
    }
    *value = aggregate_unknown_value();
    return 1;
}

static int validate_aggregate_initializer_function(
    ctool_job_t *job, const ctool_elf32_section_t *text, const ctool_elf32_symbol_t *function,
    ctool_u32 expected_zero_bytes, const aggregate_expected_store_t *expected_stores,
    ctool_u32 expected_store_count, ctool_u32 expected_call_count, const char *context) {
    aggregate_symbolic_value_t registers[8];
    aggregate_symbolic_value_t stack[AGGREGATE_SYMBOLIC_STACK_LIMIT];
    ctool_u32 stack_depth = 0u;
    ctool_u32 cursor = 0u;
    ctool_u32 call_count = 0u;
    ctool_u32 store_count = 0u;
    ctool_u32 zero_count = 0u;
    ctool_u32 edi_push_count = 0u;
    ctool_u32 edi_pop_count = 0u;
    ctool_u32 edi_push_cursor = CTOOL_C_AST_NONE;
    ctool_u32 edi_pop_cursor = CTOOL_C_AST_NONE;
    ctool_u32 stos_cursor = CTOOL_C_AST_NONE;
    ctool_i32 zero_start = 0;
    int cld_ready = 0;
    ctool_u32 index;
    if (text == NULL || function == NULL || text->contents.data == NULL ||
        function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        function->section_file_index != text->file_index || function->value > text->contents.size ||
        function->size > text->contents.size - function->value) {
        (void)fprintf(stderr, "%s: function range differs\n", context);
        return 0;
    }
    for (index = 0u; index < 8u; index++) {
        registers[index] = aggregate_unknown_value();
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
            (void)fprintf(stderr, "%s: decode failed at byte %u\n", context, cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_PUSH && instruction->operand_count == 1u) {
            if (stack_depth >= AGGREGATE_SYMBOLIC_STACK_LIMIT) {
                (void)fprintf(stderr, "%s: symbolic stack overflowed\n", context);
                return 0;
            }
            stack[stack_depth++] = aggregate_read_operand(&instruction->operands[0], registers);
            if (instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                aggregate_register_is(instruction->operands[0].as.reg, 7u)) {
                edi_push_count++;
                if (edi_push_cursor == CTOOL_C_AST_NONE) {
                    edi_push_cursor = cursor;
                }
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_POP && instruction->operand_count == 1u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            if (stack_depth == 0u ||
                aggregate_gpr_index(instruction->operands[0].as.reg, &destination) == 0) {
                (void)fprintf(stderr, "%s: symbolic stack underflowed\n", context);
                return 0;
            }
            registers[destination] = stack[--stack_depth];
            if (destination == 7u) {
                edi_pop_count++;
                edi_pop_cursor = cursor;
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_LEA && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_MEMORY) {
            ctool_u32 destination;
            ctool_i32 frame_offset;
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) == 0) {
                return 0;
            }
            if (aggregate_memory_frame_offset(&instruction->operands[1].as.memory, registers,
                                              &frame_offset) != 0) {
                registers[destination].kind = AGGREGATE_SYMBOLIC_FRAME_ADDRESS;
                registers[destination].frame_offset = frame_offset;
                registers[destination].bits = 0u;
            } else {
                registers[destination] = aggregate_unknown_value();
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u) {
            const ctool_x86_operand_t *destination = &instruction->operands[0];
            const ctool_x86_operand_t *source = &instruction->operands[1];
            if (destination->kind == CTOOL_X86_OPERAND_REGISTER) {
                ctool_u32 destination_index;
                if (aggregate_gpr_index(destination->as.reg, &destination_index) != 0) {
                    registers[destination_index] = aggregate_read_operand(source, registers);
                }
            } else if (destination->kind == CTOOL_X86_OPERAND_MEMORY) {
                aggregate_symbolic_value_t stored = aggregate_read_operand(source, registers);
                ctool_i32 frame_offset;
                if ((stored.kind == AGGREGATE_SYMBOLIC_CALL ||
                     stored.kind == AGGREGATE_SYMBOLIC_CONSTANT) &&
                    aggregate_memory_frame_offset(&destination->as.memory, registers,
                                                  &frame_offset) != 0) {
                    int64_t relative = (int64_t)frame_offset - (int64_t)zero_start;
                    if (zero_count != 1u || store_count >= expected_store_count ||
                        destination->width_bits != 32u || relative < INT32_MIN ||
                        relative > INT32_MAX ||
                        expected_stores[store_count].relative_offset != (ctool_i32)relative ||
                        expected_stores[store_count].value_kind != stored.kind ||
                        expected_stores[store_count].value_bits != stored.bits) {
                        (void)fprintf(stderr, "%s: scalar store %u differs at frame offset %d\n",
                                      context, store_count, frame_offset);
                        return 0;
                    }
                    store_count++;
                }
            }
        } else if ((instruction->mnemonic == CTOOL_X86_MN_ADD ||
                    instruction->mnemonic == CTOOL_X86_MN_SUB) &&
                   instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            aggregate_symbolic_value_t amount =
                aggregate_read_operand(&instruction->operands[1], registers);
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) != 0) {
                if (instruction->mnemonic == CTOOL_X86_MN_SUB &&
                    instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER &&
                    aggregate_register_is(instruction->operands[1].as.reg, destination)) {
                    registers[destination].kind = AGGREGATE_SYMBOLIC_CONSTANT;
                    registers[destination].bits = 0u;
                } else if (amount.kind == AGGREGATE_SYMBOLIC_CONSTANT &&
                           aggregate_adjust_symbolic_value(&registers[destination],
                                                           instruction->mnemonic == CTOOL_X86_MN_ADD
                                                               ? (ctool_i32)amount.bits
                                                               : -(ctool_i32)amount.bits) == 0) {
                    return 0;
                } else if (amount.kind != AGGREGATE_SYMBOLIC_CONSTANT) {
                    registers[destination] = aggregate_unknown_value();
                }
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_XOR && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) != 0) {
                if (aggregate_register_is(instruction->operands[1].as.reg, destination)) {
                    registers[destination].kind = AGGREGATE_SYMBOLIC_CONSTANT;
                    registers[destination].bits = 0u;
                } else {
                    registers[destination] = aggregate_unknown_value();
                }
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_CALL) {
            if (zero_count != 1u || call_count >= expected_call_count) {
                (void)fprintf(stderr, "%s: call ordering differs\n", context);
                return 0;
            }
            call_count++;
            registers[0].kind = AGGREGATE_SYMBOLIC_CALL;
            registers[0].bits = call_count;
            registers[1] = aggregate_unknown_value();
            registers[2] = aggregate_unknown_value();
        } else if (instruction->mnemonic == CTOOL_X86_MN_CLD) {
            cld_ready = 1;
        } else if (instruction->mnemonic == CTOOL_X86_MN_STOSB ||
                   instruction->mnemonic == CTOOL_X86_MN_STOSW ||
                   instruction->mnemonic == CTOOL_X86_MN_STOSD) {
            int64_t zero_bytes;
            ctool_u32 zero_width = instruction->mnemonic == CTOOL_X86_MN_STOSB
                                       ? 1u
                                       : (instruction->mnemonic == CTOOL_X86_MN_STOSW ? 2u : 4u);
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP || cld_ready == 0 ||
                zero_count != 0u || registers[7].kind != AGGREGATE_SYMBOLIC_FRAME_ADDRESS ||
                registers[1].kind != AGGREGATE_SYMBOLIC_CONSTANT ||
                registers[0].kind != AGGREGATE_SYMBOLIC_CONSTANT || registers[0].bits != 0u) {
                (void)fprintf(stderr, "%s: REP STOS zeroing shape differs\n", context);
                return 0;
            }
            zero_bytes = (int64_t)registers[1].bits * zero_width;
            if (zero_bytes != expected_zero_bytes) {
                (void)fprintf(stderr, "%s: expected %u zeroed bytes, got %lld\n", context,
                              expected_zero_bytes, (long long)zero_bytes);
                return 0;
            }
            zero_start = registers[7].frame_offset;
            stos_cursor = cursor;
            zero_count++;
            cld_ready = 0;
            if (aggregate_adjust_symbolic_value(&registers[7], (ctool_i32)expected_zero_bytes) ==
                0) {
                return 0;
            }
            registers[1].bits = 0u;
        }
        cursor += decoded.consumed;
    }
    if (cursor != function->size || zero_count != 1u || store_count != expected_store_count ||
        call_count != expected_call_count || edi_push_count != 1u || edi_pop_count != 1u ||
        edi_push_cursor == CTOOL_C_AST_NONE || edi_pop_cursor == CTOOL_C_AST_NONE ||
        stos_cursor == CTOOL_C_AST_NONE || edi_push_cursor >= stos_cursor ||
        edi_pop_cursor <= stos_cursor) {
        (void)fprintf(stderr, "%s: initializer instruction inventory differs\n", context);
        return 0;
    }
    return 1;
}

static int validate_aggregate_initializer_object(ctool_job_t *job,
                                                 const ctool_elf32_object_t *object) {
    static const char *const call_names[] = {"first_leaf", "second_leaf", "third_leaf",
                                             "fourth_leaf"};
    static const aggregate_expected_store_t path_stores[] = {{32, AGGREGATE_SYMBOLIC_CALL, 1u},
                                                             {24, AGGREGATE_SYMBOLIC_CALL, 2u},
                                                             {12, AGGREGATE_SYMBOLIC_CALL, 3u},
                                                             {0, AGGREGATE_SYMBOLIC_CALL, 4u}};
    static const aggregate_expected_store_t zero_record_stores[] = {
        {0, AGGREGATE_SYMBOLIC_CONSTANT, 0u}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *paths = obj_test_find_symbol(object, "aggregate_paths");
    const ctool_elf32_symbol_t *zero_record = obj_test_find_symbol(object, "active_zero_record");
    const ctool_elf32_symbol_t *call_symbols[4];
    ctool_u32 index;
    if (text == NULL || rel_text == NULL || paths == NULL || zero_record == NULL ||
        text->contents.data == NULL || object->symbol_count != 7u ||
        object->relocation_count != 4u || text->relocation_count != 4u ||
        object->relocations == NULL ||
        !obj_test_symbol_matches(paths, 5u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u, paths->size) ||
        !obj_test_symbol_matches(zero_record, 6u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, paths->size, zero_record->size) ||
        paths->size == 0u || zero_record->size == 0u ||
        text->contents.size != paths->size + zero_record->size) {
        (void)fprintf(stderr, "aggregate initializer object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < 4u; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        call_symbols[index] = obj_test_find_symbol(object, call_names[index]);
        if (!obj_test_symbol_matches(call_symbols[index], index + 1u, CTOOL_ELF32_BIND_GLOBAL,
                                     CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                     CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
            relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->entry_index != index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->offset <= paths->value ||
            relocation->offset > paths->value + paths->size - 4u ||
            relocation->symbol_file_index != call_symbols[index]->file_index ||
            relocation->type != CTOOL_ELF32_R_386_PC32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != -4 ||
            (index != 0u && relocation->offset <= object->relocations[index - 1u].offset)) {
            (void)fprintf(stderr, "aggregate initializer call relocation %u differs\n", index);
            return 0;
        }
    }
    return validate_aggregate_initializer_function(
               job, text, paths, 40u, path_stores,
               (ctool_u32)(sizeof(path_stores) / sizeof(path_stores[0])), 4u, "aggregate_paths") &&
           validate_aggregate_initializer_function(
               job, text, zero_record, 16u, zero_record_stores,
               (ctool_u32)(sizeof(zero_record_stores) / sizeof(zero_record_stores[0])), 0u,
               "active_zero_record");
}

static int validate_runtime_string_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                            const ctool_elf32_symbol_t *function,
                                            ctool_u32 expected_zero_bytes,
                                            ctool_u32 expected_copy_bytes, const char *context) {
    aggregate_symbolic_value_t registers[8];
    aggregate_symbolic_value_t stack[AGGREGATE_SYMBOLIC_STACK_LIMIT];
    ctool_u32 stack_depth = 0u;
    ctool_u32 cursor = 0u;
    ctool_u32 zero_count = 0u;
    ctool_u32 copy_count = 0u;
    ctool_u32 return_count = 0u;
    ctool_u32 edi_push_count = 0u;
    ctool_u32 edi_pop_count = 0u;
    ctool_u32 esi_push_count = 0u;
    ctool_u32 esi_pop_count = 0u;
    int cld_ready = 0;
    ctool_u32 index;
    if (job == (ctool_job_t *)0 || text == NULL || function == NULL ||
        text->contents.data == NULL || function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        function->section_file_index != text->file_index || function->value > text->contents.size ||
        function->size > text->contents.size - function->value) {
        return 0;
    }
    for (index = 0u; index < 8u; index++) {
        registers[index] = aggregate_unknown_value();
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
            (void)fprintf(stderr, "%s: decode failed at byte %u\n", context, cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_PUSH && instruction->operand_count == 1u) {
            if (stack_depth >= AGGREGATE_SYMBOLIC_STACK_LIMIT) {
                (void)fprintf(stderr, "%s: symbolic stack overflowed\n", context);
                return 0;
            }
            stack[stack_depth++] = aggregate_read_operand(&instruction->operands[0], registers);
            if (instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER) {
                if (aggregate_register_is(instruction->operands[0].as.reg, 7u)) {
                    edi_push_count++;
                } else if (aggregate_register_is(instruction->operands[0].as.reg, 6u)) {
                    esi_push_count++;
                }
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_POP && instruction->operand_count == 1u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            if (stack_depth == 0u ||
                aggregate_gpr_index(instruction->operands[0].as.reg, &destination) == 0) {
                (void)fprintf(stderr, "%s: symbolic stack underflowed\n", context);
                return 0;
            }
            registers[destination] = stack[--stack_depth];
            if (destination == 7u) {
                edi_pop_count++;
            } else if (destination == 6u) {
                esi_pop_count++;
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_LEA && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_MEMORY) {
            ctool_u32 destination;
            ctool_i32 frame_offset;
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) == 0) {
                return 0;
            }
            if (aggregate_memory_frame_offset(&instruction->operands[1].as.memory, registers,
                                              &frame_offset) != 0) {
                registers[destination].kind = AGGREGATE_SYMBOLIC_FRAME_ADDRESS;
                registers[destination].frame_offset = frame_offset;
                registers[destination].bits = 0u;
            } else {
                registers[destination] = aggregate_unknown_value();
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) != 0) {
                registers[destination] =
                    aggregate_read_operand(&instruction->operands[1], registers);
            }
        } else if ((instruction->mnemonic == CTOOL_X86_MN_ADD ||
                    instruction->mnemonic == CTOOL_X86_MN_SUB) &&
                   instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            aggregate_symbolic_value_t amount =
                aggregate_read_operand(&instruction->operands[1], registers);
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) != 0) {
                if (instruction->mnemonic == CTOOL_X86_MN_SUB &&
                    instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER &&
                    aggregate_register_is(instruction->operands[1].as.reg, destination)) {
                    registers[destination].kind = AGGREGATE_SYMBOLIC_CONSTANT;
                    registers[destination].bits = 0u;
                } else if (amount.kind == AGGREGATE_SYMBOLIC_CONSTANT) {
                    if (aggregate_adjust_symbolic_value(&registers[destination],
                                                        instruction->mnemonic == CTOOL_X86_MN_ADD
                                                            ? (ctool_i32)amount.bits
                                                            : -(ctool_i32)amount.bits) == 0) {
                        return 0;
                    }
                } else {
                    registers[destination] = aggregate_unknown_value();
                }
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_XOR && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) != 0) {
                if (aggregate_register_is(instruction->operands[1].as.reg, destination)) {
                    registers[destination].kind = AGGREGATE_SYMBOLIC_CONSTANT;
                    registers[destination].bits = 0u;
                } else {
                    registers[destination] = aggregate_unknown_value();
                }
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_CLD) {
            cld_ready = 1;
        } else if (instruction->mnemonic == CTOOL_X86_MN_STOSB) {
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP || cld_ready == 0 ||
                expected_zero_bytes == 0u || zero_count != 0u ||
                registers[7].kind != AGGREGATE_SYMBOLIC_FRAME_ADDRESS ||
                registers[1].kind != AGGREGATE_SYMBOLIC_CONSTANT ||
                registers[1].bits != expected_zero_bytes ||
                registers[0].kind != AGGREGATE_SYMBOLIC_CONSTANT || registers[0].bits != 0u) {
                (void)fprintf(stderr, "%s: string destination zeroing differs\n", context);
                return 0;
            }
            zero_count++;
            cld_ready = 0;
            registers[1].bits = 0u;
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOVSB) {
            if (instruction->prefixes != CTOOL_X86_PREFIX_REP || cld_ready == 0 ||
                expected_copy_bytes == 0u || copy_count != 0u ||
                registers[1].kind != AGGREGATE_SYMBOLIC_CONSTANT ||
                registers[1].bits != expected_copy_bytes ||
                (expected_zero_bytes != 0u && zero_count != 1u)) {
                (void)fprintf(stderr, "%s: retained string copy differs\n", context);
                return 0;
            }
            copy_count++;
            cld_ready = 0;
            registers[1].bits = 0u;
        } else if (instruction->mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != function->size || return_count != 1u ||
        zero_count != (expected_zero_bytes == 0u ? 0u : 1u) ||
        copy_count != (expected_copy_bytes == 0u ? 0u : 1u) ||
        edi_push_count != zero_count + copy_count || edi_pop_count != edi_push_count ||
        esi_push_count != copy_count || esi_pop_count != esi_push_count) {
        (void)fprintf(stderr, "%s: runtime string inventory differs\n", context);
        return 0;
    }
    return 1;
}

static int validate_runtime_string_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_rodata[] = {'a', 'b', 'c', 0u,  'h', 'i', 0u,  'C', 'u', 'p',
                                               'i', 'd', 0u,  'C', 'u', 'p', 'i', 'd', 0u};
    static const char *const function_names[] = {"string_leaf", "string_tail", "string_address",
                                                 "string_compound"};
    static const char *const literal_names[] = {".LC0", ".LC1", ".LC2", ".LC3"};
    static const ctool_u32 literal_offsets[] = {0u, 4u, 7u, 13u};
    static const ctool_u32 literal_sizes[] = {4u, 3u, 6u, 6u};
    static const ctool_u32 zero_sizes[] = {8u, 6u, 0u, 6u};
    static const ctool_u32 copy_sizes[] = {4u, 3u, 0u, 6u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    ctool_u32 index;
    if (job == (ctool_job_t *)0 || text == NULL || rodata == NULL || rel_text == NULL ||
        text->contents.data == NULL || rodata->contents.data == NULL ||
        object->symbol_count != 9u || object->relocation_count != 4u ||
        object->relocations == NULL || text->relocation_count != 4u ||
        rodata->contents.size != (ctool_u32)sizeof(expected_rodata) ||
        memcmp(rodata->contents.data, expected_rodata, sizeof(expected_rodata)) != 0) {
        (void)fprintf(stderr, "runtime string object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < 4u; index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, function_names[index]);
        const ctool_elf32_symbol_t *literal = obj_test_find_symbol(object, literal_names[index]);
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        if (function == NULL || literal == NULL || function->size == 0u ||
            function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            function->section_file_index != text->file_index ||
            literal->binding != CTOOL_ELF32_BIND_LOCAL ||
            literal->type != CTOOL_ELF32_SYMBOL_OBJECT ||
            literal->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            literal->section_file_index != rodata->file_index ||
            literal->value != literal_offsets[index] || literal->size != literal_sizes[index] ||
            relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->entry_index != index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->offset < function->value ||
            relocation->offset > function->value + function->size - 4u ||
            relocation->symbol_file_index != literal->file_index ||
            relocation->type != CTOOL_ELF32_R_386_32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != 0 ||
            !validate_runtime_string_function(job, text, function, zero_sizes[index],
                                              copy_sizes[index], function_names[index])) {
            (void)fprintf(stderr, "runtime string object %u differs\n", index);
            return 0;
        }
    }
    return 1;
}

int run_aggregate_initializer_object(const char *host_root) {
    static const char source[] =
        "typedef unsigned int ctool_u32;\n"
        "typedef struct { ctool_u32 words[4]; } row_t;\n"
        "typedef struct { ctool_u32 marker; row_t rows[2]; ctool_u32 tail; } aggregate_t;\n"
        "extern ctool_u32 first_leaf(void);\n"
        "extern ctool_u32 second_leaf(void);\n"
        "extern ctool_u32 third_leaf(void);\n"
        "extern ctool_u32 fourth_leaf(void);\n"
        "ctool_u32 aggregate_paths(void) {\n"
        "  aggregate_t value = {\n"
        "      .rows = {\n"
        "          [1] = {.words = {[3] = first_leaf(), [1] = second_leaf()}},\n"
        "          [0] = {.words = {[2] = third_leaf()}}},\n"
        "      .marker = fourth_leaf()};\n"
        "  return value.rows[1].words[3] + value.rows[1].words[1] +\n"
        "         value.rows[0].words[2] + value.marker + value.tail;\n"
        "}\n"
        "typedef struct {\n"
        "  ctool_u32 kind;\n"
        "  ctool_u32 referenced_type;\n"
        "  ctool_u32 first_member;\n"
        "  ctool_u32 member_count;\n"
        "} ctool_c_type_node_t;\n"
        "ctool_u32 active_zero_record(void) {\n"
        "  ctool_c_type_node_t node = {0};\n"
        "  return node.kind + node.referenced_type + node.first_member +\n"
        "         node.member_count;\n"
        "}\n";
    static const char string_source[] =
        "typedef unsigned int ctool_u32;\n"
        "typedef struct { char text[4]; ctool_u32 value; } string_record_t;\n"
        "ctool_u32 string_leaf(void) {\n"
        "  string_record_t record = {\"abc\", 1u};\n"
        "  return record.value + record.text[3];\n"
        "}\n"
        "ctool_u32 string_tail(void) {\n"
        "  char text[6] = \"hi\";\n"
        "  return text[5];\n"
        "}\n"
        "char *string_address(void) {\n"
        "  return \"Cupid\";\n"
        "}\n"
        "char *string_compound(void) {\n"
        "  return (char[]){\"Cupid\"};\n"
        "}\n";
    static const char bit_field_source[] =
        "typedef unsigned int ctool_u32;\n"
        "typedef struct { ctool_u32 flag : 1; ctool_u32 value; } bit_record_t;\n"
        "ctool_u32 bit_field_leaf(ctool_u32 seed) {\n"
        "  bit_record_t record = {.flag = seed, .value = seed};\n"
        "  return record.value;\n"
        "}\n";
    static const char narrow_field_source[] =
        "int narrow(int x) {\n"
        "  struct { unsigned char flag : 3; } value = { .flag = x };\n"
        "  return 0;\n"
        "}\n";
    static const char record_expression_source[] =
        "typedef unsigned int ctool_u32;\n"
        "typedef struct { ctool_u32 left; ctool_u32 right; } pair_t;\n"
        "typedef struct { pair_t pair; ctool_u32 tail; } pair_box_t;\n"
        "ctool_u32 record_expression_leaf(void) {\n"
        "  pair_t pair = {1u, 2u};\n"
        "  pair_box_t box = {pair, 3u};\n"
        "  return box.tail;\n"
        "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *output = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t string_unit;
    ctool_c_translation_unit_t invalid_string_unit;
    ctool_c_translation_unit_t bit_field_unit;
    ctool_c_translation_unit_t narrow_field_unit;
    ctool_c_translation_unit_t record_expression_unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t bytes;
    ctool_u8 *first_object = NULL;
    ctool_u8 *string_object = NULL;
    ctool_c_initializer_t *invalid_string_initializers = NULL;
    ctool_c_expression_t *invalid_string_expressions = NULL;
    ctool_u32 first_object_size = 0u;
    ctool_u32 string_object_size = 0u;
    ctool_u32 string_initializer = CTOOL_C_AST_NONE;
    ctool_u32 string_expression = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_arena_mark_t mark;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&string_unit, 0, sizeof(string_unit));
    (void)memset(&invalid_string_unit, 0, sizeof(invalid_string_unit));
    (void)memset(&bit_field_unit, 0, sizeof(bit_field_unit));
    (void)memset(&narrow_field_unit, 0, sizeof(narrow_field_unit));
    (void)memset(&record_expression_unit, 0, sizeof(record_expression_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_source_contains(job, "/toolchain/cupidc_frontend_types.cc",
                                         "load active CupidC frontend source",
                                         "the active zero-initialized type-node record changed",
                                         active_zero_record_initializer, NULL) ||
        !obj_test_parse_source(job, "/aggregate-initializer-object.c", source, &unit) ||
        unit.function_definition_count != 2u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "aggregate initializer setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &output);
    if (!obj_test_check_status(status, CTOOL_OK, "aggregate initializer object buffer")) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, output);
    bytes = ctool_buffer_view(output);
    if (!obj_test_check_status(status, CTOOL_OK, "aggregate initializer object emission") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_object_size = bytes.size;
    first_object = (ctool_u8 *)malloc((size_t)first_object_size);
    if (first_object == NULL) {
        (void)fprintf(stderr, "aggregate initializer object copy failed\n");
        goto cleanup;
    }
    (void)memcpy(first_object, bytes.data, (size_t)first_object_size);
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, output);
    bytes = ctool_buffer_view(output);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat aggregate initializer object") ||
        bytes.size != first_object_size ||
        memcmp(bytes.data, first_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "aggregate initializer object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/aggregate-initializer-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read aggregate initializer object") ||
        !validate_aggregate_initializer_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_active_source_contains(job, "/drivers/serial.cc", "load active serial source",
                                         "the active automatic hexadecimal string changed",
                                         active_serial_hex_initializer, NULL) ||
        !obj_test_parse_source(job, "/aggregate-string-leaf.c", string_source, &string_unit) ||
        string_unit.function_definition_count != 4u ||
        !obj_test_expect_object_success_preserves_unit(job, &string_unit, output,
                                                       "runtime automatic strings")) {
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    string_object_size = bytes.size;
    string_object = (ctool_u8 *)malloc((size_t)string_object_size);
    if (string_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(string_object, bytes.data, (size_t)string_object_size);
    object_source.path.text = ctool_string("/runtime-automatic-strings.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read runtime string object") ||
        !validate_runtime_string_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &string_unit, output,
                                                       "repeat runtime automatic strings")) {
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    if (bytes.size != string_object_size ||
        memcmp(bytes.data, string_object, (size_t)bytes.size) != 0) {
        (void)fprintf(stderr, "runtime automatic string object is not deterministic\n");
        goto cleanup;
    }
    for (index = 0u; index < string_unit.initializer_count; index++) {
        if (string_unit.initializers[index].kind == CTOOL_C_INITIALIZER_STRING &&
            string_initializer == CTOOL_C_AST_NONE) {
            string_initializer = index;
        }
    }
    for (index = 0u; index < string_unit.expression_count; index++) {
        if (string_unit.expressions[index].kind == CTOOL_C_EXPRESSION_STRING &&
            string_expression == CTOOL_C_AST_NONE) {
            string_expression = index;
        }
    }
    if (string_initializer == CTOOL_C_AST_NONE || string_expression == CTOOL_C_AST_NONE ||
        sizeof(*invalid_string_initializers) > SIZE_MAX / (size_t)string_unit.initializer_count ||
        sizeof(*invalid_string_expressions) > SIZE_MAX / (size_t)string_unit.expression_count) {
        goto cleanup;
    }
    invalid_string_initializers = (ctool_c_initializer_t *)malloc(
        (size_t)string_unit.initializer_count * sizeof(*invalid_string_initializers));
    invalid_string_expressions = (ctool_c_expression_t *)malloc(
        (size_t)string_unit.expression_count * sizeof(*invalid_string_expressions));
    if (invalid_string_initializers == NULL || invalid_string_expressions == NULL) {
        goto cleanup;
    }
    invalid_string_unit = string_unit;
    invalid_string_unit.initializers = invalid_string_initializers;
    invalid_string_unit.expressions = invalid_string_expressions;
    (void)memcpy(invalid_string_initializers, string_unit.initializers,
                 (size_t)string_unit.initializer_count * sizeof(*invalid_string_initializers));
    (void)memcpy(invalid_string_expressions, string_unit.expressions,
                 (size_t)string_unit.expression_count * sizeof(*invalid_string_expressions));
    invalid_string_initializers[string_initializer].string_bytes.size++;
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_string_unit, output, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "oversized automatic string initializer object")) {
        goto cleanup;
    }
    (void)memcpy(invalid_string_initializers, string_unit.initializers,
                 (size_t)string_unit.initializer_count * sizeof(*invalid_string_initializers));
    (void)memcpy(invalid_string_expressions, string_unit.expressions,
                 (size_t)string_unit.expression_count * sizeof(*invalid_string_expressions));
    invalid_string_expressions[string_expression].string_bytes.size--;
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_string_unit, output, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "undersized runtime string expression object") ||
        ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/aggregate-bit-field-leaf.c", bit_field_source,
                               &bit_field_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &bit_field_unit, output,
                                                       "automatic aggregate bit-field leaf") ||
        ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/aggregate-narrow-field.cc", narrow_field_source,
                               &narrow_field_unit) ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &narrow_field_unit, output, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC automatic bit-field initializers require a four-byte integer unit",
            "automatic aggregate narrow bit-field leaf") ||
        ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/aggregate-record-expression-leaf.c", record_expression_source,
                               &record_expression_unit) ||
        !obj_test_expect_object_success_preserves_unit(
            job, &record_expression_unit, output,
            "automatic aggregate record-valued expression leaf")) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_string_expressions);
    free(invalid_string_initializers);
    free(string_object);
    free(first_object);
    obj_test_dispose_unit_snapshot(&snapshot);
    if (output != (ctool_buffer_t *)0) {
        ctool_buffer_close(output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("aggregate-initializers: ok");
        return 0;
    }
    return 1;
}
