/**
 * @file cupidc_values.h
 * @brief Track expression results and emit calls, operators and assignments.
 *
 * The expression parser passes type and lvalue information through the
 * compiler session. These helpers consume or replace that result.
 */

#ifndef CUPIDC_VALUES_H
#define CUPIDC_VALUES_H

#include "cupidc.h"

/* Parse operators by precedence and track expression results. */
void cc_clear_expr_callable_provenance(cc_state_t *cc);
void cc_publish_integer_constant_expression(cc_state_t *cc, uint32_t value, int is_unsigned);
void cc_set_expr_function_signature(cc_state_t *cc, cc_symbol_t *symbol);
void cc_set_expr_function_signature_handle(cc_state_t *cc, int signature_handle);
int cc_reject_incomplete_simd_row(cc_state_t *cc);
void cc_reset_expr_subscript_metadata(cc_state_t *cc);
void cc_seed_pointer_subscript_metadata(cc_state_t *cc, cc_type_t type, int struct_index);
int cc_is_arithmetic_scalar_type(cc_type_t type);
int cc_materialize_scalar_truth(cc_state_t *cc, cc_type_t type);
int cc_is_simd_value_type(cc_type_t type);
cc_type_t cc_integer_operation_type(cc_state_t *cc, cc_token_type_t op, cc_type_t left_type,
                                    cc_type_t right_type);
int cc_parse_runtime_subscript_index(cc_state_t *cc);
int cc_prepare_wide_rhs(cc_state_t *cc, cc_type_t left, cc_type_t right);
void cc_emit_wide_xmm_binary(cc_state_t *cc, cc_token_type_t op, cc_type_t left, cc_type_t right);
int cc_precedence(cc_token_type_t op);
void cc_parse_expression(cc_state_t *cc, int min_prec);

/* Parse literals, unary operators, casts and postfix expressions. */
void cc_parse_primary(cc_state_t *cc);

/* Resolve identifiers and emit intrinsic and cdecl calls. */
int32_t cc_cdecl_slot_size(cc_type_t type);
int cc_coerce_cdecl_argument(cc_state_t *cc, cc_type_t target_type);
int cc_emit_call_argument_push(cc_state_t *cc, cc_symbol_t *callee, int argument_index,
                               int *slot_size);
int cc_bind_cdecl_parameter(cc_state_t *cc, const char *name, cc_type_t type, int struct_index,
                            uint32_t const_qualifiers, int function_pointer_signature_handle,
                            int32_t offset);
void cc_intr_spill_xmm0(cc_state_t *cc);
void cc_intr_restore_xmm1(cc_state_t *cc);
void cc_intr_emit_op_rr(cc_state_t *cc, uint8_t prefix, uint8_t opcode, int dst, int src, int imm8);
int cc_extract_simd_lane(cc_state_t *cc, cc_type_t vector_type);
int cc_emit_function_address_value(cc_state_t *cc, cc_symbol_t *symbol);
int cc_emit_retained_postfix_call(cc_state_t *cc, int signature_handle);
void cc_parse_ident_expr(cc_state_t *cc);

/* Check assignment targets and emit stores and updates. */
int cc_emit_variable_update(cc_state_t *cc, cc_symbol_t *sym, int decrement, int preserve_old);
int cc_emit_indirect_update(cc_state_t *cc, cc_type_t object_type, int decrement, int preserve_old);
void cc_error_update_target(cc_state_t *cc);
int cc_is_assignment_op(cc_token_type_t t);
int cc_coerce_fp_assignment(cc_state_t *cc, cc_type_t target_type);
int cc_emit_indirect_scalar_load(cc_state_t *cc, cc_type_t object_type);
int cc_finish_indirect_assignment(cc_state_t *cc, cc_type_t object_type, cc_token_type_t op,
                                  const char *fp_operator_error,
                                  int function_pointer_signature_handle);
void cc_parse_assignment(cc_state_t *cc, const char *name);
void cc_parse_deref_assignment(cc_state_t *cc);
void cc_emit_scale_eax_by_stride(cc_state_t *cc, int32_t stride);
void cc_parse_call_result_subscript_mutation(cc_state_t *cc);
int cc_parse_member_lvalue_chain(cc_state_t *cc, int struct_index, cc_type_t *leaf_type,
                                 int *leaf_function_pointer_signature_handle,
                                 uint32_t *leaf_qualifiers);
void cc_parse_subscript_assignment(cc_state_t *cc, const char *name);

#endif
