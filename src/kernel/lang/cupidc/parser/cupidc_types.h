/**
 * @file cupidc_types.h
 * @brief Resolve type names, storage layouts and constant expressions.
 *
 * Declarations, casts and sizeof share the same type and layout rules.
 * Constant expressions also carry their signedness.
 */

#ifndef CUPIDC_TYPES_H
#define CUPIDC_TYPES_H

#include "cupidc.h"

enum { CC_CONST_OBJECT = 1 };

typedef struct {
    uint64_t bits;
    cc_type_t type;
} cc_const_int_value_t;

/* Parse type names and compute record, array and pointer layouts. */
int cc_is_type_prefix(cc_token_type_t t);
void cc_add_typedef_alias(cc_state_t *cc, const char *name, cc_type_t type, int struct_index,
                          int array_count, uint32_t const_qualifiers);
int cc_is_type_or_typedef(cc_state_t *cc, cc_token_t tok);
int cc_last_type_function_pointer_signature_handle(cc_state_t *cc, cc_type_t type);
int cc_parse_record_field_declarator(cc_state_t *cc, cc_type_t *field_type, int *field_struct_index,
                                     int *field_array_count, cc_token_t *field_name,
                                     int *signature_handle, uint32_t *field_qualifiers);
void cc_retain_field_function_pointer_signature(cc_field_t *field, int signature_handle);
int cc_is_object_pointer_type(cc_type_t type);
uint32_t cc_pointer_result_qualifiers(cc_type_t type, uint32_t qualifiers);
cc_type_t cc_pointed_object_type(cc_type_t type);
cc_type_t cc_object_pointer_type(cc_type_t type);
cc_type_t cc_apply_pointer_declarator(cc_state_t *cc, cc_type_t base, int pointer_depth);
cc_type_t cc_adjust_array_parameter_declarator(cc_state_t *cc, cc_type_t element_type,
                                               int typedef_array_count);
int cc_get_or_add_struct_tag(cc_state_t *cc, const char *name);
int cc_struct_is_complete(cc_state_t *cc, int struct_index);
cc_field_t *cc_find_field(cc_state_t *cc, int struct_index, const char *name);
void cc_make_method_symbol(char *out, const char *class_name, const char *method_name);
int cc_checked_record_field_layout(cc_state_t *cc, int32_t current_size, int32_t field_size,
                                   int32_t field_align, int32_t *field_offset, int32_t *next_size);
int cc_parse_typedef_array_declarator(cc_state_t *cc, cc_type_t element_type, int struct_index,
                                      int inherited_count, int *array_count);
uint32_t cc_parse_pointer_qualifiers(cc_state_t *cc);
cc_type_t cc_parse_type(cc_state_t *cc);
int32_t cc_align_up(int32_t value, int32_t align);
int32_t cc_type_align(cc_state_t *cc, cc_type_t type, int struct_index);
int32_t cc_type_size(cc_state_t *cc, cc_type_t type, int struct_index);
int cc_checked_array_bytes(cc_state_t *cc, int32_t count, int32_t stride, int32_t *out);
int cc_reserve_local_frame(cc_state_t *cc, int32_t bytes, int32_t align, int32_t *out_offset);
int32_t cc_sizeof_symbol_deref(cc_state_t *cc, cc_symbol_t *sym, int deref_count);

/* Evaluate integer constant expressions for bounds and pointer checks. */
cc_const_int_value_t cc_const_int(uint64_t bits, cc_type_t type);
int cc_parse_const_int_value_expr(cc_state_t *cc, cc_const_int_value_t *out);
int cc_parse_const_int_expr(cc_state_t *cc, int32_t *out);
int cc_parse_enum_definition(cc_state_t *cc);
int cc_parse_static_scalar_initializer(cc_state_t *cc, uint32_t offset, cc_type_t type,
                                       int align_strings);
int cc_eval_integer_constant_binary(cc_token_type_t op, uint32_t left_value, int left_is_unsigned,
                                    uint32_t right_value, int right_is_unsigned,
                                    cc_type_t operation_type, uint32_t *result,
                                    int *result_is_unsigned);

#endif
