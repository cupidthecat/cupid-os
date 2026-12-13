/**
 * @file floating.h
 * @brief Declare checks for floating payloads and long double objects.
 *
 * These routines compare emitted objects with source-level initializer records.
 */

#ifndef CUPIDC_OBJECT_TEST_FLOATING_H
#define CUPIDC_OBJECT_TEST_FLOATING_H

#include "contract.h"

typedef struct {
    const char *symbol_name;
    ctool_u32 arguments[6];
    ctool_u32 argument_count;
    ctool_u32 expected;
    const char *context;
} floating_arithmetic_case_t;

int validate_float_promotion_function(ctool_job_t *job, const ctool_elf32_object_t *object,
                                      const ctool_elf32_section_t *text, const char *name);
int validate_long_double_local_object(ctool_job_t *job, const ctool_elf32_object_t *object);
int validate_integer_long_double_usual_object(ctool_job_t *job, const ctool_elf32_object_t *object);
int validate_long_double_literal_function(ctool_job_t *job, const ctool_elf32_object_t *object,
                                          const char *name, ctool_u32 low_word, ctool_u32 high_word,
                                          ctool_u32 biased_exponent,
                                          ctool_u32 expected_fingerprint);
int validate_long_double_call_object(ctool_job_t *job, const ctool_elf32_object_t *object);
int long_double_payload_matches(const ctool_elf32_section_t *section, ctool_u32 offset,
                                ctool_u64 significand, ctool_u32 high_bits);
int long_double_symbol_payload_matches(const ctool_elf32_section_t *section,
                                       const ctool_elf32_symbol_t *symbol, ctool_u64 significand,
                                       ctool_u32 high_bits);
int little_u32_payload_matches(const ctool_elf32_section_t *section, ctool_u32 offset,
                               ctool_u32 expected);
ctool_u32 find_file_static_initializer(const ctool_c_translation_unit_t *unit, const char *name);
ctool_u32 find_single_return_expression(const ctool_c_translation_unit_t *unit, const char *name);
ctool_u32 find_initializer_child_at(const ctool_c_translation_unit_t *unit, ctool_u32 initializer,
                                    ctool_u32 child_offset);
const ctool_c_type_node_t *object_unwrapped_type(const ctool_c_translation_unit_t *unit,
                                                 ctool_u32 type, ctool_u32 *base_out,
                                                 ctool_u32 *qualifiers_out);
int validate_static_long_double_integer_object(const ctool_c_translation_unit_t *unit,
                                               const ctool_elf32_object_t *object,
                                               ctool_bytes_t image);
int static_control_symbol_payloads_match(const ctool_elf32_object_t *actual,
                                         const ctool_elf32_object_t *canonical);
int validate_static_long_double_control_object(const ctool_c_translation_unit_t *unit,
                                               const ctool_elf32_object_t *object,
                                               ctool_bytes_t image);
int validate_long_double_static_object(const ctool_c_translation_unit_t *unit,
                                       const ctool_elf32_object_t *object);
int validate_long_double_static_aggregate_object(const ctool_c_translation_unit_t *unit,
                                                 const ctool_elf32_object_t *object);

#endif
