/**
 * @file machine.h
 * @brief Share the register model and instruction execution checks.
 *
 * The integer and floating tests use one model of i386 registers and memory.
 */

#ifndef CUPIDC_OBJECT_TEST_MACHINE_H
#define CUPIDC_OBJECT_TEST_MACHINE_H

#include "contract.h"

#define NARROW_ORACLE_MEMORY_SIZE 256u
#define NARROW_ORACLE_INITIAL_ESP 192u
#define NARROW_ORACLE_EAX 0u
#define NARROW_ORACLE_ECX 1u
#define NARROW_ORACLE_EDX 2u
#define NARROW_ORACLE_EBX 3u
#define NARROW_ORACLE_ESP 4u
#define NARROW_ORACLE_EBP 5u
#define NARROW_ORACLE_ESI 6u
#define NARROW_ORACLE_EDI 7u
#define FLOATING_ORACLE_X87_DEPTH 8u

#define WIDE_ORACLE_TEXT_LIMIT 16384u
#define WIDE_ORACLE_BSS_BASE 32u
#define WIDE_ORACLE_INITIAL_ESP 204u
#define WIDE_ORACLE_RETURN_SENTINEL 0x13579bdfu
#define WIDE_ORACLE_EBX_SENTINEL 0xc3d2e1f0u
#define WIDE_ORACLE_ESI_SENTINEL 0x4b5a6978u
#define WIDE_ORACLE_EDI_SENTINEL 0x8796a5b4u
#define WIDE_ORACLE_STEP_LIMIT 8192u
#define WIDE_ORACLE_CALL_LIMIT 32u

typedef struct {
    ctool_u32 registers[8];
    ctool_u64 xmm_bits[8];
    ctool_u8 memory[NARROW_ORACLE_MEMORY_SIZE];
    long double x87_values[FLOATING_ORACLE_X87_DEPTH];
    ctool_u64 x87_bits[FLOATING_ORACLE_X87_DEPTH];
    ctool_u16 x87_width_bits[FLOATING_ORACLE_X87_DEPTH];
    ctool_bool x87_bits_valid[FLOATING_ORACLE_X87_DEPTH];
    ctool_u8 x87_depth;
    ctool_bool zero_flag;
} narrow_oracle_machine_t;

int narrow_oracle_memory_range(ctool_u32 address, ctool_u32 width);
int narrow_oracle_read_memory(const narrow_oracle_machine_t *machine, ctool_u32 address,
                              ctool_u16 width_bits, ctool_u32 *value);
int narrow_oracle_write_memory(narrow_oracle_machine_t *machine, ctool_u32 address,
                               ctool_u16 width_bits, ctool_u32 value);
int narrow_oracle_memory_address(const narrow_oracle_machine_t *machine,
                                 const ctool_x86_memory_t *memory, ctool_u32 *address);
int narrow_oracle_read_operand(const narrow_oracle_machine_t *machine,
                               const ctool_x86_operand_t *operand, ctool_u32 *value);
int narrow_oracle_write_operand(narrow_oracle_machine_t *machine,
                                const ctool_x86_operand_t *operand, ctool_u32 value);
int narrow_oracle_step(narrow_oracle_machine_t *machine, const ctool_x86_instruction_t *instruction,
                       ctool_bool *returned);
int narrow_oracle_execute(ctool_job_t *job, const ctool_elf32_section_t *text,
                          const ctool_elf32_symbol_t *symbol, ctool_u32 input,
                          ctool_u16 stored_width_bits, ctool_u32 *result, ctool_u32 *stored_slot);
int validate_wide_snapshot_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                    const ctool_elf32_symbol_t *function,
                                    ctool_u32 minimum_eax_stores, ctool_u32 minimum_edx_stores,
                                    ctool_u32 expected_return_pairs, int require_literal_words,
                                    const char *context);
int wide_oracle_relocate_text_with_data(const ctool_elf32_object_t *object,
                                        const ctool_elf32_section_t *text,
                                        const ctool_elf32_section_t *data, ctool_u32 data_base,
                                        ctool_u8 *relocated, ctool_u32 relocated_capacity);
int wide_oracle_add_subtract_step(narrow_oracle_machine_t *machine,
                                  const ctool_x86_instruction_t *instruction,
                                  ctool_bool *carry_flag, ctool_bool *handled);
int wide_oracle_flag_step(narrow_oracle_machine_t *machine,
                          const ctool_x86_instruction_t *instruction, ctool_bool *zero_flag,
                          ctool_bool *carry_flag, ctool_bool *sign_flag, ctool_bool *overflow_flag,
                          ctool_bool *handled);
int floating_oracle_step(narrow_oracle_machine_t *machine,
                         const ctool_x86_instruction_t *instruction, ctool_bool *handled);
int wide_oracle_execute_arguments(ctool_job_t *job, const ctool_elf32_object_t *object,
                                  const ctool_elf32_section_t *text,
                                  const ctool_elf32_symbol_t *symbol, const ctool_u32 *arguments,
                                  ctool_u32 argument_count, ctool_u32 *low_out,
                                  ctool_u32 *high_out);
int wide_oracle_execute(ctool_job_t *job, const ctool_elf32_object_t *object,
                        const ctool_elf32_section_t *text, const ctool_elf32_symbol_t *symbol,
                        ctool_u32 input, ctool_u32 *low_out, ctool_u32 *high_out);
int wide_function_symbol_is_valid(const ctool_elf32_object_t *object,
                                  const ctool_elf32_section_t *text,
                                  const ctool_elf32_symbol_t *symbol);
int validate_wide_value_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                 const ctool_elf32_symbol_t *symbol, ctool_u32 expected_copies,
                                 ctool_u32 expected_zeroes);
int validate_wide_parameter_object(ctool_job_t *job, const ctool_elf32_object_t *object);
int expect_wide_oracle_result(ctool_job_t *job, const ctool_elf32_object_t *object,
                              const ctool_elf32_section_t *text, const char *symbol_name,
                              const ctool_u32 *arguments, ctool_u32 argument_count,
                              ctool_u32 expected_low, ctool_u32 expected_high, const char *context);
int expect_wide_oracle_low_result(ctool_job_t *job, const ctool_elf32_object_t *object,
                                  const ctool_elf32_section_t *text, const char *symbol_name,
                                  const ctool_u32 *arguments, ctool_u32 argument_count,
                                  ctool_u32 expected_low, const char *context);
int validate_wide_operation_object(ctool_job_t *job, const ctool_elf32_object_t *object);
int validate_active_wide_helper_object(const ctool_elf32_object_t *object);

#endif
