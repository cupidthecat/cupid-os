/**
 * @file validation.h
 * @brief Share decoding and layout checks across related object tests.
 *
 * The static data and assembly suites call these checks across translation
 * units.
 */

#ifndef CUPIDC_OBJECT_TEST_VALIDATION_H
#define CUPIDC_OBJECT_TEST_VALIDATION_H

#include "contract.h"

int validate_external_definition_inline_object(const ctool_c_translation_unit_t *unit,
                                               const ctool_elf32_object_t *object);
int validate_external_object_load(const ctool_elf32_object_t *object);
int validate_while_object(ctool_job_t *job, const ctool_elf32_object_t *object);
int validate_do_object(ctool_job_t *job, const ctool_elf32_object_t *object);
int validate_for_object(ctool_job_t *job, const ctool_elf32_object_t *object);
int validate_declaration_for_object(ctool_job_t *job, const ctool_elf32_object_t *object);
int validate_selection_edge_object(ctool_job_t *job, const ctool_elf32_object_t *object);
int validate_function_object(ctool_job_t *job, const ctool_elf32_object_t *object);
int validate_object(const ctool_c_translation_unit_t *unit, const ctool_elf32_object_t *object);
int validate_layout_object(const ctool_elf32_object_t *object);
int check_integer_emission(ctool_job_t *job, ctool_buffer_t *second);
int check_assignment_emission(ctool_job_t *job, ctool_buffer_t *second);
int block_static_relocation_matches(const ctool_elf32_object_t *object,
                                    const ctool_elf32_section_t *target_section, ctool_u32 offset,
                                    const ctool_elf32_symbol_t *symbol);
int inline_assembly_memory_uses_ebp(const ctool_x86_operand_t *operand);
int inline_assembly_values_match(const ctool_x86_value_t *left, const ctool_x86_value_t *right);
int validate_x87_register_operand(const ctool_x86_operand_t *operand,
                                  ctool_x86_reg_class_t class_id, ctool_u8 index);
int validate_x87_memory_operand(const ctool_x86_operand_t *operand, ctool_u16 width_bits,
                                ctool_u8 base_register, ctool_i32 displacement);
int validate_x87_round_down_memory_operand(const ctool_x86_operand_t *operand, ctool_u16 width_bits,
                                           ctool_u8 base_register, ctool_i32 displacement);
int validate_x87_round_down_register_operand(const ctool_x86_operand_t *operand,
                                             ctool_x86_reg_class_t class_id, ctool_u8 index);
int validate_x87_round_down_immediate_operand(const ctool_x86_operand_t *operand,
                                              ctool_u16 width_bits, ctool_u32 bits);
int file_scope_rounding_imm8_matches(const ctool_x86_operand_t *operand, ctool_u32 bits);
int file_scope_fabs_register_matches(const ctool_x86_operand_t *operand);
int file_scope_fabs_memory_matches(const ctool_x86_operand_t *operand, ctool_u16 width_bits,
                                   ctool_x86_reg_class_t base_class, ctool_u8 base_index,
                                   ctool_u16 displacement_bits, ctool_u32 displacement);

#endif
