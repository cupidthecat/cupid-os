/**
 * @file cupidc_machine.h
 * @brief Emit instructions for the i386 shell calling convention.
 *
 * Expression and statement parsers use these helpers to encode operands,
 * convert values and manage stack frames.
 */

#ifndef CUPIDC_MACHINE_H
#define CUPIDC_MACHINE_H

#include "cupidc.h"

/* Emit i386 instructions and scalar conversions for shell programs. */
void cc_emit_load_local(cc_state_t *cc, int32_t offset);
void cc_emit_store_local(cc_state_t *cc, int32_t offset);
void cc_emit_push_eax(cc_state_t *cc);
void cc_emit_pop_eax(cc_state_t *cc);
void cc_emit_pop_ebx(cc_state_t *cc);
void cc_emit_call_abs(cc_state_t *cc, uint32_t addr);
void cc_emit_forward_call(cc_state_t *cc, const char *name);
void cc_emit_prologue(cc_state_t *cc);
void cc_emit_epilogue(cc_state_t *cc);
void cc_emit_cmp_eax_zero(cc_state_t *cc);
void cc_emit_ret(cc_state_t *cc);
void cc_emit_nop(cc_state_t *cc);
int cc_is_halfword_type(cc_type_t type);
int cc_is_integer_scalar_type(cc_type_t type);
int cc_is_wide_integer_type(cc_type_t type);
int cc_is_floating_scalar_type(cc_type_t type);
int cc_is_wide_pointer_type(cc_type_t type);
void cc_emit_deref_halfword(cc_state_t *cc, cc_type_t type);
void cc_emit_store_halfword_ptr(cc_state_t *cc);
void cc_emit_load_local_halfword(cc_state_t *cc, int32_t offset, cc_type_t type);
void cc_emit_store_local_halfword(cc_state_t *cc, int32_t offset);
void cc_emit_load_halfword_symbol(cc_state_t *cc, cc_symbol_t *sym);
void cc_emit_store_halfword_symbol(cc_state_t *cc, cc_symbol_t *sym);
void cc_emit_store_byte_ptr(cc_state_t *cc);
void cc_emit_store_dword_ptr(cc_state_t *cc);
void cc_emit_deref_dword(cc_state_t *cc);
void cc_emit_deref_byte(cc_state_t *cc);
void cc_emit_lea_local(cc_state_t *cc, int32_t offset);
void cc_emit_movss_xmm_disp32(cc_state_t *cc, int xmm, uint32_t addr);
void cc_emit_movsd_xmm_disp32(cc_state_t *cc, int xmm, uint32_t addr);
void cc_emit_movups_xmm_disp32(cc_state_t *cc, int xmm, uint32_t addr);
void cc_emit_movups_disp32_xmm(cc_state_t *cc, int xmm, uint32_t addr);
void cc_emit_movss_disp32_xmm(cc_state_t *cc, int xmm, uint32_t addr);
void cc_emit_movsd_disp32_xmm(cc_state_t *cc, int xmm, uint32_t addr);
void cc_emit_movss_xmm_local(cc_state_t *cc, int xmm, int32_t offset);
void cc_emit_movsd_xmm_local(cc_state_t *cc, int xmm, int32_t offset);
void cc_emit_movss_local_xmm(cc_state_t *cc, int xmm, int32_t offset);
void cc_emit_movsd_local_xmm(cc_state_t *cc, int xmm, int32_t offset);
void cc_emit_movss_xmm_eax(cc_state_t *cc, int xmm);
void cc_emit_movsd_xmm_eax(cc_state_t *cc, int xmm);
void cc_emit_movss_eax_xmm(cc_state_t *cc, int xmm);
void cc_emit_movsd_eax_xmm(cc_state_t *cc, int xmm);
void cc_emit_movups_xmm_eax(cc_state_t *cc, int xmm);
void cc_emit_movups_eax_xmm(cc_state_t *cc, int xmm);
void cc_emit_movss_esp_xmm(cc_state_t *cc, int xmm);
void cc_emit_movsd_esp_xmm(cc_state_t *cc, int xmm);
void cc_emit_negate_xmm0_scalar(cc_state_t *cc, int is_double);
void cc_emit_push_xmm_float(cc_state_t *cc, int xmm);
void cc_emit_push_xmm_vector(cc_state_t *cc, int xmm);
void cc_emit_movups_xmm_local(cc_state_t *cc, int xmm, int32_t offset);
void cc_emit_movups_local_xmm(cc_state_t *cc, int xmm, int32_t offset);
uint8_t cc_fp_arithmetic_opcode(cc_token_type_t op);
uint64_t cc_wide_literal_value(const cc_token_t *token);
int cc_coerce_wide_integer(cc_state_t *cc, cc_type_t target, cc_type_t source);
void cc_coerce_fp_to_integer(cc_state_t *cc, cc_type_t target_type, cc_type_t source_type);
int cc_coerce_integer_conversion(cc_state_t *cc, cc_type_t target_type, cc_type_t source_type);
int cc_coerce_integer_assignment(cc_state_t *cc, cc_type_t target_type, cc_type_t source_type,
                                 cc_token_type_t operation);
int cc_emit_cdecl_argument_layout(cc_state_t *cc, const int *argument_sizes, int argument_count);

#endif
