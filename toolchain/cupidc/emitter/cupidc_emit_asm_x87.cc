/**
 * @file cupidc_emit_asm_x87.cc
 * @brief Emit supported inline x87 assembly sequences.
 *
 * Validates operand metadata and emits the x87 memory and register
 * sequences used by the kernel floating-point helpers.
 */

#include "cupidc_emit_internal.h"

ctool_bool cemit_assembly_uses_x87_sine_memory_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_string_equals_literal(assembly->template_text,
                                               "fldl %1\n\tfsin\n\tfstpl %0\n\t") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool
cemit_assembly_uses_x87_round_down_memory_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_string_equals_literal(assembly->template_text,
                                               "fldl %1\n\t"
                                               "fnstcw -2(%%esp)\n\t"
                                               "movw  -2(%%esp), %%ax\n\t"
                                               "movw  %%ax, -4(%%esp)\n\t"
                                               "andw  $0xF3FF, -4(%%esp)\n\t"
                                               "orw   $0x0400, -4(%%esp)\n\t"
                                               "fldcw -4(%%esp)\n\t"
                                               "frndint\n\t"
                                               "fldcw -2(%%esp)\n\t"
                                               "fstpl %0\n\t") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_assembly_uses_x87_pow_memory_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_x87_fraction_template_equal(assembly->template_text,
                                                     "fldl   %3\n\t"
                                                     "fldl   %1\n\t"
                                                     "fyl2x\n\t"
                                                     "fldl   %2\n\t"
                                                     "fmulp\n\t"
                                                     "fldl   %4\n\t"
                                                     "fmulp\n\t"
                                                     "fld    %%st(0)\n\t"
                                                     "frndint\n\t"
                                                     "fsubr  %%st, %%st(1)\n\t"
                                                     "fxch\n\t"
                                                     "f2xm1\n\t"
                                                     "fld1\n\t"
                                                     "faddp\n\t"
                                                     "fscale\n\t"
                                                     "fstp   %%st(1)\n\t"
                                                     "fstpl  %0\n\t") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_assembly_uses_x87_powf_memory_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_x87_fraction_template_equal(assembly->template_text,
                                                     "fldl   %3\n\t"
                                                     "flds   %1\n\t"
                                                     "fyl2x\n\t"
                                                     "flds   %2\n\t"
                                                     "fmulp\n\t"
                                                     "fldl   %4\n\t"
                                                     "fmulp\n\t"
                                                     "fld    %%st(0)\n\t"
                                                     "frndint\n\t"
                                                     "fsubr  %%st, %%st(1)\n\t"
                                                     "fxch\n\t"
                                                     "f2xm1\n\t"
                                                     "fld1\n\t"
                                                     "faddp\n\t"
                                                     "fscale\n\t"
                                                     "fstp   %%st(1)\n\t"
                                                     "fstps  %0\n\t") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool
cemit_x87_double_memory_operand_is_valid(const cemit_context_t *context,
                                         const ctool_c_assembly_operand_t *operand,
                                         const char *constraint, ctool_bool output) {
    const ctool_c_type_node_t *node;
    const ctool_c_type_layout_t *layout;
    ctool_u32 qualifiers;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->type >= context->unit->layout.type_count ||
        operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        context->unit->expressions == (const ctool_c_expression_t *)0 ||
        context->unit->expressions[operand->expression].type != operand->type ||
        cemit_string_equals_literal(operand->constraint, constraint) == CTOOL_FALSE ||
        cemit_underlying_type(context, operand->type, &qualifiers, &node) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[operand->type];
    return node->kind == CTOOL_C_TYPE_DOUBLE && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size == 8u &&
                   (qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u &&
                   (output == CTOOL_FALSE || (qualifiers & CTOOL_C_QUAL_CONST) == 0u)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_sqrtsd_register_metadata_is_valid(const cemit_context_t *context,
                                                          const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *output;
    const ctool_c_assembly_operand_t *input;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        cemit_assembly_uses_sqrtsd_register_path(assembly) == CTOOL_FALSE ||
        assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE || assembly->output_count != 1u ||
        assembly->input_count != 1u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        2u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    output = &context->unit->assembly_operands[assembly->first_operand];
    input = &context->unit->assembly_operands[assembly->first_operand + 1u];
    return cemit_x87_double_memory_operand_is_valid(context, output, "=x", CTOOL_TRUE) ==
                       CTOOL_TRUE &&
                   cemit_x87_double_memory_operand_is_valid(context, input, "x", CTOOL_FALSE) ==
                       CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_emit_sqrtsd_register_assembly(cemit_context_t *context,
                                                          const ctool_c_assembly_t *assembly,
                                                          ctool_u32 temporary_offset) {
    const ctool_c_assembly_operand_t *input;
    ctool_status_t status;
    if (temporary_offset != 0u ||
        cemit_sqrtsd_register_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    input = &context->unit->assembly_operands[assembly->first_operand + 1u];
    status = cemit_x86_load_floating_xmm_stack_value(context, input->type, 0u);
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_SQRTSD, CTOOL_X86_REG_XMM, 0u,
                                         CTOOL_X86_REG_XMM, 0u, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_sse_memory(context, CTOOL_X86_MN_MOVSD, CTOOL_FALSE, 0u, 0u, 0, 64u);
    }
    return status;
}

static ctool_bool cemit_x87_atan2_memory_metadata_is_valid(const cemit_context_t *context,
                                                           const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    ctool_u32 index;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        cemit_assembly_uses_x87_atan2_memory_path(assembly) == CTOOL_FALSE ||
        assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 2u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        3u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < 3u; index++) {
        operand = &context->unit->assembly_operands[assembly->first_operand + index];
        if (cemit_x87_double_memory_operand_is_valid(context, operand, index == 0u ? "=m" : "m",
                                                     index == 0u ? CTOOL_TRUE : CTOOL_FALSE) ==
            CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

ctool_status_t cemit_emit_x87_atan2_memory_assembly(cemit_context_t *context,
                                                           const ctool_c_assembly_t *assembly,
                                                           ctool_u32 temporary_offset) {
    ctool_status_t status;
    if (temporary_offset != 0u ||
        cemit_x87_atan2_memory_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    status = cemit_x86_load_stack(context, 0u, 4u);
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FPATAN);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FSTP, 0u, 0, 64u);
    }
    return status;
}

static ctool_bool cemit_x87_exp_memory_metadata_is_valid(const cemit_context_t *context,
                                                         const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    ctool_u32 index;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        cemit_assembly_uses_x87_exp_memory_path(assembly) == CTOOL_FALSE ||
        assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 2u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        3u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < 3u; index++) {
        operand = &context->unit->assembly_operands[assembly->first_operand + index];
        if (cemit_x87_double_memory_operand_is_valid(context, operand, index == 0u ? "=m" : "m",
                                                     index == 0u ? CTOOL_TRUE : CTOOL_FALSE) ==
            CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

ctool_status_t cemit_emit_x87_exp_memory_assembly(cemit_context_t *context,
                                                         const ctool_c_assembly_t *assembly,
                                                         ctool_u32 temporary_offset) {
    ctool_status_t status;
    if (temporary_offset != 0u ||
        cemit_x87_exp_memory_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    status = cemit_x86_load_stack(context, 0u, 4u);
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FMULP, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FLD, CTOOL_X86_REG_X87, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FRNDINT);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(
            context,
            cemit_x87_fraction_template_is_corrected(assembly->template_text) == CTOOL_TRUE
                ? CTOOL_X86_MN_FSUB
                : CTOOL_X86_MN_FSUBR,
            CTOOL_X86_REG_X87, 1u, CTOOL_X86_REG_X87, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FXCH, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_F2XM1);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FLD1);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FADDP, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FSCALE);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FSTP, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FSTP, 0u, 0, 64u);
    }
    return status;
}

static ctool_bool cemit_x87_sine_memory_metadata_is_valid(const cemit_context_t *context,
                                                          const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *output;
    const ctool_c_assembly_operand_t *input;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        cemit_assembly_uses_x87_sine_memory_path(assembly) == CTOOL_FALSE ||
        assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE || assembly->output_count != 1u ||
        assembly->input_count != 1u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        2u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    output = &context->unit->assembly_operands[assembly->first_operand];
    input = &context->unit->assembly_operands[assembly->first_operand + 1u];
    return cemit_x87_double_memory_operand_is_valid(context, output, "=m", CTOOL_TRUE) ==
                       CTOOL_TRUE &&
                   cemit_x87_double_memory_operand_is_valid(context, input, "m", CTOOL_FALSE) ==
                       CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_emit_x87_sine_memory_assembly(cemit_context_t *context,
                                                          const ctool_c_assembly_t *assembly,
                                                          ctool_u32 temporary_offset) {
    ctool_status_t status;
    if (temporary_offset != 0u ||
        cemit_x87_sine_memory_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FSIN);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FSTP, 0u, 0, 64u);
    }
    return status;
}

static ctool_bool
cemit_x87_round_down_memory_metadata_is_valid(const cemit_context_t *context,
                                              const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *output;
    const ctool_c_assembly_operand_t *input;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        cemit_assembly_uses_x87_round_down_memory_path(assembly) == CTOOL_FALSE ||
        assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER |
                            CTOOL_C_ASSEMBLY_AX_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 1u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        2u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    output = &context->unit->assembly_operands[assembly->first_operand];
    input = &context->unit->assembly_operands[assembly->first_operand + 1u];
    return cemit_x87_double_memory_operand_is_valid(context, output, "=m", CTOOL_TRUE) ==
                       CTOOL_TRUE &&
                   cemit_x87_double_memory_operand_is_valid(context, input, "m", CTOOL_FALSE) ==
                       CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_emit_x87_round_down_memory_assembly(cemit_context_t *context,
                                                                const ctool_c_assembly_t *assembly,
                                                                ctool_u32 temporary_offset) {
    ctool_status_t status;
    if (temporary_offset != 0u ||
        cemit_x87_round_down_memory_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FNSTCW, 4u, -2);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_word_stack_ax(context, CTOOL_TRUE, -2);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_word_stack_ax(context, CTOOL_FALSE, -4);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_word_stack_immediate(context, CTOOL_X86_MN_AND, -4, 0xf3ffu);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_word_stack_immediate(context, CTOOL_X86_MN_OR, -4, 0x0400u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FLDCW, 4u, -4);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FRNDINT);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FLDCW, 4u, -2);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FSTP, 0u, 0, 64u);
    }
    return status;
}

static ctool_bool cemit_x87_pow_memory_metadata_is_valid(const cemit_context_t *context,
                                                         const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    ctool_u32 index;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        cemit_assembly_uses_x87_pow_memory_path(assembly) == CTOOL_FALSE ||
        assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 4u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        5u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < 5u; index++) {
        operand = &context->unit->assembly_operands[assembly->first_operand + index];
        if (cemit_x87_double_memory_operand_is_valid(context, operand, index == 0u ? "=m" : "m",
                                                     index == 0u ? CTOOL_TRUE : CTOOL_FALSE) ==
            CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_bool cemit_x87_powf_memory_metadata_is_valid(const cemit_context_t *context,
                                                          const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    ctool_u32 index;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        cemit_assembly_uses_x87_powf_memory_path(assembly) == CTOOL_FALSE ||
        assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 4u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        5u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < 5u; index++) {
        operand = &context->unit->assembly_operands[assembly->first_operand + index];
        if ((index <= 2u
                 ? cemit_movss_memory_operand_is_valid(context, operand, index == 0u ? "=m" : "m",
                                                       index == 0u ? CTOOL_TRUE : CTOOL_FALSE)
                 : cemit_x87_double_memory_operand_is_valid(context, operand, "m", CTOOL_FALSE)) ==
            CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_status_t cemit_emit_x87_pow_sequence(cemit_context_t *context,
                                                  ctool_u16 value_width_bits,
                                                  ctool_u16 output_width_bits,
                                                  ctool_x86_mnemonic_t fraction_subtract) {
    ctool_status_t status;
    if ((value_width_bits != 32u && value_width_bits != 64u) ||
        (output_width_bits != 32u && output_width_bits != 64u) ||
        (fraction_subtract != CTOOL_X86_MN_FSUB && fraction_subtract != CTOOL_X86_MN_FSUBR)) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_load_stack(context, 0u, 4u);
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, 12u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0, value_width_bits);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FYL2X);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0, value_width_bits);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FMULP, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 0u, 0, 64u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FMULP, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FLD, CTOOL_X86_REG_X87, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FRNDINT);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, fraction_subtract, CTOOL_X86_REG_X87, 1u,
                                         CTOOL_X86_REG_X87, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FXCH, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_F2XM1);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FLD1);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FADDP, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FSCALE);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FSTP, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 0u, 16u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FSTP, 0u, 0, output_width_bits);
    }
    return status == CTOOL_OK ? cemit_x86_add_register_constant(context, 4u, 20u) : status;
}

ctool_status_t cemit_emit_x87_pow_memory_assembly(cemit_context_t *context,
                                                         const ctool_c_assembly_t *assembly,
                                                         ctool_u32 temporary_offset) {
    if (temporary_offset != 0u ||
        cemit_x87_pow_memory_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    return cemit_emit_x87_pow_sequence(
        context, 64u, 64u,
        cemit_x87_fraction_template_is_corrected(assembly->template_text) == CTOOL_TRUE
            ? CTOOL_X86_MN_FSUB
            : CTOOL_X86_MN_FSUBR);
}

ctool_status_t cemit_emit_x87_powf_memory_assembly(cemit_context_t *context,
                                                          const ctool_c_assembly_t *assembly,
                                                          ctool_u32 temporary_offset) {
    if (temporary_offset != 0u ||
        cemit_x87_powf_memory_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    return cemit_emit_x87_pow_sequence(
        context, 32u, 32u,
        cemit_x87_fraction_template_is_corrected(assembly->template_text) == CTOOL_TRUE
            ? CTOOL_X86_MN_FSUB
            : CTOOL_X86_MN_FSUBR);
}
