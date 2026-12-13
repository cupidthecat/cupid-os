/**
 * @file modes.h
 * @brief Declare the modes run by the CupidC object test driver.
 *
 * Each entry accepts the same paths as its command-line counterpart.
 */

#ifndef CUPIDC_OBJECT_TEST_MODES_H
#define CUPIDC_OBJECT_TEST_MODES_H

#include "contract.h"

int run_fpu_init_codegen_policy(const char *host_root, const char *object_path);
int run_weak_symbols(const char *host_root);
int run_static_typed_null(const char *host_root);
int run_static_data(const char *host_root);
int run_direct_goto(const char *host_root);
int run_switch_object(const char *host_root);
int run_integer_mutation_object(const char *host_root);
int run_pointer_value_object(const char *host_root);
int run_pointer_comparison_object(const char *host_root);
int run_pointer_condition_object(const char *host_root);
int run_pointer_arithmetic_object(const char *host_root);
int run_function_pointer_object(const char *host_root);
int run_function_pointer_cast_object(const char *host_root);
int run_aggregate_initializer_object(const char *host_root);
int run_automatic_object(const char *host_root);
int run_doom_compatibility_pointer_object(const char *host_root);
int run_narrow_mutation_object(const char *host_root);
int run_narrow_value_object(const char *host_root);
int run_void_cast_object(const char *host_root);
int run_structure_value_object(const char *host_root);
int run_call_alignment_object(const char *host_root);
int run_block_static_object(const char *host_root);
int run_compound_literal_object(const char *host_root);
int run_old_style_empty_object(const char *host_root);
int run_doom_implicit_function_object(const char *host_root);
int run_block_record_object(const char *host_root);
int run_variadic_callee_object(const char *host_root);
int run_block_extern_object(const char *host_root);
int run_block_function_object(const char *host_root);
int run_block_typedef_object(const char *host_root);
int run_block_static_assert_object(const char *host_root);
int run_block_enum_object(const char *host_root);
int run_bit_field_promotion_object(const char *host_root);
int run_bit_field_store_object(const char *host_root);
int run_bit_field_mutation_object(const char *host_root);
int run_wide_value_object(const char *host_root);
int run_wide_condition_object(const char *host_root);
int run_wide_multiplication_object(const char *host_root);
int run_wide_division_object(const char *host_root);
int run_wide_mutation_object(const char *host_root);
int run_wide_variadic_object(const char *host_root);
int run_floating_comparison_object(const char *host_root);
int run_floating_truth_object(const char *host_root);
int run_floating_arithmetic_object(const char *host_root);
int run_floating_update_object(const char *host_root);
int run_floating_conversion_object(const char *host_root);
int run_floating_scalar_object(const char *host_root);
int run_static_long_double_arithmetic_object(const char *host_root);
int run_floating_transport_object(const char *host_root);
int run_wide_return_object(const char *host_root);
int run_self_host_hosted_adapters(const char *host_root);
int run_self_host_hosted_profile_errors(const char *host_root);
int run_self_host_link_tools(const char *host_root, const char *cupidasm_output,
                             const char *cupiddis_output, const char *cupidld_output,
                             const char *cupidobj_output, const char *cupidc_output,
                             const char *cupidbuild_output, const char *runtime_output);
int run_self_host_link_ctool_host(const char *host_root, const char *output_path);
int run_self_host_frontier_object(const char *host_root);
int run_self_host_frontier_cupidobj_object(const char *host_root);
int run_inline_assembly_object(const char *host_root);
int run_atomic_builtin_object(const char *host_root);
int run_privileged_register_assembly_object(const char *host_root);
int run_fxsave_assembly_object(const char *host_root);
int run_ldmxcsr_memory_input_object(const char *host_root);
int run_movss_memory_assembly_object(const char *host_root);
int run_kernel_simd_assembly_object(const char *host_root);
int run_union_initializer_object(const char *host_root);
int run_x87_sine_memory_assembly_object(const char *host_root);
int run_x87_pow_memory_assembly_object(const char *host_root);
int run_x87_powf_memory_assembly_object(const char *host_root);
int run_sqrtsd_register_assembly_object(const char *host_root);
int run_x87_atan2_memory_assembly_object(const char *host_root);
int run_x87_exp_memory_assembly_object(const char *host_root);
int run_x87_round_down_memory_assembly_object(const char *host_root);
int run_descriptor_table_assembly_object(const char *host_root);
int run_state_memory_assembly_object(const char *host_root);
int run_port_io_assembly_object(const char *host_root);
int run_legacy_port_assembly_object(const char *host_root);
int run_pointer_output_assembly_object(const char *host_root);
int run_register_snapshot_assembly_object(const char *host_root);
int run_call_next_assembly_object(const char *host_root);
int run_naked_functions_object(const char *host_root);
int run_operand_free_assembly_object(const char *host_root);
int run_kernel_start_assembly_object(const char *host_root);
int run_file_scope_assembly_object(const char *host_root);
int run_file_scope_fabs_assembly_object(const char *host_root);
int run_file_scope_exp_log_assembly_object(const char *host_root);
int run_file_scope_cdecl_bridge_assembly_object(const char *host_root);
int run_dglibc_jump_assembly_object(const char *host_root);
int run_returns_twice_call_object(const char *host_root);
int run_section_attributes_object(const char *host_root);
int run_unused_attributes_object(const char *host_root);
int run_used_attributes_object(const char *host_root);
int run_function_codegen_attributes_object(const char *host_root);
int run_unsigned_rotate_leaves(const char *host_root);

#endif
