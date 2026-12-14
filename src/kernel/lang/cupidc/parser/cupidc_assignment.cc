/**
 * @file cupidc_assignment.cc
 * @brief Check assignment targets and emit stores and updates.
 *
 * Direct variables, fields and subscripts share the same checks for
 * writability and scalar conversions.
 */

#include "cupidc_callbacks.h"
#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "cupidc_types.h"
#include "cupidc_values.h"
#include "string.h"

static int cc_is_direct_update_type(cc_type_t type) {
    return cc_is_integer_scalar_type(type) || cc_is_wide_integer_type(type) ||
           cc_is_wide_pointer_type(type) || type == TYPE_PTR || type == TYPE_INT_PTR ||
           type == TYPE_UINT_PTR || type == TYPE_SHORT_PTR || type == TYPE_USHORT_PTR ||
           type == TYPE_CHAR_PTR || type == TYPE_STRUCT_PTR || type == TYPE_FLOAT_PTR ||
           type == TYPE_DOUBLE_PTR || type == TYPE_FLOAT || type == TYPE_DOUBLE ||
           cc_is_simd_value_type(type);
}

static void cc_error_simd_update_target(cc_state_t *cc) {
    cc_error(cc, "SIMD increment or decrement requires a modifiable "
                 "whole-vector lvalue");
}

static void cc_error_simd_assignment_target(cc_state_t *cc) {
    cc_error(cc, "SIMD assignment requires a modifiable whole-vector lvalue");
}

static int cc_validate_variable_update(cc_state_t *cc, cc_symbol_t *sym) {
    if (sym && (sym->const_qualifiers & CC_CONST_OBJECT) && cc_is_simd_value_type(sym->type)) {
        cc_error_simd_update_target(cc);
        return 0;
    }
    if (!sym || sym->is_array ||
        (sym->kind != SYM_LOCAL && sym->kind != SYM_PARAM && sym->kind != SYM_GLOBAL) ||
        !cc_is_direct_update_type(sym->type)) {
        cc_error(cc, "increment or decrement requires a scalar variable");
        return 0;
    }
    if (sym->const_qualifiers & CC_CONST_OBJECT) {
        cc_error(cc, cc_is_object_pointer_type(sym->type)
                         ? "increment or decrement requires a modifiable pointer lvalue"
                         : "increment or decrement requires a modifiable scalar lvalue");
        return 0;
    }
    return 1;
}

static int32_t cc_variable_update_step(cc_state_t *cc, cc_symbol_t *sym) {
    if (sym->type == TYPE_SHORT_PTR || sym->type == TYPE_USHORT_PTR)
        return 2;
    if (sym->type == TYPE_CHAR_PTR || sym->type == TYPE_PTR)
        return 1;
    if (sym->type == TYPE_INT_PTR || sym->type == TYPE_UINT_PTR || sym->type == TYPE_FLOAT_PTR)
        return 4;
    if (sym->type == TYPE_DOUBLE_PTR || cc_is_wide_pointer_type(sym->type))
        return 8;
    if (sym->type == TYPE_STRUCT_PTR) {
        if (sym->struct_index < 0 || sym->struct_index >= cc->struct_count ||
            cc->structs[sym->struct_index].total_size <= 0) {
            cc_error(cc, "struct pointer update requires a complete pointed-to type");
            return 0;
        }
        return cc->structs[sym->struct_index].total_size;
    }
    return 1;
}

static int cc_emit_indirect_scalar_store(cc_state_t *cc, cc_type_t object_type);

/* Update a direct local, parameter, or global variable. A postfix floating or
 * SIMD expression keeps its original payload in XMM2 while XMM0 is updated
 * and stored. The integer path uses the existing stack preservation. */
int cc_emit_variable_update(cc_state_t *cc, cc_symbol_t *sym, int decrement, int preserve_old) {
    if (!cc_validate_variable_update(cc, sym))
        return 0;

    if (cc_is_wide_integer_type(sym->type)) {
        if (sym->kind == SYM_GLOBAL)
            cc_emit_mov_eax_imm(cc, sym->address);
        else
            cc_emit_lea_local(cc, sym->offset);
        cc_emit_movsd_xmm_eax(cc, 0);
        cc->expr.const_qualifiers = sym->const_qualifiers;
        return cc_emit_indirect_update(cc, sym->type, decrement, preserve_old);
    }

    if (cc_is_simd_value_type(sym->type)) {
        if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM)
            cc_emit_movups_xmm_local(cc, 0, sym->offset);
        else
            cc_emit_movups_xmm_disp32(cc, 0, sym->address);

        if (preserve_old)
            cc_emit_movaps_xmm_xmm(cc, 2, 0);
        cc_emit_update_xmm0_vector(cc, sym->type, decrement);

        if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM)
            cc_emit_movups_local_xmm(cc, 0, sym->offset);
        else
            cc_emit_movups_disp32_xmm(cc, 0, sym->address);
        if (preserve_old)
            cc_emit_movaps_xmm_xmm(cc, 0, 2);
    } else if (sym->type == TYPE_FLOAT || sym->type == TYPE_DOUBLE) {
        int is_double = sym->type == TYPE_DOUBLE;
        if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
            if (is_double)
                cc_emit_movsd_xmm_local(cc, 0, sym->offset);
            else
                cc_emit_movss_xmm_local(cc, 0, sym->offset);
        } else {
            if (is_double)
                cc_emit_movsd_xmm_disp32(cc, 0, sym->address);
            else
                cc_emit_movss_xmm_disp32(cc, 0, sym->address);
        }

        if (preserve_old)
            cc_emit_movaps_xmm_xmm(cc, 2, 0);
        cc_emit_update_xmm0_scalar(cc, is_double, decrement);

        if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
            if (is_double)
                cc_emit_movsd_local_xmm(cc, 0, sym->offset);
            else
                cc_emit_movss_local_xmm(cc, 0, sym->offset);
        } else {
            cc_emit8(cc, is_double ? 0xF2 : 0xF3);
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x11);
            cc_emit8(cc, 0x05); /* movss/movsd [disp32], xmm0 */
            cc_emit32(cc, sym->address);
        }

        if (preserve_old)
            cc_emit_movaps_xmm_xmm(cc, 0, 2);
    } else {
        int32_t update_step = cc_variable_update_step(cc, sym);
        if (update_step <= 0)
            return 0;
        if (cc_is_halfword_type(sym->type)) {
            cc_emit_load_halfword_symbol(cc, sym);
        } else if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
            cc_emit_load_local(cc, sym->offset);
        } else {
            cc_emit8(cc, 0xA1);
            cc_emit32(cc, sym->address);
        }

        if (preserve_old)
            cc_emit_push_eax(cc);
        if (update_step == 1) {
            cc_emit8(cc, decrement ? 0x48 : 0x40); /* dec/inc eax */
        } else {
            cc_emit8(cc, decrement ? 0x2D : 0x05); /* sub/add eax, imm32 */
            cc_emit32(cc, (uint32_t)update_step);
        }

        if (cc_is_halfword_type(sym->type)) {
            cc_emit_store_halfword_symbol(cc, sym);
        } else if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
            cc_emit_store_local(cc, sym->offset);
        } else {
            cc_emit8(cc, 0xA3);
            cc_emit32(cc, sym->address);
        }
        if (preserve_old)
            cc_emit_pop_eax(cc);
    }

    cc->expr.type = sym->type;
    cc->expr.const_qualifiers = sym->const_qualifiers & ~CC_CONST_OBJECT;
    return 1;
}

/* Word-sized integer loads retain the address in EDX and the value in EAX.
 * Wide integer, floating and SIMD loads keep the address in EAX and the value
 * in XMM0. Each path stores once and preserves the original value for postfix. */
int cc_emit_indirect_update(cc_state_t *cc, cc_type_t object_type, int decrement,
                            int preserve_old) {
    if ((cc->expr.const_qualifiers & CC_CONST_OBJECT) && cc_is_simd_value_type(object_type)) {
        cc_error_simd_update_target(cc);
        return 0;
    }
    if ((cc->expr.const_qualifiers & CC_CONST_OBJECT) &&
        cc_is_arithmetic_scalar_type(object_type)) {
        cc_error(cc, "increment or decrement requires a modifiable scalar lvalue");
        return 0;
    }
    if (cc_is_integer_scalar_type(object_type)) {
        /* The scalar load retained the evaluated destination in EDX. EAX is the
         * already loaded integer, so postfix saves its exact normalized value. */
        if (preserve_old)
            cc_emit_push_eax(cc);
        cc_emit8(cc, 0x89);
        cc_emit8(cc, 0xC3);                    /* mov ebx, eax */
        cc_emit8(cc, decrement ? 0x4B : 0x43); /* dec/inc ebx */
        cc_emit8(cc, 0x89);
        cc_emit8(cc, 0xD0); /* mov eax, edx */
        if (!cc_emit_indirect_scalar_store(cc, object_type))
            return 0;
        cc_emit8(cc, 0x89);
        cc_emit8(cc, 0xD8); /* mov eax, ebx */
        if (cc_is_halfword_type(object_type))
            cc_emit_normalize_halfword(cc, object_type);
        else if (object_type == TYPE_CHAR) {
            cc_emit8(cc, 0x25);
            cc_emit32(cc, 0xffu); /* and eax, 255 */
        }
        if (preserve_old)
            cc_emit_pop_eax(cc);
        cc->expr.type = object_type;
        cc->expr.indirect_lvalue = 0;
        cc->expr.direct_lvalue_sym = NULL;
        cc->expr.simd_lane = 0;
        cc->expr.const_qualifiers = 0;
        return 1;
    }
    if (object_type != TYPE_FLOAT && object_type != TYPE_DOUBLE &&
        !cc_is_simd_value_type(object_type) && !cc_is_wide_integer_type(object_type)) {
        cc_error(cc, "indirect increment or decrement is not supported");
        return 0;
    }

    cc_emit_push_eax(cc);
    if (preserve_old)
        cc_emit_movaps_xmm_xmm(cc, 2, 0);
    if (cc_is_simd_value_type(object_type)) {
        cc_emit_update_xmm0_vector(cc, object_type, decrement);
    } else if (cc_is_wide_integer_type(object_type)) {
        cc_emit_mov_eax_imm(cc, 1);
        cc_emit_integer_xmm_op(cc, 0x6E, 1, 0);                    /* movd xmm1, eax */
        cc_emit_integer_xmm_op(cc, decrement ? 0xFB : 0xD4, 0, 1); /* psubq/paddq */
    } else {
        cc_emit_update_xmm0_scalar(cc, object_type == TYPE_DOUBLE, decrement);
    }
    cc_emit_pop_eax(cc);
    if (cc_is_simd_value_type(object_type))
        cc_emit_movups_eax_xmm(cc, 0);
    else if (!cc_emit_indirect_scalar_store(cc, object_type))
        return 0;
    if (preserve_old)
        cc_emit_movaps_xmm_xmm(cc, 0, 2);

    cc->expr.type = object_type;
    cc->expr.indirect_lvalue = 0;
    cc->expr.direct_lvalue_sym = NULL;
    cc->expr.simd_lane = 0;
    cc->expr.const_qualifiers = 0;
    return 1;
}

void cc_error_update_target(cc_state_t *cc) {
    if (cc->expr.simd_lane) {
        cc_error(cc, "SIMD lane increment or decrement is not supported");
    } else if (cc_is_simd_value_type(cc->expr.type)) {
        cc_error_simd_update_target(cc);
    } else if (cc->expr.indirect_lvalue) {
        cc_error(cc, "indirect increment or decrement is not supported");
    } else {
        cc_error(cc, "increment or decrement requires a scalar variable");
    }
}

/* Assignment Parsing */

static cc_token_type_t cc_compound_binary_operator(cc_token_type_t op) {
    switch (op) {
        case CC_TOK_PLUSEQ:
            return CC_TOK_PLUS;
        case CC_TOK_MINUSEQ:
            return CC_TOK_MINUS;
        case CC_TOK_STAREQ:
            return CC_TOK_STAR;
        case CC_TOK_SLASHEQ:
            return CC_TOK_SLASH;
        case CC_TOK_PERCENTEQ:
            return CC_TOK_PERCENT;
        case CC_TOK_ANDEQ:
            return CC_TOK_AMP;
        case CC_TOK_OREQ:
            return CC_TOK_BOR;
        case CC_TOK_XOREQ:
            return CC_TOK_BXOR;
        case CC_TOK_SHLEQ:
            return CC_TOK_SHL;
        case CC_TOK_SHREQ:
            return CC_TOK_SHR;
        default:
            return CC_TOK_ERROR;
    }
}

int cc_is_assignment_op(cc_token_type_t t) {
    return t == CC_TOK_EQ || cc_compound_binary_operator(t) != CC_TOK_ERROR;
}

int cc_coerce_fp_assignment(cc_state_t *cc, cc_type_t target_type) {
    if (!cc_is_arithmetic_scalar_type(cc->expr.type)) {
        cc_error(cc, "FP assignment type mismatch"
                     " (no implicit conversion from this source type)");
        return 0;
    }
    cc_emit_convert_scalar_to_fp(cc, cc->expr.type, target_type, 0);
    cc->expr.type = target_type;
    return 1;
}

/* Combine integer EAX with floating RHS XMM0 before converting for storage. */
static int cc_emit_integer_fp_compound(cc_state_t *cc, cc_type_t target_type, cc_type_t source_type,
                                       cc_token_type_t operation) {
    uint8_t opcode = cc_fp_arithmetic_opcode(cc_compound_binary_operator(operation));
    if (!opcode) {
        cc_error(cc, "integer floating compound requires +=, -=, *=, or /=");
        return 0;
    }
    cc_emit_convert_scalar_to_fp(cc, target_type, source_type, 1);
    cc_emit_sse_scalar_op(cc, source_type == TYPE_DOUBLE, opcode, 1, 0);
    cc_emit_movaps_xmm_xmm(cc, 0, 1);
    cc_coerce_fp_to_integer(cc, target_type, source_type);
    return 1;
}

/* Load one scalar object through the address in EAX. Integer values stay in
 * EAX. Floating values use XMM0, which is the private compiler's scalar lane. */
int cc_emit_indirect_scalar_load(cc_state_t *cc, cc_type_t object_type) {
    int struct_index = cc->expr.struct_index;

    if (cc_is_integer_scalar_type(object_type)) {
        cc_emit8(cc, 0x89);
        cc_emit8(cc, 0xC2); /* mov edx, eax: retained lvalue address */
    }
    if (cc_is_halfword_type(object_type)) {
        cc_emit_deref_halfword(cc, object_type);
    } else if (object_type == TYPE_CHAR) {
        cc_emit_deref_byte(cc);
    } else if (object_type == TYPE_FLOAT) {
        cc_emit_movss_xmm_eax(cc, 0);
    } else if (object_type == TYPE_DOUBLE || cc_is_wide_integer_type(object_type)) {
        cc_emit_movsd_xmm_eax(cc, 0);
    } else if (object_type == TYPE_INT || object_type == TYPE_UINT ||
               cc_is_object_pointer_type(object_type) || object_type == TYPE_FUNC_PTR) {
        cc_emit_deref_dword(cc);
    } else {
        cc_error(cc, "indirect load requires a supported scalar object");
        return 0;
    }
    cc->expr.type = object_type;
    cc->expr.direct_lvalue_sym = NULL;
    cc_seed_pointer_subscript_metadata(cc, object_type, struct_index);
    return 1;
}

/* Store one scalar through the address in EAX. Integer and pointer payloads
 * arrive in EBX because EAX owns the address. Floating payloads stay in XMM0. */
static int cc_emit_indirect_scalar_store(cc_state_t *cc, cc_type_t object_type) {
    if (cc_is_halfword_type(object_type)) {
        cc_emit_store_halfword_ptr(cc);
    } else if (object_type == TYPE_CHAR) {
        cc_emit_store_byte_ptr(cc);
    } else if (object_type == TYPE_FLOAT) {
        cc_emit_movss_eax_xmm(cc, 0);
    } else if (object_type == TYPE_DOUBLE || cc_is_wide_integer_type(object_type)) {
        cc_emit_movsd_eax_xmm(cc, 0);
    } else if (object_type == TYPE_INT || object_type == TYPE_UINT ||
               cc_is_object_pointer_type(object_type) || object_type == TYPE_FUNC_PTR) {
        cc_emit_store_dword_ptr(cc);
    } else {
        cc_error(cc, "indirect store requires a supported scalar object");
        return 0;
    }
    cc->expr.type = object_type;
    return 1;
}

static int cc_finish_wide_compound(cc_state_t *cc, cc_token_type_t op, cc_type_t object_type,
                                   cc_type_t rhs) {
    cc_token_type_t operator_type = cc_compound_binary_operator(op);
    if (cc_is_floating_scalar_type(rhs)) {
        uint8_t opcode = cc_fp_arithmetic_opcode(operator_type);
        if (!opcode) {
            cc_error(cc,
                     "wide integer compound with a floating operand requires +=, -=, *=, or /=");
            return 0;
        }
        cc_emit_convert_scalar_to_fp(cc, object_type, rhs, 1);
        cc_emit_sse_scalar_op(cc, rhs == TYPE_DOUBLE, opcode, 1, 0);
        cc_emit_movaps_xmm_xmm(cc, 0, 1);
        cc->expr.type = rhs;
    } else {
        cc_emit_wide_xmm_binary(cc, operator_type, object_type, rhs);
    }
    return !cc->error && cc_coerce_wide_integer(cc, object_type, cc->expr.type);
}

/* Load the destination address without releasing its slot. */
static void emit_peek_saved_address(cc_state_t *cc) {
    cc_emit8(cc, 0x8B);
    cc_emit8(cc, 0x04);
    cc_emit8(cc, 0x24); /* mov eax, [esp] */
}

static int cc_validate_const_assignment(cc_state_t *cc, cc_type_t type, uint32_t qualifiers) {
    if (!(qualifiers & CC_CONST_OBJECT))
        return 1;
    if (cc_is_object_pointer_type(type) || type == TYPE_FUNC_PTR) {
        cc_error(cc, "assignment requires a modifiable pointer lvalue");
        return 0;
    }
    if (cc_is_arithmetic_scalar_type(type)) {
        cc_error(cc, cc_is_integer_scalar_type(type)
                         ? "assignment requires a modifiable integer lvalue"
                         : "assignment requires a modifiable scalar lvalue");
        return 0;
    }
    return 1;
}

/* Finish an assignment whose destination address is already saved on the
 * stack. The address is evaluated once, including for compound assignment. */
int cc_finish_indirect_assignment(cc_state_t *cc, cc_type_t object_type, cc_token_type_t op,
                                  const char *fp_operator_error,
                                  int function_pointer_signature_handle) {
    if (!cc_validate_const_assignment(cc, object_type, cc->expr.const_qualifiers))
        return 0;
    if (cc_is_wide_integer_type(object_type)) {
        cc_parse_expression(cc, 1);
        if (cc->error)
            return 0;
        cc_type_t rhs = cc->expr.type;
        if (op == CC_TOK_EQ) {
            if (!cc_coerce_wide_integer(cc, object_type, rhs))
                return 0;
        } else {
            if (!cc_is_floating_scalar_type(rhs) && !cc_prepare_wide_rhs(cc, object_type, rhs))
                return 0;
            emit_peek_saved_address(cc);
            cc_emit_movsd_xmm_eax(cc, 1);
            if (!cc_finish_wide_compound(cc, op, object_type, rhs))
                return 0;
        }
        cc_emit_pop_eax(cc);
        return cc_emit_indirect_scalar_store(cc, object_type);
    }

    int is_fp = object_type == TYPE_FLOAT || object_type == TYPE_DOUBLE;

    if (is_fp) {
        int is_compound = op == CC_TOK_PLUSEQ || op == CC_TOK_MINUSEQ || op == CC_TOK_STAREQ ||
                          op == CC_TOK_SLASHEQ;
        int is_double = object_type == TYPE_DOUBLE;
        uint8_t op_byte = 0;

        if (op != CC_TOK_EQ && !is_compound) {
            cc_error(cc, op == CC_TOK_PERCENTEQ
                             ? "remainder compound assignment requires an integer lvalue"
                             : fp_operator_error);
            return 0;
        }

        cc_parse_expression(cc, 1);
        if (!cc_coerce_fp_assignment(cc, object_type))
            return 0;

        if (is_compound) {
            cc_emit8(cc, 0x83);
            cc_emit8(cc, 0xEC);
            cc_emit8(cc, 0x08); /* sub esp, 8 */
            if (is_double)
                cc_emit_movsd_esp_xmm(cc, 0);
            else
                cc_emit_movss_esp_xmm(cc, 0);

            cc_emit8(cc, 0x8B);
            cc_emit8(cc, 0x44);
            cc_emit8(cc, 0x24);
            cc_emit8(cc, 0x08); /* mov eax, [esp + 8] */
            if (!cc_emit_indirect_scalar_load(cc, object_type))
                return 0;
            if (is_double)
                cc_emit_movsd_xmm_esp(cc, 1);
            else
                cc_emit_movss_xmm_esp(cc, 1);
            cc_emit8(cc, 0x83);
            cc_emit8(cc, 0xC4);
            cc_emit8(cc, 0x08); /* add esp, 8 */

            switch (op) {
                case CC_TOK_PLUSEQ:
                    op_byte = 0x58;
                    break;
                case CC_TOK_MINUSEQ:
                    op_byte = 0x5C;
                    break;
                case CC_TOK_STAREQ:
                    op_byte = 0x59;
                    break;
                case CC_TOK_SLASHEQ:
                    op_byte = 0x5E;
                    break;
                default:
                    break;
            }
            cc_emit_sse_scalar_op(cc, is_double, op_byte, 0, 1);
        }

        cc_emit_pop_eax(cc);
        return cc_emit_indirect_scalar_store(cc, object_type);
    }

    if (op != CC_TOK_EQ) {
        emit_peek_saved_address(cc);
        if (!cc_emit_indirect_scalar_load(cc, object_type))
            return 0;
        cc_emit_push_eax(cc);
    }

    cc_parse_expression(cc, 1);
    if (cc->error)
        return 0;
    cc_type_t rhs = cc->expr.type;
    int wide_compound =
        op != CC_TOK_EQ && cc_is_integer_scalar_type(object_type) && cc_is_wide_integer_type(rhs);
    if (wide_compound) {
        cc_emit_pop_eax(cc);
        cc_emit_widen_word(cc, object_type, 1);
        if (!cc_finish_wide_compound(cc, op, object_type, rhs))
            return 0;
    } else if (!cc_coerce_integer_assignment(cc, object_type, rhs, op)) {
        return 0;
    }
    if (object_type == TYPE_FUNC_PTR && function_pointer_signature_handle >= 0) {
        if (op != CC_TOK_EQ) {
            cc_error(cc, "function-pointer assignment requires plain =");
            return 0;
        }
        if (!cc_validate_function_pointer_assignment_value_handle(
                cc, function_pointer_signature_handle))
            return 0;
    }
    if (op != CC_TOK_EQ && !wide_compound) {
        if (cc_is_integer_scalar_type(object_type) && cc_is_floating_scalar_type(rhs)) {
            cc_emit_pop_eax(cc);
            if (!cc_emit_integer_fp_compound(cc, object_type, rhs, op))
                return 0;
        } else {
            cc_type_t operation_type =
                cc_integer_operation_type(cc, op, object_type, cc->expr.type);
            cc_emit_pop_ebx(cc);
            cc_emit_word_operation(cc, cc_compound_binary_operator(op), operation_type);
        }
    }

    cc_emit8(cc, 0x89);
    cc_emit8(cc, 0xC3); /* mov ebx, eax */
    cc_emit_pop_eax(cc);
    return cc_emit_indirect_scalar_store(cc, object_type);
}

static void cc_store_integer_symbol(cc_state_t *cc, cc_symbol_t *sym) {
    if (cc_is_wide_integer_type(sym->type)) {
        if (sym->kind == SYM_GLOBAL)
            cc_emit_movsd_disp32_xmm(cc, 0, sym->address);
        else if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM)
            cc_emit_movsd_local_xmm(cc, 0, sym->offset);
        else
            cc_error(cc, "wide integer assignment requires an object");
    } else if (cc_is_halfword_type(sym->type)) {
        cc_emit_store_halfword_symbol(cc, sym);
    } else if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
        cc_emit_store_local(cc, sym->offset);
    } else if (sym->kind == SYM_GLOBAL) {
        cc_emit8(cc, 0xA3); /* mov [addr], eax */
        cc_emit32(cc, sym->address);
    }
}

static void cc_emit_wide_symbol_compound(cc_state_t *cc, cc_symbol_t *sym, cc_token_type_t op,
                                         cc_type_t rhs) {
    int frame_object = sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM;
    if (sym->is_array || (!frame_object && sym->kind != SYM_GLOBAL)) {
        cc_error(cc, "wide integer assignment requires an object");
        return;
    }
    if (!cc_is_floating_scalar_type(rhs) && !cc_prepare_wide_rhs(cc, sym->type, rhs))
        return;
    if (cc_is_wide_integer_type(sym->type)) {
        if (frame_object)
            cc_emit_movsd_xmm_local(cc, 1, sym->offset);
        else
            cc_emit_movsd_xmm_disp32(cc, 1, sym->address);
    } else {
        if (cc_is_halfword_type(sym->type))
            cc_emit_load_halfword_symbol(cc, sym);
        else if (frame_object)
            cc_emit_load_local(cc, sym->offset);
        else {
            cc_emit8(cc, 0xA1); /* mov eax, [addr] */
            cc_emit32(cc, sym->address);
        }
        cc_emit_widen_word(cc, sym->type, 1);
    }
    if (cc_finish_wide_compound(cc, op, sym->type, rhs))
        cc_store_integer_symbol(cc, sym);
}

/* Parse assignment: var = expr, var += expr, *ptr = expr, arr[i] = expr */
void cc_parse_assignment(cc_state_t *cc, const char *name) {
    cc_symbol_t *sym = cc_sym_find(cc, name);
    cc_symbol_t *assignment_targets[CC_MAX_PARAMS];
    int assignment_target_count = 0;
    if (!sym) {
        cc_error(cc, "undefined variable in assignment");
        return;
    }
    if ((sym->const_qualifiers & CC_CONST_OBJECT) && cc_is_simd_value_type(sym->type)) {
        cc_error_simd_assignment_target(cc);
        return;
    }

    cc_token_t op = cc_next(cc); /* consume =, +=, etc. */
    if (!cc_validate_const_assignment(cc, sym->type, sym->const_qualifiers))
        return;

    cc_parse_expression(cc, 1);
    if (cc->error)
        return;
    if (cc_is_wide_integer_type(sym->type) || cc_is_wide_integer_type(cc->expr.type)) {
        if (op.type != CC_TOK_EQ) {
            if (!cc_is_floating_scalar_type(sym->type)) {
                cc_emit_wide_symbol_compound(cc, sym, op.type, cc->expr.type);
                return;
            }
            if (!cc_coerce_fp_assignment(cc, sym->type))
                return;
        }
    }
    if (!cc_coerce_integer_assignment(cc, sym->type, cc->expr.type, op.type))
        return;
    if (cc_is_wide_integer_type(sym->type)) {
        cc_store_integer_symbol(cc, sym);
        return;
    }

    if (sym->type == TYPE_FUNC_PTR) {
        if (op.type != CC_TOK_EQ) {
            cc_error(cc, "function-pointer assignment requires plain =");
            return;
        }
        if (!cc_validate_function_pointer_assignment_value(cc, sym))
            return;
        if (!cc->expr.is_null_pointer_constant && !cc->expr.function_signature_erased &&
            cc->expr.type == TYPE_FUNC_PTR) {
            assignment_target_count = cc->expr.function_signature_count;
            memcpy(assignment_targets, cc->expr.function_signature_candidates,
                   sizeof(*assignment_targets) * (size_t)assignment_target_count);
        }
    }

    /* SIMD assignment path - MOVUPS xmm0 to the 16-byte destination.
     * Plain '=' and the four arithmetic compound ops (+=, -=, *=, /=) are
     * supported via the packed-vector instructions ADDPS/ADDPD etc.
     * RHS must be the same SIMD type - no implicit conversions across
     * float4/double2.  Locals, params, and globals are all valid targets;
     * struct fields are not (would need l-value address computation).
     *    float4 s;
     *    s = _mm_add_ps(a, b);     // plain assign
     *    s += other_v4;            // compound, packed-add
     */
    if (sym->type == TYPE_FLOAT4 || sym->type == TYPE_DOUBLE2) {
        int simd_compound = (op.type == CC_TOK_PLUSEQ || op.type == CC_TOK_MINUSEQ ||
                             op.type == CC_TOK_STAREQ || op.type == CC_TOK_SLASHEQ);
        if (op.type != CC_TOK_EQ && !simd_compound) {
            cc_error(cc, "SIMD compound op must be +=, -=, *=, or /=");
            return;
        }
        if (cc->expr.type != sym->type) {
            cc_error(cc, "SIMD assignment type mismatch");
            return;
        }

        int is_pd = (sym->type == TYPE_DOUBLE2);

        /* Compound: combine current value with RHS using packed op. */
        if (simd_compound) {
            /* Spill RHS (XMM0) into a 16-byte stack slot. */
            cc_emit8(cc, 0x83);
            cc_emit8(cc, 0xEC);
            cc_emit8(cc, 0x10); /* sub esp, 16 */
            /* MOVUPS [esp], xmm0 : 0F 11 04 24 */
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x11);
            cc_emit8(cc, 0x04);
            cc_emit8(cc, 0x24);

            /* Load current LHS into XMM0. */
            if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
                cc_emit_movups_xmm_local(cc, 0, sym->offset);
            } else if (sym->kind == SYM_GLOBAL) {
                /* MOVUPS xmm0, [disp32] : 0F 10 05 dd dd dd dd */
                cc_emit8(cc, 0x0F);
                cc_emit8(cc, 0x10);
                cc_emit8(cc, 0x05);
                cc_emit32(cc, sym->address);
            } else {
                cc_error(cc, "SIMD compound on unsupported symbol kind");
                return;
            }

            /* Reload spilled RHS into XMM1 and free slot. */
            /* MOVUPS xmm1, [esp] : 0F 10 0C 24 */
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x10);
            cc_emit8(cc, 0x0C);
            cc_emit8(cc, 0x24);
            cc_emit8(cc, 0x83);
            cc_emit8(cc, 0xC4);
            cc_emit8(cc, 0x10); /* add esp, 16 */

            /* Packed op: XMM0 = XMM0 OP XMM1.
             * ADDPS/SUBPS/MULPS/DIVPS: 0F (58|5C|59|5E) /r
             * ADDPD/SUBPD/MULPD/DIVPD: 66 0F same opcode /r*/
            uint8_t op_byte = 0;
            switch (op.type) {
                case CC_TOK_PLUSEQ:
                    op_byte = 0x58;
                    break;
                case CC_TOK_MINUSEQ:
                    op_byte = 0x5C;
                    break;
                case CC_TOK_STAREQ:
                    op_byte = 0x59;
                    break;
                case CC_TOK_SLASHEQ:
                    op_byte = 0x5E;
                    break;
                default:
                    break;
            }
            if (is_pd)
                cc_emit8(cc, 0x66);
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, op_byte);
            cc_emit8(cc, 0xC1); /* mod=11, reg=0(xmm0), r/m=1(xmm1) */
        }

        if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
            cc_emit_movups_local_xmm(cc, 0, sym->offset);
        } else if (sym->kind == SYM_GLOBAL) {
            /* MOVUPS [disp32], xmm0 : 0F 11 05 dd dd dd dd */
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x11);
            cc_emit8(cc, 0x05);
            cc_emit32(cc, sym->address);
        } else {
            cc_error(cc, "SIMD assignment to unsupported symbol kind");
        }
        return;
    }

    /* FP assignment path - store XMM0 to the destination.  Plain '=' and
     * the four arithmetic compound ops (+=, -=, *=, /=) are supported.
     * Bitwise/shift compound ops are rejected on FP types.  Implicit
     * promotion of the RHS when it differs from the target's FP type.*/
    if (sym->type == TYPE_FLOAT || sym->type == TYPE_DOUBLE) {
        int is_compound_fp = (op.type == CC_TOK_PLUSEQ || op.type == CC_TOK_MINUSEQ ||
                              op.type == CC_TOK_STAREQ || op.type == CC_TOK_SLASHEQ);
        if (op.type != CC_TOK_EQ && !is_compound_fp) {
            cc_error(cc, op.type == CC_TOK_PERCENTEQ
                             ? "remainder compound assignment requires an integer lvalue"
                             : "bitwise/shift compound assignment not valid on FP types");
            return;
        }
        /* Coerce RHS into the destination's FP type when possible. */
        if (!cc_coerce_fp_assignment(cc, sym->type))
            return;

        int is_double = (sym->type == TYPE_DOUBLE);

        /* Compound FP: combine current value of sym with the RHS already in
         * XMM0.  Sequence: spill RHS, load LHS into XMM0, reload RHS into
         * XMM1, op XMM0,XMM1, store.  All four ops use XMM0 as accumulator
         * (XMM0 := XMM0 op XMM1) which matches the natural read direction
         * for both commutative (+,*) and non-commutative (-,/) cases.*/
        if (is_compound_fp) {
            /* Spill RHS (currently in XMM0). 8-byte slot keeps ESP aligned. */
            cc_emit8(cc, 0x83);
            cc_emit8(cc, 0xEC);
            cc_emit8(cc, 0x08); /* sub esp, 8 */
            if (is_double)
                cc_emit_movsd_esp_xmm(cc, 0);
            else
                cc_emit_movss_esp_xmm(cc, 0);

            /* Load current value of sym into XMM0. */
            if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
                if (is_double)
                    cc_emit_movsd_xmm_local(cc, 0, sym->offset);
                else
                    cc_emit_movss_xmm_local(cc, 0, sym->offset);
            } else if (sym->kind == SYM_GLOBAL) {
                if (is_double)
                    cc_emit_movsd_xmm_disp32(cc, 0, sym->address);
                else
                    cc_emit_movss_xmm_disp32(cc, 0, sym->address);
            } else {
                cc_error(cc, "FP compound on unsupported symbol kind");
                return;
            }

            /* Reload spilled RHS into XMM1, drop spill slot. */
            if (is_double)
                cc_emit_movsd_xmm_esp(cc, 1);
            else
                cc_emit_movss_xmm_esp(cc, 1);
            cc_emit8(cc, 0x83);
            cc_emit8(cc, 0xC4);
            cc_emit8(cc, 0x08); /* add esp, 8 */

            uint8_t op_byte = 0;
            switch (op.type) {
                case CC_TOK_PLUSEQ:
                    op_byte = 0x58;
                    break;
                case CC_TOK_MINUSEQ:
                    op_byte = 0x5C;
                    break;
                case CC_TOK_STAREQ:
                    op_byte = 0x59;
                    break;
                case CC_TOK_SLASHEQ:
                    op_byte = 0x5E;
                    break;
                default:
                    break; /* unreachable */
            }
            cc_emit_sse_scalar_op(cc, is_double, op_byte, 0, 1);
        }

        if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
            if (is_double)
                cc_emit_movsd_local_xmm(cc, 0, sym->offset);
            else
                cc_emit_movss_local_xmm(cc, 0, sym->offset);
        } else if (sym->kind == SYM_GLOBAL) {
            /* MOVSS/MOVSD [disp32], xmm0: prefix + 0F 11 /0 + mod=00,r/m=101 */
            cc_emit8(cc, is_double ? 0xF2 : 0xF3);
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x11);
            cc_emit8(cc, 0x05); /* mod=00, reg=0, r/m=101 (disp32) */
            cc_emit32(cc, sym->address);
        }
        return;
    }

    /* Handle compound assignment */
    if (op.type != CC_TOK_EQ) {
        cc_type_t source_type = cc->expr.type;
        int floating_rhs =
            cc_is_integer_scalar_type(sym->type) && cc_is_floating_scalar_type(source_type);
        if (cc_is_object_pointer_type(sym->type) &&
            (op.type == CC_TOK_PLUSEQ || op.type == CC_TOK_MINUSEQ)) {
            int32_t stride;
            if (!cc_is_integer_scalar_type(cc->expr.type)) {
                cc_error(cc, "pointer compound assignment requires an integer index");
                return;
            }
            stride = cc_variable_update_step(cc, sym);
            if (stride <= 0)
                return;
            cc_emit_scale_eax_by_stride(cc, stride);
        }
        if (!floating_rhs)
            cc_emit_push_eax(cc);
        if (cc_is_halfword_type(sym->type)) {
            cc_emit_load_halfword_symbol(cc, sym);
        } else if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
            cc_emit_load_local(cc, sym->offset);
        } else if (sym->kind == SYM_GLOBAL) {
            cc_emit8(cc, 0xA1);
            cc_emit32(cc, sym->address);
        }
        if (floating_rhs) {
            if (!cc_emit_integer_fp_compound(cc, sym->type, source_type, op.type))
                return;
        } else {
            cc_type_t operation_type =
                cc_integer_operation_type(cc, op.type, sym->type, source_type);
            cc_emit8(cc, 0x89);
            cc_emit8(cc, 0xC3); /* mov ebx, eax (current val) */
            cc_emit_pop_eax(cc);
            cc_emit_word_operation(cc, cc_compound_binary_operator(op.type), operation_type);
        }
    }

    cc_store_integer_symbol(cc, sym);
    if (assignment_target_count > 0)
        (void)cc_apply_function_pointer_initializer_candidates(cc, sym, assignment_targets,
                                                               assignment_target_count);
}

/* Parse pointer dereference assignment: *expr = val */
void cc_parse_deref_assignment(cc_state_t *cc) {
    /* Parse the pointer expression once and keep its target address. */
    cc_parse_primary(cc);
    if (cc_reject_incomplete_simd_row(cc))
        return;
    cc_type_t ptr_type = cc->expr.type;
    cc_type_t object_type = cc_pointed_object_type(ptr_type);
    cc_token_t op;

    if (object_type == TYPE_VOID) {
        cc_error(cc, "dereference assignment requires a supported pointer");
        return;
    }

    op = cc_next(cc);
    if (!cc_is_assignment_op(op.type)) {
        cc_error(cc, "expected assignment operator after dereference");
        return;
    }

    cc_emit_push_eax(cc);
    cc->expr.const_qualifiers >>= 1;
    (void)cc_finish_indirect_assignment(
        cc, object_type, op.type, "bitwise or shift compound assignment requires an integer lvalue",
        -1);
}

void cc_emit_scale_eax_by_stride(cc_state_t *cc, int32_t stride) {
    if (stride <= 1) {
        return;
    }
    if (stride == 2) {
        cc_emit8(cc, 0xC1);
        cc_emit8(cc, 0xE0);
        cc_emit8(cc, 0x01); /* shl eax, 1 */
        return;
    }
    if (stride == 4) {
        cc_emit8(cc, 0xC1);
        cc_emit8(cc, 0xE0);
        cc_emit8(cc, 0x02); /* shl eax, 2 */
        return;
    }
    cc_emit8(cc, 0x69);
    cc_emit8(cc, 0xC0);
    cc_emit32(cc, (uint32_t)stride); /* imul eax, eax, stride */
}

void cc_parse_call_result_subscript_mutation(cc_state_t *cc) {
    cc_type_t pointer_type = cc->expr.type;
    cc_type_t object_type = cc_pointed_object_type(pointer_type);
    uint32_t qualifiers = cc->expr.const_qualifiers >> 1;

    if (pointer_type == TYPE_PTR || pointer_type == TYPE_FUNC_PTR ||
        (!cc_is_integer_scalar_type(object_type) && !cc_is_wide_integer_type(object_type) &&
         !cc_is_floating_scalar_type(object_type))) {
        cc_error(cc, "indexed call result assignment requires a pointer to a supported scalar");
        return;
    }

    cc_emit_push_eax(cc);
    if (!cc_parse_runtime_subscript_index(cc))
        return;
    cc_expect(cc, CC_TOK_RBRACK);
    if (cc->error)
        return;
    cc_token_type_t op = cc_advance(cc);
    if (!cc_is_assignment_op(op) && op != CC_TOK_PLUSPLUS && op != CC_TOK_MINUSMINUS) {
        cc_error(cc, "expected assignment or update after call result subscript");
        return;
    }

    cc_emit_scale_eax_by_stride(cc, cc_type_size(cc, object_type, -1));
    cc_emit_pop_ebx(cc);
    cc_emit8(cc, 0x01);
    cc_emit8(cc, 0xD8); /* add eax, ebx */
    cc->expr.const_qualifiers = qualifiers;
    if (op == CC_TOK_PLUSPLUS || op == CC_TOK_MINUSMINUS) {
        if (cc_emit_indirect_scalar_load(cc, object_type))
            (void)cc_emit_indirect_update(cc, object_type, op == CC_TOK_MINUSMINUS, 0);
        return;
    }

    cc_emit_push_eax(cc);
    (void)cc_finish_indirect_assignment(
        cc, object_type, op, "bitwise or shift compound assignment requires an integer lvalue", -1);
}

/* EAX starts as the address of a record. Consume a member lvalue chain and
 * leave EAX at the selected scalar or aggregate slot. Array fields require
 * one index, after which traversal may continue through a record element. */
int cc_parse_member_lvalue_chain(cc_state_t *cc, int struct_index, cc_type_t *leaf_type,
                                 int *leaf_function_pointer_signature_handle,
                                 uint32_t *leaf_qualifiers) {
    cc_type_t current_type = TYPE_STRUCT;
    int current_struct_index = struct_index;
    int current_function_pointer_signature_handle = -1;

    while (cc_lex_peek_type(cc) == CC_TOK_DOT || cc_lex_peek_type(cc) == CC_TOK_ARROW) {
        cc_field_t *field;
        cc_token_t field_token;

        cc_advance(cc); /* consume . or -> */
        field_token = cc_next(cc);
        if (field_token.type != CC_TOK_IDENT) {
            cc_error(cc, "expected field");
            return 0;
        }
        field = cc_find_field(cc, current_struct_index, field_token.text);
        if (field == NULL) {
            cc_error(cc, "unknown field");
            return 0;
        }
        if (field->offset > 0) {
            cc_emit8(cc, 0x05);
            cc_emit32(cc, (uint32_t)field->offset);
        }

        current_type = field->type;
        *leaf_qualifiers = field->const_qualifiers | (*leaf_qualifiers & CC_CONST_OBJECT);
        current_struct_index = field->struct_index;
        current_function_pointer_signature_handle = field->function_pointer_signature_handle;
        if (field->array_count > 0 || cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
            if (field->array_count == 0) {
                cc_type_t element = cc_pointed_object_type(current_type);
                if (element == TYPE_VOID || current_type == TYPE_PTR ||
                    current_type == TYPE_FUNC_PTR) {
                    cc_error(cc, "indexed field requires an object pointer");
                    return 0;
                }
                cc_emit_deref_dword(cc);
                *leaf_qualifiers >>= 1;
                current_type = element;
                current_function_pointer_signature_handle = -1;
            }
            int32_t stride = cc_type_size(cc, current_type, current_struct_index);
            if (!cc_match(cc, CC_TOK_LBRACK)) {
                cc_error(cc, "array field assignment requires an index");
                return 0;
            }
            cc_emit_push_eax(cc);
            if (!cc_parse_runtime_subscript_index(cc))
                return 0;
            cc_emit_scale_eax_by_stride(cc, stride);
            cc_emit_pop_ebx(cc);
            cc_emit8(cc, 0x01);
            cc_emit8(cc, 0xD8); /* add eax, ebx */
            cc_expect(cc, CC_TOK_RBRACK);
            if (cc->error)
                return 0;
            if (current_type == TYPE_STRUCT_PTR &&
                (cc_lex_peek_type(cc) == CC_TOK_DOT || cc_lex_peek_type(cc) == CC_TOK_ARROW)) {
                cc_emit_deref_dword(cc);
                *leaf_qualifiers >>= 1;
                continue;
            }
            if (current_type == TYPE_STRUCT &&
                (cc_lex_peek_type(cc) == CC_TOK_DOT || cc_lex_peek_type(cc) == CC_TOK_ARROW))
                continue;
            break;
        }

        if (current_type == TYPE_STRUCT_PTR &&
            (cc_lex_peek_type(cc) == CC_TOK_DOT || cc_lex_peek_type(cc) == CC_TOK_ARROW)) {
            cc_emit_deref_dword(cc);
            *leaf_qualifiers >>= 1;
            continue;
        }
        if (current_type == TYPE_STRUCT &&
            (cc_lex_peek_type(cc) == CC_TOK_DOT || cc_lex_peek_type(cc) == CC_TOK_ARROW))
            continue;
        break;
    }

    if (cc_is_simd_value_type(current_type) &&
        (cc_lex_peek_type(cc) == CC_TOK_PLUSPLUS || cc_lex_peek_type(cc) == CC_TOK_MINUSMINUS)) {
        cc_error(cc, "SIMD record-field increment or decrement is not supported");
        return 0;
    }

    *leaf_type = current_type;
    if (leaf_function_pointer_signature_handle)
        *leaf_function_pointer_signature_handle = current_function_pointer_signature_handle;
    return 1;
}

/* Parse array subscript assignment: arr[i]=val, arr[i].f=val, arr[i][j]=val */
void cc_parse_subscript_assignment(cc_state_t *cc, const char *name) {
    cc_symbol_t *sym = cc_sym_find(cc, name);
    if (!sym) {
        cc_error(cc, "undefined array");
        return;
    }

    if (!sym->is_array && !cc_is_object_pointer_type(sym->type)) {
        cc_error(cc, "subscript requires a pointer or array");
        return;
    }

    if (!cc_parse_runtime_subscript_index(cc))
        return;

    int function_pointer_signature_handle = -1;
    cc_type_t elem_type = sym->is_array ? sym->array_elem_type : cc_pointed_object_type(sym->type);
    if (sym->is_array && elem_type == TYPE_FUNC_PTR)
        function_pointer_signature_handle = sym->function_pointer_signature_handle;
    if (elem_type == TYPE_VOID)
        elem_type = TYPE_INT;
    int is_fp = elem_type == TYPE_FLOAT || elem_type == TYPE_DOUBLE;
    int is_simd = elem_type == TYPE_FLOAT4 || elem_type == TYPE_DOUBLE2;
    int elem_size = sym->is_array && sym->array_elem_size > 0
                        ? sym->array_elem_size
                        : cc_type_size(cc, elem_type, sym->struct_index);
    if (elem_size <= 0) {
        cc_error(cc, "subscript requires a complete element type");
        return;
    }
    int array_rank_remaining = sym->is_array && sym->array_rank > 0 ? sym->array_rank - 1 : 0;

    cc_emit_scale_eax_by_stride(cc, elem_size);

    /* Compute address = base + scaled_index */
    cc_emit_push_eax(cc);

    if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
        if (sym->is_array) {
            cc_emit_lea_local(cc, sym->offset);
        } else {
            cc_emit_load_local(cc, sym->offset);
        }
    } else if (sym->kind == SYM_GLOBAL) {
        if (sym->is_array) {
            cc_emit_mov_eax_imm(cc, sym->address);
        } else {
            cc_emit8(cc, 0xA1);
            cc_emit32(cc, sym->address);
        }
    }

    cc_emit_pop_ebx(cc);
    cc_emit8(cc, 0x01);
    cc_emit8(cc, 0xD8); /* add eax, ebx */

    cc_expect(cc, CC_TOK_RBRACK);

    uint32_t destination_qualifiers = sym->const_qualifiers >> !sym->is_array;

    /* Determine final store type */
    int is_char = (sym->type == TYPE_CHAR_PTR || sym->type == TYPE_CHAR);

    /* Handle struct array element member chains, including array fields whose
     * elements are records: arr[i].field[j].member = value. */
    if ((elem_type == TYPE_STRUCT || sym->type == TYPE_STRUCT_PTR) &&
        (cc_lex_peek_type(cc) == CC_TOK_DOT || cc_lex_peek_type(cc) == CC_TOK_ARROW)) {
        int si = sym->struct_index;
        if (!cc_parse_member_lvalue_chain(cc, si, &elem_type, &function_pointer_signature_handle,
                                          &destination_qualifiers))
            return;
        is_char = elem_type == TYPE_CHAR;
        is_fp = elem_type == TYPE_FLOAT || elem_type == TYPE_DOUBLE;
        is_simd = elem_type == TYPE_FLOAT4 || elem_type == TYPE_DOUBLE2;
    }
    /* Handle 2D/3D char array second subscript: arr[i][j] = val */
    else if (is_char && array_rank_remaining > 0 && cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
        cc_advance(cc); /* consume '[' */
        cc_emit_push_eax(cc);
        if (!cc_parse_runtime_subscript_index(cc))
            return;
        /* For 3D char arrays, the middle stride (dim2) scales the second
         * subscript. For pure 2D, inner is char (1 byte) and no scale.*/
        if (sym->array_dim2 > 0) {
            int j_stride = sym->array_dim2;
            if (j_stride == 1) {
                /* no scaling */
            } else if (j_stride == 2) {
                cc_emit8(cc, 0xC1);
                cc_emit8(cc, 0xE0);
                cc_emit8(cc, 0x01);
            } else if (j_stride == 4) {
                cc_emit8(cc, 0xC1);
                cc_emit8(cc, 0xE0);
                cc_emit8(cc, 0x02);
            } else {
                cc_emit8(cc, 0x69);
                cc_emit8(cc, 0xC0);
                cc_emit32(cc, (uint32_t)j_stride);
            }
        }
        cc_emit_pop_ebx(cc);
        cc_emit8(cc, 0x01);
        cc_emit8(cc, 0xD8); /* add eax, ebx */
        cc_expect(cc, CC_TOK_RBRACK);
        array_rank_remaining--;
        is_char = 1;
        /* Optional third subscript for 3D char arrays. */
        if (array_rank_remaining > 0 && cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
            cc_advance(cc);
            cc_emit_push_eax(cc);
            if (!cc_parse_runtime_subscript_index(cc))
                return;
            /* Innermost is char (1 byte) - no scaling. */
            cc_emit_pop_ebx(cc);
            cc_emit8(cc, 0x01);
            cc_emit8(cc, 0xD8);
            cc_expect(cc, CC_TOK_RBRACK);
            array_rank_remaining--;
        }
    }
    /* Descend through remaining floating or SIMD array rows. */
    else if ((is_fp || is_simd || cc_is_halfword_type(elem_type) ||
              cc_is_wide_integer_type(elem_type)) &&
             array_rank_remaining > 0 && cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
        int scalar_size = cc_type_size(cc, elem_type, -1);
        int j_stride = sym->array_dim2 > 0 ? sym->array_dim2 : scalar_size;
        cc_advance(cc);
        cc_emit_push_eax(cc);
        if (!cc_parse_runtime_subscript_index(cc))
            return;
        if (j_stride == 2) {
            cc_emit8(cc, 0xC1);
            cc_emit8(cc, 0xE0);
            cc_emit8(cc, 0x01);
        } else if (j_stride == 4) {
            cc_emit8(cc, 0xC1);
            cc_emit8(cc, 0xE0);
            cc_emit8(cc, 0x02);
        } else if (j_stride > 1) {
            cc_emit8(cc, 0x69);
            cc_emit8(cc, 0xC0);
            cc_emit32(cc, (uint32_t)j_stride);
        }
        cc_emit_pop_ebx(cc);
        cc_emit8(cc, 0x01);
        cc_emit8(cc, 0xD8);
        cc_expect(cc, CC_TOK_RBRACK);
        array_rank_remaining--;

        if (array_rank_remaining > 0 && cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
            cc_advance(cc);
            cc_emit_push_eax(cc);
            if (!cc_parse_runtime_subscript_index(cc))
                return;
            if (scalar_size == 2) {
                cc_emit8(cc, 0xC1);
                cc_emit8(cc, 0xE0);
                cc_emit8(cc, 0x01);
            } else if (scalar_size == 4) {
                cc_emit8(cc, 0xC1);
                cc_emit8(cc, 0xE0);
                cc_emit8(cc, 0x02);
            } else if (scalar_size > 1) {
                cc_emit8(cc, 0x69);
                cc_emit8(cc, 0xC0);
                cc_emit32(cc, (uint32_t)scalar_size);
            }
            cc_emit_pop_ebx(cc);
            cc_emit8(cc, 0x01);
            cc_emit8(cc, 0xD8);
            cc_expect(cc, CC_TOK_RBRACK);
            array_rank_remaining--;
        }
    }
    /* Handle 2D/3D int array second subscript */
    else if (!is_char && !is_fp && !is_simd && array_rank_remaining > 0 &&
             cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
        cc_advance(cc); /* consume '[' */
        cc_emit_push_eax(cc);
        if (!cc_parse_runtime_subscript_index(cc))
            return;
        /* For 3D int arrays, scale by dim2 (middle stride). Pure 2D scales
         * by 4 (a row of 32-bit ints).*/
        int j_stride = (sym->array_dim2 > 0) ? sym->array_dim2 : 4;
        if (j_stride == 4) {
            cc_emit8(cc, 0xC1);
            cc_emit8(cc, 0xE0);
            cc_emit8(cc, 0x02); /* shl eax, 2 */
        } else if (j_stride == 1) {
            /* no scaling */
        } else if (j_stride == 2) {
            cc_emit8(cc, 0xC1);
            cc_emit8(cc, 0xE0);
            cc_emit8(cc, 0x01);
        } else {
            cc_emit8(cc, 0x69);
            cc_emit8(cc, 0xC0);
            cc_emit32(cc, (uint32_t)j_stride);
        }
        cc_emit_pop_ebx(cc);
        cc_emit8(cc, 0x01);
        cc_emit8(cc, 0xD8); /* add eax, ebx */
        cc_expect(cc, CC_TOK_RBRACK);
        array_rank_remaining--;
        is_char = 0;
        /* Optional third subscript for 3D int arrays. Innermost stride = 4. */
        if (array_rank_remaining > 0 && cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
            cc_advance(cc);
            cc_emit_push_eax(cc);
            if (!cc_parse_runtime_subscript_index(cc))
                return;
            cc_emit8(cc, 0xC1);
            cc_emit8(cc, 0xE0);
            cc_emit8(cc, 0x02); /* shl eax, 2 */
            cc_emit_pop_ebx(cc);
            cc_emit8(cc, 0x01);
            cc_emit8(cc, 0xD8);
            cc_expect(cc, CC_TOK_RBRACK);
            array_rank_remaining--;
        }
    }

    if (array_rank_remaining > 0) {
        if (is_simd && (cc_lex_peek_type(cc) == CC_TOK_PLUSPLUS ||
                        cc_lex_peek_type(cc) == CC_TOK_MINUSMINUS)) {
            cc_error(cc, "SIMD array row values are not supported");
        } else {
            cc_error(cc, is_simd ? "SIMD array assignment requires every subscript"
                                 : "array assignment requires every subscript");
        }
        return;
    }

    if (elem_type == TYPE_FUNC_PTR && function_pointer_signature_handle >= 0 &&
        cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
        cc_emit_deref_dword(cc);
        cc->expr.type = TYPE_FUNC_PTR;
        cc_set_expr_function_signature_handle(cc, function_pointer_signature_handle);
        if (cc_emit_retained_postfix_call(cc, function_pointer_signature_handle) &&
            cc_match(cc, CC_TOK_LBRACK))
            cc_parse_call_result_subscript_mutation(cc);
        return;
    }

    if ((destination_qualifiers & CC_CONST_OBJECT) && is_simd) {
        cc_token_type_t mutation = cc_lex_peek_type(cc);
        if (mutation == CC_TOK_PLUSPLUS || mutation == CC_TOK_MINUSMINUS)
            cc_error_simd_update_target(cc);
        else if (cc_is_assignment_op(mutation))
            cc_error_simd_assignment_target(cc);
        else
            cc_error(cc, "expected assignment operator");
        return;
    }

    if (cc_lex_peek_type(cc) == CC_TOK_PLUSPLUS || cc_lex_peek_type(cc) == CC_TOK_MINUSMINUS) {
        int decrement = cc_advance(cc) == CC_TOK_MINUSMINUS;
        if (!is_fp && !is_simd && !cc_is_integer_scalar_type(elem_type) &&
            !cc_is_wide_integer_type(elem_type)) {
            cc_error(cc, "indirect increment or decrement is not supported");
            return;
        }
        if (is_simd) {
            cc_emit_movups_xmm_eax(cc, 0);
            cc->expr.type = elem_type;
        } else if (!cc_emit_indirect_scalar_load(cc, elem_type)) {
            return;
        }
        cc->expr.indirect_lvalue = 1;
        cc->expr.const_qualifiers = destination_qualifiers;
        if (!cc_emit_indirect_update(cc, elem_type, decrement, 0))
            return;
        return;
    }

    cc_emit_push_eax(cc); /* save computed address */

    /* Expect = or compound assignment */
    cc_token_t assign_op = cc_next(cc);
    if (!cc_is_assignment_op(assign_op.type)) {
        cc_error(cc, "expected assignment operator");
        return;
    }

    if (is_simd) {
        int is_compound_simd = assign_op.type == CC_TOK_PLUSEQ ||
                               assign_op.type == CC_TOK_MINUSEQ ||
                               assign_op.type == CC_TOK_STAREQ || assign_op.type == CC_TOK_SLASHEQ;
        if (assign_op.type != CC_TOK_EQ && !is_compound_simd) {
            cc_error(cc, "SIMD array compound assignment supports only +=, -=, *=, and /=");
            return;
        }

        cc_parse_expression(cc, 1);
        if (cc->expr.type != elem_type) {
            cc_error(cc, elem_type == TYPE_FLOAT4
                             ? "float4 array assignment requires a float4 value"
                             : "double2 array assignment requires a double2 value");
            return;
        }

        if (is_compound_simd) {
            uint8_t op_byte = 0;
            cc_intr_spill_xmm0(cc);
            cc_emit8(cc, 0x8B);
            cc_emit8(cc, 0x44);
            cc_emit8(cc, 0x24);
            cc_emit8(cc, 0x10); /* mov eax, [esp + 16] */
            cc_emit_movups_xmm_eax(cc, 0);
            cc_intr_restore_xmm1(cc);

            switch (assign_op.type) {
                case CC_TOK_PLUSEQ:
                    op_byte = 0x58;
                    break;
                case CC_TOK_MINUSEQ:
                    op_byte = 0x5C;
                    break;
                case CC_TOK_STAREQ:
                    op_byte = 0x59;
                    break;
                case CC_TOK_SLASHEQ:
                    op_byte = 0x5E;
                    break;
                default:
                    break;
            }
            cc_intr_emit_op_rr(cc, elem_type == TYPE_DOUBLE2 ? 0x66 : 0x00, op_byte, 0, 1, -1);
        }

        cc_emit_pop_eax(cc);
        cc_emit_movups_eax_xmm(cc, 0);
        cc->expr.type = elem_type;
        return;
    }

    cc->expr.const_qualifiers = destination_qualifiers;
    if (is_fp || cc_is_integer_scalar_type(elem_type) || cc_is_wide_integer_type(elem_type)) {
        (void)cc_finish_indirect_assignment(
            cc, elem_type, assign_op.type,
            "bitwise/shift compound assignment not valid on FP arrays", -1);
        return;
    }

    if (elem_type == TYPE_FUNC_PTR && function_pointer_signature_handle >= 0) {
        (void)cc_finish_indirect_assignment(
            cc, elem_type, assign_op.type,
            "bitwise or shift compound assignment requires an integer lvalue",
            function_pointer_signature_handle);
        return;
    }

    if (!cc_validate_const_assignment(cc, elem_type, destination_qualifiers))
        return;

    if (assign_op.type != CC_TOK_EQ) {
        /* Compound assignment: load current value from [address] first */
        /* address is on the stack - peek at it */
        cc_emit8(cc, 0x8B);
        cc_emit8(cc, 0x04);
        cc_emit8(cc, 0x24); /* mov eax, [esp] */
        if (is_char) {
            cc_emit_deref_byte(cc);
        } else {
            cc_emit_deref_dword(cc);
        }
        cc_emit_push_eax(cc); /* push current value */
    }

    cc_parse_expression(cc, 1);

    if (!cc_coerce_integer_assignment(cc, elem_type, cc->expr.type, assign_op.type))
        return;

    if (assign_op.type != CC_TOK_EQ) {
        cc_type_t operation_type =
            cc_integer_operation_type(cc, assign_op.type, elem_type, cc->expr.type);
        /* Pop old value into ebx, apply operation */
        cc_emit_pop_ebx(cc);
        cc_emit_word_operation(cc, cc_compound_binary_operator(assign_op.type), operation_type);
    }

    /* EAX = value, stack = address */
    cc_emit8(cc, 0x89);
    cc_emit8(cc, 0xC3);  /* mov ebx, eax */
    cc_emit_pop_eax(cc); /* eax = address */

    if (is_char) {
        cc_emit_store_byte_ptr(cc);
    } else {
        cc_emit_store_dword_ptr(cc);
    }
}
