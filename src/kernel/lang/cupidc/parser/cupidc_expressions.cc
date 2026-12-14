/**
 * @file cupidc_expressions.cc
 * @brief Parse operators by precedence and track expression results.
 *
 * Each operator consumes its operands and leaves the result type, qualifiers
 * and remaining array dimensions in the current session.
 */

#include "cupidc_callbacks.h"
#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "cupidc_types.h"
#include "cupidc_values.h"
#include "string.h"

static void cc_clear_expr_function_signatures(cc_state_t *cc) {
    cc->expr.function_signature_sym = NULL;
    cc->expr.function_signature_count = 0;
    cc->expr.function_signature_handle = -1;
}

void cc_clear_expr_callable_provenance(cc_state_t *cc) {
    cc_clear_expr_function_signatures(cc);
    cc->expr.function_signature_erased = 0;
    cc->expr.is_null_pointer_constant = 0;
    cc->expr.is_integer_constant_expression = 0;
    cc->expr.integer_constant_value = 0;
    cc->expr.integer_constant_is_unsigned = 0;
}

void cc_publish_integer_constant_expression(cc_state_t *cc, uint32_t value, int is_unsigned) {
    cc->expr.is_integer_constant_expression = 1;
    cc->expr.integer_constant_value = value;
    cc->expr.integer_constant_is_unsigned = is_unsigned;
    cc->expr.is_null_pointer_constant = value == 0;
}

static int cc_append_expr_function_signature(cc_state_t *cc, cc_symbol_t *symbol) {
    int candidate_index;

    if (!symbol)
        return 1;
    for (candidate_index = 0; candidate_index < cc->expr.function_signature_count;
         candidate_index++) {
        if (cc->expr.function_signature_candidates[candidate_index] == symbol)
            return 1;
    }
    if (cc->expr.function_signature_count >= CC_MAX_PARAMS)
        return 0;
    cc->expr.function_signature_candidates[cc->expr.function_signature_count++] = symbol;
    cc->expr.function_signature_sym = cc->expr.function_signature_candidates[0];
    return 1;
}

void cc_set_expr_function_signature(cc_state_t *cc, cc_symbol_t *symbol) {
    cc_clear_expr_function_signatures(cc);
    (void)cc_append_expr_function_signature(cc, symbol);
}

void cc_set_expr_function_signature_handle(cc_state_t *cc, int signature_handle) {
    cc_clear_expr_function_signatures(cc);
    cc->expr.function_signature_handle = signature_handle;
}

static int cc_has_incomplete_simd_row(cc_state_t *cc) {
    return cc->expr.array_rank > 0 &&
           (cc->expr.array_elem_type == TYPE_FLOAT4 || cc->expr.array_elem_type == TYPE_DOUBLE2);
}

int cc_reject_incomplete_simd_row(cc_state_t *cc) {
    if (!cc_has_incomplete_simd_row(cc))
        return 0;
    cc_error(cc, "SIMD array row values are not supported");
    return 1;
}

void cc_reset_expr_subscript_metadata(cc_state_t *cc) {
    cc->expr.dim2 = 0;
    cc->expr.array_rank = 0;
    cc->expr.elem_size = 0;
    cc->expr.array_object_size = 0;
    cc->expr.array_elem_type = TYPE_INT;
    cc->expr.simd_lane = 0;
}

/* A call or cast returns a scalar type rather than an array symbol, but a
 * following subscript still needs the ordinary pointee stride. Keep that
 * baseline separate from fixed-array metadata so an unrelated array
 * expression cannot leak its wider stride into the result. */
void cc_seed_pointer_subscript_metadata(cc_state_t *cc, cc_type_t type, int struct_index) {
    cc_reset_expr_subscript_metadata(cc);
    cc->expr.struct_index = struct_index;
    if (type == TYPE_SHORT_PTR || type == TYPE_USHORT_PTR) {
        cc->expr.elem_size = 2;
        cc->expr.array_elem_type = cc_pointed_object_type(type);
    } else if (type == TYPE_CHAR_PTR) {
        cc->expr.elem_size = 1;
        cc->expr.array_elem_type = TYPE_CHAR;
    } else if (type == TYPE_FLOAT_PTR) {
        cc->expr.elem_size = 4;
        cc->expr.array_elem_type = TYPE_FLOAT;
    } else if (type == TYPE_DOUBLE_PTR || cc_is_wide_pointer_type(type)) {
        cc->expr.elem_size = 8;
        cc->expr.array_elem_type = cc_pointed_object_type(type);
    } else if (type == TYPE_UINT_PTR) {
        cc->expr.elem_size = 4;
        cc->expr.array_elem_type = TYPE_UINT;
    } else if (type == TYPE_INT_PTR || type == TYPE_PTR || type == TYPE_FUNC_PTR) {
        cc->expr.elem_size = 4;
    } else if (type == TYPE_STRUCT_PTR) {
        if (struct_index >= 0 && struct_index < cc->struct_count &&
            cc->structs[struct_index].total_size > 0)
            cc->expr.elem_size = cc->structs[struct_index].total_size;
        else
            cc->expr.elem_size = 4;
    }
}

int cc_is_arithmetic_scalar_type(cc_type_t type) {
    return cc_is_integer_scalar_type(type) || cc_is_wide_integer_type(type) ||
           cc_is_floating_scalar_type(type);
}

static int cc_is_scalar_truth_type(cc_type_t type) {
    return cc_is_integer_scalar_type(type) || cc_is_wide_integer_type(type) || type == TYPE_PTR ||
           type == TYPE_INT_PTR || type == TYPE_UINT_PTR || type == TYPE_SHORT_PTR ||
           type == TYPE_USHORT_PTR || type == TYPE_CHAR_PTR || type == TYPE_STRUCT_PTR ||
           type == TYPE_FLOAT_PTR || cc_is_wide_pointer_type(type) || type == TYPE_DOUBLE_PTR ||
           type == TYPE_FUNC_PTR || type == TYPE_FLOAT || type == TYPE_DOUBLE;
}

/* Materialize a scalar expression's C truth value in EAX. Integer and
 * pointer expressions already use EAX. Floating expressions use XMM0 and
 * need an explicit comparison with zero before control-flow code tests EAX. */
int cc_materialize_scalar_truth(cc_state_t *cc, cc_type_t type) {
    if (!cc_is_scalar_truth_type(type)) {
        cc_error(cc, "truth test requires a scalar operand");
        return 0;
    }
    if (type == TYPE_FLOAT || type == TYPE_DOUBLE)
        cc_emit_scalar_truth_xmm0(cc, type == TYPE_DOUBLE);
    else if (cc_is_wide_integer_type(type)) {
        cc_emit_movaps_xmm_xmm(cc, 1, 0);
        cc_emit_movd_from_xmm(cc, 0, 0);
        cc_emit_shift_right_wide_immediate(cc, 1, 32);
        cc_emit_movd_from_xmm(cc, 2, 1);
        cc_emit8(cc, 0x09);
        cc_emit8(cc, 0xD0); /* or eax, edx */
    }
    return 1;
}

int cc_is_simd_value_type(cc_type_t type) {
    return type == TYPE_FLOAT4 || type == TYPE_DOUBLE2;
}

/* Promote binary-op types per scalar hierarchy. Rules:
 *  - SIMD (float4/double2) must match exactly on both sides.
 *  - double > float > int for scalar ops.
 *  - char undergoes the C integer promotions before arithmetic.
 *  - int + float -> float (int promoted via CVTSI2SS).
 *  - float + double -> double.
 *  - pointer arithmetic stays int-only.
 */
static cc_type_t cc_promote(cc_state_t *cc, cc_type_t a, cc_type_t b) {
    /* Reject scalar-with-SIMD mixing */
    if (a == TYPE_FLOAT4 || b == TYPE_FLOAT4) {
        if (a != b)
            cc_error(cc, "mixing float4 with non-float4");
        return TYPE_FLOAT4;
    }
    if (a == TYPE_DOUBLE2 || b == TYPE_DOUBLE2) {
        if (a != b)
            cc_error(cc, "mixing double2 with non-double2");
        return TYPE_DOUBLE2;
    }
    /* Scalar FP hierarchy */
    if (a == TYPE_DOUBLE || b == TYPE_DOUBLE)
        return TYPE_DOUBLE;
    if (a == TYPE_FLOAT || b == TYPE_FLOAT)
        return TYPE_FLOAT;
    if ((cc_is_integer_scalar_type(a)) && (cc_is_integer_scalar_type(b)))
        return a == TYPE_UINT || b == TYPE_UINT ? TYPE_UINT : TYPE_INT;
    /* Preserve the existing pointer-shaped result for integer-only paths. */
    return a;
}

cc_type_t cc_integer_operation_type(cc_state_t *cc, cc_token_type_t op, cc_type_t left_type,
                                    cc_type_t right_type) {
    if (op == CC_TOK_SHL || op == CC_TOK_SHR || op == CC_TOK_SHLEQ || op == CC_TOK_SHREQ)
        return left_type == TYPE_UINT ? TYPE_UINT : TYPE_INT;
    return cc_promote(cc, left_type, right_type);
}

/* A valid i386 element address uses the low word of the index. Wide
 * expressions leave that word in XMM0, while narrow ones use EAX. */
int cc_parse_runtime_subscript_index(cc_state_t *cc) {
    cc_parse_expression(cc, 1);
    if (cc->error)
        return 0;
    if (cc_is_wide_integer_type(cc->expr.type))
        cc_emit_movd_from_xmm(cc, 0, 0);
    else if (!cc_is_integer_scalar_type(cc->expr.type)) {
        cc_error(cc, "subscript requires an integer index");
        return 0;
    }
    return 1;
}

int cc_prepare_wide_rhs(cc_state_t *cc, cc_type_t left, cc_type_t right) {
    if ((!cc_is_wide_integer_type(left) && !cc_is_integer_scalar_type(left)) ||
        (!cc_is_wide_integer_type(right) && !cc_is_integer_scalar_type(right))) {
        cc_error(cc, "wide binary operator requires integer operands");
        return 0;
    }
    if (!cc_is_wide_integer_type(right))
        cc_emit_widen_word(cc, right, 0);
    return 1;
}

/* The output module returns the register class through the result type. */
void cc_emit_wide_xmm_binary(cc_state_t *cc, cc_token_type_t op, cc_type_t left, cc_type_t right) {
    cc_type_t result = cc_emit_wide_operation(cc, op, left, right);
    if (cc->error)
        return;
    cc->expr.type = result;
    cc_reset_expr_subscript_metadata(cc);
}

static void cc_emit_wide_binary(cc_state_t *cc, cc_token_type_t op, cc_type_t left,
                                cc_type_t right) {
    if (!cc_prepare_wide_rhs(cc, left, right))
        return;
    if (cc_is_wide_integer_type(left)) {
        cc_emit_movsd_xmm_esp(cc, 1);
        cc_emit_add_esp(cc, 8);
    } else {
        cc_emit_pop_eax(cc);
        cc_emit_widen_word(cc, left, 1);
    }
    cc_emit_wide_xmm_binary(cc, op, left, right);
}

/* Operator Precedence */

int cc_precedence(cc_token_type_t op) {
    switch (op) {
        case CC_TOK_OR:
            return 1;
        case CC_TOK_AND:
            return 2;
        case CC_TOK_BOR:
            return 3;
        case CC_TOK_BXOR:
            return 4;
        case CC_TOK_AMP:
            return 5; /* bitwise AND */
        case CC_TOK_EQEQ:
        case CC_TOK_NE:
            return 6;
        case CC_TOK_LT:
        case CC_TOK_GT:
        case CC_TOK_LE:
        case CC_TOK_GE:
            return 7;
        case CC_TOK_SHL:
        case CC_TOK_SHR:
            return 8;
        case CC_TOK_PLUS:
        case CC_TOK_MINUS:
            return 9;
        case CC_TOK_STAR:
        case CC_TOK_SLASH:
        case CC_TOK_PERCENT:
            return 10;
        default:
            return -1;
    }
}

static int cc_is_binary_op(cc_token_type_t t) {
    return cc_precedence(t) > 0;
}

/* Expression Parsing */

/* Ordinary expressions save the left operand on the stack. Compound
 * assignments load it from the destination directly into EBX. */
static void cc_emit_binop(cc_state_t *cc, cc_token_type_t op, cc_type_t operation_type) {
    cc_emit_pop_ebx(cc);
    cc_emit_word_operation(cc, op, operation_type);
}

static void cc_parse_expression_impl(cc_state_t *cc, int min_prec) {
    if (cc->error)
        return;

    cc_parse_primary(cc);

    while (!cc->error) {
        cc_token_t op = cc_lex_peek(cc);
        int prec = cc_precedence(op.type);
        if (prec < min_prec)
            break;
        if (!cc_is_binary_op(op.type))
            break;
        if (cc_reject_incomplete_simd_row(cc))
            return;

        cc_advance(cc); /* consume operator */

        cc_type_t left_type = cc->expr.type;
        int32_t left_pointer_stride = cc->expr.elem_size;
        uint32_t left_const_qualifiers = cc->expr.const_qualifiers;
        int left_struct_index = cc->expr.struct_index;
        int left_array_rank = cc->expr.array_rank;
        int32_t left_array_dim2 = cc->expr.dim2;
        cc_type_t left_array_element_type = cc->expr.array_elem_type;
        int left_is_integer_constant = cc->expr.is_integer_constant_expression;
        uint32_t left_integer_constant = cc->expr.integer_constant_value;
        int left_integer_constant_is_unsigned = cc->expr.integer_constant_is_unsigned;
        int left_is_fp = (left_type == TYPE_FLOAT || left_type == TYPE_DOUBLE);
        int left_is_simd = (left_type == TYPE_FLOAT4 || left_type == TYPE_DOUBLE2);
        if (op.type == CC_TOK_AND || op.type == CC_TOK_OR) {
            if (!cc_materialize_scalar_truth(cc, left_type))
                return;
            cc_emit_cmp_eax_zero(cc);
            uint32_t skip = cc_emit_jcc_placeholder(cc, op.type == CC_TOK_AND ? 0x84 : 0x85);
            cc_parse_expression(cc, prec + 1);
            if (cc->error || cc_reject_incomplete_simd_row(cc) ||
                !cc_materialize_scalar_truth(cc, cc->expr.type))
                return;
            int constant = left_is_integer_constant && cc->expr.is_integer_constant_expression;
            int right_truth = cc->expr.integer_constant_value != 0;
            cc_emit_cmp_eax_zero(cc);
            /* The taken branch keeps the left comparison's flags. */
            cc_patch_jump(cc, skip);
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x95);
            cc_emit8(cc, 0xC0); /* setne al */
            cc_emit_movzx_eax_al(cc);
            cc->expr.type = TYPE_INT;
            cc->expr.struct_index = -1;
            cc->expr.const_qualifiers = 0;
            cc->expr.direct_lvalue_sym = NULL;
            cc->expr.indirect_lvalue = 0;
            cc_clear_expr_callable_provenance(cc);
            cc_reset_expr_subscript_metadata(cc);
            if (constant)
                cc_publish_integer_constant_expression(cc,
                                                       op.type == CC_TOK_AND
                                                           ? left_integer_constant && right_truth
                                                           : left_integer_constant || right_truth,
                                                       0);
            continue;
        }
        if (left_is_simd) {
            cc_intr_spill_xmm0(cc);
        } else if (cc_is_wide_integer_type(left_type)) {
            cc_emit_push_xmm_double(cc, 0);
        } else if (left_is_fp) {
            /* Spill XMM0 (the FP accumulator) onto the stack.  Reserve 8 bytes
             * regardless of type so ESP stays 4-byte aligned in both cases.*/
            cc_emit8(cc, 0x83);
            cc_emit8(cc, 0xEC);
            cc_emit8(cc, 0x08); /* sub esp, 8 */
            if (left_type == TYPE_DOUBLE) {
                cc_emit_movsd_esp_xmm(cc, 0);
            } else {
                cc_emit_movss_esp_xmm(cc, 0);
            }
        } else {
            cc_emit_push_eax(cc); /* save integer left operand */
        }
        cc_parse_expression(cc, prec + 1);
        cc_type_t right_type = cc->expr.type;
        int32_t right_pointer_stride = cc->expr.elem_size;
        uint32_t right_const_qualifiers = cc->expr.const_qualifiers;
        int right_struct_index = cc->expr.struct_index;
        int right_array_rank = cc->expr.array_rank;
        int32_t right_array_dim2 = cc->expr.dim2;
        cc_type_t right_array_element_type = cc->expr.array_elem_type;
        int right_is_integer_constant = cc->expr.is_integer_constant_expression;
        uint32_t right_integer_constant = cc->expr.integer_constant_value;
        int right_integer_constant_is_unsigned = cc->expr.integer_constant_is_unsigned;
        int right_is_fp = (right_type == TYPE_FLOAT || right_type == TYPE_DOUBLE);
        int right_is_simd = (right_type == TYPE_FLOAT4 || right_type == TYPE_DOUBLE2);

        cc->expr.direct_lvalue_sym = NULL;
        cc_clear_expr_callable_provenance(cc);
        cc->expr.indirect_lvalue = 0;
        cc->expr.simd_lane = 0;

        cc->expr.const_qualifiers = 0;

        /* A binary expression is a computed value, not the array object that a
         * subscript operand may have produced. */
        cc->expr.array_object_size = 0;

        if (left_is_simd || right_is_simd) {
            if (!left_is_simd || !right_is_simd || left_type != right_type) {
                cc_error(cc, "SIMD operator requires matching float4 or double2 operands");
                return;
            }

            uint8_t op_byte;
            switch (op.type) {
                case CC_TOK_PLUS:
                    op_byte = 0x58;
                    break;
                case CC_TOK_MINUS:
                    op_byte = 0x5C;
                    break;
                case CC_TOK_STAR:
                    op_byte = 0x59;
                    break;
                case CC_TOK_SLASH:
                    op_byte = 0x5E;
                    break;
                default:
                    cc_error(cc, "SIMD operator supports only +, -, *, and /");
                    return;
            }

            cc_intr_restore_xmm1(cc);
            uint8_t prefix = (left_type == TYPE_DOUBLE2) ? 0x66 : 0x00;
            /* Keep the source-language left operand in the machine destination for
             * every direct packed operator. This makes the emitted order stable even
             * for ADD and MUL. */
            cc_intr_emit_op_rr(cc, prefix, op_byte, 1, 0, -1);
            cc_emit_movaps_xmm_xmm(cc, 0, 1);
            cc->expr.type = left_type;
            continue;
        }

        if ((op.type == CC_TOK_SHL || op.type == CC_TOK_SHR) &&
            cc_is_integer_scalar_type(left_type) && cc_is_wide_integer_type(right_type)) {
            cc_emit_movd_from_xmm(cc, 0, 0);
            cc_type_t type = left_type == TYPE_UINT ? TYPE_UINT : TYPE_INT;
            cc_emit_binop(cc, op.type, type);
            cc->expr.type = type;
            cc_reset_expr_subscript_metadata(cc);
            continue;
        }
        if (!left_is_fp && !right_is_fp &&
            (cc_is_wide_integer_type(left_type) || cc_is_wide_integer_type(right_type))) {
            cc_emit_wide_binary(cc, op.type, left_type, right_type);
            if (cc->error)
                return;
            continue;
        }

        if (left_is_fp || right_is_fp) {
            if (!cc_is_arithmetic_scalar_type(left_type) ||
                !cc_is_arithmetic_scalar_type(right_type)) {
                cc_error(cc, "floating operator requires arithmetic scalar operands");
                return;
            }

            /* Scalar SSE arithmetic and comparison.
             *
             * Implicit promotion for mixed int/FP and mixed float/double.
             * The promoted type is determined by cc_promote().
             * Each mismatched case arranges for:
             *    - LHS loaded into XMM1 in the promoted type
             *    - RHS loaded into XMM0 in the promoted type
             *    - ESP restored (spill slot discarded)
             * after which the common SSE-op emit below applies unchanged.
             *
             * Spill-slot layout:
             *    floating or wide integer left operand -> 8 bytes in [esp]
             *    word-sized left operand              -> 4 bytes in [esp]
             */
            cc_type_t fp_result_type = cc_promote(cc, left_type, right_type);
            int is_double = (fp_result_type == TYPE_DOUBLE);
            uint8_t op_byte = 0;
            int is_comparison = 0;
            int ok = 1;
            switch (op.type) {
                case CC_TOK_PLUS:
                case CC_TOK_MINUS:
                case CC_TOK_STAR:
                case CC_TOK_SLASH:
                    op_byte = cc_fp_arithmetic_opcode(op.type);
                    break;
                case CC_TOK_EQEQ:
                case CC_TOK_NE:
                case CC_TOK_LT:
                case CC_TOK_GT:
                case CC_TOK_LE:
                case CC_TOK_GE:
                    is_comparison = 1;
                    break;
                default:
                    cc_error(cc, "invalid operator for floating-point operands");
                    ok = 0;
                    break;
            }

            int need_default_reload = 1;
            if (ok && left_type != right_type) {
                /* Mismatched types - need at least one conversion. */
                if (!left_is_fp) {
                    /* Load the left integer without disturbing the right XMM0 value. */
                    if (cc_is_wide_integer_type(left_type)) {
                        cc_emit_movsd_xmm_esp(cc, 1);
                        cc_emit_add_esp(cc, 8);
                    } else {
                        cc_emit_pop_eax(cc);
                    }
                    cc_emit_convert_scalar_to_fp(cc, left_type, fp_result_type, 1);
                    need_default_reload = 0;
                } else if (!right_is_fp) {
                    /* Convert the right integer to the left operand's floating
                     * type before restoring the left operand to XMM1. */
                    cc_emit_convert_scalar_to_fp(cc, right_type, fp_result_type, 0);
                    if (is_double) {
                        cc_emit_movsd_xmm_esp(cc, 1);
                    } else {
                        cc_emit_movss_xmm_esp(cc, 1);
                    }
                    cc_emit8(cc, 0x83);
                    cc_emit8(cc, 0xC4);
                    cc_emit8(cc, 0x08); /* add esp, 8 */
                    need_default_reload = 0;
                } else {
                    /* Case E/F: both FP but different precision.
                     *   E: LHS float, RHS double -> promote to double.
                     *      Stack has 4 bytes of float in an 8-byte slot.
                     *      Load as float into XMM1, widen to double.
                     *   F: LHS double, RHS float -> promote to double.
                     *      Stack has 8 bytes of double. Load as double into XMM1.
                     *      Widen RHS (XMM0) from float to double.*/
                    if (left_type == TYPE_FLOAT && right_type == TYPE_DOUBLE) {
                        cc_emit_movss_xmm_esp(cc, 1);
                        cc_emit_convert_scalar_to_fp(cc, TYPE_FLOAT, TYPE_DOUBLE, 1);
                    } else { /* left double, right float */
                        cc_emit_movsd_xmm_esp(cc, 1);
                        cc_emit_convert_scalar_to_fp(cc, TYPE_FLOAT, TYPE_DOUBLE,
                                                     0); /* widen RHS */
                    }
                    cc_emit8(cc, 0x83);
                    cc_emit8(cc, 0xC4);
                    cc_emit8(cc, 0x08); /* add esp, 8 */
                    need_default_reload = 0;
                }
            }

            if (ok && need_default_reload) {
                /* Same-type fast path: XMM0 holds RHS; [esp] holds LHS.
                 * Reload LHS into XMM1 and discard spill slot.*/
                if (is_double) {
                    cc_emit_movsd_xmm_esp(cc, 1);
                } else {
                    cc_emit_movss_xmm_esp(cc, 1);
                }
                cc_emit8(cc, 0x83);
                cc_emit8(cc, 0xC4);
                cc_emit8(cc, 0x08); /* add esp, 8  discard spill slot */
            }

            if (ok) {
                if (is_comparison) {
                    cc_emit_compare_xmm1_xmm0(cc, is_double, op.type);
                    cc->expr.type = TYPE_INT;
                    continue;
                }

                /* Result = LHS OP RHS must land in XMM0.
                 *   For + and *: commutative, XMM0 := XMM0 OP XMM1.
                 *   For - and /: non-commutative, compute XMM1 OP= XMM0 then
                 *                MOVAPS XMM0, XMM1.*/
                if (op.type == CC_TOK_PLUS || op.type == CC_TOK_STAR) {
                    cc_emit_sse_scalar_op(cc, is_double, op_byte, 0, 1);
                } else {
                    cc_emit_sse_scalar_op(cc, is_double, op_byte, 1, 0);
                    /* MOVAPS xmm0, xmm1: 0F 28 C1 (mod=11,reg=0,r/m=1). */
                    cc_emit8(cc, 0x0F);
                    cc_emit8(cc, 0x28);
                    cc_emit8(cc, 0xC1);
                }
            }
            cc->expr.type = fp_result_type;
            continue; /* skip the int binop path below */
        }

        if (op.type == CC_TOK_MINUS && cc_is_object_pointer_type(left_type) &&
            cc_is_object_pointer_type(right_type)) {
            int32_t stride = left_pointer_stride;
            int32_t right_stride = right_pointer_stride;
            int left_rank = left_array_rank > 0 ? left_array_rank : 1;
            int right_rank = right_array_rank > 0 ? right_array_rank : 1;
            if (stride <= 0)
                stride = cc_type_size(cc, cc_pointed_object_type(left_type), left_struct_index);
            if (right_stride <= 0)
                right_stride =
                    cc_type_size(cc, cc_pointed_object_type(right_type), right_struct_index);
            if (left_type != right_type || left_type == TYPE_PTR ||
                (left_type == TYPE_STRUCT_PTR &&
                 (left_struct_index != right_struct_index ||
                  cc_type_size(cc, TYPE_STRUCT, left_struct_index) <= 0)) ||
                stride <= 0 || stride != right_stride || left_rank != right_rank ||
                (left_rank > 1 && (left_array_dim2 != right_array_dim2 ||
                                   left_array_element_type != right_array_element_type))) {
                cc_error(cc, "pointer difference requires compatible complete pointed-to types");
                return;
            }
            /* Each operand is already evaluated once. Subtract addresses, then
             * divide the signed byte distance by the complete element size. */
            cc_emit_binop(cc, CC_TOK_MINUS, TYPE_INT);
            if (stride != 1) {
                cc_emit8(cc, 0xB9); /* mov ecx, stride */
                cc_emit32(cc, (uint32_t)stride);
                cc_emit8(cc, 0x99); /* cdq */
                cc_emit8(cc, 0xF7);
                cc_emit8(cc, 0xF9); /* idiv ecx */
            }
            cc->expr.type = TYPE_INT;
            cc->expr.struct_index = -1;
            cc_reset_expr_subscript_metadata(cc);
            continue;
        }

        if ((op.type == CC_TOK_PLUS || op.type == CC_TOK_MINUS) &&
            cc_is_object_pointer_type(left_type) && cc_is_integer_scalar_type(right_type)) {
            int32_t stride = left_type == TYPE_PTR ? 1 : left_pointer_stride;
            if (stride <= 0)
                stride = cc_type_size(cc, cc_pointed_object_type(left_type), left_struct_index);
            if (stride <= 0) {
                cc_error(cc, "pointer arithmetic requires a complete pointed-to type");
                return;
            }
            cc_emit_scale_eax_by_stride(cc, stride);
            cc_emit_binop(cc, op.type, TYPE_INT);
            cc->expr.type = left_type;
            cc_seed_pointer_subscript_metadata(cc, left_type, left_struct_index);
            cc->expr.const_qualifiers = left_const_qualifiers & ~CC_CONST_OBJECT;
            if (left_array_rank > 0) {
                cc->expr.elem_size = left_pointer_stride;
                cc->expr.array_rank = left_array_rank;
                cc->expr.dim2 = left_array_dim2;
                cc->expr.array_elem_type = left_array_element_type;
            }
            continue;
        }
        if (op.type == CC_TOK_PLUS && cc_is_integer_scalar_type(left_type) &&
            cc_is_object_pointer_type(right_type)) {
            int32_t stride = right_type == TYPE_PTR ? 1 : right_pointer_stride;
            if (stride <= 0)
                stride = cc_type_size(cc, cc_pointed_object_type(right_type), right_struct_index);
            if (stride <= 0) {
                cc_error(cc, "pointer arithmetic requires a complete pointed-to type");
                return;
            }
            cc_emit_pop_ebx(cc);
            cc_emit8(cc, 0x93); /* xchg eax, ebx: preserve pointer while scaling index */
            cc_emit_scale_eax_by_stride(cc, stride);
            cc_emit8(cc, 0x01);
            cc_emit8(cc, 0xD8); /* add eax, ebx */
            cc->expr.type = right_type;
            cc_seed_pointer_subscript_metadata(cc, right_type, right_struct_index);
            cc->expr.const_qualifiers = right_const_qualifiers & ~CC_CONST_OBJECT;
            if (right_array_rank > 0) {
                cc->expr.elem_size = right_pointer_stride;
                cc->expr.array_rank = right_array_rank;
                cc->expr.dim2 = right_array_dim2;
                cc->expr.array_elem_type = right_array_element_type;
            }
            continue;
        }

        cc_type_t integer_operation_type =
            cc_integer_operation_type(cc, op.type, left_type, right_type);
        cc_emit_binop(cc, op.type, integer_operation_type);
        /* Arithmetic, bitwise, and shift operations keep their integer type.
         * Comparisons and logical operations produce int. */
        if (op.type == CC_TOK_PLUS || op.type == CC_TOK_MINUS || op.type == CC_TOK_STAR ||
            op.type == CC_TOK_SLASH || op.type == CC_TOK_PERCENT || op.type == CC_TOK_AMP ||
            op.type == CC_TOK_BOR || op.type == CC_TOK_BXOR || op.type == CC_TOK_SHL ||
            op.type == CC_TOK_SHR) {
            cc->expr.type = integer_operation_type;
        } else {
            cc->expr.type = TYPE_INT;
        }
        if (left_is_integer_constant && right_is_integer_constant) {
            uint32_t constant_result;
            int constant_result_is_unsigned;
            if (cc_eval_integer_constant_binary(
                    op.type, left_integer_constant, left_integer_constant_is_unsigned,
                    right_integer_constant, right_integer_constant_is_unsigned,
                    integer_operation_type, &constant_result, &constant_result_is_unsigned)) {
                cc_publish_integer_constant_expression(cc, constant_result,
                                                       constant_result_is_unsigned);
            }
        }
    }

    /* Ternary operator ?: (lowest precedence; right-associative).
     * We keep this outside binary-op precedence handling and only allow
     * it when caller accepts lowest-precedence expressions (min_prec <= 1).*/
    while (!cc->error && min_prec <= 1 && cc_lex_peek_type(cc) == CC_TOK_QUESTION) {
        cc_type_t condition_type = cc->expr.type;
        int condition_is_integer_constant = cc->expr.is_integer_constant_expression;
        uint32_t condition_integer_constant = cc->expr.integer_constant_value;
        if (cc_reject_incomplete_simd_row(cc))
            return;
        cc_advance(cc); /* consume ? */

        if (!cc_materialize_scalar_truth(cc, condition_type))
            return;

        /* EAX now holds the condition's normalized scalar truth value. */
        cc_emit8(cc, 0x85);
        cc_emit8(cc, 0xC0); /* test eax, eax */
        uint32_t jz_off = cc->code_pos;
        cc_emit8(cc, 0x0F);
        cc_emit8(cc, 0x84);
        cc_emit32(cc, 0); /* jz <false> placeholder */

        /* Parse true arm. */
        cc_parse_expression(cc, 1);
        cc_type_t true_type = cc->expr.type;
        uint32_t true_const_qualifiers =
            cc_is_object_pointer_type(true_type) ? cc->expr.const_qualifiers & ~CC_CONST_OBJECT : 0;
        int true_signature_erased = cc->expr.function_signature_erased;
        int true_is_null_pointer_constant = cc->expr.is_null_pointer_constant;
        int true_is_integer_constant = cc->expr.is_integer_constant_expression;
        uint32_t true_integer_constant = cc->expr.integer_constant_value;
        int true_integer_constant_is_unsigned = cc->expr.integer_constant_is_unsigned;
        cc_symbol_t *true_function_signatures[CC_MAX_PARAMS];
        int true_function_signature_count = cc->expr.function_signature_count;
        memcpy(true_function_signatures, cc->expr.function_signature_candidates,
               sizeof(*true_function_signatures) * (size_t)true_function_signature_count);

        /* Jump over false arm. */
        uint32_t jmp_off = cc->code_pos;
        cc_emit8(cc, 0xE9);
        cc_emit32(cc, 0); /* jmp <end> placeholder */

        /* False arm starts here. */
        cc_patch_code32(cc, jz_off + 2, (uint32_t)(cc->code_pos - (jz_off + 6)));

        cc_token_t colon = cc_next(cc);
        if (colon.type != CC_TOK_COLON) {
            cc_error(cc, "expected ':' in ternary");
            return;
        }

        /* Parse false arm. Using min_prec=1 keeps right-associative chaining:
         * a ? b : c ? d : e  => a ? b : (c ? d : e).*/
        cc_parse_expression(cc, 1);
        cc_type_t false_type = cc->expr.type;
        uint32_t false_const_qualifiers = cc_is_object_pointer_type(false_type)
                                              ? cc->expr.const_qualifiers & ~CC_CONST_OBJECT
                                              : 0;
        int false_signature_erased = cc->expr.function_signature_erased;
        int false_is_null_pointer_constant = cc->expr.is_null_pointer_constant;
        int false_is_integer_constant = cc->expr.is_integer_constant_expression;
        uint32_t false_integer_constant = cc->expr.integer_constant_value;
        int false_integer_constant_is_unsigned = cc->expr.integer_constant_is_unsigned;
        int false_function_signature_count = cc->expr.function_signature_count;
        cc->expr.direct_lvalue_sym = NULL;
        cc->expr.indirect_lvalue = 0;

        /* Branches skip their sibling's conversion. Emit any true-arm
         * conversion after the false arm, then join the two value paths. */
        if (cc_is_arithmetic_scalar_type(true_type) && cc_is_arithmetic_scalar_type(false_type) &&
            (cc_is_floating_scalar_type(true_type) || cc_is_floating_scalar_type(false_type))) {
            cc_type_t result = cc_promote(cc, true_type, false_type);
            cc_emit_convert_scalar_to_fp(cc, false_type, result, 0);
            if (true_type != result) {
                uint32_t false_done = cc_emit_jmp_placeholder(cc);
                cc_patch_jump(cc, jmp_off + 1);
                cc_emit_convert_scalar_to_fp(cc, true_type, result, 0);
                cc_patch_jump(cc, false_done);
            } else {
                cc_patch_jump(cc, jmp_off + 1);
            }
            cc->expr.type = result;
        } else if (cc_is_wide_integer_type(true_type) || cc_is_wide_integer_type(false_type)) {
            if ((!cc_is_wide_integer_type(true_type) && !cc_is_integer_scalar_type(true_type)) ||
                (!cc_is_wide_integer_type(false_type) && !cc_is_integer_scalar_type(false_type))) {
                cc_error(cc, "wide conditional requires integer arms");
                return;
            }
            if (!cc_is_wide_integer_type(true_type)) {
                uint32_t false_done = cc_emit_jmp_placeholder(cc);
                cc_patch_jump(cc, jmp_off + 1);
                cc_emit_widen_word(cc, true_type, 0);
                cc_patch_jump(cc, false_done);
            } else {
                if (!cc_is_wide_integer_type(false_type))
                    cc_emit_widen_word(cc, false_type, 0);
                cc_patch_jump(cc, jmp_off + 1);
            }
            cc->expr.type = true_type == TYPE_U64 || false_type == TYPE_U64 ? TYPE_U64 : TYPE_I64;
        } else {
            cc_patch_jump(cc, jmp_off + 1);
        }
        if ((cc_is_integer_scalar_type(true_type)) && (cc_is_integer_scalar_type(false_type))) {
            cc->expr.type = cc_promote(cc, true_type, false_type);
        } else if (cc_is_object_pointer_type(true_type) && false_is_null_pointer_constant) {
            cc->expr.type = true_type;
        } else if (true_is_null_pointer_constant && cc_is_object_pointer_type(false_type)) {
            cc->expr.type = false_type;
        }
        if (true_type == TYPE_FUNC_PTR && false_type == TYPE_FUNC_PTR) {
            int true_candidate_index;
            int false_candidate_index;

            for (true_candidate_index = 0; true_candidate_index < true_function_signature_count;
                 true_candidate_index++) {
                for (false_candidate_index = 0;
                     false_candidate_index < false_function_signature_count;
                     false_candidate_index++) {
                    if (!cc_function_pointer_signatures_match(
                            cc, true_function_signatures[true_candidate_index],
                            cc->expr.function_signature_candidates[false_candidate_index])) {
                        cc_error(cc, "conditional function-pointer signatures do not match");
                        return;
                    }
                }
            }
            cc->expr.type = TYPE_FUNC_PTR;
            if (true_function_signature_count == 0 || false_function_signature_count == 0) {
                cc_clear_expr_function_signatures(cc);
            } else {
                for (true_candidate_index = 0; true_candidate_index < true_function_signature_count;
                     true_candidate_index++) {
                    if (!cc_append_expr_function_signature(
                            cc, true_function_signatures[true_candidate_index])) {
                        cc_error(cc, "too many conditional function-pointer candidates");
                        return;
                    }
                }
            }
        } else if (true_type == TYPE_FUNC_PTR && false_is_null_pointer_constant) {
            int true_candidate_index;
            cc->expr.type = TYPE_FUNC_PTR;
            cc_clear_expr_function_signatures(cc);
            for (true_candidate_index = 0; true_candidate_index < true_function_signature_count;
                 true_candidate_index++) {
                if (!cc_append_expr_function_signature(
                        cc, true_function_signatures[true_candidate_index])) {
                    cc_error(cc, "too many conditional function-pointer candidates");
                    return;
                }
            }
        } else if (true_is_null_pointer_constant && false_type == TYPE_FUNC_PTR) {
            cc->expr.type = TYPE_FUNC_PTR;
        } else {
            cc_clear_expr_function_signatures(cc);
        }
        if (cc_is_object_pointer_type(true_type) && cc_is_object_pointer_type(false_type)) {
            cc->expr.function_signature_erased = true_signature_erased && false_signature_erased;
        } else if (cc_is_object_pointer_type(true_type) && false_is_null_pointer_constant) {
            cc->expr.function_signature_erased = true_signature_erased;
        } else if (true_is_null_pointer_constant && cc_is_object_pointer_type(false_type)) {
            cc->expr.function_signature_erased = false_signature_erased;
        } else {
            cc->expr.function_signature_erased = 0;
        }
        cc->expr.const_qualifiers = true_const_qualifiers | false_const_qualifiers;
        cc->expr.is_null_pointer_constant = 0;
        cc->expr.is_integer_constant_expression = 0;
        cc->expr.integer_constant_value = 0;
        cc->expr.integer_constant_is_unsigned = 0;
        if (condition_is_integer_constant && true_is_integer_constant &&
            false_is_integer_constant && (cc_is_integer_scalar_type(cc->expr.type))) {
            if (condition_integer_constant != 0) {
                cc_publish_integer_constant_expression(cc, true_integer_constant,
                                                       true_integer_constant_is_unsigned);
            } else {
                cc_publish_integer_constant_expression(cc, false_integer_constant,
                                                       false_integer_constant_is_unsigned);
            }
        }
        cc->expr.array_object_size = 0;
    }
}

void cc_parse_expression(cc_state_t *cc, int min_prec) {
    int expression_depth;
    if (cc->error)
        return;
    cc->expression_depth++;
    expression_depth = cc->expression_depth;
    cc_parse_expression_impl(cc, min_prec);
    if (!cc->error && cc_has_incomplete_simd_row(cc) &&
        expression_depth != cc->sizeof_simd_row_depth &&
        expression_depth != cc->grouped_simd_row_depth)
        cc_error(cc, "SIMD array row values are not supported");
    cc->expression_depth--;
}
