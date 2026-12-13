/**
 * @file cupidc_frontend_assembly_operands.cc
 * @brief Read CupidC inline assembly templates and operands.
 *
 * Parses templates, constraints, operand bindings, and clobbers
 * before checking the assembly shape.
 */

#include "cupidc_frontend_internal.h"

ctool_bool cfront_body_starts_gnu_assembly(const cfront_context_t *context) {
    return (context->request->gnu_extensions == CTOOL_TRUE &&
            cfront_peek_is(context, "asm") == CTOOL_TRUE) ||
                   cfront_peek_is(context, "__asm") == CTOOL_TRUE ||
                   cfront_peek_is(context, "__asm__") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cfront_body_assembly_volatile(const cfront_context_t *context) {
    return cfront_peek_is(context, "volatile") == CTOOL_TRUE ||
                   cfront_peek_is(context, "__volatile") == CTOOL_TRUE ||
                   cfront_peek_is(context, "__volatile__") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cfront_decode_assembly_string(cfront_context_t *context,
                                                    const ctool_c_pp_token_t *token,
                                                    const char *missing_message,
                                                    ctool_string_t *text_out) {
    ctool_bytes_t decoded = {0};
    ctool_u32 index;
    ctool_status_t status;
    if (cfront_ordinary_narrow_string_token(cfront_peek(context)) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   cfront_peek(context), missing_message);
    }
    status = cfront_decode_body_string(context, &decoded);
    if (status != CTOOL_OK) {
        return status;
    }
    if (decoded.size == 0u || decoded.data == (const ctool_u8 *)0) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "decoded assembly string is unavailable");
    }
    for (index = 0u; index + 1u < decoded.size; index++) {
        if (decoded.data[index] == 0u) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                       token,
                                       "GNU inline assembly strings cannot contain a null byte");
        }
    }
    text_out->data = (const char *)decoded.data;
    text_out->size = decoded.size - 1u;
    return CTOOL_OK;
}

cfront_kernel_simd_kind_t cfront_kernel_simd_template_kind(ctool_string_t template_text) {
    if (cfront_string_literal(template_text, "movdqu   (%1), %%xmm0\n\t"
                                             "movdqu 16(%1), %%xmm1\n\t"
                                             "movdqu 32(%1), %%xmm2\n\t"
                                             "movdqu 48(%1), %%xmm3\n\t"
                                             "movntdq %%xmm0,   (%0)\n\t"
                                             "movntdq %%xmm1, 16(%0)\n\t"
                                             "movntdq %%xmm2, 32(%0)\n\t"
                                             "movntdq %%xmm3, 48(%0)\n\t") == CTOOL_TRUE) {
        return CFRONT_KERNEL_SIMD_COPY_64;
    }
    if (cfront_string_literal(template_text, "movdqu (%1), %%xmm0\n\t"
                                             "movntdq %%xmm0, (%0)\n\t") == CTOOL_TRUE) {
        return CFRONT_KERNEL_SIMD_COPY_16;
    }
    if (cfront_string_literal(template_text, "movd %0, %%xmm0\n\t"
                                             "pshufd $0x00, %%xmm0, %%xmm0\n\t") == CTOOL_TRUE) {
        return CFRONT_KERNEL_SIMD_BROADCAST;
    }
    if (cfront_string_literal(template_text, "movntdq %%xmm0, (%0)\n\t") == CTOOL_TRUE) {
        return CFRONT_KERNEL_SIMD_STORE_16;
    }
    if (cfront_string_literal(template_text, "movd %2, %%xmm5\n\t"
                                             "movd %3, %%xmm6\n\t"
                                             "movd %4, %%xmm7\n\t"
                                             "punpcklwd %%xmm5, %%xmm5\n\t"
                                             "punpcklwd %%xmm6, %%xmm6\n\t"
                                             "punpcklwd %%xmm7, %%xmm7\n\t"
                                             "pshufd $0x00, %%xmm5, %%xmm5\n\t"
                                             "pshufd $0x00, %%xmm6, %%xmm6\n\t"
                                             "pshufd $0x00, %%xmm7, %%xmm7\n\t"
                                             "pxor %%xmm4, %%xmm4\n\t"
                                             "movdqu (%1), %%xmm0\n\t"
                                             "movdqu (%0), %%xmm1\n\t"
                                             "movdqa %%xmm0, %%xmm2\n\t"
                                             "punpcklbw %%xmm4, %%xmm2\n\t"
                                             "movdqa %%xmm1, %%xmm3\n\t"
                                             "punpcklbw %%xmm4, %%xmm3\n\t"
                                             "pmullw %%xmm5, %%xmm2\n\t"
                                             "pmullw %%xmm6, %%xmm3\n\t"
                                             "paddw %%xmm3, %%xmm2\n\t"
                                             "paddw %%xmm7, %%xmm2\n\t"
                                             "psrlw $8, %%xmm2\n\t"
                                             "punpckhbw %%xmm4, %%xmm0\n\t"
                                             "punpckhbw %%xmm4, %%xmm1\n\t"
                                             "pmullw %%xmm5, %%xmm0\n\t"
                                             "pmullw %%xmm6, %%xmm1\n\t"
                                             "paddw %%xmm1, %%xmm0\n\t"
                                             "paddw %%xmm7, %%xmm0\n\t"
                                             "psrlw $8, %%xmm0\n\t"
                                             "packuswb %%xmm0, %%xmm2\n\t"
                                             "movdqu %%xmm2, (%0)\n\t") == CTOOL_TRUE) {
        return CFRONT_KERNEL_SIMD_BLEND_16;
    }
    return cfront_string_literal(template_text, "movdqu (%1), %%xmm0\n\t"
                                                "movdqu (%0), %%xmm1\n\t"
                                                "paddusb %%xmm0, %%xmm1\n\t"
                                                "movdqu %%xmm1, (%0)\n\t") == CTOOL_TRUE
               ? CFRONT_KERNEL_SIMD_ADD_16
               : CFRONT_KERNEL_SIMD_NONE;
}

ctool_u32 cfront_xmm_clobber_flag(ctool_string_t name) {
    if (cfront_string_literal(name, "xmm0") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_XMM0_CLOBBER;
    }
    if (cfront_string_literal(name, "xmm1") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_XMM1_CLOBBER;
    }
    if (cfront_string_literal(name, "xmm2") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_XMM2_CLOBBER;
    }
    if (cfront_string_literal(name, "xmm3") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_XMM3_CLOBBER;
    }
    if (cfront_string_literal(name, "xmm4") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_XMM4_CLOBBER;
    }
    if (cfront_string_literal(name, "xmm5") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_XMM5_CLOBBER;
    }
    if (cfront_string_literal(name, "xmm6") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_XMM6_CLOBBER;
    }
    return cfront_string_literal(name, "xmm7") == CTOOL_TRUE ? CTOOL_C_ASSEMBLY_XMM7_CLOBBER : 0u;
}

const char *cfront_xmm_duplicate_message(ctool_u32 flag) {
    if (flag == CTOOL_C_ASSEMBLY_XMM0_CLOBBER) {
        return "GNU inline assembly xmm0 clobber is listed twice";
    }
    if (flag == CTOOL_C_ASSEMBLY_XMM1_CLOBBER) {
        return "GNU inline assembly xmm1 clobber is listed twice";
    }
    if (flag == CTOOL_C_ASSEMBLY_XMM2_CLOBBER) {
        return "GNU inline assembly xmm2 clobber is listed twice";
    }
    if (flag == CTOOL_C_ASSEMBLY_XMM3_CLOBBER) {
        return "GNU inline assembly xmm3 clobber is listed twice";
    }
    if (flag == CTOOL_C_ASSEMBLY_XMM4_CLOBBER) {
        return "GNU inline assembly xmm4 clobber is listed twice";
    }
    if (flag == CTOOL_C_ASSEMBLY_XMM5_CLOBBER) {
        return "GNU inline assembly xmm5 clobber is listed twice";
    }
    if (flag == CTOOL_C_ASSEMBLY_XMM6_CLOBBER) {
        return "GNU inline assembly xmm6 clobber is listed twice";
    }
    return "GNU inline assembly xmm7 clobber is listed twice";
}

cfront_movss_memory_kind_t cfront_movss_memory_template_kind(ctool_string_t template_text) {
    if (cfront_string_literal(template_text, "movss %1, %%xmm0\n\tmovss %%xmm0, %0\n\t") ==
        CTOOL_TRUE) {
        return CFRONT_MOVSS_MEMORY_ROUND_TRIP;
    }
    if (cfront_string_literal(template_text, "movss %0, %%xmm0") == CTOOL_TRUE) {
        return CFRONT_MOVSS_MEMORY_LOAD;
    }
    return cfront_string_literal(template_text, "movss %%xmm0, %0") == CTOOL_TRUE
               ? CFRONT_MOVSS_MEMORY_STORE
               : CFRONT_MOVSS_MEMORY_NONE;
}

ctool_bool cfront_sqrtsd_register_template(ctool_string_t template_text) {
    return cfront_string_literal(template_text, "sqrtsd %1, %0");
}

ctool_bool cfront_x87_atan2_memory_template(ctool_string_t template_text) {
    return cfront_string_literal(template_text, "fldl  %1\n\t"
                                                "fldl  %2\n\t"
                                                "fpatan\n\t"
                                                "fstpl %0\n\t") == CTOOL_TRUE ||
                   cfront_string_literal(template_text, "fldl  %[y]\n\t"
                                                        "fldl  %[x]\n\t"
                                                        "fpatan\n\t"
                                                        "fstpl %[out]\n\t") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cfront_x87_exp_memory_template(ctool_string_t template_text) {
    return cfront_x87_fraction_template_equal(template_text, "fldl   %1\n\t"
                                                             "fldl   %2\n\t"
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
                                                             "fstpl  %0\n\t") == CTOOL_TRUE ||
                   cfront_x87_fraction_template_equal(template_text,
                                                      "fldl   %[x]\n\t"
                                                      "fldl   %[log2e]\n\t"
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
                                                      "fstpl  %[out]\n\t") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cfront_x87_sine_memory_template(ctool_string_t template_text) {
    return cfront_string_literal(template_text, "fldl %1\n\tfsin\n\tfstpl %0\n\t");
}

ctool_bool cfront_flags_restore_assembly_template(ctool_string_t template_text) {
    return cfront_string_literal(template_text, "pushl %0\n\tpopfl\n\t");
}

ctool_bool cfront_x87_round_down_memory_template(ctool_string_t template_text) {
    return cfront_string_literal(template_text, "fldl %1\n\t"
                                                "fnstcw -2(%%esp)\n\t"
                                                "movw  -2(%%esp), %%ax\n\t"
                                                "movw  %%ax, -4(%%esp)\n\t"
                                                "andw  $0xF3FF, -4(%%esp)\n\t"
                                                "orw   $0x0400, -4(%%esp)\n\t"
                                                "fldcw -4(%%esp)\n\t"
                                                "frndint\n\t"
                                                "fldcw -2(%%esp)\n\t"
                                                "fstpl %0\n\t");
}

ctool_bool cfront_x87_pow_memory_template(ctool_string_t template_text) {
    return cfront_x87_fraction_template_equal(template_text, "fldl   %3\n\t"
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
                                                             "fstpl  %0\n\t") == CTOOL_TRUE ||
                   cfront_x87_fraction_template_equal(template_text,
                                                      "fldl   %[ln2]\n\t"
                                                      "fldl   %[x]\n\t"
                                                      "fyl2x\n\t"
                                                      "fldl   %[y]\n\t"
                                                      "fmulp\n\t"
                                                      "fldl   %[log2e]\n\t"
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
                                                      "fstpl  %[out]\n\t") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cfront_x87_powf_memory_template(ctool_string_t template_text) {
    return cfront_x87_fraction_template_equal(template_text, "fldl   %3\n\t"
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
                                                             "fstps  %0\n\t") == CTOOL_TRUE ||
                   cfront_x87_fraction_template_equal(template_text,
                                                      "fldl   %[ln2]\n\t"
                                                      "flds   %[x]\n\t"
                                                      "fyl2x\n\t"
                                                      "flds   %[y]\n\t"
                                                      "fmulp\n\t"
                                                      "fldl   %[log2e]\n\t"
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
                                                      "fstps  %[out]\n\t") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

cfront_descriptor_table_assembly_kind_t
cfront_descriptor_table_assembly_kind(ctool_string_t template_text) {
    if (cfront_string_literal(template_text, "lgdt %0\n"
                                             "mov $0x10, %%ax\n"
                                             "mov %%ax, %%ds\n"
                                             "mov %%ax, %%es\n"
                                             "mov %%ax, %%ss\n") == CTOOL_TRUE) {
        return CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA;
    }
    if (cfront_string_literal(template_text, "pushl $0x08\n"
                                             "pushl $1f\n"
                                             "lretl\n"
                                             "1:\n") == CTOOL_TRUE) {
        return CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_RELOAD_CODE;
    }
    if (cfront_string_literal(template_text, "lgdt %0\n"
                                             "mov $0x10, %%ax\n"
                                             "mov %%ax, %%ds\n"
                                             "mov %%ax, %%es\n"
                                             "mov %%ax, %%ss\n"
                                             "ljmp $0x08, $1f\n"
                                             "1:\n") == CTOOL_TRUE) {
        return CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL;
    }
    return cfront_string_literal(template_text, "mov %0, %%gs") == CTOOL_TRUE
               ? CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS
               : CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_NONE;
}

static ctool_bool
cfront_descriptor_table_assembly_uses_gdtr(cfront_descriptor_table_assembly_kind_t kind) {
    return kind == CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA ||
                   kind == CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cfront_x87_double_memory_template(ctool_string_t template_text) {
    return cfront_x87_sine_memory_template(template_text) == CTOOL_TRUE ||
                   cfront_x87_round_down_memory_template(template_text) == CTOOL_TRUE ||
                   cfront_x87_pow_memory_template(template_text) == CTOOL_TRUE ||
                   cfront_x87_atan2_memory_template(template_text) == CTOOL_TRUE ||
                   cfront_x87_exp_memory_template(template_text) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cfront_x87_memory_template(ctool_string_t template_text) {
    return cfront_x87_double_memory_template(template_text) == CTOOL_TRUE ||
                   cfront_x87_powf_memory_template(template_text) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_u32 cfront_fixed_assembly_output_register(ctool_string_t constraint) {
    if (cfront_string_literal(constraint, "=a") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_FIXED_A;
    }
    if (cfront_string_literal(constraint, "=b") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_FIXED_B;
    }
    if (cfront_string_literal(constraint, "=c") == CTOOL_TRUE ||
        cfront_string_literal(constraint, "+c") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_FIXED_C;
    }
    if (cfront_string_literal(constraint, "=d") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_FIXED_D;
    }
    if (cfront_string_literal(constraint, "+S") == CTOOL_TRUE) {
        return CTOOL_C_ASSEMBLY_FIXED_SI;
    }
    return cfront_string_literal(constraint, "+D") == CTOOL_TRUE ? CTOOL_C_ASSEMBLY_FIXED_DI : 0u;
}

static ctool_status_t cfront_validate_assembly_output(cfront_context_t *context,
                                                      const ctool_c_pp_token_t *constraint_token,
                                                      ctool_string_t template_text,
                                                      ctool_string_t constraint,
                                                      cfront_expression_value_t *value,
                                                      ctool_u32 *fixed_registers_io) {
    cfront_integer_type_t integer;
    ctool_c_type_node_t node;
    ctool_c_type_node_t referent;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_bool is_floating = CTOOL_FALSE;
    ctool_bool is_pointer = CTOOL_FALSE;
    ctool_bool is_supported_pointer = CTOOL_FALSE;
    ctool_bool modifiable = CTOOL_FALSE;
    ctool_bool memory_output = CTOOL_FALSE;
    ctool_bool sqrtsd_register = cfront_sqrtsd_register_template(template_text);
    ctool_bool x87_atan2_memory = cfront_x87_atan2_memory_template(template_text);
    ctool_bool x87_exp_memory = cfront_x87_exp_memory_template(template_text);
    cfront_movss_memory_kind_t movss_kind = cfront_movss_memory_template_kind(template_text);
    ctool_bool x87_sine_memory = cfront_x87_sine_memory_template(template_text);
    ctool_bool x87_round_down_memory = cfront_x87_round_down_memory_template(template_text);
    ctool_bool x87_pow_memory = cfront_x87_pow_memory_template(template_text);
    ctool_bool x87_powf_memory = cfront_x87_powf_memory_template(template_text);
    ctool_bool x87_double_memory = cfront_x87_double_memory_template(template_text);
    ctool_bool pointer_only = CTOOL_FALSE;
    ctool_u32 expected_width = 32u;
    ctool_bool any_integer_width = CTOOL_FALSE;
    ctool_u32 fixed_register;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 referent_base = 0u;
    ctool_u32 referent_qualifiers = 0u;
    ctool_status_t status;
    if (sqrtsd_register == CTOOL_TRUE && cfront_string_literal(constraint, "=x") == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token,
                                   "GNU SQRTSD assembly output requires the =x constraint");
    }
    if (x87_atan2_memory == CTOOL_TRUE && cfront_string_literal(constraint, "=m") == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token,
                                   "GNU x87 atan2 assembly output requires the =m constraint");
    }
    if (x87_exp_memory == CTOOL_TRUE && cfront_string_literal(constraint, "=m") == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token,
                                   "GNU x87 exp assembly output requires the =m constraint");
    }
    fixed_register = cfront_fixed_assembly_output_register(constraint);
    if (fixed_register != 0u) {
        if (cfront_string_literal(constraint, "=a") == CTOOL_TRUE) {
            any_integer_width = CTOOL_TRUE;
        } else if (cfront_string_literal(constraint, "+S") == CTOOL_TRUE ||
                   cfront_string_literal(constraint, "+D") == CTOOL_TRUE) {
            pointer_only = CTOOL_TRUE;
        }
    } else if (sqrtsd_register == CTOOL_TRUE) {
    } else if (cfront_string_literal(constraint, "=r") == CTOOL_TRUE) {
    } else if (cfront_string_literal(constraint, "=m") == CTOOL_TRUE) {
        memory_output = CTOOL_TRUE;
    } else if (cfront_string_literal(constraint, "=qm") == CTOOL_TRUE) {
        expected_width = 8u;
    } else {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token,
                                   "GNU inline assembly output constraint is outside this slice");
    }
    if (fixed_register != 0u && (*fixed_registers_io & fixed_register) != 0u) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            "GNU inline assembly cannot use one fixed output register twice");
    }
    status = cfront_underlying_type(context, value->type, &base, &qualifiers, &node);
    if (status == CTOOL_OK) {
        is_pointer = node.kind == CTOOL_C_TYPE_POINTER ? CTOOL_TRUE : CTOOL_FALSE;
        if (is_pointer == CTOOL_TRUE) {
            status = cfront_underlying_type(context, node.referenced_type, &referent_base,
                                            &referent_qualifiers, &referent);
            if (status == CTOOL_OK && referent.kind != CTOOL_C_TYPE_FUNCTION) {
                is_supported_pointer = CTOOL_TRUE;
            }
        }
    }
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, value->type, &integer, &is_integer);
    }
    if (status == CTOOL_OK) {
        status = cfront_floating_type(context, value->type, &is_floating);
    }
    if (status == CTOOL_OK) {
        status = cfront_type_is_modifiable_object(context, value->type, &modifiable);
    }
    (void)base;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    qualifiers |= node.qualifiers;
    if ((qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            sqrtsd_register == CTOOL_TRUE
                ? "GNU SQRTSD assembly =x output requires a modifiable "
                  "non-atomic double lvalue"
                : "atomic GNU inline assembly outputs are outside this slice");
    }
    if ((memory_output == CTOOL_TRUE || sqrtsd_register == CTOOL_TRUE) &&
        value->address_forbidden == CTOOL_TRUE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            sqrtsd_register == CTOOL_TRUE
                ? "GNU SQRTSD assembly =x output requires a modifiable "
                  "non-atomic double lvalue"
                : "GNU inline assembly =m output cannot name a register object");
    }
    if (value->is_lvalue == CTOOL_FALSE || value->is_bit_field == CTOOL_TRUE ||
        modifiable == CTOOL_FALSE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            sqrtsd_register == CTOOL_TRUE ? "GNU SQRTSD assembly =x output requires a modifiable "
                                            "non-atomic double lvalue"
            : memory_output == CTOOL_TRUE &&
                    (x87_double_memory == CTOOL_TRUE || x87_powf_memory == CTOOL_TRUE)
                ? x87_sine_memory == CTOOL_TRUE
                      ? "GNU x87 sine assembly =m output requires a modifiable "
                        "non-atomic double lvalue"
                  : x87_pow_memory == CTOOL_TRUE
                      ? "GNU x87 pow assembly =m output requires a modifiable "
                        "non-atomic double lvalue"
                  : x87_powf_memory == CTOOL_TRUE
                      ? "GNU x87 powf assembly =m output requires a modifiable "
                        "non-atomic float lvalue"
                  : x87_atan2_memory == CTOOL_TRUE
                      ? "GNU x87 atan2 assembly =m output requires a modifiable "
                        "non-atomic double lvalue"
                  : x87_exp_memory == CTOOL_TRUE
                      ? "GNU x87 exp assembly =m output requires a modifiable "
                        "non-atomic double lvalue"
                      : "GNU x87 round-down assembly =m output requires a "
                        "modifiable non-atomic double lvalue"
            : memory_output == CTOOL_TRUE && (movss_kind == CFRONT_MOVSS_MEMORY_ROUND_TRIP ||
                                              movss_kind == CFRONT_MOVSS_MEMORY_STORE)
                ? "GNU MOVSS assembly =m output requires a modifiable "
                  "non-atomic float lvalue"
            : is_pointer == CTOOL_TRUE ? "GNU inline assembly pointer output requires a modifiable "
                                         "pointer lvalue"
                                       : "GNU inline assembly output requires a modifiable integer "
                                         "lvalue");
    }
    if (sqrtsd_register == CTOOL_TRUE) {
        return is_floating == CTOOL_TRUE && node.kind == CTOOL_C_TYPE_DOUBLE
                   ? CTOOL_OK
                   : cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                         constraint_token,
                                         "GNU SQRTSD assembly =x output requires a modifiable "
                                         "non-atomic double lvalue");
    }
    if (is_pointer == CTOOL_TRUE) {
        if (is_supported_pointer == CTOOL_FALSE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
                "GNU inline assembly function-pointer outputs are outside this "
                "slice");
        }
        if (cfront_string_literal(constraint, "=r") == CTOOL_FALSE &&
            cfront_string_literal(constraint, "+S") == CTOOL_FALSE &&
            cfront_string_literal(constraint, "+D") == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                       constraint_token,
                                       "GNU inline assembly pointer output requires =r, +S, or +D");
        }
        *fixed_registers_io |= fixed_register;
        return CTOOL_OK;
    }
    if (memory_output == CTOOL_TRUE && is_floating == CTOOL_TRUE) {
        if (x87_double_memory == CTOOL_TRUE && node.kind != CTOOL_C_TYPE_DOUBLE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
                x87_sine_memory == CTOOL_TRUE
                    ? "GNU x87 sine assembly =m output requires a modifiable "
                      "non-atomic double lvalue"
                : x87_pow_memory == CTOOL_TRUE
                    ? "GNU x87 pow assembly =m output requires a modifiable "
                      "non-atomic double lvalue"
                : x87_atan2_memory == CTOOL_TRUE
                    ? "GNU x87 atan2 assembly =m output requires a modifiable "
                      "non-atomic double lvalue"
                : x87_exp_memory == CTOOL_TRUE
                    ? "GNU x87 exp assembly =m output requires a modifiable "
                      "non-atomic double lvalue"
                    : "GNU x87 round-down assembly =m output requires a "
                      "modifiable non-atomic double lvalue");
        }
        if (x87_powf_memory == CTOOL_TRUE && node.kind != CTOOL_C_TYPE_FLOAT) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                       constraint_token,
                                       "GNU x87 powf assembly =m output requires a modifiable "
                                       "non-atomic float lvalue");
        }
        if ((movss_kind == CFRONT_MOVSS_MEMORY_ROUND_TRIP ||
             movss_kind == CFRONT_MOVSS_MEMORY_STORE) &&
            node.kind != CTOOL_C_TYPE_FLOAT) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
                "GNU MOVSS assembly =m output requires a modifiable non-atomic "
                "float lvalue");
        }
        return CTOOL_OK;
    }
    if (memory_output == CTOOL_TRUE &&
        (x87_double_memory == CTOOL_TRUE || x87_powf_memory == CTOOL_TRUE)) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            x87_powf_memory == CTOOL_TRUE ? "GNU x87 powf assembly =m output requires a modifiable "
                                            "non-atomic float lvalue"
            : x87_pow_memory == CTOOL_TRUE ? "GNU x87 pow assembly =m output requires a modifiable "
                                             "non-atomic double lvalue"
            : x87_atan2_memory == CTOOL_TRUE
                ? "GNU x87 atan2 assembly =m output requires a modifiable "
                  "non-atomic double lvalue"
            : x87_exp_memory == CTOOL_TRUE ? "GNU x87 exp assembly =m output requires a modifiable "
                                             "non-atomic double lvalue"
            : x87_round_down_memory == CTOOL_TRUE
                ? "GNU x87 round-down assembly =m output requires a modifiable "
                  "non-atomic double lvalue"
                : "GNU x87 sine assembly =m output requires a modifiable "
                  "non-atomic double lvalue");
    }
    if (memory_output == CTOOL_TRUE &&
        (movss_kind == CFRONT_MOVSS_MEMORY_ROUND_TRIP || movss_kind == CFRONT_MOVSS_MEMORY_STORE)) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token,
                                   "GNU MOVSS assembly =m output requires a modifiable non-atomic "
                                   "float lvalue");
    }
    if (is_integer == CTOOL_FALSE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            "GNU inline assembly output requires a modifiable integer lvalue");
    }
    if (pointer_only == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token,
                                   "GNU inline assembly +S and +D outputs require a pointer");
    }
    if ((memory_output == CTOOL_TRUE && integer.width != 16u && integer.width != 32u) ||
        (any_integer_width == CTOOL_TRUE && integer.width != 8u && integer.width != 16u &&
         integer.width != 32u) ||
        (memory_output == CTOOL_FALSE && any_integer_width == CTOOL_FALSE &&
         integer.width != expected_width)) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            memory_output == CTOOL_TRUE ? "GNU inline assembly =m output requires a 16- or 32-bit "
                                          "integer"
            : expected_width == 8u      ? "GNU inline assembly =qm output requires an 8-bit integer"
            : any_integer_width == CTOOL_TRUE
                ? "GNU inline assembly fixed-register output requires "
                  "an 8-, 16-, or 32-bit integer"
                : "GNU inline assembly output requires a 32-bit integer");
    }
    *fixed_registers_io |= fixed_register;
    return CTOOL_OK;
}

static ctool_status_t
cfront_parse_assembly_operand_expression(cfront_context_t *context,
                                         cfront_expression_value_t *value_out) {
    ctool_status_t status = cfront_expected(context, "(");
    cfront_zero(value_out, (ctool_u32)sizeof(*value_out));
    value_out->expression = CTOOL_C_AST_NONE;
    if (status == CTOOL_OK) {
        status = cfront_parse_body_expression(context, value_out);
    }
    if (status == CTOOL_OK && cfront_peek_is(context, ")") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                     cfront_peek(context),
                                     "GNU inline assembly operand requires a closing parenthesis");
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ")");
    }
    return status;
}

static ctool_status_t
cfront_parse_assembly_operand_name(cfront_context_t *context, ctool_u32 *position_io,
                                   ctool_string_t *name_out,
                                   const ctool_c_pp_token_t **label_token_out) {
    const ctool_c_pp_token_t *token = cfront_token(context, *position_io);
    const ctool_c_pp_token_t *name;
    name_out->data = (const char *)0;
    name_out->size = 0u;
    if (label_token_out != (const ctool_c_pp_token_t **)0) {
        *label_token_out = token;
    }
    if (token == (const ctool_c_pp_token_t *)0 || cfront_token_is(token, "[") == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    (*position_io)++;
    name = cfront_token(context, *position_io);
    if (label_token_out != (const ctool_c_pp_token_t **)0) {
        *label_token_out = name;
    }
    if (name == (const ctool_c_pp_token_t *)0 || name->kind != CTOOL_C_PP_TOKEN_IDENTIFIER) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, name,
                                   "GNU inline assembly operand label requires a C identifier");
    }
    *name_out = name->spelling;
    (*position_io)++;
    token = cfront_token(context, *position_io);
    if (token == (const ctool_c_pp_token_t *)0 || cfront_token_is(token, "]") == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, token,
                                   "GNU inline assembly operand label requires a closing bracket");
    }
    (*position_io)++;
    return CTOOL_OK;
}

static ctool_status_t cfront_append_assembly_operand_name(cfront_context_t *context,
                                                          cfront_vector_t *names,
                                                          ctool_string_t name,
                                                          const ctool_c_pp_token_t *token) {
    ctool_u32 index;
    ctool_status_t status;
    for (index = 0u; index < names->count; index++) {
        ctool_string_t prior;
        status = cfront_vector_get(names, index, &prior);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (name.size != 0u && cfront_string_equal(name, prior) == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                       token, "GNU inline assembly operand label is listed twice");
        }
    }
    status = cfront_vector_append(names, &name, (ctool_u32 *)0);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t cfront_collect_assembly_operand_names(cfront_context_t *context,
                                                            ctool_u32 first_position,
                                                            cfront_vector_t *names) {
    ctool_u32 position = first_position;
    ctool_u32 clause = 0u;
    ctool_status_t status = CTOOL_OK;
    while (status == CTOOL_OK && clause < 2u) {
        const ctool_c_pp_token_t *token = cfront_token(context, position);
        ctool_string_t name = {0};
        ctool_u32 parenthesis_depth = 0u;
        if (token == (const ctool_c_pp_token_t *)0 || cfront_token_is(token, ")") == CTOOL_TRUE) {
            break;
        }
        if (cfront_token_is(token, ":") == CTOOL_TRUE) {
            clause++;
            position++;
            continue;
        }
        if (cfront_token_is(token, ",") == CTOOL_TRUE) {
            position++;
            continue;
        }
        status = cfront_parse_assembly_operand_name(context, &position, &name, &token);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_append_assembly_operand_name(context, names, name, token);
        while (status == CTOOL_OK) {
            token = cfront_token(context, position);
            if (token == (const ctool_c_pp_token_t *)0) {
                break;
            }
            if (cfront_token_is(token, "(") == CTOOL_TRUE) {
                parenthesis_depth++;
                position++;
            } else if (cfront_token_is(token, ")") == CTOOL_TRUE) {
                if (parenthesis_depth == 0u) {
                    break;
                }
                parenthesis_depth--;
                position++;
            } else if (parenthesis_depth == 0u && (cfront_token_is(token, ",") == CTOOL_TRUE ||
                                                   cfront_token_is(token, ":") == CTOOL_TRUE)) {
                break;
            } else {
                position++;
            }
        }
        if (status != CTOOL_OK || token == (const ctool_c_pp_token_t *)0 ||
            cfront_token_is(token, ")") == CTOOL_TRUE) {
            break;
        }
        if (cfront_token_is(token, ",") == CTOOL_TRUE) {
            position++;
        }
    }
    return status;
}

static ctool_bool cfront_assembly_identifier(ctool_string_t name) {
    ctool_u32 index;
    if (name.data == (const char *)0 || name.size == 0u ||
        cfront_identifier_first_character(name.data[0]) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    for (index = 1u; index < name.size; index++) {
        if (cfront_identifier_character(name.data[index]) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_bool cfront_assembly_template_has_named_operand(ctool_string_t template_text) {
    ctool_u32 index;
    for (index = 0u; index + 1u < template_text.size; index++) {
        if (template_text.data[index] == '%') {
            if (template_text.data[index + 1u] == '%') {
                index++;
            } else if (template_text.data[index + 1u] == '[') {
                return CTOOL_TRUE;
            }
        }
    }
    return CTOOL_FALSE;
}

ctool_status_t cfront_normalize_assembly_operand_names(cfront_context_t *context,
                                                              const ctool_c_pp_token_t *keyword,
                                                              cfront_vector_t *names,
                                                              ctool_string_t *template_io) {
    const ctool_limits_t *limits = ctool_job_limits(context->job);
    ctool_buffer_t *normalized = (ctool_buffer_t *)0;
    ctool_u32 cursor = 0u;
    ctool_status_t status;
    if (cfront_assembly_template_has_named_operand(*template_io) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    status =
        ctool_job_open_buffer(context->job, limits->output_bytes < 64u ? limits->output_bytes : 64u,
                              limits->output_bytes, &normalized);
    while (status == CTOOL_OK && cursor < template_io->size) {
        if (template_io->data[cursor] == '%' && cursor + 1u < template_io->size &&
            template_io->data[cursor + 1u] == '%') {
            status = ctool_buffer_put_u8(normalized, (ctool_u8)'%');
            if (status == CTOOL_OK) {
                status = ctool_buffer_put_u8(normalized, (ctool_u8)'%');
            }
            cursor += 2u;
        } else if (template_io->data[cursor] == '%' && cursor + 1u < template_io->size &&
                   template_io->data[cursor + 1u] == '[') {
            ctool_u32 name_start = cursor + 2u;
            ctool_u32 name_end = name_start;
            ctool_u32 operand = 0u;
            ctool_bool found = CTOOL_FALSE;
            ctool_string_t placeholder;
            while (name_end < template_io->size && template_io->data[name_end] != ']') {
                name_end++;
            }
            if (name_end == template_io->size) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                    "GNU inline assembly named operand reference requires a closing "
                    "bracket");
                break;
            }
            placeholder.data = template_io->data + name_start;
            placeholder.size = name_end - name_start;
            if (cfront_assembly_identifier(placeholder) == CTOOL_FALSE) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                    "GNU inline assembly named operand reference requires a C "
                    "identifier");
                break;
            }
            for (operand = 0u; operand < names->count; operand++) {
                ctool_string_t candidate;
                status = cfront_vector_get(names, operand, &candidate);
                if (status != CTOOL_OK) {
                    status = cfront_storage_failure(context, status);
                    break;
                }
                if (cfront_string_equal(candidate, placeholder) == CTOOL_TRUE) {
                    found = CTOOL_TRUE;
                    break;
                }
            }
            if (status != CTOOL_OK) {
                break;
            }
            if (found == CTOOL_FALSE) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                    "GNU inline assembly template names an unknown operand");
                break;
            }
            status = ctool_buffer_put_u8(normalized, (ctool_u8)'%');
            if (status == CTOOL_OK) {
                char digits[10];
                ctool_u32 digit_count = 0u;
                do {
                    digits[digit_count++] = (char)('0' + operand % 10u);
                    operand /= 10u;
                } while (operand != 0u);
                while (status == CTOOL_OK && digit_count != 0u) {
                    digit_count--;
                    status = ctool_buffer_put_u8(normalized, (ctool_u8)digits[digit_count]);
                }
            }
            cursor = name_end + 1u;
        } else {
            status = ctool_buffer_put_u8(normalized, (ctool_u8)template_io->data[cursor]);
            cursor++;
        }
    }
    if (status == CTOOL_OK) {
        ctool_bytes_t bytes = ctool_buffer_view(normalized);
        ctool_string_t text;
        text.data = (const char *)bytes.data;
        text.size = bytes.size;
        status = ctool_arena_copy_string(ctool_job_arena(context->job), text, template_io);
    }
    if (normalized != (ctool_buffer_t *)0) {
        ctool_buffer_close(normalized);
    }
    return status == CTOOL_OK ? CTOOL_OK
           : ctool_job_diagnostic_count(context->job) == 0u
               ? cfront_storage_failure(context, status)
               : status;
}

ctool_status_t cfront_parse_assembly_output(cfront_context_t *context,
                                                   ctool_string_t template_text,
                                                   ctool_u32 *fixed_registers_io) {
    const ctool_c_pp_token_t *constraint_token;
    ctool_c_assembly_operand_t operand;
    cfront_expression_value_t value;
    ctool_string_t name;
    ctool_status_t status;
    cfront_zero(&operand, (ctool_u32)sizeof(operand));
    operand.matching_output = CTOOL_C_AST_NONE;
    status = cfront_parse_assembly_operand_name(context, &context->position, &name,
                                                (const ctool_c_pp_token_t **)0);
    constraint_token = cfront_peek(context);
    if (constraint_token == (const ctool_c_pp_token_t *)0) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token, "GNU inline assembly output is missing");
    }
    operand.location = constraint_token->location;
    operand.physical_location = constraint_token->physical_location;
    if (status == CTOOL_OK) {
        status = cfront_decode_assembly_string(
            context, constraint_token, "GNU inline assembly output requires a string constraint",
            &operand.constraint);
    }
    if (status == CTOOL_OK) {
        status = cfront_parse_assembly_operand_expression(context, &value);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_assembly_output(context, constraint_token, template_text,
                                                 operand.constraint, &value, fixed_registers_io);
    }
    if (status == CTOOL_OK) {
        operand.expression = value.expression;
        operand.type = value.type;
        status = cfront_vector_append(&context->assembly_operands, &operand, (ctool_u32 *)0);
    }
    return status == CTOOL_OK ? CTOOL_OK
           : ctool_job_diagnostic_count(context->job) == 0u
               ? cfront_storage_failure(context, status)
               : status;
}

static ctool_status_t cfront_matching_assembly_output(cfront_context_t *context,
                                                      const ctool_c_pp_token_t *constraint_token,
                                                      ctool_string_t constraint,
                                                      ctool_u32 output_count,
                                                      ctool_u32 *matching_out) {
    ctool_u32 value;
    if (constraint.size != 1u || constraint.data == (const char *)0) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token,
                                   "GNU inline assembly input requires one matching output digit");
    }
    if (constraint.data[0] < '0' || constraint.data[0] > '9') {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token,
                                   "GNU inline assembly input constraint is outside this slice");
    }
    value = (ctool_u32)(constraint.data[0] - '0');
    if (value >= output_count) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token,
                                   "GNU inline assembly input names an unavailable output");
    }
    *matching_out = value;
    return CTOOL_OK;
}

static ctool_bool cfront_named_matching_assembly_constraint(ctool_string_t constraint) {
    ctool_string_t name;
    if (constraint.data == (const char *)0 || constraint.size < 3u || constraint.data[0] != '[' ||
        constraint.data[constraint.size - 1u] != ']') {
        return CTOOL_FALSE;
    }
    name.data = constraint.data + 1u;
    name.size = constraint.size - 2u;
    return cfront_assembly_identifier(name);
}

static ctool_bool cfront_independent_assembly_input(ctool_string_t constraint,
                                                    ctool_u32 *fixed_register_out) {
    if (cfront_string_literal(constraint, "a") == CTOOL_TRUE) {
        *fixed_register_out = CTOOL_C_ASSEMBLY_FIXED_A;
    } else if (cfront_string_literal(constraint, "c") == CTOOL_TRUE) {
        *fixed_register_out = CTOOL_C_ASSEMBLY_FIXED_C;
    } else if (cfront_string_literal(constraint, "d") == CTOOL_TRUE ||
               cfront_string_literal(constraint, "Nd") == CTOOL_TRUE) {
        *fixed_register_out = CTOOL_C_ASSEMBLY_FIXED_D;
    } else if (cfront_string_literal(constraint, "r") == CTOOL_TRUE) {
        *fixed_register_out = 0u;
    } else if (cfront_string_literal(constraint, "m") == CTOOL_TRUE) {
        *fixed_register_out = 0u;
    } else {
        *fixed_register_out = 0u;
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

ctool_u32 cfront_state_memory_input_width(ctool_string_t template_text) {
    if (cfront_string_literal(template_text, "fldcw %0") == CTOOL_TRUE) {
        return 16u;
    }
    return cfront_string_literal(template_text, "ldmxcsr %0") == CTOOL_TRUE ? 32u : 0u;
}

static ctool_status_t
cfront_find_fixed_assembly_output(cfront_context_t *context, ctool_u32 first_operand,
                                  ctool_u32 output_count, ctool_u32 fixed_register,
                                  ctool_u32 *matching_output_out, ctool_bool *found_out) {
    ctool_u32 output_index;
    *matching_output_out = CTOOL_C_AST_NONE;
    *found_out = CTOOL_FALSE;
    for (output_index = 0u; output_index < output_count; output_index++) {
        ctool_c_assembly_operand_t output;
        ctool_status_t status =
            cfront_vector_get(&context->assembly_operands, first_operand + output_index, &output);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (output.constraint.data != (const char *)0 && output.constraint.size == 2u &&
            output.constraint.data[0] == '=' &&
            cfront_fixed_assembly_output_register(output.constraint) == fixed_register) {
            *matching_output_out = output_index;
            *found_out = CTOOL_TRUE;
            return CTOOL_OK;
        }
    }
    return CTOOL_OK;
}

ctool_status_t cfront_parse_assembly_input(cfront_context_t *context,
                                                  ctool_string_t template_text,
                                                  ctool_u32 first_operand, ctool_u32 output_count,
                                                  ctool_u32 *matched_outputs_io,
                                                  ctool_u32 *fixed_registers_io) {
    const ctool_c_pp_token_t *constraint_token;
    ctool_c_assembly_operand_t operand;
    ctool_c_assembly_operand_t output;
    cfront_expression_value_t value;
    cfront_integer_type_t input_integer;
    cfront_integer_type_t output_integer;
    ctool_c_type_node_t source_input_node;
    ctool_c_type_node_t input_node;
    ctool_c_type_node_t original_input_node;
    ctool_c_type_node_t input_referent;
    ctool_c_type_node_t output_node;
    ctool_bool input_is_integer = CTOOL_FALSE;
    ctool_bool input_is_floating = CTOOL_FALSE;
    ctool_bool input_is_pointer = CTOOL_FALSE;
    ctool_bool input_is_data_pointer = CTOOL_FALSE;
    ctool_bool output_is_integer = CTOOL_FALSE;
    ctool_bool independent = CTOOL_FALSE;
    ctool_bool matching = CTOOL_FALSE;
    ctool_bool fixed_output_found = CTOOL_FALSE;
    ctool_bool memory_input = CTOOL_FALSE;
    ctool_bool sqrtsd_register = cfront_sqrtsd_register_template(template_text);
    ctool_bool sqrtsd_input = CTOOL_FALSE;
    ctool_bool sqrtsd_input_atomic = CTOOL_FALSE;
    ctool_bool flags_restore = cfront_flags_restore_assembly_template(template_text);
    ctool_bool x87_atan2_memory = cfront_x87_atan2_memory_template(template_text);
    ctool_bool x87_exp_memory = cfront_x87_exp_memory_template(template_text);
    cfront_movss_memory_kind_t movss_kind = cfront_movss_memory_template_kind(template_text);
    ctool_bool x87_round_down_memory = cfront_x87_round_down_memory_template(template_text);
    ctool_bool x87_pow_memory = cfront_x87_pow_memory_template(template_text);
    ctool_bool x87_powf_memory = cfront_x87_powf_memory_template(template_text);
    ctool_bool x87_double_memory = cfront_x87_double_memory_template(template_text);
    cfront_descriptor_table_assembly_kind_t descriptor_kind =
        cfront_descriptor_table_assembly_kind(template_text);
    ctool_bool descriptor_memory = cfront_descriptor_table_assembly_uses_gdtr(descriptor_kind);
    ctool_bool descriptor_selector =
        descriptor_kind == CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_u32 state_memory_input_width = cfront_state_memory_input_width(template_text);
    ctool_c_type_layout_t input_layout;
    ctool_u32 fixed_register = 0u;
    ctool_u32 source_input_base;
    ctool_u32 source_input_qualifiers;
    ctool_u32 input_base;
    ctool_u32 input_qualifiers;
    ctool_u32 original_input_base;
    ctool_u32 original_input_qualifiers;
    ctool_u32 referent_base;
    ctool_u32 referent_qualifiers;
    ctool_u32 output_base;
    ctool_u32 output_qualifiers;
    ctool_u32 assembly_operand_offset;
    ctool_string_t name;
    ctool_status_t status;
    cfront_zero(&operand, (ctool_u32)sizeof(operand));
    assembly_operand_offset = context->assembly_operands.count >= first_operand
                                  ? context->assembly_operands.count - first_operand
                                  : 0u;
    operand.matching_output = CTOOL_C_AST_NONE;
    status = cfront_parse_assembly_operand_name(context, &context->position, &name,
                                                (const ctool_c_pp_token_t **)0);
    constraint_token = cfront_peek(context);
    if (constraint_token == (const ctool_c_pp_token_t *)0) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token, "GNU inline assembly input is missing");
    }
    operand.location = constraint_token->location;
    operand.physical_location = constraint_token->physical_location;
    if (status == CTOOL_OK) {
        status = cfront_decode_assembly_string(
            context, constraint_token, "GNU inline assembly input requires a string constraint",
            &operand.constraint);
    }
    if (status == CTOOL_OK && cfront_string_literal(operand.constraint, "m") == CTOOL_TRUE) {
        memory_input = CTOOL_TRUE;
    }
    if (status == CTOOL_OK &&
        cfront_named_matching_assembly_constraint(operand.constraint) == CTOOL_TRUE) {
        status = cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            "GNU inline assembly named matching constraints are outside this "
            "slice");
    }
    if (status == CTOOL_OK && sqrtsd_register == CTOOL_TRUE &&
        cfront_string_literal(operand.constraint, "x") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                     constraint_token,
                                     "GNU SQRTSD assembly input requires the x constraint");
    }
    if (status == CTOOL_OK && x87_atan2_memory == CTOOL_TRUE &&
        cfront_string_literal(operand.constraint, "m") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                     constraint_token,
                                     "GNU x87 atan2 assembly inputs require the m constraint");
    }
    if (status == CTOOL_OK && x87_exp_memory == CTOOL_TRUE &&
        cfront_string_literal(operand.constraint, "m") == CTOOL_FALSE) {
        status = cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                     constraint_token,
                                     "GNU x87 exp assembly inputs require the m constraint");
    }
    if (status == CTOOL_OK && sqrtsd_register == CTOOL_TRUE) {
        independent = CTOOL_TRUE;
        sqrtsd_input = CTOOL_TRUE;
    } else if (status == CTOOL_OK && cfront_independent_assembly_input(
                                         operand.constraint, &fixed_register) == CTOOL_TRUE) {
        independent = CTOOL_TRUE;
        if (fixed_register != 0u && (*fixed_registers_io & fixed_register) != 0u) {
            status = cfront_find_fixed_assembly_output(context, first_operand, output_count,
                                                       fixed_register, &operand.matching_output,
                                                       &fixed_output_found);
            if (status == CTOOL_OK && fixed_output_found == CTOOL_TRUE) {
                independent = CTOOL_FALSE;
                matching = CTOOL_TRUE;
            } else if (status == CTOOL_OK) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
                    "GNU inline assembly cannot assign one fixed register twice");
            }
        } else if (fixed_register != 0u) {
            *fixed_registers_io |= fixed_register;
        }
    } else if (status == CTOOL_OK) {
        status = cfront_matching_assembly_output(context, constraint_token, operand.constraint,
                                                 output_count, &operand.matching_output);
        matching = status == CTOOL_OK ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (status == CTOOL_OK && matching == CTOOL_TRUE &&
        (*matched_outputs_io & (1u << operand.matching_output)) != 0u) {
        status = cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                     constraint_token,
                                     "GNU inline assembly cannot tie two inputs to one output");
    }
    if (status == CTOOL_OK && matching == CTOOL_TRUE) {
        *matched_outputs_io |= 1u << operand.matching_output;
    }
    if (status == CTOOL_OK) {
        status = cfront_parse_assembly_operand_expression(context, &value);
    }
    if (status == CTOOL_OK && flags_restore == CTOOL_TRUE) {
        status = cfront_underlying_type(context, value.type, &source_input_base,
                                        &source_input_qualifiers, &source_input_node);
    }
    if (status == CTOOL_OK && flags_restore == CTOOL_TRUE &&
        ((source_input_qualifiers | source_input_node.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u) {
        (void)source_input_base;
        status = cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                     constraint_token,
                                     "GNU flags-restore assembly requires one volatile non-atomic "
                                     "32-bit r input and one cc clobber");
    }
    if (status == CTOOL_OK && sqrtsd_input == CTOOL_TRUE) {
        status = cfront_underlying_type(context, value.type, &original_input_base,
                                        &original_input_qualifiers, &original_input_node);
        if (status == CTOOL_OK && ((original_input_qualifiers | original_input_node.qualifiers) &
                                   CTOOL_C_QUAL_ATOMIC) != 0u) {
            sqrtsd_input_atomic = CTOOL_TRUE;
        }
    }
    if (status == CTOOL_OK && memory_input == CTOOL_FALSE) {
        status = cfront_apply_default_conversion(context, &value);
    }
    if (status == CTOOL_OK && independent == CTOOL_TRUE) {
        status = cfront_underlying_type(context, value.type, &input_base, &input_qualifiers,
                                        &input_node);
    }
    if (status == CTOOL_OK && independent == CTOOL_TRUE &&
        input_node.kind == CTOOL_C_TYPE_POINTER) {
        input_is_pointer = CTOOL_TRUE;
        status = cfront_underlying_type(context, input_node.referenced_type, &referent_base,
                                        &referent_qualifiers, &input_referent);
        if (status == CTOOL_OK && input_referent.kind != CTOOL_C_TYPE_FUNCTION) {
            input_is_data_pointer = CTOOL_TRUE;
        }
    }
    if (status == CTOOL_OK && matching == CTOOL_TRUE) {
        status = cfront_vector_get(&context->assembly_operands,
                                   first_operand + operand.matching_output, &output);
    }
    if (status == CTOOL_OK && matching == CTOOL_TRUE) {
        status = cfront_underlying_type(context, output.type, &output_base, &output_qualifiers,
                                        &output_node);
    }
    if (status == CTOOL_OK && matching == CTOOL_TRUE && output_node.kind == CTOOL_C_TYPE_POINTER) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   constraint_token,
                                   "GNU inline assembly matching pointer inputs are outside this "
                                   "slice");
    }
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, value.type, &input_integer, &input_is_integer);
    }
    if (status == CTOOL_OK) {
        status = cfront_floating_type(context, value.type, &input_is_floating);
    }
    if (status == CTOOL_OK && matching == CTOOL_TRUE) {
        status = cfront_integer_type(context, output.type, &output_integer, &output_is_integer);
    }
    if (status == CTOOL_OK && memory_input == CTOOL_TRUE && descriptor_memory == CTOOL_TRUE) {
        status =
            cfront_layout_query_now(context, value.type, (const cfront_vector_t *)0,
                                    constraint_token, CTOOL_C_PARSE_DIAG_STATEMENT,
                                    "GNU descriptor-table assembly m input requires a complete "
                                    "six-byte object",
                                    &input_layout, (ctool_u32 *)0, (ctool_u32 *)0);
        if (status == CTOOL_OK && input_layout.size != 6u) {
            status = cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
                "GNU descriptor-table assembly m input requires a complete "
                "six-byte object");
        }
    }
    if (status != CTOOL_OK) {
        return ctool_job_diagnostic_count(context->job) == 0u
                   ? cfront_storage_failure(context, status)
                   : status;
    }
    if (sqrtsd_input == CTOOL_TRUE &&
        (input_is_floating == CTOOL_FALSE || input_node.kind != CTOOL_C_TYPE_DOUBLE ||
         sqrtsd_input_atomic == CTOOL_TRUE ||
         ((input_qualifiers | input_node.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u)) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            "GNU SQRTSD assembly x input requires a non-atomic double value");
    }
    if (memory_input == CTOOL_TRUE &&
        (value.is_lvalue == CTOOL_FALSE || value.is_bit_field == CTOOL_TRUE ||
         value.address_forbidden == CTOOL_TRUE ||
         (descriptor_memory == CTOOL_TRUE   ? input_layout.size != 6u
          : x87_double_memory == CTOOL_TRUE ? input_node.kind != CTOOL_C_TYPE_DOUBLE
          : x87_powf_memory == CTOOL_TRUE
              ? (assembly_operand_offset == 1u || assembly_operand_offset == 2u)
                    ? input_node.kind != CTOOL_C_TYPE_FLOAT
                : (assembly_operand_offset == 3u || assembly_operand_offset == 4u)
                    ? input_node.kind != CTOOL_C_TYPE_DOUBLE
                    : CTOOL_TRUE
          : (movss_kind == CFRONT_MOVSS_MEMORY_ROUND_TRIP || movss_kind == CFRONT_MOVSS_MEMORY_LOAD)
              ? input_node.kind != CTOOL_C_TYPE_FLOAT
          : state_memory_input_width != 0u
              ? input_is_integer == CTOOL_FALSE || input_integer.width != state_memory_input_width
              : input_is_floating == CTOOL_FALSE &&
                    (input_is_integer == CTOOL_FALSE || input_integer.width != 32u)) ||
         ((input_qualifiers | input_node.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u)) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            descriptor_memory == CTOOL_TRUE
                ? "GNU descriptor-table assembly m input requires an "
                  "addressable non-atomic complete six-byte object lvalue"
            : x87_double_memory == CTOOL_TRUE
                ? x87_pow_memory == CTOOL_TRUE
                      ? "GNU x87 pow assembly m input requires an addressable "
                        "non-atomic double lvalue"
                  : x87_round_down_memory == CTOOL_TRUE
                      ? "GNU x87 round-down assembly m input requires an "
                        "addressable non-atomic double lvalue"
                  : x87_atan2_memory == CTOOL_TRUE
                      ? "GNU x87 atan2 assembly y and x m inputs require "
                        "addressable non-atomic double lvalues"
                  : x87_exp_memory == CTOOL_TRUE
                      ? "GNU x87 exp assembly x and log2e m inputs require "
                        "addressable non-atomic double lvalues"
                      : "GNU x87 sine assembly m input requires an addressable "
                        "non-atomic double lvalue"
            : x87_powf_memory == CTOOL_TRUE
                ? (assembly_operand_offset == 1u || assembly_operand_offset == 2u)
                      ? "GNU x87 powf assembly x and y m inputs require "
                        "addressable non-atomic float lvalues"
                      : "GNU x87 powf assembly ln2 and log2e m inputs require "
                        "addressable non-atomic double lvalues"
            : movss_kind == CFRONT_MOVSS_MEMORY_ROUND_TRIP || movss_kind == CFRONT_MOVSS_MEMORY_LOAD
                ? "GNU MOVSS assembly m input requires an addressable "
                  "non-atomic float lvalue"
            : state_memory_input_width == 16u
                ? "GNU FLDCW assembly m input requires an addressable "
                  "non-atomic 16-bit integer lvalue"
            : state_memory_input_width == 32u
                ? "GNU LDMXCSR assembly m input requires an addressable "
                  "non-atomic 32-bit integer lvalue"
                : "GNU inline assembly m input requires an addressable "
                  "non-atomic 32-bit integer lvalue");
    }
    if (independent == CTOOL_TRUE && cfront_string_literal(operand.constraint, "r") == CTOOL_TRUE &&
        !(descriptor_selector == CTOOL_TRUE
              ? input_is_integer == CTOOL_TRUE && input_integer.width == 16u
              : (input_is_integer == CTOOL_TRUE && input_integer.width == 32u) ||
                    input_is_data_pointer == CTOOL_TRUE)) {
        return cfront_emit_failure(
            context,
            cfront_string_literal(template_text, "fxsave (%0)") == CTOOL_TRUE ? CTOOL_ERR_INPUT
            : input_is_pointer == CTOOL_TRUE ? CTOOL_ERR_UNSUPPORTED
                                             : CTOOL_ERR_INPUT,
            CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            cfront_string_literal(template_text, "fxsave (%0)") == CTOOL_TRUE
                ? "GNU inline assembly r input requires an object or void pointer"
            : descriptor_selector == CTOOL_TRUE
                ? "GNU segment-selector assembly r input requires a "
                  "represented 16-bit integer"
                : "GNU inline assembly r input requires a represented 32-bit "
                  "integer or data pointer");
    }
    if (independent == CTOOL_TRUE && cfront_string_literal(operand.constraint, "c") == CTOOL_TRUE &&
        (input_is_integer == CTOOL_FALSE || input_integer.width != 32u)) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            "GNU inline assembly c input requires a represented 32-bit integer");
    }
    if ((input_is_integer == CTOOL_FALSE &&
         !(sqrtsd_input == CTOOL_TRUE && input_is_floating == CTOOL_TRUE) &&
         !(memory_input == CTOOL_TRUE && input_is_floating == CTOOL_TRUE) &&
         !(memory_input == CTOOL_TRUE && descriptor_memory == CTOOL_TRUE) &&
         !(independent == CTOOL_TRUE &&
           cfront_string_literal(operand.constraint, "r") == CTOOL_TRUE &&
           input_is_data_pointer == CTOOL_TRUE)) ||
        (independent == CTOOL_FALSE && matching == CTOOL_TRUE &&
         (output_is_integer == CTOOL_FALSE || input_integer.width != output_integer.width)) ||
        (independent == CTOOL_TRUE &&
         cfront_string_literal(operand.constraint, "r") == CTOOL_FALSE &&
         cfront_string_literal(operand.constraint, "c") == CTOOL_FALSE &&
         input_is_integer == CTOOL_TRUE && input_integer.width != 8u &&
         input_integer.width != 16u && input_integer.width != 32u)) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, constraint_token,
            matching == CTOOL_TRUE
                ? "GNU inline assembly matching input has the wrong integer width"
            : input_is_integer == CTOOL_FALSE
                ? "GNU inline assembly fixed-register input requires an integer"
                : "GNU inline assembly fixed-register input requires an "
                  "8-, 16-, or 32-bit integer");
    }
    operand.expression = value.expression;
    operand.type = value.type;
    status = cfront_vector_append(&context->assembly_operands, &operand, (ctool_u32 *)0);
    return status == CTOOL_OK ? CTOOL_OK
           : ctool_job_diagnostic_count(context->job) == 0u
               ? cfront_storage_failure(context, status)
               : status;
}
