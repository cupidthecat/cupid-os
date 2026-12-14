/**
 * @file cupidc_ir_internal.h
 * @brief Declare interfaces between CupidC IR lowering modules.
 *
 * Shares the private lowering context, types, and operations used to
 * turn a typed translation unit into linear IR.
 */

#ifndef CUPID_TOOLCHAIN_CUPIDC_IR_INTERNAL_H
#define CUPID_TOOLCHAIN_CUPIDC_IR_INTERNAL_H

#include "cupidc_ir.h"

#define CIR_STACK_LIMIT (CTOOL_C_PARSE_NESTING_LIMIT + 1u)
#define CIR_CONTROL_PATCH_BREAK 1u
#define CIR_CONTROL_PATCH_CONTINUE 2u
#define CIR_SWITCH_EXIT_PATCH 3u
#define CIR_SWITCH_CASE_PATCH_TAG 0x4000000000000000ull
#define CIR_GOTO_PATCH_TAG 0x8000000000000000ull

typedef enum {
  CIR_STACK_VALUE = 1,
  CIR_STACK_ADDRESS,
  CIR_STACK_FUNCTION_DESIGNATOR
} cir_stack_kind_t;

typedef struct {
  cir_stack_kind_t kind;
  ctool_u32 type;
} cir_stack_entry_t;

typedef enum {
  CIR_INITIALIZER_ARRAY_ELEMENT = 1,
  CIR_INITIALIZER_RECORD_MEMBER
} cir_initializer_path_kind_t;

typedef struct {
  cir_initializer_path_kind_t kind;
  ctool_u32 parent_type;
  ctool_u32 child_type;
  ctool_u32 subobject;
} cir_initializer_path_t;

typedef struct {
  ctool_c_ir_instruction_kind_t address_kind;
  ctool_u32 reference;
  ctool_u32 type;
  const ctool_c_pp_location_t *location;
  const ctool_c_pp_location_t *physical_location;
} cir_initializer_object_t;

typedef struct {
  ctool_u32 left;
  ctool_u32 right;
  ctool_u32 left_carried_qualifiers;
  ctool_u32 right_carried_qualifiers;
  ctool_bool parameter_context;
  ctool_bool ignore_qualifiers;
} cir_type_pair_t;

typedef struct {
  cir_type_pair_t *items;
  ctool_u32 count;
  ctool_u32 capacity;
} cir_type_pair_vector_t;

typedef enum { CIR_CONTROL_LOOP = 1, CIR_CONTROL_SWITCH } cir_control_kind_t;

typedef struct {
  cir_control_kind_t kind;
  ctool_u32 first_instruction;
  ctool_u32 continue_target;
  ctool_u32 condition_type;
  ctool_bool has_break;
  ctool_bool has_continue;
  ctool_bool switch_entry_reachable;
} cir_control_frame_t;

typedef struct {
  cir_control_kind_t kind;
  ctool_bool has_break;
  ctool_bool has_continue;
  ctool_bool has_default;
  ctool_bool switch_entry_reachable;
} cir_reach_control_frame_t;

typedef struct {
  ctool_job_t *job;
  const ctool_c_translation_unit_t *unit;
  ctool_arena_t *arena;
  ctool_c_ir_function_t *functions;
  ctool_c_ir_instruction_t *instructions;
  ctool_u32 instruction_count;
  ctool_u32 instruction_capacity;
  ctool_u32 *argument_types;
  ctool_u32 argument_type_count;
  ctool_u32 argument_type_capacity;
  ctool_u32 *file_assemblies;
  ctool_u32 function_first_instruction;
  ctool_u32 function_binding;
  ctool_u32 function_declared_type;
  ctool_u32 function_body_statement;
  ctool_u32 function_first_parameter;
  ctool_u32 function_parameter_count;
  ctool_u32 function_first_block_binding;
  ctool_u32 function_block_binding_count;
  ctool_u32 visible_block_binding_end;
  ctool_u32 block_binding_cursor;
  ctool_u32 function_first_label;
  ctool_u32 function_label_count;
  ctool_u32 label_cursor;
  ctool_u32 statement_cursor;
  ctool_u32 assembly_cursor;
  ctool_u32 *label_targets;
  ctool_bool *label_reachable;
  ctool_bool function_reachable_fallthrough;
  ctool_bool function_has_patched_target;
  ctool_u32 function_maximum_patched_target;
  ctool_bool count_only_validation;
  ctool_u32 function_result_type;
  ctool_bool function_variadic;
  cir_stack_entry_t stack[CIR_STACK_LIMIT];
  ctool_u32 stack_depth;
  ctool_u32 maximum_stack_depth;
  cir_initializer_path_t initializer_path[CTOOL_C_PARSE_NESTING_LIMIT];
  cir_control_frame_t control_frames[CTOOL_C_PARSE_NESTING_LIMIT];
  ctool_u32 control_depth;
  cir_reach_control_frame_t reach_control_frames[CTOOL_C_PARSE_NESTING_LIMIT];
  ctool_u32 reach_control_depth;
  ctool_bool failure_reported;
  ctool_status_t relation_status;
} cir_context_t;

typedef struct {
  const ctool_c_expression_t *record_expression;
  const ctool_c_record_member_t *member;
  const ctool_c_type_layout_t *record_layout;
  const ctool_c_type_layout_t *member_type_layout;
  const ctool_c_type_layout_t *designator_layout;
  const ctool_c_member_layout_t *member_layout;
  ctool_u32 record_child;
  ctool_u32 member_base;
  ctool_u32 member_qualifiers;
} cir_member_info_t;

void cir_zero(void *destination, ctool_u32 size);
ctool_bool cir_string_equal(ctool_string_t left, ctool_string_t right);
ctool_bool cir_add_overflows(ctool_u32 left, ctool_u32 right);
ctool_bool cir_multiply_overflows(ctool_u32 left, ctool_u32 right);
ctool_status_t cir_emit_failure(cir_context_t *context, ctool_status_t status,
                                ctool_u32 code,
                                const ctool_c_pp_location_t *location,
                                const char *message);
ctool_status_t cir_invalid_unit(cir_context_t *context,
                                const ctool_c_pp_location_t *location);
ctool_status_t cir_unsupported_statement(cir_context_t *context,
                                         const ctool_c_pp_location_t *location);
ctool_status_t
cir_unsupported_expression(cir_context_t *context,
                           const ctool_c_pp_location_t *location);
ctool_status_t
cir_unsupported_conversion(cir_context_t *context,
                           const ctool_c_pp_location_t *location);
ctool_status_t cir_unsupported_type(cir_context_t *context,
                                    const ctool_c_pp_location_t *location);
ctool_status_t
cir_unsupported_initializer_leaf(cir_context_t *context,
                                 const ctool_c_pp_location_t *location,
                                 const char *message);
ctool_status_t cir_alloc_array(cir_context_t *context, ctool_u32 count,
                               ctool_u32 element_size, void **array_out);

ctool_bool cir_naked_ipi_wrapper_template(ctool_string_t template_text,
                                          ctool_string_t *callee_out);
ctool_bool cir_naked_panic_template(ctool_string_t template_text);
ctool_status_t cir_validate_assembly_slices(cir_context_t *context);
ctool_status_t cir_validate_file_assemblies(cir_context_t *context);
ctool_status_t
cir_lower_assembly_statement(cir_context_t *context, ctool_u32 statement_index,
                             const ctool_c_statement_t *statement,
                             ctool_u32 statement_depth);

const ctool_c_type_node_t *cir_type_node(const cir_context_t *context,
                                         ctool_u32 type);
const ctool_c_type_node_t *cir_unwrapped_type(const cir_context_t *context,
                                              ctool_u32 type);
ctool_bool cir_underlying_type(const cir_context_t *context, ctool_u32 type,
                               ctool_u32 *base_out, ctool_u32 *qualifiers_out,
                               const ctool_c_type_node_t **node_out);
ctool_bool cir_type_has_atomic_qualification(const cir_context_t *context,
                                             ctool_u32 type);
ctool_bool cir_type_has_volatile_qualification(const cir_context_t *context,
                                               ctool_u32 type);
ctool_bool cir_type_is_void(const cir_context_t *context, ctool_u32 type);
ctool_bool cir_kernel_entry_context_is_valid(const cir_context_t *context,
                                             ctool_u32 statement_index,
                                             ctool_u32 statement_depth);
ctool_bool cir_type_is_i32_integer(const cir_context_t *context,
                                   ctool_u32 type);
ctool_bool cir_type_is_represented_integer(const cir_context_t *context,
                                           ctool_u32 type);
ctool_bool cir_type_is_wide_integer(const cir_context_t *context,
                                    ctool_u32 type);
ctool_bool cir_type_is_value_integer(const cir_context_t *context,
                                     ctool_u32 type);
ctool_bool cir_type_is_i32_pointer(const cir_context_t *context,
                                   ctool_u32 type);
ctool_bool cir_type_is_i32_function_pointer(const cir_context_t *context,
                                            ctool_u32 type);
ctool_bool cir_function_pointer_cast_is_valid(const cir_context_t *context,
                                              ctool_u32 source_type,
                                              ctool_u32 target_type);
ctool_bool cir_type_is_i32_pointer_value(const cir_context_t *context,
                                         ctool_u32 type);
ctool_bool cir_null_pointer_conversion_source_is_valid(
    const cir_context_t *context, ctool_u32 expression, ctool_u32 type);
ctool_bool cir_type_is_i32_scalar(const cir_context_t *context, ctool_u32 type);
ctool_bool cir_type_is_floating_value(const cir_context_t *context,
                                      ctool_u32 type);
ctool_bool cir_type_is_value_scalar(const cir_context_t *context,
                                    ctool_u32 type);
ctool_bool cir_type_is_truth_scalar(const cir_context_t *context,
                                    ctool_u32 type);
ctool_bool
cir_type_is_addressable_unspecified_array(const cir_context_t *context,
                                          ctool_u32 type);
ctool_bool cir_types_compatible(cir_context_t *context, ctool_u32 left,
                                ctool_u32 right);
ctool_bool cir_array_decay_types_match(cir_context_t *context,
                                       ctool_u32 array_type,
                                       ctool_u32 pointer_type);
ctool_bool cir_pointer_value_types_match(cir_context_t *context,
                                         ctool_u32 object_type,
                                         ctool_u32 value_type);
ctool_bool
cir_pointer_comparison_types_match(cir_context_t *context, ctool_u32 left_type,
                                   ctool_u32 right_type,
                                   ctool_bool require_object_referents);
ctool_bool
cir_pointer_conversion_is_valid(cir_context_t *context, ctool_u32 source_type,
                                ctool_u32 target_type,
                                ctool_c_conversion_kind_t conversion);
ctool_bool cir_i32_bits_are_canonical(ctool_u64 bits, ctool_bool is_signed);
ctool_bool cir_type_is_plain_signed_int(const cir_context_t *context,
                                        ctool_u32 type);
ctool_u32 cir_plain_signed_int_type(const cir_context_t *context);
ctool_bool cir_type_is_complete_aggregate_object(const cir_context_t *context,
                                                 ctool_u32 type);
ctool_bool cir_type_is_complete_record_object(const cir_context_t *context,
                                              ctool_u32 type);
ctool_bool cir_type_is_character_array(const cir_context_t *context,
                                       ctool_u32 type);
ctool_bool cir_type_is_record_value(const cir_context_t *context,
                                    ctool_u32 type);
ctool_bool cir_type_is_record_candidate(const cir_context_t *context,
                                        ctool_u32 type);
ctool_bool cir_record_value_types_match(const cir_context_t *context,
                                        ctool_u32 left, ctool_u32 right);
ctool_bool cir_integer_value_types_match(const cir_context_t *context,
                                         ctool_u32 object_type,
                                         ctool_u32 value_type);
ctool_bool cir_scalar_value_types_match(cir_context_t *context,
                                        ctool_u32 object_type,
                                        ctool_u32 value_type);
ctool_bool cir_narrow_integer_kind(ctool_c_type_kind_t kind);
ctool_bool cir_integer_promotion_is_valid(const cir_context_t *context,
                                          ctool_u32 source_type,
                                          ctool_u32 target_type);
ctool_bool
cir_integer_conversion_is_valid(const cir_context_t *context,
                                ctool_u32 source_type, ctool_u32 target_type,
                                ctool_c_conversion_kind_t conversion);
ctool_bool cir_float_promotion_is_valid(const cir_context_t *context,
                                        ctool_u32 source_type,
                                        ctool_u32 target_type);
ctool_bool
cir_floating_conversion_is_valid(const cir_context_t *context,
                                 ctool_u32 source_type, ctool_u32 target_type,
                                 ctool_c_conversion_kind_t conversion);

ctool_status_t cir_push(cir_context_t *context, cir_stack_kind_t kind,
                        ctool_u32 type);
ctool_status_t cir_pop(cir_context_t *context, cir_stack_entry_t *entry_out);
ctool_u32 cir_function_offset(const cir_context_t *context);
ctool_status_t cir_append_instruction(
    cir_context_t *context, ctool_c_ir_instruction_kind_t kind, ctool_u32 type,
    ctool_u32 input_type, ctool_c_expression_operator_t operation,
    ctool_c_conversion_kind_t conversion, ctool_u32 reference,
    ctool_u64 integer_bits, const ctool_c_pp_location_t *location,
    const ctool_c_pp_location_t *physical_location, ctool_u32 *index_out);
ctool_status_t cir_append_argument_type(cir_context_t *context, ctool_u32 type);
ctool_status_t
cir_duplicate_address(cir_context_t *context, ctool_u32 type,
                      const ctool_c_pp_location_t *location,
                      const ctool_c_pp_location_t *physical_location);
ctool_bool cir_integer_mutation_promotion_type(const cir_context_t *context,
                                               ctool_u32 type,
                                               ctool_u32 *promoted_type_out);
ctool_bool
cir_represented_bit_field_promotion_type(const cir_context_t *context,
                                         ctool_u32 type, ctool_u32 bit_width,
                                         ctool_u32 *promoted_type_out);
ctool_status_t cir_convert_top_integer(
    cir_context_t *context, ctool_u32 input_type, ctool_u32 output_type,
    ctool_c_conversion_kind_t conversion, const ctool_c_pp_location_t *location,
    const ctool_c_pp_location_t *physical_location);
ctool_status_t cir_convert_top_floating(
    cir_context_t *context, ctool_u32 input_type, ctool_u32 output_type,
    ctool_c_conversion_kind_t conversion, const ctool_c_pp_location_t *location,
    const ctool_c_pp_location_t *physical_location);
ctool_status_t cir_convert_top_bit_field_promotion(
    cir_context_t *context, ctool_u32 input_type, ctool_u32 output_type,
    ctool_u32 bit_width, ctool_u32 member,
    const ctool_c_pp_location_t *location,
    const ctool_c_pp_location_t *physical_location);
ctool_status_t cir_require_integer_mutation_computation(
    cir_context_t *context, ctool_u32 value_type, ctool_u32 computation_type,
    const ctool_c_pp_location_t *location);
ctool_status_t
cir_require_mutation_right_operand(cir_context_t *context,
                                   const cir_stack_entry_t *right,
                                   ctool_u32 computation_type, ctool_bool shift,
                                   const ctool_c_pp_location_t *location);
void cir_record_patched_target(cir_context_t *context, ctool_u32 target);
ctool_status_t cir_patch_reference(cir_context_t *context,
                                   ctool_u32 instruction, ctool_u32 reference);
ctool_status_t cir_expression_child(cir_context_t *context,
                                    ctool_u32 expression_index,
                                    const ctool_c_expression_t *expression,
                                    ctool_u32 child_offset,
                                    ctool_u32 *child_out);
ctool_status_t
cir_duplicate_value(cir_context_t *context, ctool_u32 type,
                    const ctool_c_pp_location_t *location,
                    const ctool_c_pp_location_t *physical_location);

ctool_status_t cir_validate_atomic_expression_shape(
    cir_context_t *context, ctool_u32 expression_index,
    const ctool_c_expression_t *expression, ctool_u32 *pointer_child_out,
    ctool_u32 *value_child_out, ctool_u32 *object_type_out);
ctool_status_t cir_lower_member_record_address(
    cir_context_t *context, const cir_member_info_t *info,
    const ctool_c_pp_location_t *location, ctool_u32 depth);
ctool_status_t cir_require_represented_bit_field(
    cir_context_t *context, ctool_u32 member_expression_index,
    const ctool_c_expression_t *member_expression, ctool_u32 value_type,
    const ctool_c_pp_location_t *location, cir_member_info_t *info);
ctool_status_t cir_lower_bit_field_load(
    cir_context_t *context, const ctool_c_expression_t *conversion,
    ctool_u32 member_expression_index,
    const ctool_c_expression_t *member_expression, ctool_u32 depth);
ctool_status_t
cir_lower_bit_field_store_value(cir_context_t *context,
                                const ctool_c_expression_t *assignment,
                                ctool_u32 member_expression_index,
                                const ctool_c_expression_t *member_expression,
                                ctool_u32 right_child, ctool_u32 depth);
ctool_status_t cir_require_bit_field_promotion_provenance(
    cir_context_t *context, ctool_u32 expression_index,
    const ctool_c_expression_t *expression, ctool_u32 child,
    ctool_u32 *bit_width_out);
ctool_status_t cir_lower_expression(cir_context_t *context,
                                    ctool_u32 expression_index,
                                    ctool_u32 depth);

ctool_status_t cir_lower_conversion(cir_context_t *context,
                                    ctool_u32 expression_index,
                                    const ctool_c_expression_t *expression,
                                    ctool_u32 depth);
ctool_status_t cir_lower_cast(cir_context_t *context,
                              ctool_u32 expression_index,
                              const ctool_c_expression_t *expression,
                              ctool_u32 depth);
ctool_status_t
cir_append_pointer_binary(cir_context_t *context, const cir_stack_entry_t *left,
                          const cir_stack_entry_t *right, ctool_u32 result_type,
                          ctool_c_expression_operator_t operation,
                          const ctool_c_pp_location_t *location,
                          const ctool_c_pp_location_t *physical_location);
ctool_status_t cir_lower_comma(cir_context_t *context,
                               ctool_u32 expression_index,
                               const ctool_c_expression_t *expression,
                               ctool_u32 depth);
ctool_status_t cir_lower_binary(cir_context_t *context,
                                ctool_u32 expression_index,
                                const ctool_c_expression_t *expression,
                                ctool_u32 depth);
ctool_status_t cir_lower_unary(cir_context_t *context,
                               ctool_u32 expression_index,
                               const ctool_c_expression_t *expression,
                               ctool_u32 depth);
ctool_status_t cir_lower_logical_and(cir_context_t *context,
                                     ctool_u32 expression_index,
                                     const ctool_c_expression_t *expression,
                                     ctool_u32 depth);
ctool_status_t cir_lower_logical_or(cir_context_t *context,
                                    ctool_u32 expression_index,
                                    const ctool_c_expression_t *expression,
                                    ctool_u32 depth);

ctool_status_t cir_lower_assignment(cir_context_t *context,
                                    ctool_u32 expression_index,
                                    const ctool_c_expression_t *expression,
                                    ctool_u32 depth);
ctool_status_t cir_lower_update(cir_context_t *context,
                                ctool_u32 expression_index,
                                const ctool_c_expression_t *expression,
                                ctool_u32 depth);

ctool_status_t
cir_require_initializable_aggregate(cir_context_t *context, ctool_u32 root_type,
                                    const ctool_c_pp_location_t *location);
ctool_status_t cir_require_record_value(cir_context_t *context, ctool_u32 type,
                                        const ctool_c_pp_location_t *location);
ctool_status_t cir_lower_compound_literal_expression(
    cir_context_t *context, ctool_u32 expression_index,
    const ctool_c_expression_t *expression, ctool_u32 depth);
ctool_status_t
cir_validate_block_enumerator(cir_context_t *context, ctool_u32 binding_index,
                              ctool_u32 activation_expression,
                              ctool_u32 activation_initializer,
                              const ctool_c_pp_location_t *owner_location);
ctool_status_t cir_validate_implicit_function_binding(
    cir_context_t *context, ctool_u32 binding_index,
    ctool_u32 activation_expression,
    const ctool_c_pp_location_t *owner_location);
ctool_bool cir_static_integer_initializer_is_valid(
    const cir_context_t *context, const ctool_c_initializer_t *initializer);
ctool_bool cir_static_floating_initializer_is_valid(
    const cir_context_t *context, const ctool_c_initializer_t *initializer);
ctool_status_t cir_validate_static_scalar_initializer_forest(
    cir_context_t *context, ctool_u32 initializer_index, ctool_u32 depth);
ctool_status_t cir_lower_declaration(cir_context_t *context,
                                     const ctool_c_statement_t *statement);

ctool_bool cir_label_in_function(const cir_context_t *context, ctool_u32 label);
ctool_bool cir_statement_contains_reachable_label(const cir_context_t *context,
                                                  ctool_u32 statement_index,
                                                  ctool_u32 depth);
ctool_status_t cir_validate_unreachable_statement(cir_context_t *context,
                                                  ctool_u32 statement_index,
                                                  ctool_u32 depth);
ctool_bool cir_constant_condition_nonzero(const cir_context_t *context,
                                          ctool_u32 expression_index,
                                          ctool_bool *known_out);
ctool_status_t cir_lower_statement(cir_context_t *context,
                                   ctool_u32 statement_index, ctool_u32 depth,
                                   ctool_bool entry_reachable,
                                   ctool_bool *falls_through_out);

ctool_status_t cir_lower_functions(cir_context_t *context);

#endif
