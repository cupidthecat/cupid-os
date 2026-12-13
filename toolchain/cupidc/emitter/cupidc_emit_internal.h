/**
 * @file cupidc_emit_internal.h
 * @brief Declare the private interfaces of the CupidC object emitter.
 *
 * Shares the object writer state, target types, and machine-code operations
 * used by the i386 emission modules.
 */

#ifndef CUPID_TOOLCHAIN_CUPIDC_EMIT_INTERNAL_H
#define CUPID_TOOLCHAIN_CUPIDC_EMIT_INTERNAL_H

#include "cupidc_emit.h"
#include "cupidc_ir.h"
#include "elf32.h"
#include "x86.h"

#define CEMIT_SECTION_TEXT 0u
#define CEMIT_SECTION_RODATA 1u
#define CEMIT_SECTION_DATA 2u
#define CEMIT_SECTION_BSS 3u
#define CEMIT_SECTION_COUNT 4u

#define CEMIT_STACK_PROBE_BYTES 4096u

#define CEMIT_WIDE_DIVIDEND_LOW_STACK 0u
#define CEMIT_WIDE_DIVIDEND_HIGH_STACK 4u
#define CEMIT_WIDE_DIVISOR_LOW_STACK 8u
#define CEMIT_WIDE_DIVISOR_HIGH_STACK 12u
#define CEMIT_WIDE_QUOTIENT_LOW_STACK 16u
#define CEMIT_WIDE_QUOTIENT_HIGH_STACK 20u
#define CEMIT_WIDE_REMAINDER_LOW_STACK 24u
#define CEMIT_WIDE_REMAINDER_HIGH_STACK 28u
#define CEMIT_WIDE_QUOTIENT_SIGN_STACK 32u
#define CEMIT_WIDE_REMAINDER_SIGN_STACK 36u
#define CEMIT_WIDE_DIVIDE_STACK_SIZE 40u

typedef enum {
  CEMIT_FILE_ASSEMBLY_NONE = 0,
  CEMIT_FILE_ASSEMBLY_SQRT,
  CEMIT_FILE_ASSEMBLY_SQRTF,
  CEMIT_FILE_ASSEMBLY_SIN,
  CEMIT_FILE_ASSEMBLY_SINF,
  CEMIT_FILE_ASSEMBLY_COS,
  CEMIT_FILE_ASSEMBLY_COSF,
  CEMIT_FILE_ASSEMBLY_TAN,
  CEMIT_FILE_ASSEMBLY_TANF,
  CEMIT_FILE_ASSEMBLY_ATAN,
  CEMIT_FILE_ASSEMBLY_ATANF,
  CEMIT_FILE_ASSEMBLY_ATAN2,
  CEMIT_FILE_ASSEMBLY_ATAN2F,
  CEMIT_FILE_ASSEMBLY_FABS,
  CEMIT_FILE_ASSEMBLY_FABSF,
  CEMIT_FILE_ASSEMBLY_FLOOR,
  CEMIT_FILE_ASSEMBLY_FLOORF,
  CEMIT_FILE_ASSEMBLY_CEIL,
  CEMIT_FILE_ASSEMBLY_CEILF,
  CEMIT_FILE_ASSEMBLY_ROUND,
  CEMIT_FILE_ASSEMBLY_ROUNDF,
  CEMIT_FILE_ASSEMBLY_TRUNC,
  CEMIT_FILE_ASSEMBLY_TRUNCF,
  CEMIT_FILE_ASSEMBLY_FMOD,
  CEMIT_FILE_ASSEMBLY_FMODF,
  CEMIT_FILE_ASSEMBLY_EXP2,
  CEMIT_FILE_ASSEMBLY_EXP2F,
  CEMIT_FILE_ASSEMBLY_EXP,
  CEMIT_FILE_ASSEMBLY_EXPF,
  CEMIT_FILE_ASSEMBLY_LOG2,
  CEMIT_FILE_ASSEMBLY_LOG2F,
  CEMIT_FILE_ASSEMBLY_LOG,
  CEMIT_FILE_ASSEMBLY_LOGF,
  CEMIT_FILE_ASSEMBLY_POW,
  CEMIT_FILE_ASSEMBLY_POWF,
  CEMIT_FILE_ASSEMBLY_ASIN,
  CEMIT_FILE_ASSEMBLY_ASINF,
  CEMIT_FILE_ASSEMBLY_ACOS,
  CEMIT_FILE_ASSEMBLY_ACOSF,
  CEMIT_FILE_ASSEMBLY_SINH,
  CEMIT_FILE_ASSEMBLY_SINHF,
  CEMIT_FILE_ASSEMBLY_COSH,
  CEMIT_FILE_ASSEMBLY_COSHF,
  CEMIT_FILE_ASSEMBLY_TANH,
  CEMIT_FILE_ASSEMBLY_TANHF,
  CEMIT_FILE_ASSEMBLY_CBRT,
  CEMIT_FILE_ASSEMBLY_CBRTF,
  CEMIT_FILE_ASSEMBLY_HYPOT,
  CEMIT_FILE_ASSEMBLY_HYPOTF,
  CEMIT_FILE_ASSEMBLY_NEXTAFTER,
  CEMIT_FILE_ASSEMBLY_NEXTAFTERF,
  CEMIT_FILE_ASSEMBLY_FABS_MASKS,
  CEMIT_FILE_ASSEMBLY_EXP_LOG_CONSTANTS,
  CEMIT_FILE_ASSEMBLY_DGLIBC_JUMPS,
  CEMIT_FILE_ASSEMBLY_COUNT
} cemit_file_assembly_kind_t;

typedef struct {
  ctool_string_t name;
  ctool_u32 flags;
  ctool_u32 alignment;
  ctool_buffer_t *contents;
} cemit_named_section_t;

typedef struct {
  ctool_job_t *job;
  const ctool_c_translation_unit_t *unit;
  ctool_c_ir_unit_t ir;
  ctool_arena_t *arena;
  ctool_buffer_t *text;
  ctool_buffer_t *active_text;
  ctool_buffer_t *rodata;
  ctool_buffer_t *data;
  ctool_buffer_t *object_output;
  ctool_u32 bss_size;
  ctool_u32 active_text_section;
  ctool_u32 section_alignment[CEMIT_SECTION_COUNT];
  cemit_named_section_t *named_sections;
  ctool_u32 named_section_count;
  ctool_u32 named_section_capacity;
  ctool_u32 *binding_sections;
  ctool_elf32_symbol_spec_t *symbols;
  ctool_u32 symbol_count;
  ctool_u32 symbol_capacity;
  ctool_elf32_relocation_spec_t *relocations;
  ctool_u32 relocation_count;
  ctool_u32 relocation_capacity;
  ctool_u32 *binding_symbols;
  ctool_u32 *binding_object_definitions;
  ctool_u32 *binding_function_definitions;
  ctool_u32 *file_assembly_bindings;
  ctool_u32 *file_assembly_callee_bindings;
  ctool_u32 *file_assembly_kinds;
  ctool_u32 fabs_mask_assembly;
  ctool_u32 fabs_mask_d_symbol;
  ctool_u32 fabs_mask_s_symbol;
  ctool_u32 exp_log_constant_assembly;
  ctool_u32 log2e_constant_symbol;
  ctool_u32 ln2_constant_symbol;
  ctool_u32 *block_binding_symbols;
  ctool_u32 *block_binding_offsets;
  ctool_u32 *compound_literal_offsets;
  ctool_u32 *compound_literal_staging_offsets;
  ctool_u32 *value_temporary_offsets;
  ctool_u32 *returns_twice_spill_offsets;
  ctool_bool *binding_needed;
  ctool_bool *initializer_is_zero;
  ctool_bool has_omittable_inline;
  ctool_u32 literal_count;
  ctool_bool failure_reported;
  ctool_status_t relation_status;
  ctool_buffer_t *last_push_text;
  ctool_u32 last_push_offset;
  ctool_bool last_push_eax;
} cemit_context_t;

typedef struct {
  const ctool_c_type_node_t *record;
  const ctool_c_type_node_t *member_type;
  const ctool_c_type_node_t *result_type;
  const ctool_c_record_member_t *member;
  const ctool_c_type_layout_t *record_layout;
  const ctool_c_type_layout_t *member_type_layout;
  const ctool_c_type_layout_t *result_layout;
  const ctool_c_member_layout_t *member_layout;
} cemit_member_info_t;

typedef enum {
  CEMIT_PRIVILEGED_ASSEMBLY_NONE = 0,
  CEMIT_PRIVILEGED_ASSEMBLY_READ_CR0,
  CEMIT_PRIVILEGED_ASSEMBLY_READ_CR2,
  CEMIT_PRIVILEGED_ASSEMBLY_READ_CR4,
  CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR0,
  CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR3,
  CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR4,
  CEMIT_PRIVILEGED_ASSEMBLY_RDMSR
} cemit_privileged_assembly_kind_t;

typedef enum {
  CEMIT_STATE_MEMORY_NONE = 0,
  CEMIT_STATE_MEMORY_FNSTSW,
  CEMIT_STATE_MEMORY_FNSTCW,
  CEMIT_STATE_MEMORY_STMXCSR
} cemit_state_memory_kind_t;

typedef enum {
  CEMIT_PORT_IO_NONE = 0,
  CEMIT_PORT_IO_INB,
  CEMIT_PORT_IO_OUTB,
  CEMIT_PORT_IO_INW,
  CEMIT_PORT_IO_OUTW,
  CEMIT_PORT_IO_INL,
  CEMIT_PORT_IO_OUTL,
  CEMIT_PORT_IO_INSW,
  CEMIT_PORT_IO_OUTSW
} cemit_port_io_kind_t;

typedef enum {
  CEMIT_STATE_MEMORY_INPUT_NONE = 0,
  CEMIT_STATE_MEMORY_INPUT_FLDCW,
  CEMIT_STATE_MEMORY_INPUT_LDMXCSR
} cemit_state_memory_input_kind_t;

typedef enum {
  CEMIT_MOVSS_MEMORY_NONE = 0,
  CEMIT_MOVSS_MEMORY_ROUND_TRIP,
  CEMIT_MOVSS_MEMORY_LOAD,
  CEMIT_MOVSS_MEMORY_STORE
} cemit_movss_memory_kind_t;

typedef enum {
  CEMIT_KERNEL_SIMD_NONE = 0,
  CEMIT_KERNEL_SIMD_COPY_64,
  CEMIT_KERNEL_SIMD_COPY_16,
  CEMIT_KERNEL_SIMD_BROADCAST,
  CEMIT_KERNEL_SIMD_STORE_16,
  CEMIT_KERNEL_SIMD_BLEND_16,
  CEMIT_KERNEL_SIMD_ADD_16
} cemit_kernel_simd_kind_t;

void cemit_zero(void *destination, ctool_u32 size);
ctool_bool cemit_add_overflows(ctool_u32 left, ctool_u32 right);
ctool_bool cemit_multiply_overflows(ctool_u32 left, ctool_u32 right);
ctool_bool cemit_power_of_two(ctool_u32 value);
ctool_bool cemit_strings_equal(ctool_string_t left, ctool_string_t right);
ctool_status_t cemit_align_value(ctool_u32 value, ctool_u32 alignment,
                                 ctool_u32 *aligned_out);
ctool_status_t cemit_emit_failure(cemit_context_t *context,
                                  ctool_status_t status, ctool_u32 code,
                                  const ctool_c_pp_location_t *location,
                                  const char *message);
ctool_status_t cemit_invalid_unit(cemit_context_t *context,
                                  const ctool_c_pp_location_t *location);
ctool_status_t cemit_alloc_array(cemit_context_t *context, ctool_u32 count,
                                 ctool_u32 element_size, void **array_out);

const ctool_c_type_node_t *cemit_unwrapped_type(const cemit_context_t *context,
                                                ctool_u32 type);
ctool_bool cemit_underlying_type(const cemit_context_t *context, ctool_u32 type,
                                 ctool_u32 *qualifiers_out,
                                 const ctool_c_type_node_t **node_out);
ctool_bool cemit_type_has_atomic_qualification(const cemit_context_t *context,
                                               ctool_u32 type);
ctool_status_t cemit_validate_member_instruction(
    const cemit_context_t *context,
    const ctool_c_ir_instruction_t *ir_instruction,
    ctool_c_conversion_kind_t expected_conversion, cemit_member_info_t *info);
ctool_status_t cemit_validate_i32_bit_field_instruction(
    const cemit_context_t *context,
    const ctool_c_ir_instruction_t *ir_instruction,
    ctool_c_conversion_kind_t expected_conversion, cemit_member_info_t *info);
ctool_bool cemit_bit_field_promotion_is_valid(
    const cemit_context_t *context,
    const ctool_c_ir_instruction_t *ir_instruction);
ctool_bool cemit_type_is_const(const cemit_context_t *context, ctool_u32 type);
ctool_bool
cemit_binding_has_function_definition(const ctool_c_translation_unit_t *unit,
                                      ctool_u32 binding);
ctool_bool cemit_ir_type_is_i32_integer(const cemit_context_t *context,
                                        ctool_u32 type);
ctool_bool cemit_ir_type_is_represented_integer(const cemit_context_t *context,
                                                ctool_u32 type);
ctool_bool cemit_ir_type_is_wide_integer(const cemit_context_t *context,
                                         ctool_u32 type);
ctool_bool cemit_ir_type_is_value_integer(const cemit_context_t *context,
                                          ctool_u32 type);
ctool_bool cemit_ir_type_is_i32_pointer(const cemit_context_t *context,
                                        ctool_u32 type);
ctool_bool cemit_ir_type_is_i32_function_pointer(const cemit_context_t *context,
                                                 ctool_u32 type);
ctool_bool
cemit_ir_function_pointer_cast_is_valid(const cemit_context_t *context,
                                        ctool_u32 source_type,
                                        ctool_u32 target_type);
ctool_bool cemit_ir_type_is_i32_pointer_value(const cemit_context_t *context,
                                              ctool_u32 type);
ctool_bool cemit_ir_type_is_i32_void_pointer(const cemit_context_t *context,
                                             ctool_u32 type);
ctool_bool cemit_ir_type_is_i32_scalar(const cemit_context_t *context,
                                       ctool_u32 type);
ctool_bool cemit_ir_type_is_floating_value(const cemit_context_t *context,
                                           ctool_u32 type);
ctool_bool cemit_ir_type_is_represented_scalar(const cemit_context_t *context,
                                               ctool_u32 type);
ctool_bool cemit_ir_type_is_value_scalar(const cemit_context_t *context,
                                         ctool_u32 type);
ctool_bool cemit_ir_type_is_truth_scalar(const cemit_context_t *context,
                                         ctool_u32 type);
ctool_bool cemit_ir_type_is_variadic_cursor(const cemit_context_t *context,
                                            ctool_u32 type);
ctool_bool cemit_ir_type_is_variadic_argument(const cemit_context_t *context,
                                              ctool_u32 type);
ctool_bool cemit_ir_pointer_arithmetic_size(const cemit_context_t *context,
                                            ctool_u32 type,
                                            ctool_u32 *size_out);
ctool_bool cemit_ir_function_types_match(cemit_context_t *context,
                                         ctool_u32 left, ctool_u32 right);
ctool_bool cemit_ir_pointer_types_match(cemit_context_t *context,
                                        ctool_u32 object_type,
                                        ctool_u32 value_type);
ctool_bool cemit_ir_scalar_types_match(cemit_context_t *context,
                                       ctool_u32 object_type,
                                       ctool_u32 value_type);
ctool_bool cemit_ir_integer_conversion_is_valid(
    const cemit_context_t *context, ctool_u32 source_type,
    ctool_u32 target_type, ctool_c_conversion_kind_t conversion);
ctool_bool cemit_ir_floating_conversion_is_valid(
    const cemit_context_t *context, ctool_u32 source_type,
    ctool_u32 target_type, ctool_c_conversion_kind_t conversion);
ctool_bool cemit_ir_pointer_conversion_is_valid(
    cemit_context_t *context, ctool_u32 source_type, ctool_u32 target_type,
    ctool_c_conversion_kind_t conversion);
ctool_bool cemit_ir_pointer_comparison_types_match(
    cemit_context_t *context, ctool_u32 left_type, ctool_u32 right_type,
    ctool_bool require_object_referents);
ctool_bool cemit_ir_pointer_arithmetic_types_match(cemit_context_t *context,
                                                   ctool_u32 left_type,
                                                   ctool_u32 right_type);
ctool_bool cemit_ir_array_decay_types_match(cemit_context_t *context,
                                            ctool_u32 array_type,
                                            ctool_u32 pointer_type);
ctool_bool cemit_ir_type_is_plain_signed_int(const cemit_context_t *context,
                                             ctool_u32 type);
ctool_x86_mnemonic_t
cemit_comparison_predicate(ctool_c_expression_operator_t operation,
                           ctool_bool is_signed);
ctool_status_t
cemit_x86_push_wide_comparison(cemit_context_t *context,
                               ctool_c_expression_operator_t operation,
                               ctool_bool is_signed);
ctool_bool
cemit_ir_type_is_complete_aggregate_object(const cemit_context_t *context,
                                           ctool_u32 type);
ctool_bool
cemit_ir_type_is_addressable_unspecified_array(const cemit_context_t *context,
                                               ctool_u32 type);
ctool_bool cemit_ir_type_is_record_value(const cemit_context_t *context,
                                         ctool_u32 type);
ctool_bool
cemit_ir_type_is_complete_record_object(const cemit_context_t *context,
                                        ctool_u32 type);
ctool_bool cemit_ir_record_types_match(const cemit_context_t *context,
                                       ctool_u32 left, ctool_u32 right);
ctool_status_t cemit_ir_argument_size(const cemit_context_t *context,
                                      ctool_u32 type, ctool_u32 *size_out);
ctool_bool
cemit_ir_function_returns_record(const cemit_context_t *context,
                                 const ctool_c_type_node_t *function_type);
ctool_status_t
cemit_ir_parameter_offset(const cemit_context_t *context,
                          const ctool_c_type_node_t *function_type,
                          ctool_u32 relative_parameter, ctool_u32 *offset_out);
ctool_bool cemit_ir_type_is_automatic_object(const cemit_context_t *context,
                                             ctool_u32 type);
ctool_bool
cemit_ir_type_is_initializable_aggregate_object(const cemit_context_t *context,
                                                ctool_u32 type);
ctool_bool cemit_ir_type_is_character_array(const cemit_context_t *context,
                                            ctool_u32 type);
ctool_bool cemit_ir_type_is_void(const cemit_context_t *context,
                                 ctool_u32 type);

ctool_status_t cemit_index_initializers(cemit_context_t *context);
ctool_status_t cemit_ensure_binding_symbol(cemit_context_t *context,
                                           ctool_u32 binding_index,
                                           ctool_u32 *symbol_out);
ctool_status_t cemit_index_file_assembly_symbols(cemit_context_t *context);
ctool_status_t cemit_index_symbols(cemit_context_t *context);
ctool_status_t cemit_index_block_static_symbols(cemit_context_t *context);
ctool_buffer_t *cemit_section_buffer(cemit_context_t *context,
                                     ctool_u32 section);
ctool_u32 cemit_section_flags(const cemit_context_t *context,
                              ctool_u32 section);
ctool_string_t cemit_section_name(const cemit_context_t *context,
                                  ctool_u32 section);
ctool_u32 cemit_section_alignment(const cemit_context_t *context,
                                  ctool_u32 section);
ctool_status_t cemit_raise_section_alignment(cemit_context_t *context,
                                             ctool_u32 section,
                                             ctool_u32 alignment);
ctool_status_t cemit_index_named_sections(cemit_context_t *context);
ctool_status_t cemit_align_buffer(cemit_context_t *context, ctool_u32 section,
                                  ctool_u32 alignment);
ctool_status_t cemit_add_relocation(cemit_context_t *context, ctool_u32 section,
                                    ctool_u32 offset, ctool_u32 symbol,
                                    ctool_elf32_relocation_type_t type,
                                    ctool_i32 addend);
ctool_status_t cemit_add_literal_bytes(cemit_context_t *context,
                                       ctool_bytes_t bytes,
                                       ctool_u32 *symbol_out);
ctool_status_t cemit_place_definition(cemit_context_t *context,
                                      ctool_u32 definition_index);
ctool_status_t cemit_place_block_static(cemit_context_t *context,
                                        ctool_u32 block_binding_index);
ctool_x86_reg_t cemit_x86_register(ctool_x86_reg_class_t class_id,
                                   ctool_u8 index);
ctool_x86_operand_t cemit_x86_register_operand(ctool_x86_reg_class_t class_id,
                                               ctool_u8 index);
ctool_x86_operand_t cemit_x86_value_operand(ctool_x86_operand_kind_t kind,
                                            ctool_u16 width_bits,
                                            ctool_u16 encoding_bits,
                                            ctool_u32 bits);
ctool_x86_operand_t cemit_x86_memory_operand(ctool_x86_reg_t base,
                                             ctool_i32 displacement,
                                             ctool_u16 displacement_bits);

ctool_x86_instruction_t cemit_x86_instruction(ctool_x86_mnemonic_t mnemonic,
                                              ctool_u16 operand_bits);
ctool_status_t cemit_x86_encode(cemit_context_t *context,
                                const ctool_x86_instruction_t *instruction,
                                ctool_x86_encoding_t *encoding_out,
                                ctool_u32 *offset_out);
ctool_status_t cemit_x86_no_operand(cemit_context_t *context,
                                    ctool_x86_mnemonic_t mnemonic);
ctool_status_t cemit_x86_x87_memory(cemit_context_t *context,
                                    ctool_x86_mnemonic_t mnemonic,
                                    ctool_u8 base_register,
                                    ctool_i32 displacement,
                                    ctool_u16 width_bits);
ctool_status_t cemit_x86_x87_absolute_symbol(cemit_context_t *context,
                                             ctool_u32 symbol);
ctool_status_t cemit_x86_sse_memory(cemit_context_t *context,
                                    ctool_x86_mnemonic_t mnemonic,
                                    ctool_bool load, ctool_u8 xmm_register,
                                    ctool_u8 base_register,
                                    ctool_i32 displacement,
                                    ctool_u16 width_bits);
ctool_status_t cemit_x86_simd_memory(cemit_context_t *context,
                                     ctool_x86_mnemonic_t mnemonic,
                                     ctool_bool load, ctool_u8 xmm_register,
                                     ctool_u8 base_register,
                                     ctool_i32 displacement,
                                     ctool_u16 width_bits);
ctool_status_t cemit_x86_xmm_shuffle_immediate(cemit_context_t *context,
                                               ctool_u8 destination,
                                               ctool_u8 source,
                                               ctool_u8 immediate);
ctool_status_t cemit_x86_xmm_shift_immediate(cemit_context_t *context,
                                             ctool_u8 destination,
                                             ctool_u8 immediate);
ctool_status_t cemit_x86_sse_absolute_mask(cemit_context_t *context,
                                           ctool_x86_mnemonic_t mnemonic,
                                           ctool_u32 symbol);
ctool_status_t cemit_x86_fxsave_memory(cemit_context_t *context,
                                       ctool_u8 base_register);
ctool_status_t cemit_x86_ldmxcsr_memory(cemit_context_t *context,
                                        ctool_u8 base_register);
ctool_status_t cemit_x86_lgdt_memory(cemit_context_t *context,
                                     ctool_u8 base_register);
ctool_status_t cemit_x86_move_ax_immediate(cemit_context_t *context,
                                           ctool_u16 immediate);
ctool_status_t cemit_x86_move_segment_ax(cemit_context_t *context,
                                         ctool_u8 segment_register);
ctool_status_t cemit_x86_state_memory(cemit_context_t *context,
                                      ctool_x86_mnemonic_t mnemonic,
                                      ctool_u8 base_register,
                                      ctool_u16 width_bits);
ctool_status_t cemit_x86_x87_control_memory(cemit_context_t *context,
                                            ctool_x86_mnemonic_t mnemonic,
                                            ctool_u8 base_register,
                                            ctool_i32 displacement);
ctool_status_t cemit_x86_move_word_stack_ax(cemit_context_t *context,
                                            ctool_bool load,
                                            ctool_i32 displacement);
ctool_status_t cemit_x86_word_stack_immediate(cemit_context_t *context,
                                              ctool_x86_mnemonic_t mnemonic,
                                              ctool_i32 displacement,
                                              ctool_u16 immediate);
ctool_status_t cemit_x86_word_ax_immediate(cemit_context_t *context,
                                           ctool_x86_mnemonic_t mnemonic,
                                           ctool_u16 immediate);
ctool_status_t cemit_x86_repeat_string(cemit_context_t *context,
                                       ctool_x86_mnemonic_t mnemonic,
                                       ctool_u16 operand_bits);
ctool_status_t cemit_x86_one_register(cemit_context_t *context,
                                      ctool_x86_mnemonic_t mnemonic,
                                      ctool_x86_reg_class_t class_id,
                                      ctool_u8 index, ctool_u16 operand_bits);
ctool_status_t
cemit_x86_two_registers(cemit_context_t *context, ctool_x86_mnemonic_t mnemonic,
                        ctool_x86_reg_class_t left_class, ctool_u8 left_index,
                        ctool_x86_reg_class_t right_class, ctool_u8 right_index,
                        ctool_u16 operand_bits);
ctool_status_t cemit_x86_load_segment_absolute_register(
    cemit_context_t *context, ctool_u8 destination_register,
    ctool_u8 segment_register, ctool_u32 address);
ctool_status_t cemit_x86_push_integer(cemit_context_t *context, ctool_u32 bits);
ctool_status_t cemit_x86_push_stack_dword(cemit_context_t *context,
                                          ctool_u32 displacement);
ctool_status_t cemit_x86_move_register_constant(cemit_context_t *context,
                                                ctool_u8 register_index,
                                                ctool_u32 bits);
ctool_status_t cemit_x86_move_register_symbol(cemit_context_t *context,
                                              ctool_u8 register_index,
                                              ctool_u32 symbol);
ctool_status_t cemit_x86_scale_register(cemit_context_t *context,
                                        ctool_u8 register_index,
                                        ctool_u32 scale);
ctool_status_t cemit_x86_lea_parameter(cemit_context_t *context,
                                       ctool_u32 offset);
ctool_status_t cemit_x86_reserve_locals(cemit_context_t *context,
                                        ctool_u32 byte_count);
ctool_status_t cemit_x86_reserve_fixed_frame(cemit_context_t *context,
                                             ctool_u32 byte_count);
ctool_status_t cemit_x86_lea_local(cemit_context_t *context, ctool_u32 offset);
ctool_status_t cemit_x86_lea_stack(cemit_context_t *context,
                                   ctool_u8 register_index, ctool_u32 offset);
ctool_status_t cemit_x86_load_frame(cemit_context_t *context,
                                    ctool_u8 register_index, ctool_u32 offset);
ctool_status_t cemit_x86_load_eax(cemit_context_t *context, ctool_u32 type);
ctool_status_t cemit_x86_store_ecx_at_eax(cemit_context_t *context,
                                          ctool_u32 type);
ctool_status_t cemit_x86_atomic_memory_ecx(cemit_context_t *context,
                                           ctool_x86_mnemonic_t mnemonic,
                                           ctool_u32 type, ctool_bool locked);
ctool_status_t cemit_emit_atomic_fetch_or(cemit_context_t *context,
                                          ctool_u32 type);
ctool_status_t cemit_x86_canonicalize_eax_lane(cemit_context_t *context,
                                               ctool_u32 type);
ctool_status_t cemit_x86_convert_eax_to_integer(cemit_context_t *context,
                                                ctool_u32 type);
ctool_status_t cemit_x86_canonicalize_scalar_eax(cemit_context_t *context,
                                                 ctool_u32 type);
ctool_status_t cemit_x86_add_register_constant(cemit_context_t *context,
                                               ctool_u8 register_index,
                                               ctool_u32 value);
ctool_status_t cemit_x86_enter_extended_precision(cemit_context_t *context);
ctool_status_t cemit_x86_leave_extended_precision(cemit_context_t *context);
ctool_status_t cemit_x86_add_eax_constant(cemit_context_t *context,
                                          ctool_u32 value);
ctool_status_t cemit_x86_shift_register(cemit_context_t *context,
                                        ctool_x86_mnemonic_t mnemonic,
                                        ctool_u8 register_index,
                                        ctool_u32 count);
ctool_status_t cemit_x86_shift_eax(cemit_context_t *context,
                                   ctool_x86_mnemonic_t mnemonic,
                                   ctool_u32 count);
ctool_status_t cemit_x86_and_register_constant(cemit_context_t *context,
                                               ctool_u8 register_index,
                                               ctool_u32 value);
ctool_status_t cemit_x86_store_eax_at_edx(cemit_context_t *context);
ctool_status_t cemit_x86_load_stack(cemit_context_t *context,
                                    ctool_u8 register_index,
                                    ctool_u32 stack_offset);
ctool_status_t cemit_x86_store_stack(cemit_context_t *context,
                                     ctool_u32 stack_offset,
                                     ctool_u8 register_index);
ctool_status_t cemit_x86_store_local_register(cemit_context_t *context,
                                              ctool_u32 local_offset,
                                              ctool_u32 byte_offset,
                                              ctool_u8 register_index);
ctool_status_t cemit_x86_load_local_register(cemit_context_t *context,
                                             ctool_u8 register_index,
                                             ctool_u32 local_offset,
                                             ctool_u32 byte_offset);
ctool_status_t cemit_x86_load_register_at_register(
    cemit_context_t *context, ctool_u8 destination_register,
    ctool_u8 address_register, ctool_u32 byte_offset);
ctool_status_t cemit_x86_load_register_at_register_compact(
    cemit_context_t *context, ctool_u8 destination_register,
    ctool_u8 address_register, ctool_u32 byte_offset);
ctool_status_t cemit_x86_store_register_at_register_offset(
    cemit_context_t *context, ctool_u8 address_register, ctool_u32 byte_offset,
    ctool_u8 source_register);
ctool_status_t cemit_x86_store_register_at_register(cemit_context_t *context,
                                                    ctool_u8 address_register,
                                                    ctool_u8 source_register);
ctool_status_t cemit_x86_binary_register_at_register(
    cemit_context_t *context, ctool_x86_mnemonic_t mnemonic,
    ctool_u8 destination_register, ctool_u8 address_register,
    ctool_u32 byte_offset);
ctool_status_t cemit_x86_branch(cemit_context_t *context,
                                ctool_x86_mnemonic_t mnemonic,
                                ctool_u32 *patch_out, ctool_u32 *after_out);
ctool_status_t cemit_x86_short_branch(cemit_context_t *context,
                                      ctool_x86_mnemonic_t mnemonic,
                                      ctool_u32 *patch_out,
                                      ctool_u32 *after_out);
ctool_status_t cemit_patch_branch(ctool_buffer_t *text, ctool_u32 patch,
                                  ctool_u32 after, ctool_u32 target);
ctool_status_t cemit_patch_short_branch(ctool_buffer_t *text, ctool_u32 patch,
                                        ctool_u32 after, ctool_u32 target);

ctool_status_t cemit_x86_push_wide_constant_snapshot(cemit_context_t *context,
                                                     ctool_u32 temporary_offset,
                                                     ctool_u64 bits);
ctool_status_t cemit_x86_push_long_double_constant_snapshot(
    cemit_context_t *context, ctool_u32 temporary_offset, ctool_u64 significand,
    ctool_u32 high_bits);
ctool_status_t cemit_x86_push_wide_result_snapshot(cemit_context_t *context,
                                                   ctool_u32 temporary_offset);
ctool_status_t
cemit_x86_push_widened_integer_snapshot(cemit_context_t *context,
                                        ctool_u32 temporary_offset,
                                        ctool_bool source_signed);
ctool_status_t cemit_x86_push_narrowed_wide_integer(cemit_context_t *context,
                                                    ctool_u32 target_type,
                                                    ctool_bool target_boolean);
ctool_status_t cemit_x86_push_wide_register_snapshot(cemit_context_t *context,
                                                     ctool_u32 temporary_offset,
                                                     ctool_u8 low_register,
                                                     ctool_u8 high_register);
ctool_status_t
cemit_x86_push_wide_bitwise_snapshot(cemit_context_t *context,
                                     ctool_u32 temporary_offset,
                                     ctool_x86_mnemonic_t mnemonic);
ctool_status_t cemit_x86_push_wide_add_subtract_snapshot(
    cemit_context_t *context, ctool_u32 temporary_offset, ctool_bool subtract);
ctool_status_t
cemit_x86_push_wide_multiply_snapshot(cemit_context_t *context,
                                      ctool_u32 temporary_offset);
ctool_status_t cemit_x86_push_wide_divide_remainder_snapshot(
    cemit_context_t *context, ctool_u32 temporary_offset,
    ctool_bool value_signed, ctool_bool remainder);
ctool_status_t
cemit_x86_push_wide_unary_snapshot(cemit_context_t *context,
                                   ctool_u32 temporary_offset,
                                   ctool_c_expression_operator_t operation);
ctool_status_t cemit_x86_push_wide_shift_snapshot(cemit_context_t *context,
                                                  ctool_u32 temporary_offset,
                                                  ctool_bool shift_left,
                                                  ctool_bool value_signed);
ctool_status_t cemit_x86_pop_wide_result(cemit_context_t *context);

ctool_status_t cemit_x86_push_floating_result(cemit_context_t *context,
                                              ctool_u32 type,
                                              ctool_u32 temporary_offset);
ctool_status_t cemit_x86_load_floating_stack_value(cemit_context_t *context,
                                                   ctool_u32 type,
                                                   ctool_u32 stack_offset);
ctool_status_t cemit_x86_load_floating_xmm_stack_value(cemit_context_t *context,
                                                       ctool_u32 type,
                                                       ctool_u8 xmm_register);
ctool_status_t cemit_x86_materialize_floating_truth(cemit_context_t *context,
                                                    ctool_u32 type,
                                                    ctool_bool logical_not);
ctool_status_t
cemit_x86_push_floating_comparison(cemit_context_t *context, ctool_u32 type,
                                   ctool_c_expression_operator_t operation);
ctool_status_t cemit_x86_convert_integer_to_floating(
    cemit_context_t *context, ctool_u32 source_type, ctool_u32 target_type,
    ctool_u32 temporary_offset);
ctool_status_t cemit_x86_convert_floating_to_integer(
    cemit_context_t *context, ctool_u32 source_type, ctool_u32 target_type,
    ctool_u32 temporary_offset);

ctool_status_t cemit_x86_discard_arguments(cemit_context_t *context,
                                           ctool_u32 byte_count);
ctool_status_t cemit_x86_copy_edx_to_eax(cemit_context_t *context,
                                         ctool_u32 byte_count);
ctool_status_t cemit_x86_push_variadic_snapshot(cemit_context_t *context,
                                                ctool_u32 temporary_offset,
                                                ctool_u32 cursor_type,
                                                ctool_u32 value_type);
ctool_status_t cemit_x86_return_and_pop(cemit_context_t *context,
                                        ctool_u32 byte_count);
ctool_status_t cemit_x86_call_symbol(cemit_context_t *context,
                                     ctool_u32 symbol);
ctool_status_t cemit_x86_jump_register(cemit_context_t *context,
                                       ctool_u8 register_index);
ctool_status_t cemit_x86_push_symbol(cemit_context_t *context,
                                     ctool_u32 symbol);
ctool_bool
cemit_call_argument_count_is_valid(const ctool_c_type_node_t *function_type,
                                   const ctool_c_ir_instruction_t *instruction);
ctool_status_t cemit_validate_argument_type_slices(cemit_context_t *context);
ctool_status_t cemit_emit_direct_call(
    cemit_context_t *context, const ctool_c_ir_instruction_t *instruction,
    ctool_u32 temporary_offset, ctool_u32 returns_twice_spill_offset,
    ctool_u32 stack_base_residue, ctool_u32 frame_size, ctool_u32 stack_depth);
ctool_status_t cemit_emit_indirect_call(
    cemit_context_t *context, const ctool_c_ir_instruction_t *instruction,
    ctool_u32 temporary_offset, ctool_u32 stack_base_residue,
    ctool_u32 frame_size, ctool_u32 stack_depth);

ctool_bool cemit_string_equals_literal(ctool_string_t value,
                                       const char *literal);
ctool_bool cemit_x87_fraction_template_equal(ctool_string_t value,
                                             const char *corrected_literal);
ctool_bool cemit_x87_fraction_template_is_corrected(ctool_string_t value);
ctool_bool cemit_assembly_output_fixed_register(ctool_string_t constraint,
                                                ctool_u8 *register_out);
ctool_bool cemit_assembly_input_fixed_register(ctool_string_t constraint,
                                               ctool_u8 *register_out);
cemit_privileged_assembly_kind_t
cemit_privileged_assembly_template_kind(ctool_string_t template_text);
ctool_status_t
cemit_emit_privileged_assembly(cemit_context_t *context,
                               const ctool_c_assembly_t *assembly,
                               cemit_privileged_assembly_kind_t kind);
ctool_bool
cemit_assembly_uses_state_memory_path(const ctool_c_assembly_t *assembly);
ctool_status_t
cemit_emit_state_memory_assembly(cemit_context_t *context,
                                 const ctool_c_assembly_t *assembly,
                                 ctool_u32 temporary_offset);
cemit_port_io_kind_t cemit_port_io_template_kind(ctool_string_t template_text);
ctool_bool cemit_assembly_uses_port_io_path(const cemit_context_t *context,
                                            const ctool_c_assembly_t *assembly);
ctool_bool cemit_assembly_uses_fxsave_path(const ctool_c_assembly_t *assembly);
ctool_status_t cemit_emit_fxsave_assembly(cemit_context_t *context,
                                          const ctool_c_assembly_t *assembly,
                                          ctool_u32 temporary_offset);
cemit_state_memory_input_kind_t
cemit_state_memory_input_template_kind(ctool_string_t template_text);
ctool_status_t cemit_emit_state_memory_input_assembly(
    cemit_context_t *context, const ctool_c_assembly_t *assembly,
    ctool_u32 temporary_offset, cemit_state_memory_input_kind_t kind);
ctool_bool
cemit_assembly_uses_kernel_simd_path(const ctool_c_assembly_t *assembly);
ctool_bool
cemit_assembly_uses_movss_memory_path(const ctool_c_assembly_t *assembly);
ctool_bool
cemit_assembly_uses_sqrtsd_register_path(const ctool_c_assembly_t *assembly);
ctool_bool
cemit_assembly_uses_x87_atan2_memory_path(const ctool_c_assembly_t *assembly);
ctool_bool
cemit_assembly_uses_x87_exp_memory_path(const ctool_c_assembly_t *assembly);
ctool_bool
cemit_movss_memory_operand_is_valid(const cemit_context_t *context,
                                    const ctool_c_assembly_operand_t *operand,
                                    const char *constraint, ctool_bool output);
ctool_status_t
cemit_emit_movss_memory_assembly(cemit_context_t *context,
                                 const ctool_c_assembly_t *assembly,
                                 ctool_u32 temporary_offset);
ctool_status_t
cemit_emit_kernel_simd_assembly(cemit_context_t *context,
                                const ctool_c_assembly_t *assembly,
                                ctool_u32 temporary_offset);

ctool_bool
cemit_assembly_uses_x87_sine_memory_path(const ctool_c_assembly_t *assembly);
ctool_bool cemit_assembly_uses_x87_round_down_memory_path(
    const ctool_c_assembly_t *assembly);
ctool_bool
cemit_assembly_uses_x87_pow_memory_path(const ctool_c_assembly_t *assembly);
ctool_bool
cemit_assembly_uses_x87_powf_memory_path(const ctool_c_assembly_t *assembly);
ctool_status_t
cemit_emit_sqrtsd_register_assembly(cemit_context_t *context,
                                    const ctool_c_assembly_t *assembly,
                                    ctool_u32 temporary_offset);
ctool_status_t
cemit_emit_x87_atan2_memory_assembly(cemit_context_t *context,
                                     const ctool_c_assembly_t *assembly,
                                     ctool_u32 temporary_offset);
ctool_status_t
cemit_emit_x87_exp_memory_assembly(cemit_context_t *context,
                                   const ctool_c_assembly_t *assembly,
                                   ctool_u32 temporary_offset);
ctool_status_t
cemit_emit_x87_sine_memory_assembly(cemit_context_t *context,
                                    const ctool_c_assembly_t *assembly,
                                    ctool_u32 temporary_offset);
ctool_status_t
cemit_emit_x87_round_down_memory_assembly(cemit_context_t *context,
                                          const ctool_c_assembly_t *assembly,
                                          ctool_u32 temporary_offset);
ctool_status_t
cemit_emit_x87_pow_memory_assembly(cemit_context_t *context,
                                   const ctool_c_assembly_t *assembly,
                                   ctool_u32 temporary_offset);
ctool_status_t
cemit_emit_x87_powf_memory_assembly(cemit_context_t *context,
                                    const ctool_c_assembly_t *assembly,
                                    ctool_u32 temporary_offset);

ctool_bool
cemit_assembly_uses_descriptor_table_path(const ctool_c_assembly_t *assembly);
ctool_bool
cemit_assembly_uses_flags_restore_path(const ctool_c_assembly_t *assembly);
ctool_status_t
cemit_emit_assembly(cemit_context_t *context,
                    const ctool_c_ir_instruction_t *ir_instruction,
                    ctool_u32 temporary_offset);

cemit_file_assembly_kind_t
cemit_file_assembly_template_kind(ctool_string_t text);
ctool_bool
cemit_file_assembly_has_text_relocation(cemit_file_assembly_kind_t kind);
ctool_status_t cemit_index_file_assemblies(cemit_context_t *context);
ctool_status_t cemit_place_file_assembly(cemit_context_t *context,
                                         ctool_u32 index);

ctool_status_t cemit_emit_ir_instruction(
    cemit_context_t *context, const ctool_c_ir_instruction_t *ir_instruction,
    const ctool_c_type_node_t *function_type,
    const ctool_u32 *block_binding_offsets, ctool_u32 ir_offset,
    ctool_u32 value_temporary_offset, ctool_u32 returns_twice_spill_offset,
    ctool_u32 stack_base_residue, ctool_u32 frame_size, ctool_u32 stack_depth,
    ctool_u32 *branch_patches, ctool_u32 *branch_afters);

ctool_bool cemit_kernel_bss_clear_stack_top(ctool_string_t template_text,
                                            ctool_u32 *stack_top_out);
ctool_bool cemit_kernel_bss_clear_template(ctool_string_t template_text);
ctool_bool cemit_find_external_object_binding(const cemit_context_t *context,
                                              ctool_string_t name,
                                              ctool_u32 *binding_out);
ctool_bool cemit_kernel_bss_clear_assembly_metadata_is_valid(
    const cemit_context_t *context, const ctool_c_assembly_t *assembly);
ctool_bool cemit_naked_ipi_wrapper_template(ctool_string_t template_text,
                                            ctool_string_t *callee_out);
ctool_bool cemit_naked_panic_template(ctool_string_t template_text);
ctool_bool cemit_naked_control_assembly_metadata_is_valid(
    const cemit_context_t *context, const ctool_c_assembly_t *assembly);
ctool_status_t
cemit_emit_unsigned_rotate_call(cemit_context_t *context,
                                const ctool_c_binding_t *binding,
                                const ctool_c_type_node_t *function_type,
                                const ctool_c_ir_instruction_t *instruction,
                                ctool_u32 stack_depth, ctool_bool *folded);
ctool_status_t cemit_place_function(cemit_context_t *context,
                                    ctool_u32 function_index);

#endif
