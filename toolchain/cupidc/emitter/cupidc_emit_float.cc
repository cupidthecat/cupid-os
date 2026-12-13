/**
 * @file cupidc_emit_float.cc
 * @brief Emit i386 floating-point operations for CupidC.
 *
 * Uses x87 and SSE for floating values, conversions, comparisons, and
 * results according to their storage types.
 */

#include "cupidc_emit_internal.h"

ctool_status_t cemit_x86_push_floating_result(cemit_context_t *context, ctool_u32 type,
                                                     ctool_u32 temporary_offset) {
    const ctool_c_type_layout_t *layout;
    ctool_status_t status;
    if (cemit_ir_type_is_floating_value(context, type) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->size == 4u) {
        status = cemit_x86_reserve_locals(context, 4u);
        return status == CTOOL_OK ? cemit_x86_x87_memory(context, CTOOL_X86_MN_FSTP, 4u, 0, 32u)
                                  : status;
    }
    if ((layout->size != 8u && layout->size != 12u) || temporary_offset == CTOOL_C_AST_NONE ||
        temporary_offset < layout->size || temporary_offset > 0x7fffffffu ||
        (temporary_offset & (layout->alignment - 1u)) != 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = CTOOL_OK;
    if (layout->size == 12u) {
        status = cemit_x86_move_register_constant(context, 0u, 0u);
        if (status == CTOOL_OK) {
            status = cemit_x86_store_local_register(context, temporary_offset, 8u, 0u);
        }
    }
    if (status == CTOOL_OK) {
        status =
            cemit_x86_x87_memory(context, CTOOL_X86_MN_FSTP, 5u, 0 - (ctool_i32)temporary_offset,
                                 layout->size == 8u ? 64u : 80u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_local(context, temporary_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_load_floating_stack_value(cemit_context_t *context, ctool_u32 type,
                                                          ctool_u32 stack_offset) {
    const ctool_c_type_layout_t *layout;
    ctool_status_t status;
    if (cemit_ir_type_is_floating_value(context, type) == CTOOL_FALSE ||
        stack_offset > 0x7fffffffu) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->size == 4u) {
        return cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 4u, (ctool_i32)stack_offset, 32u);
    }
    if (layout->size != 8u && layout->size != 12u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_load_register_at_register(context, 0u, 4u, stack_offset);
    return status == CTOOL_OK ? cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0,
                                                     layout->size == 8u ? 64u : 80u)
                              : status;
}

ctool_status_t cemit_x86_load_floating_xmm_stack_value(cemit_context_t *context,
                                                              ctool_u32 type,
                                                              ctool_u8 xmm_register) {
    const ctool_c_type_layout_t *layout;
    ctool_status_t status;
    if (cemit_ir_type_is_floating_value(context, type) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->size != 4u && layout->size != 8u) {
        return CTOOL_ERR_INTERNAL;
    }
    if (layout->size == 4u) {
        status =
            cemit_x86_sse_memory(context, CTOOL_X86_MN_MOVSS, CTOOL_TRUE, xmm_register, 4u, 0, 32u);
        return status == CTOOL_OK ? cemit_x86_discard_arguments(context, 4u) : status;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    return status == CTOOL_OK ? cemit_x86_sse_memory(context, CTOOL_X86_MN_MOVSD, CTOOL_TRUE,
                                                     xmm_register, 0u, 0, 64u)
                              : status;
}

ctool_status_t cemit_x86_materialize_floating_truth(cemit_context_t *context, ctool_u32 type,
                                                           ctool_bool logical_not) {
    const ctool_c_type_layout_t *layout;
    ctool_x86_mnemonic_t comparison;
    ctool_x86_mnemonic_t predicate;
    ctool_u32 unordered_patch = CTOOL_C_AST_NONE;
    ctool_u32 unordered_after = CTOOL_C_AST_NONE;
    ctool_u32 done_patch = CTOOL_C_AST_NONE;
    ctool_u32 done_after = CTOOL_C_AST_NONE;
    ctool_u32 unordered_target;
    ctool_u32 done_target;
    ctool_status_t status;
    if (cemit_ir_type_is_floating_value(context, type) == CTOOL_FALSE ||
        (logical_not != CTOOL_FALSE && logical_not != CTOOL_TRUE)) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    predicate = logical_not == CTOOL_TRUE ? CTOOL_X86_MN_SETE : CTOOL_X86_MN_SETNE;
    if (layout->size != 4u && layout->size != 8u && layout->size != 12u) {
        return CTOOL_ERR_INTERNAL;
    }
    if (layout->size == 12u) {
        status = cemit_x86_load_floating_stack_value(context, type, 0u);
        if (status == CTOOL_OK) {
            status = cemit_x86_discard_arguments(context, 4u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_FLDZ);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_FUCOMIP, CTOOL_X86_REG_X87, 0u,
                                             CTOOL_X86_REG_X87, 1u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_one_register(context, CTOOL_X86_MN_FSTP, CTOOL_X86_REG_X87, 0u, 32u);
        }
    } else {
        comparison = layout->size == 4u ? CTOOL_X86_MN_UCOMISS : CTOOL_X86_MN_UCOMISD;
        status = cemit_x86_load_floating_xmm_stack_value(context, type, 0u);
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_PXOR, CTOOL_X86_REG_XMM, 1u,
                                             CTOOL_X86_REG_XMM, 1u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, comparison, CTOOL_X86_REG_XMM, 0u,
                                             CTOOL_X86_REG_XMM, 1u, 32u);
        }
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JP, &unordered_patch, &unordered_after);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, predicate, CTOOL_X86_REG_GPR8, 0u, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOVZX, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR8, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JMP, &done_patch, &done_after);
    }
    unordered_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, unordered_patch, unordered_after,
                                    unordered_target);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_constant(context, 0u, logical_not == CTOOL_TRUE ? 0u : 1u);
    }
    done_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, done_patch, done_after, done_target);
    }
    return status;
}

ctool_status_t cemit_x86_push_floating_comparison(cemit_context_t *context, ctool_u32 type,
                                                         ctool_c_expression_operator_t operation) {
    const ctool_c_type_layout_t *layout;
    ctool_x86_mnemonic_t predicate;
    ctool_x86_mnemonic_t comparison = CTOOL_X86_MN_INVALID;
    ctool_bool ordered_sensitive;
    ctool_u32 unordered_patch = CTOOL_C_AST_NONE;
    ctool_u32 unordered_after = CTOOL_C_AST_NONE;
    ctool_u32 done_patch = CTOOL_C_AST_NONE;
    ctool_u32 done_after = CTOOL_C_AST_NONE;
    ctool_u32 unordered_target;
    ctool_u32 done_target;
    ctool_status_t status;
    if (cemit_ir_type_is_floating_value(context, type) == CTOOL_FALSE ||
        (operation != CTOOL_C_EXPRESSION_OPERATOR_EQUAL &&
         operation != CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL &&
         operation != CTOOL_C_EXPRESSION_OPERATOR_LESS &&
         operation != CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL &&
         operation != CTOOL_C_EXPRESSION_OPERATOR_GREATER &&
         operation != CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL)) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->size != 4u && layout->size != 8u && layout->size != 12u) {
        return CTOOL_ERR_INTERNAL;
    }
    if (layout->size != 12u) {
        comparison = layout->size == 4u ? CTOOL_X86_MN_UCOMISS : CTOOL_X86_MN_UCOMISD;
    }
    predicate = cemit_comparison_predicate(operation, CTOOL_FALSE);
    ordered_sensitive = operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER ||
                                operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER_EQUAL
                            ? CTOOL_FALSE
                            : CTOOL_TRUE;

    if (layout->size == 12u) {
        status = cemit_x86_load_floating_stack_value(context, type, 0u);
        if (status == CTOOL_OK) {
            status = cemit_x86_load_floating_stack_value(context, type, 4u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_discard_arguments(context, 8u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_FUCOMIP, CTOOL_X86_REG_X87, 0u,
                                             CTOOL_X86_REG_X87, 1u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_one_register(context, CTOOL_X86_MN_FSTP, CTOOL_X86_REG_X87, 0u, 32u);
        }
    } else {
        status = cemit_x86_load_floating_xmm_stack_value(context, type, 1u);
        if (status == CTOOL_OK) {
            status = cemit_x86_load_floating_xmm_stack_value(context, type, 0u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, comparison, CTOOL_X86_REG_XMM, 0u,
                                             CTOOL_X86_REG_XMM, 1u, 32u);
        }
    }
    if (status == CTOOL_OK && ordered_sensitive == CTOOL_TRUE) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JP, &unordered_patch, &unordered_after);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, predicate, CTOOL_X86_REG_GPR8, 0u, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOVZX, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR8, 0u, 32u);
    }
    if (status == CTOOL_OK && ordered_sensitive == CTOOL_TRUE) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JMP, &done_patch, &done_after);
    }
    unordered_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK && ordered_sensitive == CTOOL_TRUE) {
        status = cemit_patch_branch(context->active_text, unordered_patch, unordered_after,
                                    unordered_target);
    }
    if (status == CTOOL_OK && ordered_sensitive == CTOOL_TRUE) {
        status = cemit_x86_move_register_constant(
            context, 0u, operation == CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL ? 1u : 0u);
    }
    done_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK && ordered_sensitive == CTOOL_TRUE) {
        status = cemit_patch_branch(context->active_text, done_patch, done_after, done_target);
    }
    return status == CTOOL_OK
               ? cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u)
               : status;
}

static ctool_status_t cemit_x86_push_floating_xmm_result(cemit_context_t *context, ctool_u32 type,
                                                         ctool_u32 temporary_offset,
                                                         ctool_u8 xmm_register) {
    const ctool_c_type_layout_t *layout;
    ctool_status_t status;
    if (cemit_ir_type_is_floating_value(context, type) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[type];
    if (layout->size == 4u) {
        status = cemit_x86_reserve_locals(context, 4u);
        return status == CTOOL_OK ? cemit_x86_sse_memory(context, CTOOL_X86_MN_MOVSS, CTOOL_FALSE,
                                                         xmm_register, 4u, 0, 32u)
                                  : status;
    }
    if (temporary_offset == CTOOL_C_AST_NONE || temporary_offset < 8u ||
        temporary_offset > 0x7fffffffu || (temporary_offset & 3u) != 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_sse_memory(context, CTOOL_X86_MN_MOVSD, CTOOL_FALSE, xmm_register, 5u,
                                  0 - (ctool_i32)temporary_offset, 64u);
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_local(context, temporary_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

static ctool_status_t cemit_x86_load_x87_power_of_two(cemit_context_t *context,
                                                      ctool_u32 doublings) {
    ctool_u32 index;
    ctool_status_t status;
    if (doublings == 0u || doublings > 2u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_push_integer(context, 0x40000000u);
    if (status == CTOOL_OK) {
        status = cemit_x86_push_integer(context, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FILD, 4u, 0, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_discard_arguments(context, 8u);
    }
    for (index = 0u; status == CTOOL_OK && index < doublings; index++) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FLD, CTOOL_X86_REG_X87, 0u, 32u);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_FADDP, CTOOL_X86_REG_X87, 1u, 32u);
        }
    }
    return status;
}

static ctool_status_t cemit_x86_load_integer_x87(cemit_context_t *context, ctool_u32 source_type) {
    const ctool_c_type_layout_t *layout;
    ctool_bool source_wide;
    ctool_u32 done_patch = CTOOL_C_AST_NONE;
    ctool_u32 done_after = CTOOL_C_AST_NONE;
    ctool_u32 done_target;
    ctool_status_t status;
    if (source_type >= context->unit->layout.type_count ||
        cemit_ir_type_is_value_integer(context, source_type) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    layout = &context->unit->layout.types[source_type];
    source_wide = cemit_ir_type_is_wide_integer(context, source_type);
    if (source_wide == CTOOL_TRUE) {
        status = cemit_x86_pop_wide_result(context);
    } else {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 2u,
                                             CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK && layout->is_signed == CTOOL_TRUE) {
            status = cemit_x86_shift_register(context, CTOOL_X86_MN_SAR, 2u, 31u);
        } else if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 2u,
                                             CTOOL_X86_REG_GPR32, 2u, 32u);
        }
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FILD, 4u, 0, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_discard_arguments(context, 8u);
    }
    if (status == CTOOL_OK && source_wide == CTOOL_TRUE && layout->is_signed == CTOOL_FALSE) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_TEST, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 2u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_branch(context, CTOOL_X86_MN_JNS, &done_patch, &done_after);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_enter_extended_precision(context);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_load_x87_power_of_two(context, 2u);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_FADDP, CTOOL_X86_REG_X87, 1u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_leave_extended_precision(context);
        }
        done_target = ctool_buffer_view(context->active_text).size;
        if (status == CTOOL_OK) {
            status = cemit_patch_branch(context->active_text, done_patch, done_after, done_target);
        }
    }
    return status;
}

ctool_status_t cemit_x86_convert_integer_to_floating(cemit_context_t *context,
                                                            ctool_u32 source_type,
                                                            ctool_u32 target_type,
                                                            ctool_u32 temporary_offset) {
    const ctool_c_type_layout_t *source_layout;
    const ctool_c_type_node_t *target;
    ctool_x86_mnemonic_t conversion;
    ctool_status_t status;
    if (source_type >= context->unit->layout.type_count ||
        cemit_ir_type_is_value_integer(context, source_type) == CTOOL_FALSE ||
        cemit_ir_type_is_floating_value(context, target_type) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    source_layout = &context->unit->layout.types[source_type];
    target = cemit_unwrapped_type(context, target_type);
    if (target == (const ctool_c_type_node_t *)0 ||
        (target->kind != CTOOL_C_TYPE_FLOAT && target->kind != CTOOL_C_TYPE_DOUBLE &&
         target->kind != CTOOL_C_TYPE_LONG_DOUBLE)) {
        return CTOOL_ERR_INTERNAL;
    }
    if (target->kind == CTOOL_C_TYPE_LONG_DOUBLE ||
        cemit_ir_type_is_wide_integer(context, source_type) == CTOOL_TRUE) {
        status = cemit_x86_load_integer_x87(context, source_type);
        return status == CTOOL_OK
                   ? cemit_x86_push_floating_result(context, target_type, temporary_offset)
                   : status;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status != CTOOL_OK) {
        return status;
    }
    if (source_layout->size == 4u && source_layout->is_signed == CTOOL_FALSE) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_shift_register(context, CTOOL_X86_MN_SHR, 0u, 1u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_and_register_constant(context, 2u, 1u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_CVTSI2SD, CTOOL_X86_REG_XMM, 0u,
                                             CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_ADDSD, CTOOL_X86_REG_XMM, 0u,
                                             CTOOL_X86_REG_XMM, 0u, 64u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_CVTSI2SD, CTOOL_X86_REG_XMM, 1u,
                                             CTOOL_X86_REG_GPR32, 2u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_ADDSD, CTOOL_X86_REG_XMM, 0u,
                                             CTOOL_X86_REG_XMM, 1u, 64u);
        }
        if (status == CTOOL_OK && target->kind == CTOOL_C_TYPE_FLOAT) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_CVTSD2SS, CTOOL_X86_REG_XMM, 0u,
                                             CTOOL_X86_REG_XMM, 0u, 32u);
        }
    } else {
        conversion =
            target->kind == CTOOL_C_TYPE_FLOAT ? CTOOL_X86_MN_CVTSI2SS : CTOOL_X86_MN_CVTSI2SD;
        status = cemit_x86_two_registers(context, conversion, CTOOL_X86_REG_XMM, 0u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status == CTOOL_OK
               ? cemit_x86_push_floating_xmm_result(context, target_type, temporary_offset, 0u)
               : status;
}

static ctool_status_t cemit_x86_load_double_constant(cemit_context_t *context,
                                                     ctool_u8 xmm_register, ctool_u32 low,
                                                     ctool_u32 high) {
    ctool_status_t status = cemit_x86_push_integer(context, high);
    if (status == CTOOL_OK) {
        status = cemit_x86_push_integer(context, low);
    }
    if (status == CTOOL_OK) {
        status =
            cemit_x86_sse_memory(context, CTOOL_X86_MN_MOVSD, CTOOL_TRUE, xmm_register, 4u, 0, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_discard_arguments(context, 8u);
    }
    return status;
}

static ctool_status_t cemit_x86_truncate_double_to_u32(cemit_context_t *context,
                                                       ctool_u8 source_xmm,
                                                       ctool_u8 result_register) {
    ctool_u32 low_patch = CTOOL_C_AST_NONE;
    ctool_u32 low_after = CTOOL_C_AST_NONE;
    ctool_u32 done_patch = CTOOL_C_AST_NONE;
    ctool_u32 done_after = CTOOL_C_AST_NONE;
    ctool_u32 low_target;
    ctool_u32 done_target;
    ctool_status_t status;
    if (source_xmm >= 7u || result_register >= 8u || result_register == 1u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_load_double_constant(context, 7u, 0x00000000u, 0x41e00000u);
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_UCOMISD, CTOOL_X86_REG_XMM,
                                         source_xmm, CTOOL_X86_REG_XMM, 7u, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JB, &low_patch, &low_after);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_SUBSD, CTOOL_X86_REG_XMM, source_xmm,
                                         CTOOL_X86_REG_XMM, 7u, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_CVTTSD2SI, CTOOL_X86_REG_GPR32,
                                         result_register, CTOOL_X86_REG_XMM, source_xmm, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_constant(context, 1u, 0x80000000u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_OR, CTOOL_X86_REG_GPR32,
                                         result_register, CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JMP, &done_patch, &done_after);
    }
    low_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, low_patch, low_after, low_target);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_CVTTSD2SI, CTOOL_X86_REG_GPR32,
                                         result_register, CTOOL_X86_REG_XMM, source_xmm, 32u);
    }
    done_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, done_patch, done_after, done_target);
    }
    return status;
}

static ctool_status_t cemit_x86_convert_double_to_unsigned_wide(cemit_context_t *context,
                                                                ctool_u32 source_type,
                                                                ctool_u32 temporary_offset) {
    ctool_status_t status;
    if (temporary_offset == CTOOL_C_AST_NONE || temporary_offset < 8u ||
        temporary_offset > 0x7fffffffu) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_load_floating_xmm_stack_value(context, source_type, 0u);
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOVSD, CTOOL_X86_REG_XMM, 2u,
                                         CTOOL_X86_REG_XMM, 0u, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_double_constant(context, 1u, 0x00000000u, 0x41f00000u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_DIVSD, CTOOL_X86_REG_XMM, 0u,
                                         CTOOL_X86_REG_XMM, 1u, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_truncate_double_to_u32(context, 0u, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 1u,
                                         CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_SHR, 0u, 1u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_and_register_constant(context, 1u, 1u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_CVTSI2SD, CTOOL_X86_REG_XMM, 3u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_ADDSD, CTOOL_X86_REG_XMM, 3u,
                                         CTOOL_X86_REG_XMM, 3u, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_CVTSI2SD, CTOOL_X86_REG_XMM, 4u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_ADDSD, CTOOL_X86_REG_XMM, 3u,
                                         CTOOL_X86_REG_XMM, 4u, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MULSD, CTOOL_X86_REG_XMM, 3u,
                                         CTOOL_X86_REG_XMM, 1u, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_SUBSD, CTOOL_X86_REG_XMM, 2u,
                                         CTOOL_X86_REG_XMM, 3u, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_truncate_double_to_u32(context, 2u, 0u);
    }
    return status == CTOOL_OK ? cemit_x86_push_wide_result_snapshot(context, temporary_offset)
                              : status;
}

static ctool_status_t cemit_x86_x87_truncate_to_signed_wide(cemit_context_t *context) {
    ctool_status_t status = cemit_x86_reserve_locals(context, 12u);
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FNSTCW, 4u, 0);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_word_stack_ax(context, CTOOL_TRUE, 0);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_word_ax_immediate(context, CTOOL_X86_MN_AND, 0xf3ffu);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_word_ax_immediate(context, CTOOL_X86_MN_OR, 0x0c00u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_word_stack_ax(context, CTOOL_FALSE, 2);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FLDCW, 4u, 2);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FISTP, 4u, 4, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FLDCW, 4u, 0);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 2u, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_add_register_constant(context, 4u, 12u);
    }
    return status;
}

static ctool_status_t cemit_x86_convert_floating_to_integer_x87(cemit_context_t *context,
                                                                ctool_u32 source_type,
                                                                ctool_u32 target_type,
                                                                ctool_u32 temporary_offset) {
    const ctool_c_type_layout_t *target_layout;
    ctool_bool target_wide;
    ctool_u32 low_patch = CTOOL_C_AST_NONE;
    ctool_u32 low_after = CTOOL_C_AST_NONE;
    ctool_u32 ready_patch = CTOOL_C_AST_NONE;
    ctool_u32 ready_after = CTOOL_C_AST_NONE;
    ctool_u32 low_target;
    ctool_u32 ready_target;
    ctool_status_t status;
    if (target_type >= context->unit->layout.type_count ||
        cemit_ir_type_is_floating_value(context, source_type) == CTOOL_FALSE ||
        cemit_ir_type_is_value_integer(context, target_type) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    target_layout = &context->unit->layout.types[target_type];
    target_wide = cemit_ir_type_is_wide_integer(context, target_type);
    status = cemit_x86_load_floating_stack_value(context, source_type, 0u);
    if (status == CTOOL_OK) {
        status = cemit_x86_discard_arguments(context, 4u);
    }
    if (status == CTOOL_OK && target_wide == CTOOL_TRUE &&
        target_layout->is_signed == CTOOL_FALSE) {
        status = cemit_x86_enter_extended_precision(context);
        if (status == CTOOL_OK) {
            status = cemit_x86_load_x87_power_of_two(context, 1u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_FUCOMIP, CTOOL_X86_REG_X87, 0u,
                                             CTOOL_X86_REG_X87, 1u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_branch(context, CTOOL_X86_MN_JA, &low_patch, &low_after);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_load_x87_power_of_two(context, 1u);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_FSUBP, CTOOL_X86_REG_X87, 1u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_move_register_constant(context, 1u, 0x80000000u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_branch(context, CTOOL_X86_MN_JMP, &ready_patch, &ready_after);
        }
        low_target = ctool_buffer_view(context->active_text).size;
        if (status == CTOOL_OK) {
            status = cemit_patch_branch(context->active_text, low_patch, low_after, low_target);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 1u,
                                             CTOOL_X86_REG_GPR32, 1u, 32u);
        }
        ready_target = ctool_buffer_view(context->active_text).size;
        if (status == CTOOL_OK) {
            status =
                cemit_patch_branch(context->active_text, ready_patch, ready_after, ready_target);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_leave_extended_precision(context);
        }
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_truncate_to_signed_wide(context);
    }
    if (status == CTOOL_OK && target_wide == CTOOL_TRUE &&
        target_layout->is_signed == CTOOL_FALSE) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_OR, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (target_wide == CTOOL_TRUE) {
        return cemit_x86_push_wide_register_snapshot(context, temporary_offset, 0u, 2u);
    }
    status = cemit_x86_canonicalize_scalar_eax(context, target_type);
    return status == CTOOL_OK
               ? cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u)
               : status;
}

ctool_status_t cemit_x86_convert_floating_to_integer(cemit_context_t *context,
                                                            ctool_u32 source_type,
                                                            ctool_u32 target_type,
                                                            ctool_u32 temporary_offset) {
    const ctool_c_type_node_t *source = cemit_unwrapped_type(context, source_type);
    const ctool_c_type_node_t *target = cemit_unwrapped_type(context, target_type);
    const ctool_c_type_layout_t *target_layout;
    ctool_x86_mnemonic_t conversion;
    ctool_status_t status;
    if (source == (const ctool_c_type_node_t *)0 || target == (const ctool_c_type_node_t *)0 ||
        (source->kind != CTOOL_C_TYPE_FLOAT && source->kind != CTOOL_C_TYPE_DOUBLE &&
         source->kind != CTOOL_C_TYPE_LONG_DOUBLE) ||
        cemit_ir_type_is_value_integer(context, target_type) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    if (source->kind == CTOOL_C_TYPE_LONG_DOUBLE ||
        (cemit_ir_type_is_wide_integer(context, target_type) == CTOOL_TRUE &&
         !(source->kind == CTOOL_C_TYPE_DOUBLE && target->kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG &&
           context->unit->layout.types[target_type].is_signed == CTOOL_FALSE))) {
        return cemit_x86_convert_floating_to_integer_x87(context, source_type, target_type,
                                                         temporary_offset);
    }
    if (cemit_ir_type_is_wide_integer(context, target_type) == CTOOL_TRUE) {
        if (source->kind != CTOOL_C_TYPE_DOUBLE ||
            target->kind != CTOOL_C_TYPE_UNSIGNED_LONG_LONG ||
            context->unit->layout.types[target_type].is_signed == CTOOL_TRUE) {
            return CTOOL_ERR_INTERNAL;
        }
        return cemit_x86_convert_double_to_unsigned_wide(context, source_type, temporary_offset);
    }
    target_layout = &context->unit->layout.types[target_type];
    status = cemit_x86_load_floating_xmm_stack_value(context, source_type, 0u);
    if (status == CTOOL_OK && target_layout->size == 4u &&
        target_layout->is_signed == CTOOL_FALSE) {
        if (source->kind == CTOOL_C_TYPE_FLOAT) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_CVTSS2SD, CTOOL_X86_REG_XMM, 0u,
                                             CTOOL_X86_REG_XMM, 0u, 64u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_truncate_double_to_u32(context, 0u, 0u);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    conversion =
        source->kind == CTOOL_C_TYPE_FLOAT ? CTOOL_X86_MN_CVTTSS2SI : CTOOL_X86_MN_CVTTSD2SI;
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, conversion, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_XMM, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_canonicalize_scalar_eax(context, target_type);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}
