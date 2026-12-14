/**
 * @file symbolic.h
 * @brief Share symbolic stack values and call alignment checks.
 *
 * The initializer and call tests track stack addresses without running guest
 * code.
 */

#ifndef CUPIDC_OBJECT_TEST_SYMBOLIC_H
#define CUPIDC_OBJECT_TEST_SYMBOLIC_H

#include "contract.h"

#define AGGREGATE_SYMBOLIC_STACK_LIMIT 128u

typedef enum {
    AGGREGATE_SYMBOLIC_UNKNOWN = 0,
    AGGREGATE_SYMBOLIC_FRAME_ADDRESS,
    AGGREGATE_SYMBOLIC_CONSTANT,
    AGGREGATE_SYMBOLIC_CALL
} aggregate_symbolic_kind_t;

typedef struct {
    aggregate_symbolic_kind_t kind;
    ctool_i32 frame_offset;
    ctool_u32 bits;
} aggregate_symbolic_value_t;

typedef struct {
    const char *name;
    ctool_u32 value;
    ctool_u32 size;
    const ctool_i32 *positive_frame_offsets;
    ctool_u32 positive_frame_offset_count;
    ctool_u32 move_count;
    ctool_u32 zero_count;
    ctool_u32 direct_call_count;
    ctool_u32 indirect_call_count;
    ctool_u32 plain_return_count;
    ctool_u32 cleanup_return_count;
    ctool_u32 caller_cleanup;
} structure_function_expectation_t;

aggregate_symbolic_value_t aggregate_unknown_value(void);
int aggregate_gpr_index(ctool_x86_reg_t reg, ctool_u32 *index_out);
int aggregate_register_is(ctool_x86_reg_t reg, ctool_u32 index);
int aggregate_memory_frame_offset(const ctool_x86_memory_t *memory,
                                  const aggregate_symbolic_value_t registers[8],
                                  ctool_i32 *offset_out);
aggregate_symbolic_value_t aggregate_read_operand(const ctool_x86_operand_t *operand,
                                                  const aggregate_symbolic_value_t registers[8]);
int aggregate_adjust_symbolic_value(aggregate_symbolic_value_t *value, ctool_i32 amount);
ctool_u32 structure_text_fingerprint(ctool_bytes_t bytes);
int call_alignment_branch_target(const ctool_x86_decoded_t *decoded, ctool_u32 cursor,
                                 ctool_u32 function_size, ctool_u32 *target_out);
int validate_call_alignment_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                     const ctool_elf32_symbol_t *function, ctool_u32 expected_calls,
                                     ctool_u32 callee_cleanup_call_mask,
                                     ctool_u32 minimum_conditional_jumps, ctool_u32 minimum_joins,
                                     ctool_u32 minimum_back_edges, const char *context);
int validate_call_alignment_arguments(ctool_job_t *job, const ctool_elf32_section_t *text,
                                      const ctool_elf32_symbol_t *function, ctool_bool indirect,
                                      const char *context);

#endif
