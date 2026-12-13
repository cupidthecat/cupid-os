/**
 * @file cupidc_callbacks.h
 * @brief Check function signatures and manage symbol transactions.
 *
 * Declarations and calls use these checks before binding a callback. Program
 * and REPL entry points decide when to roll back changes.
 */

#ifndef CUPIDC_CALLBACKS_H
#define CUPIDC_CALLBACKS_H

#include "cupidc.h"

typedef struct {
    cc_token_t name;
    cc_function_pointer_signature_t signature;
    uint32_t const_qualifiers;
    /* 0 is scalar, -1 is inferred from an initializer, positive is fixed. */
    int array_count;
} cc_named_function_pointer_declarator_t;

typedef struct {
    cc_token_t name;
    cc_type_t type;
    int struct_index;
    uint32_t const_qualifiers;
    int function_pointer_signature_handle;
} cc_named_parameter_declarator_t;

/* Parse and check function pointer declarators and initializers. */
int cc_parse_named_function_pointer_declarator(cc_state_t *cc, cc_type_t return_type,
                                               int return_struct_index, int return_array_count,
                                               uint32_t return_const_qualifiers,
                                               cc_named_function_pointer_declarator_t *declarator);
void cc_apply_named_function_pointer_declarator(
    cc_symbol_t *symbol, const cc_named_function_pointer_declarator_t *declarator);
int cc_parse_raw_function_pointer_field(cc_state_t *cc, cc_type_t return_type,
                                        int return_struct_index, int return_array_count,
                                        cc_token_t *field_name, int *signature_handle,
                                        uint32_t *field_qualifiers);
int cc_parse_named_free_function_parameter(cc_state_t *cc, cc_type_t base_type, int struct_index,
                                           int typedef_array_count, uint32_t const_qualifiers,
                                           int typedef_index,
                                           cc_named_parameter_declarator_t *parameter);
int cc_parse_typedef_declaration(cc_state_t *cc, int require_semicolon);
int cc_function_pointer_signatures_match(cc_state_t *cc, const cc_symbol_t *left,
                                         const cc_symbol_t *right);
int cc_apply_function_pointer_initializer_candidates(cc_state_t *cc, const cc_symbol_t *pointer,
                                                     cc_symbol_t *const *targets, int target_count);
int cc_validate_function_pointer_argument_value(cc_state_t *cc,
                                                int function_pointer_signature_handle);
int cc_validate_function_pointer_assignment_value(cc_state_t *cc, const cc_symbol_t *pointer);
int cc_validate_function_pointer_assignment_value_handle(cc_state_t *cc,
                                                         int function_pointer_signature_handle);
int cc_parse_global_function_pointer_initializer(cc_state_t *cc, cc_symbol_t *pointer,
                                                 uint32_t data_offset, int list_element);
int cc_parse_data_backed_raw_function_pointer_declaration(
    cc_state_t *cc, const cc_named_function_pointer_declarator_t *declarator,
    int require_semicolon);
int cc_parse_function_pointer_local_initializer(cc_state_t *cc, cc_symbol_t *pointer,
                                                int32_t local_slot);
int cc_parse_automatic_raw_function_pointer_array_declaration(
    cc_state_t *cc, const cc_named_function_pointer_declarator_t *declarator);

/* Manage symbol lookup, binding signatures and parser rollback. */
int cc_copy_function_pointer_typedef_signature(cc_state_t *cc, int typedef_index,
                                               cc_symbol_t *symbol);
int cc_get_function_pointer_signature(cc_state_t *cc, int signature_handle,
                                      cc_function_pointer_signature_t *signature);
int cc_copy_function_pointer_signature_handle(cc_state_t *cc, int signature_handle,
                                              cc_symbol_t *symbol);
int cc_function_pointer_signature_handles_match(cc_state_t *cc, int left_handle, int right_handle);
int cc_function_pointer_signature_handles_equal(cc_state_t *cc, int left_handle, int right_handle);
int cc_validate_function_pointer_parameter_signature(cc_state_t *cc, int signature_handle,
                                                     int depth);
int cc_validate_kernel_binding_signature(cc_state_t *cc,
                                         const cc_function_pointer_signature_t *signature);
int cc_begin_program_symbol_transaction(cc_state_t *cc, int symbol_checkpoint);
int cc_snapshot_program_symbol(cc_state_t *cc, cc_symbol_t *symbol);
void cc_finish_program_symbol_transaction(cc_state_t *cc, int rollback);
int cc_begin_function_signature_transaction(cc_state_t *cc);
int cc_journal_function_signature(cc_state_t *cc, cc_symbol_t *target,
                                  cc_signature_rollback_kind_t kind);
void cc_finish_function_signature_transaction(cc_state_t *cc, int rollback);

#endif
