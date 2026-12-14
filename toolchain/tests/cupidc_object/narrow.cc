/**
 * @file narrow.cc
 * @brief Verify small integer conversions, mutations and pointer compatibility.
 *
 * Run the emitted instructions against the expected signed and unsigned values.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"

static int validate_narrow_value_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 bool_conversion[] = {0x85u, 0xc0u, 0x0fu, 0x95u,
                                               0xc0u, 0x0fu, 0xb6u, 0xc0u};
    static const ctool_u8 signed_byte_load[] = {0x0fu, 0xbeu, 0x00u};
    static const ctool_u8 unsigned_byte_load[] = {0x0fu, 0xb6u, 0x00u};
    static const ctool_u8 signed_word_load[] = {0x0fu, 0xbfu, 0x00u};
    static const ctool_u8 unsigned_word_load[] = {0x0fu, 0xb7u, 0x00u};
    static const ctool_u8 byte_store[] = {0x88u, 0x08u};
    static const ctool_u8 word_store[] = {0x66u, 0x89u, 0x08u};
    static const ctool_u8 signed_byte_lane[] = {0x0fu, 0xbeu, 0xc0u};
    static const ctool_u8 unsigned_byte_lane[] = {0x0fu, 0xb6u, 0xc0u};
    static const ctool_u8 signed_word_lane[] = {0x0fu, 0xbfu, 0xc0u};
    static const ctool_u8 unsigned_word_lane[] = {0x0fu, 0xb7u, 0xc0u};
    static const ctool_u8 direct_u16_call_tail[] = {0x83u, 0xc4u, 0x08u, 0x0fu,
                                                    0xb7u, 0xc0u, 0x50u};
    static const ctool_u8 indirect_u16_call_tail[] = {0x83u, 0xc4u, 0x08u, 0x0fu,
                                                      0xb7u, 0xc0u, 0x50u};
    static const ctool_u8 direct_bool_call_tail[] = {0x83u, 0xc4u, 0x08u, 0x0fu,
                                                     0xb6u, 0xc0u, 0x50u};
    static const ctool_u8 indirect_bool_call_tail[] = {0x83u, 0xc4u, 0x08u, 0x0fu,
                                                       0xb6u, 0xc0u, 0x50u};
    static const ctool_u8 direct_i8_call_tail[] = {0x83u, 0xc4u, 0x08u, 0x0fu, 0xbeu, 0xc0u, 0x50u};
    static const ctool_u8 indirect_i16_call_tail[] = {0x83u, 0xc4u, 0x08u, 0x0fu,
                                                      0xbfu, 0xc0u, 0x50u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_symbol_t *word = obj_test_find_symbol(object, "narrow_word");
    const ctool_elf32_symbol_t *asm_lower = obj_test_find_symbol(object, "asm_lower");
    const ctool_elf32_symbol_t *load_i8 = obj_test_find_symbol(object, "load_i8");
    const ctool_elf32_symbol_t *load_u8 = obj_test_find_symbol(object, "load_u8");
    const ctool_elf32_symbol_t *load_i16 = obj_test_find_symbol(object, "load_i16");
    const ctool_elf32_symbol_t *load_u16 = obj_test_find_symbol(object, "load_u16");
    const ctool_elf32_symbol_t *store_i8 = obj_test_find_symbol(object, "store_i8");
    const ctool_elf32_symbol_t *store_u8 = obj_test_find_symbol(object, "store_u8");
    const ctool_elf32_symbol_t *store_i16 = obj_test_find_symbol(object, "store_i16");
    const ctool_elf32_symbol_t *store_u16 = obj_test_find_symbol(object, "store_u16");
    const ctool_elf32_symbol_t *load_bool = obj_test_find_symbol(object, "load_bool");
    const ctool_elf32_symbol_t *store_bool = obj_test_find_symbol(object, "store_bool");
    const ctool_elf32_symbol_t *bool_target = obj_test_find_symbol(object, "bool_target");
    const ctool_elf32_symbol_t *narrow_target = obj_test_find_symbol(object, "narrow_target");
    const ctool_elf32_symbol_t *direct_narrow = obj_test_find_symbol(object, "direct_narrow");
    const ctool_elf32_symbol_t *indirect_narrow = obj_test_find_symbol(object, "indirect_narrow");
    const ctool_elf32_symbol_t *direct_bool = obj_test_find_symbol(object, "direct_bool");
    const ctool_elf32_symbol_t *indirect_bool = obj_test_find_symbol(object, "indirect_bool");
    const ctool_elf32_symbol_t *i8_target = obj_test_find_symbol(object, "i8_target");
    const ctool_elf32_symbol_t *direct_i8 = obj_test_find_symbol(object, "direct_i8");
    const ctool_elf32_symbol_t *u8_target = obj_test_find_symbol(object, "u8_target");
    const ctool_elf32_symbol_t *direct_u8 = obj_test_find_symbol(object, "direct_u8");
    const ctool_elf32_symbol_t *i16_target = obj_test_find_symbol(object, "i16_target");
    const ctool_elf32_symbol_t *indirect_i16 = obj_test_find_symbol(object, "indirect_i16");
    ctool_u32 signed_byte_loads = 0u;
    ctool_u32 unsigned_byte_loads = 0u;
    ctool_u32 signed_word_loads = 0u;
    ctool_u32 unsigned_word_loads = 0u;
    ctool_u32 byte_stores = 0u;
    ctool_u32 word_stores = 0u;
    ctool_u32 direct_calls = 0u;
    ctool_u32 indirect_calls = 0u;
    ctool_u32 returns = 0u;
    ctool_u32 function_symbols = 0u;
    ctool_u32 symbol_index;
    ctool_u32 cursor = 0u;
    int direct_call_abi = 0;
    int indirect_call_abi = 0;
    if (text != NULL) {
        for (symbol_index = 0u; symbol_index < object->symbol_count; symbol_index++) {
            const ctool_elf32_symbol_t *symbol = &object->symbols[symbol_index];
            if (symbol->type == CTOOL_ELF32_SYMBOL_FUNCTION &&
                symbol->placement == CTOOL_ELF32_SYMBOL_DEFINED &&
                symbol->section_file_index == text->file_index) {
                function_symbols++;
            }
        }
    }
    if (text == NULL || bss == NULL || word == NULL || text->contents.data == NULL ||
        text->contents.size == 0u || function_symbols != 30u || bss->alignment != 2u ||
        bss->size != 2u || word->binding != CTOOL_ELF32_BIND_LOCAL ||
        word->type != CTOOL_ELF32_SYMBOL_OBJECT || word->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        word->section_file_index != bss->file_index || word->value != 0u || word->size != 2u ||
        !obj_test_bytes_contain(text->contents, bool_conversion,
                                (ctool_u32)sizeof(bool_conversion)) ||
        !obj_test_bytes_contain(text->contents, signed_byte_load,
                                (ctool_u32)sizeof(signed_byte_load)) ||
        !obj_test_bytes_contain(text->contents, unsigned_byte_load,
                                (ctool_u32)sizeof(unsigned_byte_load)) ||
        !obj_test_bytes_contain(text->contents, signed_word_load,
                                (ctool_u32)sizeof(signed_word_load)) ||
        !obj_test_bytes_contain(text->contents, unsigned_word_load,
                                (ctool_u32)sizeof(unsigned_word_load)) ||
        !obj_test_bytes_contain(text->contents, byte_store, (ctool_u32)sizeof(byte_store)) ||
        !obj_test_bytes_contain(text->contents, word_store, (ctool_u32)sizeof(word_store)) ||
        !obj_test_bytes_contain(text->contents, signed_byte_lane,
                                (ctool_u32)sizeof(signed_byte_lane)) ||
        !obj_test_bytes_contain(text->contents, unsigned_byte_lane,
                                (ctool_u32)sizeof(unsigned_byte_lane)) ||
        !obj_test_bytes_contain(text->contents, signed_word_lane,
                                (ctool_u32)sizeof(signed_word_lane)) ||
        !obj_test_bytes_contain(text->contents, unsigned_word_lane,
                                (ctool_u32)sizeof(unsigned_word_lane)) ||
        !obj_test_symbol_bytes_contain(text, asm_lower, signed_byte_load,
                                       (ctool_u32)sizeof(signed_byte_load)) ||
        !obj_test_symbol_bytes_contain(text, asm_lower, signed_byte_lane,
                                       (ctool_u32)sizeof(signed_byte_lane)) ||
        !obj_test_symbol_bytes_contain(text, load_i8, signed_byte_load,
                                       (ctool_u32)sizeof(signed_byte_load)) ||
        !obj_test_symbol_bytes_contain(text, load_u8, unsigned_byte_load,
                                       (ctool_u32)sizeof(unsigned_byte_load)) ||
        !obj_test_symbol_bytes_contain(text, load_i16, signed_word_load,
                                       (ctool_u32)sizeof(signed_word_load)) ||
        !obj_test_symbol_bytes_contain(text, load_u16, unsigned_word_load,
                                       (ctool_u32)sizeof(unsigned_word_load)) ||
        !obj_test_symbol_bytes_contain(text, store_i8, byte_store, (ctool_u32)sizeof(byte_store)) ||
        !obj_test_symbol_bytes_contain(text, store_i8, signed_byte_lane,
                                       (ctool_u32)sizeof(signed_byte_lane)) ||
        !obj_test_symbol_bytes_contain(text, store_u8, byte_store, (ctool_u32)sizeof(byte_store)) ||
        !obj_test_symbol_bytes_contain(text, store_u8, unsigned_byte_lane,
                                       (ctool_u32)sizeof(unsigned_byte_lane)) ||
        !obj_test_symbol_bytes_contain(text, store_i16, word_store,
                                       (ctool_u32)sizeof(word_store)) ||
        !obj_test_symbol_bytes_contain(text, store_i16, signed_word_lane,
                                       (ctool_u32)sizeof(signed_word_lane)) ||
        !obj_test_symbol_bytes_contain(text, store_u16, word_store,
                                       (ctool_u32)sizeof(word_store)) ||
        !obj_test_symbol_bytes_contain(text, store_u16, unsigned_word_lane,
                                       (ctool_u32)sizeof(unsigned_word_lane)) ||
        !obj_test_symbol_bytes_contain(text, load_bool, unsigned_byte_load,
                                       (ctool_u32)sizeof(unsigned_byte_load)) ||
        !obj_test_symbol_bytes_contain(text, store_bool, bool_conversion,
                                       (ctool_u32)sizeof(bool_conversion)) ||
        !obj_test_symbol_bytes_contain(text, store_bool, byte_store,
                                       (ctool_u32)sizeof(byte_store)) ||
        !obj_test_symbol_bytes_contain(text, bool_target, unsigned_byte_lane,
                                       (ctool_u32)sizeof(unsigned_byte_lane)) ||
        !obj_test_symbol_bytes_contain(text, narrow_target, unsigned_word_lane,
                                       (ctool_u32)sizeof(unsigned_word_lane)) ||
        !obj_test_symbol_bytes_contain(text, direct_narrow, direct_u16_call_tail,
                                       (ctool_u32)sizeof(direct_u16_call_tail)) ||
        !obj_test_symbol_bytes_contain(text, indirect_narrow, indirect_u16_call_tail,
                                       (ctool_u32)sizeof(indirect_u16_call_tail)) ||
        !obj_test_symbol_bytes_contain(text, direct_bool, direct_bool_call_tail,
                                       (ctool_u32)sizeof(direct_bool_call_tail)) ||
        !obj_test_symbol_bytes_contain(text, indirect_bool, indirect_bool_call_tail,
                                       (ctool_u32)sizeof(indirect_bool_call_tail)) ||
        !obj_test_symbol_bytes_contain(text, i8_target, signed_byte_lane,
                                       (ctool_u32)sizeof(signed_byte_lane)) ||
        !obj_test_symbol_bytes_contain(text, direct_i8, unsigned_word_load,
                                       (ctool_u32)sizeof(unsigned_word_load)) ||
        !obj_test_symbol_bytes_contain(text, direct_i8, direct_i8_call_tail,
                                       (ctool_u32)sizeof(direct_i8_call_tail)) ||
        !obj_test_symbol_bytes_contain(text, u8_target, unsigned_byte_lane,
                                       (ctool_u32)sizeof(unsigned_byte_lane)) ||
        !obj_test_symbol_bytes_contain(text, direct_u8, direct_bool_call_tail,
                                       (ctool_u32)sizeof(direct_bool_call_tail)) ||
        !obj_test_symbol_bytes_contain(text, i16_target, signed_word_lane,
                                       (ctool_u32)sizeof(signed_word_lane)) ||
        !obj_test_symbol_bytes_contain(text, indirect_i16, indirect_i16_call_tail,
                                       (ctool_u32)sizeof(indirect_i16_call_tail))) {
        (void)fprintf(stderr, "narrow value object inventory differs\n");
        return 0;
    }
    while (cursor < text->contents.size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + cursor, text->contents.size - cursor);
        const ctool_x86_instruction_t *instruction;
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "narrow value decode failed at %u\n", (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if ((instruction->mnemonic == CTOOL_X86_MN_MOVSX ||
             instruction->mnemonic == CTOOL_X86_MN_MOVZX) &&
            instruction->operand_count == 2u &&
            instruction->operands[1].kind == CTOOL_X86_OPERAND_MEMORY) {
            if (instruction->mnemonic == CTOOL_X86_MN_MOVSX &&
                instruction->operands[1].width_bits == 8u) {
                signed_byte_loads++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_MOVZX &&
                       instruction->operands[1].width_bits == 8u) {
                unsigned_byte_loads++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_MOVSX &&
                       instruction->operands[1].width_bits == 16u) {
                signed_word_loads++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_MOVZX &&
                       instruction->operands[1].width_bits == 16u) {
                unsigned_word_loads++;
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_MEMORY &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER) {
            if (instruction->operands[0].width_bits == 8u &&
                instruction->operands[1].as.reg.class_id == CTOOL_X86_REG_GPR8) {
                byte_stores++;
            } else if (instruction->operands[0].width_bits == 16u &&
                       instruction->operands[1].as.reg.class_id == CTOOL_X86_REG_GPR16) {
                word_stores++;
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_CALL && instruction->operand_count == 1u) {
            if (instruction->operands[0].kind == CTOOL_X86_OPERAND_RELATIVE) {
                direct_calls++;
                if (cursor + decoded.consumed <= text->contents.size &&
                    text->contents.size - cursor - decoded.consumed >=
                        (ctool_u32)sizeof(direct_u16_call_tail) &&
                    memcmp(text->contents.data + cursor + decoded.consumed, direct_u16_call_tail,
                           sizeof(direct_u16_call_tail)) == 0) {
                    direct_call_abi = 1;
                }
            } else if (instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER) {
                indirect_calls++;
                if (cursor + decoded.consumed <= text->contents.size &&
                    text->contents.size - cursor - decoded.consumed >=
                        (ctool_u32)sizeof(indirect_u16_call_tail) &&
                    memcmp(text->contents.data + cursor + decoded.consumed, indirect_u16_call_tail,
                           sizeof(indirect_u16_call_tail)) == 0) {
                    indirect_call_abi = 1;
                }
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_RET) {
            returns++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size || signed_byte_loads == 0u || unsigned_byte_loads == 0u ||
        signed_word_loads == 0u || unsigned_word_loads == 0u || byte_stores == 0u ||
        word_stores == 0u || direct_calls != 4u || indirect_calls != 3u || returns != 31u ||
        direct_call_abi == 0 || indirect_call_abi == 0) {
        (void)fprintf(stderr,
                      "narrow operation inventory differs: sx8=%u zx8=%u "
                      "sx16=%u zx16=%u store8=%u store16=%u direct=%u "
                      "indirect=%u returns=%u\n",
                      (unsigned int)signed_byte_loads, (unsigned int)unsigned_byte_loads,
                      (unsigned int)signed_word_loads, (unsigned int)unsigned_word_loads,
                      (unsigned int)byte_stores, (unsigned int)word_stores,
                      (unsigned int)direct_calls, (unsigned int)indirect_calls,
                      (unsigned int)returns);
        return 0;
    }
    return 1;
}

static int compatibility_pointer_oracle_execute(ctool_job_t *job, const ctool_elf32_section_t *text,
                                                const ctool_elf32_symbol_t *symbol) {
    static const ctool_u32 entry_esp = NARROW_ORACLE_INITIAL_ESP - 4u;
    static const ctool_u32 return_address = 0x13579bdfu;
    static const ctool_u32 callback_bits = 0x2468ace0u;
    static const ctool_u32 argument = 0x11223344u;
    static const ctool_u32 callback_result = 0xb791f3d5u;
    static const ctool_u32 saved_ebp = 0x31415926u;
    static const ctool_u32 saved_ebx = 0x27182818u;
    static const ctool_u32 saved_esi = 0x16180339u;
    static const ctool_u32 saved_edi = 0x57721566u;
    narrow_oracle_machine_t machine;
    ctool_u32 cursor = 0u;
    ctool_u32 call_count = 0u;
    ctool_u32 preserved;
    ctool_bool returned = CTOOL_FALSE;
    if (job == NULL || text == NULL || symbol == NULL ||
        symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->section_file_index != text->file_index || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value) {
        return 0;
    }
    (void)memset(&machine, 0, sizeof(machine));
    machine.registers[NARROW_ORACLE_ESP] = entry_esp;
    machine.registers[NARROW_ORACLE_EBP] = saved_ebp;
    machine.registers[NARROW_ORACLE_EBX] = saved_ebx;
    machine.registers[NARROW_ORACLE_ESI] = saved_esi;
    machine.registers[NARROW_ORACLE_EDI] = saved_edi;
    if (!narrow_oracle_write_memory(&machine, entry_esp, 32u, return_address) ||
        !narrow_oracle_write_memory(&machine, entry_esp + 4u, 32u, callback_bits) ||
        !narrow_oracle_write_memory(&machine, entry_esp + 8u, 32u, argument)) {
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
            ctool_u32 callee;
            ctool_u32 outgoing_argument;
            ctool_u32 stack_pointer = machine.registers[NARROW_ORACLE_ESP];
            if (decoded.instruction.operand_count != 1u ||
                decoded.instruction.operands[0].kind != CTOOL_X86_OPERAND_REGISTER ||
                decoded.instruction.operands[0].as.reg.class_id != CTOOL_X86_REG_GPR32 ||
                decoded.instruction.operands[0].as.reg.index != NARROW_ORACLE_EAX ||
                !narrow_oracle_read_operand(&machine, &decoded.instruction.operands[0], &callee) ||
                callee != callback_bits || (stack_pointer & 15u) != 0u ||
                !narrow_oracle_read_memory(&machine, stack_pointer, 32u, &outgoing_argument) ||
                outgoing_argument != argument) {
                (void)fprintf(stderr, "compatibility pointer indirect call differs\n");
                return 0;
            }
            machine.registers[NARROW_ORACLE_EAX] = callback_result;
            call_count++;
        } else if (!narrow_oracle_step(&machine, &decoded.instruction, &returned)) {
            (void)fprintf(stderr, "compatibility pointer oracle stopped at %u on %s\n",
                          (unsigned int)cursor,
                          ctool_x86_mnemonic_name(decoded.instruction.mnemonic).data);
            return 0;
        }
        cursor += decoded.consumed;
    }
    if (returned == CTOOL_FALSE || cursor != symbol->size || call_count != 1u ||
        machine.registers[NARROW_ORACLE_EAX] != callback_result ||
        machine.registers[NARROW_ORACLE_ESP] != entry_esp ||
        machine.registers[NARROW_ORACLE_EBP] != saved_ebp ||
        machine.registers[NARROW_ORACLE_EBX] != saved_ebx ||
        machine.registers[NARROW_ORACLE_ESI] != saved_esi ||
        machine.registers[NARROW_ORACLE_EDI] != saved_edi ||
        !narrow_oracle_read_memory(&machine, entry_esp, 32u, &preserved) ||
        preserved != return_address ||
        !narrow_oracle_read_memory(&machine, entry_esp + 4u, 32u, &preserved) ||
        preserved != callback_bits ||
        !narrow_oracle_read_memory(&machine, entry_esp + 8u, 32u, &preserved) ||
        preserved != argument) {
        return 0;
    }
    return 1;
}

int run_doom_compatibility_pointer_object(const char *host_root) {
    static const char source_text[] =
        "typedef unsigned int (*callback)(unsigned int);\n"
        "unsigned int invoke(callback value, unsigned int argument) {\n"
        "  void *bits = value;\n"
        "  callback restored = bits;\n"
        "  return restored(argument);\n"
        "}\n"
        "callback cast_restore(void *bits) { return (callback)bits; }\n"
        "void *cast_store(callback value) { return (void *)value; }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t mutant;
    ctool_c_expression_t *expressions = NULL;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    const ctool_elf32_section_t *text;
    const ctool_elf32_symbol_t *invoke;
    const ctool_elf32_symbol_t *restore;
    const ctool_elf32_symbol_t *store;
    ctool_u32 conversion_expression = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_features(job, "/doom-compatibility-pointer-object.c", source_text,
                                        CTOOL_FALSE, CTOOL_FALSE, CTOOL_TRUE, &unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "compatibility pointer object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "compatibility pointer object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat compatibility pointer object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        goto cleanup;
    }
    object_source.path.text = ctool_string("/doom-compatibility-pointer-object.o");
    object_source.contents = first_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    text = status == CTOOL_OK ? obj_test_find_section(&object, ".text") : NULL;
    invoke = status == CTOOL_OK ? obj_test_find_symbol(&object, "invoke") : NULL;
    restore = status == CTOOL_OK ? obj_test_find_symbol(&object, "cast_restore") : NULL;
    store = status == CTOOL_OK ? obj_test_find_symbol(&object, "cast_store") : NULL;
    if (!obj_test_check_status(status, CTOOL_OK, "read compatibility pointer object") ||
        text == NULL || invoke == NULL || restore == NULL || store == NULL ||
        obj_test_find_section(&object, ".rel.text") != NULL || object.relocation_count != 0u ||
        text->relocation_count != 0u || invoke->size == 0u || restore->size == 0u ||
        store->size == 0u || !compatibility_pointer_oracle_execute(job, text, invoke)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    for (index = 0u; index < unit.expression_count; index++) {
        if (unit.expressions[index].kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION &&
            unit.expressions[index].conversion == CTOOL_C_CONVERSION_COMPATIBILITY_POINTER) {
            conversion_expression = index;
            break;
        }
    }
    expressions =
        (ctool_c_expression_t *)malloc((size_t)unit.expression_count * sizeof(*expressions));
    if (expressions == NULL || conversion_expression == CTOOL_C_AST_NONE) {
        goto cleanup;
    }
    (void)memcpy(expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*expressions));
    expressions[conversion_expression].conversion = CTOOL_C_CONVERSION_POINTER;
    mutant = unit;
    mutant.expressions = expressions;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &mutant, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_CONVERSION,
            "CupidC IR lowering does not yet support this conversion",
            "compatibility pointer object rollback") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, failure,
                                                       "compatibility pointer object recovery")) {
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(failure);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(expressions);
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
        (void)puts("doom-compatibility-pointers: ok");
        return 0;
    }
    return 1;
}

static int validate_narrow_mutation_results(ctool_job_t *job, const ctool_elf32_object_t *object,
                                            const ctool_elf32_section_t *text) {
    typedef struct {
        const char *function_name;
        ctool_u32 input;
        ctool_u32 expected_result;
        ctool_u32 expected_stored_value;
        ctool_u16 stored_width_bits;
    } narrow_mutation_case_t;

    static const narrow_mutation_case_t cases[] = {
        {"prefix_i8", 0u, 1u, 1u, 8u},
        {"prefix_i8", 0x7fu, 0xffffff80u, 0x80u, 8u},
        {"prefix_i8", 0x80u, 0xffffff81u, 0x81u, 8u},
        {"prefix_u8", 0u, 0xffu, 0xffu, 8u},
        {"prefix_u8", 1u, 0u, 0u, 8u},
        {"prefix_u8", 0xffu, 0xfeu, 0xfeu, 8u},
        {"postfix_i16", 0u, 0u, 1u, 16u},
        {"postfix_i16", 0x7fffu, 0x7fffu, 0x8000u, 16u},
        {"postfix_i16", 0x8000u, 0xffff8000u, 0x8001u, 16u},
        {"postfix_u16", 0u, 0u, 0xffffu, 16u},
        {"postfix_u16", 1u, 1u, 0u, 16u},
        {"postfix_u16", 0xffffu, 0xffffu, 0xfffeu, 16u}};
    ctool_u32 index;
    for (index = 0u; index < (ctool_u32)(sizeof(cases) / sizeof(cases[0])); index++) {
        const ctool_elf32_symbol_t *function =
            obj_test_find_symbol(object, cases[index].function_name);
        ctool_u32 result = 0u;
        ctool_u32 stored_slot = 0u;
        ctool_u32 expected_slot =
            cases[index].stored_width_bits == 8u
                ? 0xa5b6c700u | (cases[index].expected_stored_value & 0xffu)
                : 0xa5b60000u | (cases[index].expected_stored_value & 0xffffu);
        if (function == NULL ||
            !narrow_oracle_execute(job, text, function, cases[index].input,
                                   cases[index].stored_width_bits, &result, &stored_slot) ||
            result != cases[index].expected_result || stored_slot != expected_slot) {
            (void)fprintf(stderr,
                          "narrow mutation result %s case %u differs: "
                          "eax=%08x slot=%08x\n",
                          cases[index].function_name, (unsigned int)index, (unsigned int)result,
                          (unsigned int)stored_slot);
            return 0;
        }
    }
    return 1;
}

static int validate_narrow_mutation_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    typedef struct {
        const char *name;
        ctool_u32 offset;
        ctool_u32 size;
    } narrow_mutation_function_t;

    static const narrow_mutation_function_t functions[] = {
        {"all_u8_compounds", 0u, 406u},  {"signed_i16_compounds", 406u, 100u},
        {"prefix_i8", 506u, 44u},        {"prefix_u8", 550u, 44u},
        {"postfix_i16", 594u, 60u},      {"postfix_u16", 654u, 60u},
        {"volatile_postfix", 714u, 57u}, {"add_prefix", 771u, 55u}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *volatile_byte_symbol =
        obj_test_find_symbol(object, "volatile_byte");
    ctool_u32 cursor = 0u;
    ctool_u32 expected_offset = 0u;
    ctool_u32 signed_byte_loads = 0u;
    ctool_u32 unsigned_byte_loads = 0u;
    ctool_u32 signed_word_loads = 0u;
    ctool_u32 unsigned_word_loads = 0u;
    ctool_u32 byte_stores = 0u;
    ctool_u32 word_stores = 0u;
    ctool_u32 multiply_count = 0u;
    ctool_u32 signed_divide_count = 0u;
    ctool_u32 unsigned_divide_count = 0u;
    ctool_u32 left_shift_count = 0u;
    ctool_u32 right_shift_count = 0u;
    ctool_u32 return_count = 0u;
    ctool_u32 index;
    if (text == NULL || bss == NULL || rel_text == NULL || volatile_byte_symbol == NULL ||
        text->contents.data == NULL || text->contents.size != 826u ||
        text->relocation_count != 1u || object->relocation_count != 1u ||
        object->relocations == NULL || object->symbol_count != 10u ||
        bss->type != CTOOL_ELF32_SHT_NOBITS || bss->alignment != 1u || bss->size != 1u ||
        bss->contents.size != 0u || volatile_byte_symbol->file_index != 7u ||
        !obj_test_symbol_matches(volatile_byte_symbol, volatile_byte_symbol->file_index,
                                 CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 0u, 1u)) {
        (void)fprintf(
            stderr,
            "narrow mutation object inventory differs: text=%u bss-align=%u "
            "bss-size=%u symbols=%u relocations=%u text-relocations=%u "
            "state=%u/%u/%u/%u/%u\n",
            text == NULL ? 0u : (unsigned int)text->contents.size,
            bss == NULL ? 0u : (unsigned int)bss->alignment,
            bss == NULL ? 0u : (unsigned int)bss->size, (unsigned int)object->symbol_count,
            (unsigned int)object->relocation_count,
            text == NULL ? 0u : (unsigned int)text->relocation_count,
            volatile_byte_symbol == NULL ? 0u : (unsigned int)volatile_byte_symbol->file_index,
            volatile_byte_symbol == NULL ? 0u : (unsigned int)volatile_byte_symbol->binding,
            volatile_byte_symbol == NULL ? 0u
                                         : (unsigned int)volatile_byte_symbol->section_file_index,
            volatile_byte_symbol == NULL ? 0u : (unsigned int)volatile_byte_symbol->value,
            volatile_byte_symbol == NULL ? 0u : (unsigned int)volatile_byte_symbol->size);
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(functions) / sizeof(functions[0])); index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, functions[index].name);
        if (function == NULL || function->binding != CTOOL_ELF32_BIND_GLOBAL ||
            function->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
            function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            function->section_file_index != text->file_index ||
            function->value != expected_offset || function->value != functions[index].offset ||
            function->size != functions[index].size || function->value > text->contents.size ||
            function->size > text->contents.size - function->value) {
            (void)fprintf(stderr, "narrow mutation function %s differs\n", functions[index].name);
            return 0;
        }
        expected_offset += function->size;
    }
    if (expected_offset != text->contents.size ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].symbol_file_index != volatile_byte_symbol->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != 0) {
        (void)fprintf(stderr, "narrow mutation relocation differs\n");
        return 0;
    }
    if (!validate_narrow_mutation_results(job, object, text)) {
        return 0;
    }
    while (cursor < text->contents.size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + cursor, text->contents.size - cursor);
        const ctool_x86_instruction_t *instruction;
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "narrow mutation decode failed at %u\n", (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if ((instruction->mnemonic == CTOOL_X86_MN_MOVSX ||
             instruction->mnemonic == CTOOL_X86_MN_MOVZX) &&
            instruction->operand_count == 2u &&
            instruction->operands[1].kind == CTOOL_X86_OPERAND_MEMORY) {
            if (instruction->mnemonic == CTOOL_X86_MN_MOVSX &&
                instruction->operands[1].width_bits == 8u) {
                signed_byte_loads++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_MOVZX &&
                       instruction->operands[1].width_bits == 8u) {
                unsigned_byte_loads++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_MOVSX &&
                       instruction->operands[1].width_bits == 16u) {
                signed_word_loads++;
            } else if (instruction->mnemonic == CTOOL_X86_MN_MOVZX &&
                       instruction->operands[1].width_bits == 16u) {
                unsigned_word_loads++;
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_MEMORY &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_REGISTER) {
            if (instruction->operands[0].width_bits == 8u &&
                instruction->operands[1].as.reg.class_id == CTOOL_X86_REG_GPR8) {
                byte_stores++;
            } else if (instruction->operands[0].width_bits == 16u &&
                       instruction->operands[1].as.reg.class_id == CTOOL_X86_REG_GPR16) {
                word_stores++;
            }
        }
        if (instruction->mnemonic == CTOOL_X86_MN_IMUL) {
            multiply_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_IDIV) {
            signed_divide_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_DIV) {
            unsigned_divide_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SHL) {
            left_shift_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_SAR ||
                   instruction->mnemonic == CTOOL_X86_MN_SHR) {
            right_shift_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size || signed_byte_loads == 0u || unsigned_byte_loads == 0u ||
        signed_word_loads == 0u || unsigned_word_loads == 0u || byte_stores != 14u ||
        word_stores != 4u || multiply_count != 1u || signed_divide_count != 1u ||
        unsigned_divide_count != 2u || left_shift_count != 1u || right_shift_count != 2u ||
        return_count != 8u) {
        (void)fprintf(stderr,
                      "narrow mutation operation inventory differs: sx8=%u "
                      "zx8=%u sx16=%u zx16=%u store8=%u store16=%u ret=%u\n",
                      (unsigned int)signed_byte_loads, (unsigned int)unsigned_byte_loads,
                      (unsigned int)signed_word_loads, (unsigned int)unsigned_word_loads,
                      (unsigned int)byte_stores, (unsigned int)word_stores,
                      (unsigned int)return_count);
        return 0;
    }
    return 1;
}

int run_narrow_mutation_object(const char *host_root) {
    static const char source[] =
        "typedef signed char i8;\n"
        "typedef unsigned char u8;\n"
        "typedef signed short i16;\n"
        "typedef unsigned short u16;\n"
        "typedef unsigned int u32;\n"
        "u8 all_u8_compounds(u8 value, u32 right) {\n"
        "  value *= right;\n"
        "  value /= right;\n"
        "  value %= right;\n"
        "  value += right;\n"
        "  value -= right;\n"
        "  value <<= right;\n"
        "  value >>= right;\n"
        "  value &= right;\n"
        "  value ^= right;\n"
        "  value |= right;\n"
        "  return value;\n"
        "}\n"
        "i16 signed_i16_compounds(i16 value, int right) {\n"
        "  value /= right;\n"
        "  value >>= right;\n"
        "  return value;\n"
        "}\n"
        "i8 prefix_i8(i8 value) { return ++value; }\n"
        "u8 prefix_u8(u8 value) { return --value; }\n"
        "i16 postfix_i16(i16 value) { return value++; }\n"
        "u16 postfix_u16(u16 value) { return value--; }\n"
        "volatile u8 volatile_byte;\n"
        "u8 volatile_postfix(void) { return volatile_byte++; }\n"
        "struct decoded_instruction { u8 prefixes; };\n"
        "struct decoded_value { struct decoded_instruction instruction; };\n"
        "u8 add_prefix(struct decoded_value *decoded, u8 flag) {\n"
        "  return decoded->instruction.prefixes |= flag;\n"
        "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *output = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t bytes;
    ctool_u8 *first_object = NULL;
    ctool_u32 first_object_size = 0u;
    ctool_arena_mark_t mark;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/narrow-mutations.c", source, &unit) ||
        unit.function_definition_count != 8u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &output);
    if (!obj_test_check_status(status, CTOOL_OK, "narrow mutation object buffer")) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, output);
    bytes = ctool_buffer_view(output);
    if (!obj_test_check_status(status, CTOOL_OK, "narrow mutation object emission") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_object_size = bytes.size;
    first_object = (ctool_u8 *)malloc((size_t)first_object_size);
    if (first_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(first_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, output);
    bytes = ctool_buffer_view(output);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat narrow mutation emission") ||
        bytes.size != first_object_size ||
        memcmp(bytes.data, first_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "narrow mutation object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/narrow-mutations.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read narrow mutation object") ||
        !validate_narrow_mutation_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(first_object);
    obj_test_dispose_unit_snapshot(&snapshot);
    if (output != (ctool_buffer_t *)0) {
        ctool_buffer_close(output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("narrow-mutations: ok");
        return 0;
    }
    return 1;
}

int run_narrow_value_object(const char *host_root) {
    static const char source[] = "typedef signed char i8;\n"
                                 "typedef unsigned char u8;\n"
                                 "typedef signed short i16;\n"
                                 "typedef unsigned short u16;\n"
                                 "typedef unsigned int u32;\n"
                                 "static char asm_lower(char character) {\n"
                                 "  if (character >= 'A' && character <= 'Z') {\n"
                                 "    return (char)(character + ('a' - 'A'));\n"
                                 "  }\n"
                                 "  return character;\n"
                                 "}\n"
                                 "int load_i8(i8 *value) { return *value; }\n"
                                 "int load_u8(u8 *value) { return *value; }\n"
                                 "int load_i16(i16 *value) { return *value; }\n"
                                 "int load_u16(u16 *value) { return *value; }\n"
                                 "i8 store_i8(i8 *target, u32 value) {\n"
                                 "  return *target = (i8)value;\n"
                                 "}\n"
                                 "u8 store_u8(u8 *target, u32 value) {\n"
                                 "  return *target = (u8)value;\n"
                                 "}\n"
                                 "i16 store_i16(i16 *target, u32 value) {\n"
                                 "  return *target = (i16)value;\n"
                                 "}\n"
                                 "u16 store_u16(u16 *target, u32 value) {\n"
                                 "  return *target = (u16)value;\n"
                                 "}\n"
                                 "_Bool to_bool(u32 value) { return (_Bool)value; }\n"
                                 "_Bool load_bool(_Bool *value) { return *value; }\n"
                                 "_Bool store_bool(_Bool *target, u32 value) {\n"
                                 "  return *target = value;\n"
                                 "}\n"
                                 "_Bool bool_target(u32 value) { return value; }\n"
                                 "_Bool direct_bool(u32 value) { return bool_target(value); }\n"
                                 "typedef _Bool (*bool_callback_t)(u32);\n"
                                 "_Bool indirect_bool(bool_callback_t callback, u32 value) {\n"
                                 "  return callback(value);\n"
                                 "}\n"
                                 "u16 narrow_target(i8 value) { return (u16)value; }\n"
                                 "u16 direct_narrow(i8 value) { return narrow_target(value); }\n"
                                 "typedef u16 (*narrow_callback_t)(i8);\n"
                                 "u16 indirect_narrow(narrow_callback_t callback, i8 value) {\n"
                                 "  return callback(value);\n"
                                 "}\n"
                                 "i8 i8_target(u16 value) { return (i8)value; }\n"
                                 "i8 direct_i8(u16 value) { return i8_target(value); }\n"
                                 "u8 u8_target(u16 value) { return (u8)value; }\n"
                                 "u8 direct_u8(u16 value) { return u8_target(value); }\n"
                                 "i16 i16_target(u16 value) { return (i16)value; }\n"
                                 "typedef i16 (*i16_callback_t)(u16);\n"
                                 "i16 indirect_i16(i16_callback_t callback, u16 value) {\n"
                                 "  return callback(value);\n"
                                 "}\n"
                                 "static u16 narrow_word;\n"
                                 "u16 narrow_local_file(u16 input) {\n"
                                 "  u16 local = input;\n"
                                 "  narrow_word = local;\n"
                                 "  return narrow_word;\n"
                                 "}\n"
                                 "int narrow_truth(u8 value) { return value ? 1 : 0; }\n"
                                 "int narrow_not(u8 value) { return !value; }\n"
                                 "int narrow_logic(u8 left, u16 right) { return left && right; }\n"
                                 "struct narrow_pair { i8 byte_value; u16 word_value; };\n"
                                 "int narrow_record(struct narrow_pair *pair, u32 value) {\n"
                                 "  pair->byte_value = (i8)value;\n"
                                 "  pair->word_value = (u16)value;\n"
                                 "  return pair->byte_value + pair->word_value;\n"
                                 "}\n"
                                 "u16 narrow_auto(u32 index, u16 value) {\n"
                                 "  u16 values[2];\n"
                                 "  values[index] = value;\n"
                                 "  return values[index];\n"
                                 "}\n";
    static const char conversion_source[] =
        "typedef unsigned short u16;\n"
        "typedef unsigned int u32;\n"
        "u32 promoted_return(u16 value) { return value + 0u; }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *output = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t conversion_unit;
    ctool_c_translation_unit_t invalid_conversion_unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t bytes;
    ctool_u8 *first_object = NULL;
    ctool_c_expression_t *invalid_expressions = NULL;
    ctool_u32 first_object_size = 0u;
    ctool_u32 promotion_index = CTOOL_C_AST_NONE;
    ctool_u32 unsigned_int_type = CTOOL_C_TYPE_NONE;
    ctool_u32 index;
    ctool_arena_mark_t mark;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&conversion_unit, 0, sizeof(conversion_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/narrow-values.c", source, &unit) ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        goto cleanup;
    }
    if (unit.function_definition_count != 30u) {
        (void)fprintf(stderr, "narrow value function inventory differs\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &output);
    if (!obj_test_check_status(status, CTOOL_OK, "narrow value object buffer")) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, output);
    bytes = ctool_buffer_view(output);
    if (!obj_test_check_status(status, CTOOL_OK, "narrow value object emission") ||
        bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_object_size = bytes.size;
    first_object = (ctool_u8 *)malloc((size_t)first_object_size);
    if (first_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(first_object, bytes.data, (size_t)first_object_size);
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, output);
    bytes = ctool_buffer_view(output);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat narrow value emission") ||
        bytes.size != first_object_size ||
        memcmp(bytes.data, first_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "narrow value object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/narrow-values.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read narrow value object") ||
        !validate_narrow_value_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/narrow-object-conversion.c", conversion_source,
                               &conversion_unit)) {
        goto cleanup;
    }
    for (index = 0u; index < conversion_unit.expression_count; index++) {
        if (conversion_unit.expressions[index].kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION &&
            conversion_unit.expressions[index].conversion == CTOOL_C_CONVERSION_INTEGER_PROMOTION) {
            promotion_index = index;
            break;
        }
    }
    for (index = 0u; index < conversion_unit.graph.type_count; index++) {
        if (conversion_unit.graph.types[index].kind == CTOOL_C_TYPE_UNSIGNED_INT &&
            conversion_unit.graph.types[index].qualifiers == 0u &&
            index < conversion_unit.layout.type_count &&
            conversion_unit.layout.types[index].size == 4u) {
            unsigned_int_type = index;
            break;
        }
    }
    if (promotion_index == CTOOL_C_AST_NONE || unsigned_int_type == CTOOL_C_TYPE_NONE ||
        conversion_unit.expression_count == 0u ||
        sizeof(*invalid_expressions) > SIZE_MAX / (size_t)conversion_unit.expression_count) {
        (void)fprintf(stderr, "narrow object conversion fixture differs\n");
        goto cleanup;
    }
    invalid_expressions = (ctool_c_expression_t *)malloc((size_t)conversion_unit.expression_count *
                                                         sizeof(*invalid_expressions));
    if (invalid_expressions == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, conversion_unit.expressions,
                 (size_t)conversion_unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[promotion_index].type = unsigned_int_type;
    invalid_conversion_unit = conversion_unit;
    invalid_conversion_unit.expressions = invalid_expressions;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_conversion_unit, output, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "object integer promotion with the wrong target")) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, conversion_unit.expressions,
                 (size_t)conversion_unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[promotion_index].conversion = CTOOL_C_CONVERSION_USUAL_ARITHMETIC;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_conversion_unit, output, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "object usual conversion before integer promotion")) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_expressions);
    free(first_object);
    obj_test_dispose_unit_snapshot(&snapshot);
    if (output != (ctool_buffer_t *)0) {
        ctool_buffer_close(output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("narrow-values: ok");
        return 0;
    }
    return 1;
}
