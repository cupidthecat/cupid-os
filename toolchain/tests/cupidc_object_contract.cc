/**
 * @file cupidc_object_contract.cc
 * @brief Dispatch the CupidC object tests by command-line mode.
 *
 * Each mode returns its own exit status and owns its compiler job.
 */

#include "cupidc_object/contract.h"
#include "cupidc_object/modes.h"

int main(int argc, char **argv) {
    if (object_source_spelling_contract() != 0)
        return 1;
    if (argc == 3 && strcmp(argv[1], "unsigned-rotate-leaves") == 0) {
        return run_unsigned_rotate_leaves(argv[2]);
    }
    if (argc == 4 && strcmp(argv[1], "fpu-init-codegen-policy") == 0) {
        return run_fpu_init_codegen_policy(argv[2], argv[3]);
    }
    if (argc == 3 && strcmp(argv[1], "weak-symbols") == 0) {
        return run_weak_symbols(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "section-attributes") == 0) {
        return run_section_attributes_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "unused-attributes") == 0) {
        return run_unused_attributes_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "used-attributes") == 0) {
        return run_used_attributes_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "function-codegen-attributes") == 0) {
        return run_function_codegen_attributes_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "static-typed-null") == 0) {
        return run_static_typed_null(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "static-data") == 0) {
        return run_static_data(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "direct-goto") == 0) {
        return run_direct_goto(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "switch-object") == 0) {
        return run_switch_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "integer-mutation") == 0) {
        return run_integer_mutation_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "pointer-values") == 0) {
        return run_pointer_value_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "pointer-comparisons") == 0) {
        return run_pointer_comparison_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "pointer-conditions") == 0) {
        return run_pointer_condition_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "pointer-arithmetic") == 0) {
        return run_pointer_arithmetic_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "function-pointers") == 0) {
        return run_function_pointer_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "function-pointer-casts") == 0) {
        return run_function_pointer_cast_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "doom-compatibility-pointers") == 0) {
        return run_doom_compatibility_pointer_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "automatic-objects") == 0) {
        return run_automatic_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "block-externs") == 0) {
        return run_block_extern_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "block-functions") == 0) {
        return run_block_function_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "block-typedefs") == 0) {
        return run_block_typedef_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "block-enums") == 0) {
        return run_block_enum_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "block-static-asserts") == 0) {
        return run_block_static_assert_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "bit-field-stores") == 0) {
        return run_bit_field_store_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "bit-field-promotions") == 0) {
        return run_bit_field_promotion_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "bit-field-mutations") == 0) {
        return run_bit_field_mutation_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "aggregate-initializers") == 0) {
        return run_aggregate_initializer_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "union-initializers") == 0) {
        return run_union_initializer_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "narrow-mutations") == 0) {
        return run_narrow_mutation_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "narrow-values") == 0) {
        return run_narrow_value_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "void-casts") == 0) {
        return run_void_cast_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "inline-assembly") == 0) {
        return run_inline_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "port-io-assembly") == 0) {
        return run_port_io_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "privileged-register-assembly") == 0) {
        return run_privileged_register_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "fxsave-assembly") == 0) {
        return run_fxsave_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "ldmxcsr-memory-input") == 0) {
        return run_ldmxcsr_memory_input_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "movss-memory-assembly") == 0) {
        return run_movss_memory_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "kernel-simd-assembly") == 0) {
        return run_kernel_simd_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "x87-sine-memory-assembly") == 0) {
        return run_x87_sine_memory_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "x87-round-down-memory-assembly") == 0) {
        return run_x87_round_down_memory_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "x87-pow-memory-assembly") == 0) {
        return run_x87_pow_memory_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "x87-powf-memory-assembly") == 0) {
        return run_x87_powf_memory_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "sqrtsd-register-assembly") == 0) {
        return run_sqrtsd_register_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "x87-atan2-memory-assembly") == 0) {
        return run_x87_atan2_memory_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "x87-exp-memory-assembly") == 0) {
        return run_x87_exp_memory_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "descriptor-table-assembly") == 0) {
        return run_descriptor_table_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "legacy-port-assembly") == 0) {
        return run_legacy_port_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "state-memory-assembly") == 0) {
        return run_state_memory_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "atomic-builtins") == 0) {
        return run_atomic_builtin_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "pointer-output-assembly") == 0) {
        return run_pointer_output_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "register-snapshot-assembly") == 0) {
        return run_register_snapshot_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "call-next-assembly") == 0) {
        return run_call_next_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "naked-functions") == 0) {
        return run_naked_functions_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "operand-free-assembly") == 0) {
        return run_operand_free_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "kernel-start-assembly") == 0) {
        return run_kernel_start_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "file-scope-assembly") == 0) {
        return run_file_scope_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "file-scope-fabs-assembly") == 0) {
        return run_file_scope_fabs_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "file-scope-exp-log-assembly") == 0) {
        return run_file_scope_exp_log_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "file-scope-cdecl-bridges") == 0) {
        return run_file_scope_cdecl_bridge_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "dglibc-jump-assembly") == 0) {
        return run_dglibc_jump_assembly_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "returns-twice-calls") == 0) {
        return run_returns_twice_call_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "structure-values") == 0) {
        return run_structure_value_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "call-alignment") == 0) {
        return run_call_alignment_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "block-statics") == 0) {
        return run_block_static_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "compound-literals") == 0) {
        return run_compound_literal_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "old-style-empty-functions") == 0) {
        return run_old_style_empty_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "doom-implicit-functions") == 0) {
        return run_doom_implicit_function_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "block-records") == 0) {
        return run_block_record_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "variadic-callees") == 0) {
        return run_variadic_callee_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "wide-variadics") == 0) {
        return run_wide_variadic_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "static-long-double-arithmetic") == 0) {
        return run_static_long_double_arithmetic_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "floating-transport") == 0) {
        return run_floating_transport_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "floating-arithmetic") == 0) {
        return run_floating_arithmetic_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "floating-updates") == 0) {
        return run_floating_update_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "floating-comparisons") == 0) {
        return run_floating_comparison_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "floating-truth") == 0) {
        return run_floating_truth_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "floating-conversions") == 0) {
        return run_floating_conversion_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "floating-scalars") == 0) {
        return run_floating_scalar_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "wide-returns") == 0) {
        if (run_wide_multiplication_object(argv[2]) != 0) {
            return 1;
        }
        if (run_wide_division_object(argv[2]) != 0) {
            return 1;
        }
        return run_wide_return_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "wide-conditions") == 0) {
        return run_wide_condition_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "wide-objects") == 0) {
        return run_wide_value_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "wide-mutations") == 0) {
        return run_wide_mutation_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "self-host-frontier") == 0) {
        return run_self_host_frontier_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "self-host-frontier-cupidobj") == 0) {
        return run_self_host_frontier_cupidobj_object(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "self-host-hosted-adapters") == 0) {
        return run_self_host_hosted_adapters(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "self-host-hosted-profile-errors") == 0) {
        return run_self_host_hosted_profile_errors(argv[2]);
    }
    if (argc == 4 && strcmp(argv[1], "self-host-link-ctool-host") == 0) {
        return run_self_host_link_ctool_host(argv[2], argv[3]);
    }
    if (argc == 10 && strcmp(argv[1], "self-host-link-tools") == 0) {
        return run_self_host_link_tools(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7],
                                        argv[8], argv[9]);
    }
    (void)fprintf(stderr,
                  "usage: cupidc-object-contract "
                  "static-data|static-typed-null|section-attributes|"
                  "unused-attributes|used-attributes|"
                  "function-codegen-attributes|"
                  "fpu-init-codegen-policy HOST_ROOT OBJECT|"
                  "direct-goto|switch-object|"
                  "pointer-values|pointer-comparisons|pointer-conditions|"
                  "pointer-arithmetic|function-pointers|"
                  "function-pointer-casts|doom-compatibility-pointers|"
                  "automatic-objects|"
                  "block-externs|block-functions|block-typedefs|block-enums|block-static-asserts|"
                  "bit-field-stores|bit-field-promotions|"
                  "bit-field-mutations|"
                  "aggregate-initializers|union-initializers|"
                  "narrow-mutations|"
                  "narrow-values|"
                  "void-casts|inline-assembly|port-io-assembly|"
                  "privileged-register-assembly|fxsave-assembly|"
                  "ldmxcsr-memory-input|"
                  "movss-memory-assembly|"
                  "kernel-simd-assembly|"
                  "x87-sine-memory-assembly|"
                  "x87-round-down-memory-assembly|"
                  "x87-pow-memory-assembly|"
                  "x87-powf-memory-assembly|"
                  "sqrtsd-register-assembly|"
                  "x87-atan2-memory-assembly|"
                  "x87-exp-memory-assembly|"
                  "descriptor-table-assembly|"
                  "legacy-port-assembly|state-memory-assembly|"
                  "atomic-builtins|"
                  "register-snapshot-assembly|"
                  "call-next-assembly|"
                  "naked-functions|"
                  "pointer-output-assembly|"
                  "operand-free-assembly|kernel-start-assembly|"
                  "file-scope-assembly|file-scope-fabs-assembly|"
                  "file-scope-exp-log-assembly|"
                  "file-scope-cdecl-bridges|"
                  "structure-values|call-alignment|"
                  "compound-literals|old-style-empty-functions|"
                  "doom-implicit-functions|block-records|"
                  "variadic-callees|wide-variadics|"
                  "static-long-double-arithmetic|floating-transport|"
                  "floating-arithmetic|floating-updates|"
                  "floating-comparisons|"
                  "floating-truth|"
                  "floating-conversions|"
                  "floating-scalars|"
                  "wide-returns|"
                  "wide-conditions|wide-objects|wide-mutations|"
                  "self-host-frontier|self-host-frontier-cupidobj|"
                  "self-host-hosted-adapters|"
                  "self-host-hosted-profile-errors HOST_ROOT|"
                  "self-host-link-ctool-host HOST_ROOT OUTPUT|"
                  "self-host-link-tools HOST_ROOT CUPIDASM_OUTPUT "
                  "CUPIDDIS_OUTPUT CUPIDLD_OUTPUT CUPIDOBJ_OUTPUT "
                  "CUPIDC_OUTPUT CUPIDBUILD_OUTPUT RUNTIME_OUTPUT\n");
    return 2;
}
