/**
 * @file cupidc_emit_wide.cc
 * @brief Emit wide-integer operations for i386.
 *
 * Lowers 64-bit values, arithmetic, division, and snapshots using pairs of
 * 32-bit storage words.
 */

#define CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL
#include "cupidc_emit_internal.h"
#undef CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL

ctool_status_t cemit_x86_push_wide_constant_snapshot(cemit_context_t *context,
                                                            ctool_u32 temporary_offset,
                                                            ctool_u64 bits) {
    ctool_status_t status;
    if (temporary_offset < 8u || temporary_offset > 0x7fffffffu) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_move_register_constant(context, 0u, (ctool_u32)(bits & 0xffffffffu));
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_constant(context, 0u, (ctool_u32)(bits >> 32u));
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 4u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_local(context, temporary_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_push_long_double_constant_snapshot(cemit_context_t *context,
                                                                   ctool_u32 temporary_offset,
                                                                   ctool_u64 significand,
                                                                   ctool_u32 high_bits) {
    ctool_status_t status;
    if (temporary_offset < 12u || temporary_offset > 0x7fffffffu || (temporary_offset & 3u) != 0u ||
        cfront_decode_static_long_double_payload(
            significand, high_bits, (cfront_static_long_double_decoded_t *)0) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_move_register_constant(context, 0u, (ctool_u32)(significand & 0xffffffffu));
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_constant(context, 0u, (ctool_u32)(significand >> 32u));
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 4u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_constant(context, 0u, high_bits);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 8u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_local(context, temporary_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_push_wide_result_snapshot(cemit_context_t *context,
                                                          ctool_u32 temporary_offset) {
    ctool_status_t status;
    if (temporary_offset < 8u || temporary_offset > 0x7fffffffu) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_store_local_register(context, temporary_offset, 0u, 0u);
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 4u, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_local(context, temporary_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_push_widened_integer_snapshot(cemit_context_t *context,
                                                              ctool_u32 temporary_offset,
                                                              ctool_bool source_signed) {
    ctool_status_t status;
    if (temporary_offset < 8u || temporary_offset > 0x7fffffffu ||
        (source_signed != CTOOL_FALSE && source_signed != CTOOL_TRUE)) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK && source_signed == CTOOL_TRUE) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_SAR, 2u, 31u);
    } else if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 4u, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_local(context, temporary_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_push_narrowed_wide_integer(cemit_context_t *context,
                                                           ctool_u32 target_type,
                                                           ctool_bool target_boolean) {
    ctool_status_t status;
    if (target_boolean != CTOOL_FALSE && target_boolean != CTOOL_TRUE) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 0u, 1u, 0u);
    }
    if (status == CTOOL_OK && target_boolean == CTOOL_TRUE) {
        status = cemit_x86_load_register_at_register(context, 2u, 1u, 4u);
    }
    if (status == CTOOL_OK && target_boolean == CTOOL_TRUE) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_OR, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_convert_eax_to_integer(context, target_type);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_push_wide_register_snapshot(cemit_context_t *context,
                                                            ctool_u32 temporary_offset,
                                                            ctool_u8 low_register,
                                                            ctool_u8 high_register) {
    ctool_status_t status;
    if (temporary_offset < 8u || temporary_offset > 0x7fffffffu) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_store_local_register(context, temporary_offset, 0u, low_register);
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 4u, high_register);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_local(context, temporary_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_push_wide_bitwise_snapshot(cemit_context_t *context,
                                                           ctool_u32 temporary_offset,
                                                           ctool_x86_mnemonic_t mnemonic) {
    ctool_status_t status;
    if (mnemonic != CTOOL_X86_MN_AND && mnemonic != CTOOL_X86_MN_OR &&
        mnemonic != CTOOL_X86_MN_XOR) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, mnemonic, 2u, 1u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 0u, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 0u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, mnemonic, 2u, 1u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 4u, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_local(context, temporary_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_push_wide_add_subtract_snapshot(cemit_context_t *context,
                                                                ctool_u32 temporary_offset,
                                                                ctool_bool subtract) {
    ctool_x86_mnemonic_t low_mnemonic;
    ctool_x86_mnemonic_t high_mnemonic;
    ctool_status_t status;
    if (subtract != CTOOL_FALSE && subtract != CTOOL_TRUE) {
        return CTOOL_ERR_INTERNAL;
    }
    low_mnemonic = subtract == CTOOL_TRUE ? CTOOL_X86_MN_SUB : CTOOL_X86_MN_ADD;
    high_mnemonic = subtract == CTOOL_TRUE ? CTOOL_X86_MN_SBB : CTOOL_X86_MN_ADC;
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, low_mnemonic, 2u, 1u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 0u, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 0u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, high_mnemonic, 2u, 1u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 4u, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_local(context, temporary_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

ctool_status_t cemit_x86_push_wide_multiply_snapshot(cemit_context_t *context,
                                                            ctool_u32 temporary_offset) {
    ctool_status_t status;
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, CTOOL_X86_MN_IMUL, 2u, 1u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 0u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, CTOOL_X86_MN_IMUL, 2u, 1u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, CTOOL_X86_MN_ADD, 2u, 4u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, 0u, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 0u, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 1u, 1u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_MUL, CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, CTOOL_X86_MN_ADD, 2u, 4u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_push_wide_register_snapshot(context, temporary_offset, 0u, 2u);
    }
    return status;
}

static ctool_status_t cemit_x86_absolute_wide_stack_value(cemit_context_t *context,
                                                          ctool_u32 low_offset) {
    ctool_status_t status;
    if (low_offset > CEMIT_WIDE_DIVIDE_STACK_SIZE - 8u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_load_stack(context, 0u, low_offset);
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 2u, low_offset + 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 1u,
                                         CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_SAR, 1u, 31u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_SUB, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_SBB, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, low_offset, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, low_offset + 4u, 2u);
    }
    return status;
}

ctool_status_t cemit_x86_push_wide_divide_remainder_snapshot(cemit_context_t *context,
                                                                    ctool_u32 temporary_offset,
                                                                    ctool_bool value_signed,
                                                                    ctool_bool remainder) {
    ctool_u32 greater_patch = CTOOL_C_AST_NONE;
    ctool_u32 greater_after = CTOOL_C_AST_NONE;
    ctool_u32 overflow_patch = CTOOL_C_AST_NONE;
    ctool_u32 overflow_after = CTOOL_C_AST_NONE;
    ctool_u32 high_less_patch = CTOOL_C_AST_NONE;
    ctool_u32 high_less_after = CTOOL_C_AST_NONE;
    ctool_u32 low_less_patch = CTOOL_C_AST_NONE;
    ctool_u32 low_less_after = CTOOL_C_AST_NONE;
    ctool_u32 repeat_patch = CTOOL_C_AST_NONE;
    ctool_u32 repeat_after = CTOOL_C_AST_NONE;
    ctool_u32 repeat_target;
    ctool_u32 subtract_target;
    ctool_u32 continue_target;
    ctool_u32 result_low_offset;
    ctool_u32 result_high_offset;
    ctool_u32 result_sign_offset;
    ctool_status_t status;
    if ((value_signed != CTOOL_FALSE && value_signed != CTOOL_TRUE) ||
        (remainder != CTOOL_FALSE && remainder != CTOOL_TRUE)) {
        return CTOOL_ERR_INTERNAL;
    }
    result_low_offset =
        remainder == CTOOL_TRUE ? CEMIT_WIDE_REMAINDER_LOW_STACK : CEMIT_WIDE_QUOTIENT_LOW_STACK;
    result_high_offset =
        remainder == CTOOL_TRUE ? CEMIT_WIDE_REMAINDER_HIGH_STACK : CEMIT_WIDE_QUOTIENT_HIGH_STACK;
    result_sign_offset =
        remainder == CTOOL_TRUE ? CEMIT_WIDE_REMAINDER_SIGN_STACK : CEMIT_WIDE_QUOTIENT_SIGN_STACK;

    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_reserve_locals(context, CEMIT_WIDE_DIVIDE_STACK_SIZE);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_DIVIDEND_LOW_STACK, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 0u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_DIVIDEND_HIGH_STACK, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 1u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_DIVISOR_LOW_STACK, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 1u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_DIVISOR_HIGH_STACK, 2u);
    }

    if (status == CTOOL_OK && value_signed == CTOOL_TRUE) {
        status = cemit_x86_load_stack(context, 2u, CEMIT_WIDE_DIVIDEND_HIGH_STACK);
        if (status == CTOOL_OK) {
            status = cemit_x86_load_stack(context, 0u, CEMIT_WIDE_DIVISOR_HIGH_STACK);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 2u,
                                             CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_stack(context, CEMIT_WIDE_QUOTIENT_SIGN_STACK, 2u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_load_stack(context, 2u, CEMIT_WIDE_DIVIDEND_HIGH_STACK);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_stack(context, CEMIT_WIDE_REMAINDER_SIGN_STACK, 2u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_absolute_wide_stack_value(context, CEMIT_WIDE_DIVIDEND_LOW_STACK);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_absolute_wide_stack_value(context, CEMIT_WIDE_DIVISOR_LOW_STACK);
        }
    } else if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 2u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_store_stack(context, CEMIT_WIDE_QUOTIENT_SIGN_STACK, 2u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_stack(context, CEMIT_WIDE_REMAINDER_SIGN_STACK, 2u);
        }
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_QUOTIENT_LOW_STACK, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_QUOTIENT_HIGH_STACK, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_REMAINDER_LOW_STACK, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_REMAINDER_HIGH_STACK, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_constant(context, 1u, 64u);
    }

    repeat_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, CEMIT_WIDE_QUOTIENT_LOW_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 2u, CEMIT_WIDE_QUOTIENT_HIGH_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_SHL, 0u, 1u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_RCL, 2u, 1u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_QUOTIENT_LOW_STACK, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_QUOTIENT_HIGH_STACK, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, CEMIT_WIDE_DIVIDEND_LOW_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 2u, CEMIT_WIDE_DIVIDEND_HIGH_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_SHL, 0u, 1u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_RCL, 2u, 1u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_DIVIDEND_LOW_STACK, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_DIVIDEND_HIGH_STACK, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, CEMIT_WIDE_REMAINDER_LOW_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 2u, CEMIT_WIDE_REMAINDER_HIGH_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_RCL, 0u, 1u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_RCL, 2u, 1u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_REMAINDER_LOW_STACK, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_REMAINDER_HIGH_STACK, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JB, &overflow_patch, &overflow_after);
    }

    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 2u, CEMIT_WIDE_REMAINDER_HIGH_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, CTOOL_X86_MN_CMP, 2u, 4u,
                                                       CEMIT_WIDE_DIVISOR_HIGH_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JA, &greater_patch, &greater_after);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JB, &high_less_patch, &high_less_after);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, CEMIT_WIDE_REMAINDER_LOW_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, CTOOL_X86_MN_CMP, 0u, 4u,
                                                       CEMIT_WIDE_DIVISOR_LOW_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JB, &low_less_patch, &low_less_after);
    }

    subtract_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, overflow_patch, overflow_after,
                                    subtract_target);
    }
    if (status == CTOOL_OK) {
        status =
            cemit_patch_branch(context->active_text, greater_patch, greater_after, subtract_target);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, CEMIT_WIDE_REMAINDER_LOW_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 2u, CEMIT_WIDE_REMAINDER_HIGH_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, CTOOL_X86_MN_SUB, 0u, 4u,
                                                       CEMIT_WIDE_DIVISOR_LOW_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, CTOOL_X86_MN_SBB, 2u, 4u,
                                                       CEMIT_WIDE_DIVISOR_HIGH_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_REMAINDER_LOW_STACK, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_REMAINDER_HIGH_STACK, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, CEMIT_WIDE_QUOTIENT_LOW_STACK);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_INC, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_stack(context, CEMIT_WIDE_QUOTIENT_LOW_STACK, 0u);
    }

    continue_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, high_less_patch, high_less_after,
                                    continue_target);
    }
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, low_less_patch, low_less_after,
                                    continue_target);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_DEC, CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JNE, &repeat_patch, &repeat_after);
    }
    if (status == CTOOL_OK) {
        status =
            cemit_patch_branch(context->active_text, repeat_patch, repeat_after, repeat_target);
    }

    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, result_low_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 2u, result_high_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 1u, result_sign_offset);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_SAR, 1u, 31u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_SUB, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_SBB, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_lea_stack(context, 4u, CEMIT_WIDE_DIVIDE_STACK_SIZE);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_push_wide_register_snapshot(context, temporary_offset, 0u, 2u);
    }
    return status;
}

ctool_status_t cemit_x86_push_wide_unary_snapshot(cemit_context_t *context,
                                                         ctool_u32 temporary_offset,
                                                         ctool_c_expression_operator_t operation) {
    ctool_status_t status;
    if (operation != CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE &&
        operation != CTOOL_C_EXPRESSION_OPERATOR_BITWISE_NOT) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 0u, 1u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 1u, 4u);
    }
    if (status == CTOOL_OK && operation == CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE) {
        status = cemit_x86_move_register_constant(context, 1u, 0u);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_NEG, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_ADC, CTOOL_X86_REG_GPR32, 2u,
                                             CTOOL_X86_REG_GPR32, 1u, 32u);
        }
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_NEG, CTOOL_X86_REG_GPR32, 2u, 32u);
        }
    } else if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_NOT, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_NOT, CTOOL_X86_REG_GPR32, 2u, 32u);
        }
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_push_wide_register_snapshot(context, temporary_offset, 0u, 2u);
    }
    return status;
}

ctool_status_t cemit_x86_push_wide_shift_snapshot(cemit_context_t *context,
                                                         ctool_u32 temporary_offset,
                                                         ctool_bool shift_left,
                                                         ctool_bool value_signed) {
    ctool_u32 done_patch = CTOOL_C_AST_NONE;
    ctool_u32 done_after = CTOOL_C_AST_NONE;
    ctool_u32 repeat_patch = CTOOL_C_AST_NONE;
    ctool_u32 repeat_after = CTOOL_C_AST_NONE;
    ctool_u32 repeat_target;
    ctool_u32 done_target;
    ctool_status_t status;
    if ((shift_left != CTOOL_FALSE && shift_left != CTOOL_TRUE) ||
        (value_signed != CTOOL_FALSE && value_signed != CTOOL_TRUE)) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_and_register_constant(context, 1u, 63u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 0u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 0u, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_TEST, CTOOL_X86_REG_GPR32, 1u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JE, &done_patch, &done_after);
    }
    repeat_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK && shift_left == CTOOL_TRUE) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_SHL, 0u, 1u);
        if (status == CTOOL_OK) {
            status = cemit_x86_shift_register(context, CTOOL_X86_MN_RCL, 2u, 1u);
        }
    } else if (status == CTOOL_OK) {
        status = cemit_x86_shift_register(
            context, value_signed == CTOOL_TRUE ? CTOOL_X86_MN_SAR : CTOOL_X86_MN_SHR, 2u, 1u);
        if (status == CTOOL_OK) {
            status = cemit_x86_shift_register(context, CTOOL_X86_MN_RCR, 0u, 1u);
        }
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_DEC, CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JNE, &repeat_patch, &repeat_after);
    }
    if (status == CTOOL_OK) {
        status =
            cemit_patch_branch(context->active_text, repeat_patch, repeat_after, repeat_target);
    }
    done_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, done_patch, done_after, done_target);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_push_wide_register_snapshot(context, temporary_offset, 0u, 2u);
    }
    return status;
}

ctool_status_t cemit_x86_pop_wide_result(cemit_context_t *context) {
    ctool_status_t status =
        cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 0u, 1u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 1u, 4u);
    }
    return status;
}
