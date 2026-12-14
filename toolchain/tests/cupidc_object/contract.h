/**
 * @file contract.h
 * @brief Share job, snapshot and object inspection helpers.
 *
 * These helpers let each mode check diagnostics and preserve the original unit.
 */

#ifndef CUPIDC_OBJECT_TEST_CONTRACT_H
#define CUPIDC_OBJECT_TEST_CONTRACT_H

#include "ctool.h"
#include "ctool_host.h"
#include "cupidasm.h"
#include "cupidc_emit.h"
#include "cupidc_frontend.h"
#include "cupidc_ir.h"
#include "cupidc_pp.h"
#include "cupidld.h"
#include "elf32.h"
#include "x86.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    ctool_c_translation_unit_t unit;
    ctool_c_binding_t *bindings;
    ctool_c_object_definition_t *object_definitions;
    ctool_c_block_binding_t *block_bindings;
    ctool_c_initializer_t *initializers;
    ctool_c_initializer_element_t *initializer_elements;
    ctool_c_label_t *labels;
    ctool_c_function_definition_t *function_definitions;
    ctool_c_statement_t *statements;
    ctool_u32 *statement_children;
    ctool_c_assembly_t *assemblies;
    ctool_c_assembly_t *file_assemblies;
    ctool_c_assembly_operand_t *assembly_operands;
    ctool_c_expression_t *expressions;
    ctool_u32 *expression_children;
} unit_snapshot_t;

int obj_test_check_status(ctool_status_t actual, ctool_status_t expected, const char *context);
int obj_test_string_equal(ctool_string_t actual, const char *expected);
int obj_test_arena_marks_equal(ctool_arena_mark_t left, ctool_arena_mark_t right);
const ctool_elf32_section_t *obj_test_find_section(const ctool_elf32_object_t *object,
                                                   const char *name);
const ctool_elf32_symbol_t *obj_test_find_symbol(const ctool_elf32_object_t *object,
                                                 const char *name);
const ctool_elf32_symbol_t *obj_test_find_symbol_file_index(const ctool_elf32_object_t *object,
                                                            ctool_u32 file_index);
int obj_test_open_job(const char *host_root, ctool_host_adapter_t *adapter,
                      ctool_job_config_t *config, ctool_job_t **job_out);
int obj_test_open_arena_job(const char *host_root, ctool_u32 arena_bytes,
                            ctool_host_adapter_t *adapter, ctool_job_config_t *config,
                            ctool_job_t **job_out);
int obj_test_parse_source_features(ctool_job_t *job, const char *path, const char *text,
                                   ctool_bool gnu_extensions,
                                   ctool_bool implicit_function_declarations,
                                   ctool_bool compatibility_pointer_conversions,
                                   ctool_c_translation_unit_t *unit_out);
int obj_test_parse_source_mode(ctool_job_t *job, const char *path, const char *text,
                               ctool_bool gnu_extensions, ctool_c_translation_unit_t *unit_out);
int obj_test_parse_source(ctool_job_t *job, const char *path, const char *text,
                          ctool_c_translation_unit_t *unit_out);
int obj_test_floating_arithmetic_active_source_is_unchanged(ctool_job_t *job);
int obj_test_floating_conversion_active_source_is_unchanged(ctool_job_t *job);
int obj_test_active_source_contains(ctool_job_t *job, const char *path_text,
                                    const char *load_context, const char *change_message,
                                    const char *expected, const char *alternate);
int obj_test_active_source_contains_joined(ctool_job_t *job, const char *path_text,
                                           const char *load_context, const char *change_message,
                                           const char *expected_first, const char *expected_second);
int obj_test_active_object_sources_are_unchanged(ctool_job_t *job);
char *obj_test_make_align_up_fixture(void);
char *obj_test_make_do_fixture(void);
char *obj_test_make_integer_cast_fixture(void);
char *obj_test_make_signed_bits_fixture(void);
int obj_test_copy_array(const void *source, ctool_u32 count, size_t item_size, void **copy_out);
int obj_test_take_unit_snapshot(const ctool_c_translation_unit_t *unit, unit_snapshot_t *snapshot);
int obj_test_unit_snapshot_matches(const unit_snapshot_t *snapshot,
                                   const ctool_c_translation_unit_t *unit);
void obj_test_dispose_unit_snapshot(unit_snapshot_t *snapshot);
int obj_test_expect_new_diagnostic(const ctool_job_t *job, ctool_u32 before, ctool_u32 code,
                                   const char *expected_message, const char *context);
int obj_test_expect_object_failure(ctool_job_t *job, const ctool_c_translation_unit_t *unit,
                                   ctool_buffer_t *output, ctool_status_t expected_status,
                                   ctool_u32 expected_code, const char *expected_message,
                                   const char *context);
int obj_test_expect_object_failure_preserves_unit(
    ctool_job_t *job, const ctool_c_translation_unit_t *unit, ctool_buffer_t *output,
    ctool_status_t expected_status, ctool_u32 expected_code, const char *expected_message,
    const char *context);
int obj_test_expect_object_success_preserves_unit(ctool_job_t *job,
                                                  const ctool_c_translation_unit_t *unit,
                                                  ctool_buffer_t *output, const char *context);
int obj_test_expect_integer_initializer_rejection_and_recovery(
    ctool_job_t *job, const ctool_c_translation_unit_t *forged_unit,
    const ctool_c_translation_unit_t *valid_unit, ctool_buffer_t *scratch, ctool_bytes_t expected,
    const char *context, int *validation_red);
int obj_test_symbol_matches(const ctool_elf32_symbol_t *symbol, ctool_u32 file_index,
                            ctool_u32 binding, ctool_u32 type,
                            ctool_elf32_symbol_placement_t placement, ctool_u32 section_file_index,
                            ctool_u32 value, ctool_u32 size);
int obj_test_decode_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                             const ctool_elf32_symbol_t *symbol,
                             const ctool_x86_mnemonic_t *expected, ctool_u32 expected_count,
                             const ctool_u8 *expected_bytes, ctool_u32 expected_size,
                             const ctool_u32 *expected_branch_targets,
                             ctool_u32 expected_branch_count, const char *context);
int obj_test_bytes_contain(ctool_bytes_t haystack, const ctool_u8 *needle, ctool_u32 needle_size);
int obj_test_symbol_bytes_contain(const ctool_elf32_section_t *section,
                                  const ctool_elf32_symbol_t *symbol, const ctool_u8 *needle,
                                  ctool_u32 needle_size);
int obj_test_bit_field_promotion_active_sources_are_unchanged(ctool_job_t *job);
int object_source_spelling_contract(void);

#endif
