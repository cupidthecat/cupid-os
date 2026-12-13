/**
 * @file cupidc_primary.cc
 * @brief Parse literals, unary operators, casts and postfix expressions.
 *
 * A primary expression can lead into a chain of calls, member selections and
 * subscripts. Each step updates the type for the next one.
 */

#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "cupidc_types.h"
#include "cupidc_values.h"
#include "string.h"

void cc_parse_primary(cc_state_t *cc) {
    if (cc->error)
        return;

    cc_reset_expr_subscript_metadata(cc);
    cc->expr.indirect_lvalue = 0;
    cc->expr.direct_lvalue_sym = NULL;
    cc_clear_expr_callable_provenance(cc);
    cc->expr.simd_lane = 0;
    cc->expr.const_qualifiers = 0;
    cc_token_t tok = cc_next(cc);
    int address_of_array_element = 0;
    int address_of_member = 0;

    switch (tok.type) {
        case CC_TOK_WIDE_NUMBER: {
            uint32_t words[2] = {(uint32_t)tok.int_value, tok.int_high};
            uint32_t addr = cc_emit_data_bytes(cc, (const uint8_t *)words, 8);
            cc_emit_movsd_xmm_disp32(cc, 0, addr);
            cc->expr.type = tok.int_is_unsigned ? TYPE_U64 : TYPE_I64;
            break;
        }

        case CC_TOK_NUMBER:
            cc_emit_mov_eax_imm(cc, (uint32_t)tok.int_value);
            cc->expr.type = tok.int_is_unsigned ? TYPE_UINT : TYPE_INT;
            cc_publish_integer_constant_expression(cc, (uint32_t)tok.int_value,
                                                   tok.int_is_unsigned);
            break;

        case CC_TOK_FLIT: {
            /* Emit the raw bits into the data segment and load them
             * into XMM0 via MOVSS (float) or MOVSD (double).  XMM0 is the
             * "FP accumulator" mirroring EAX for the integer path.*/
            if (tok.flit_bits == 32) {
                float f = (float)tok.fval;
                uint8_t bytes[4];
                memcpy(bytes, &f, 4);
                uint32_t addr = cc_emit_data_bytes(cc, bytes, 4);
                cc_emit_movss_xmm_disp32(cc, 0, addr);
                cc->expr.type = TYPE_FLOAT;
            } else {
                double d = tok.fval;
                uint8_t bytes[8];
                memcpy(bytes, &d, 8);
                uint32_t addr = cc_emit_data_bytes(cc, bytes, 8);
                cc_emit_movsd_xmm_disp32(cc, 0, addr);
                cc->expr.type = TYPE_DOUBLE;
            }
            break;
        }

        case CC_TOK_CHAR_LIT:
            cc_emit_mov_eax_imm(cc, (uint32_t)tok.int_value);
            cc->expr.type = TYPE_CHAR;
            cc_publish_integer_constant_expression(cc, (uint32_t)tok.int_value, 0);
            break;

        case CC_TOK_STRING: {
            /* ISO C section 6.4.5p5 adjacent string literal concatenation:
             * "foo" "bar" parses as a single literal "foobar".*/
            uint32_t str_addr = cc_emit_adjacent_string_literal(cc, tok);
            if (str_addr == 0) {
                return;
            }
            cc_emit_mov_eax_imm(cc, str_addr);
            cc->expr.type = TYPE_CHAR_PTR;
            break;
        }

        case CC_TOK_IDENT:
            if (cc_lex_peek_type(cc) != CC_TOK_LPAREN) {
                cc_symbol_t *sym = cc_sym_find(cc, tok.text);
                if (sym && !sym->is_array && sym->type != TYPE_STRUCT &&
                    (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM || sym->kind == SYM_GLOBAL)) {
                    cc->expr.direct_lvalue_sym = sym;
                }
                if (sym)
                    cc->expr.const_qualifiers = sym->const_qualifiers << (sym->is_array != 0);
            }
            cc_parse_ident_expr(cc);
            break;

        case CC_TOK_SIZEOF: {
            /* sizeof(type) or sizeof(*ptr) */
            cc_expect(cc, CC_TOK_LPAREN);
            int32_t size = 0;
            cc_token_t p = cc_lex_peek(cc);

            if (p.type == CC_TOK_STAR) {
                int deref_count = 0;
                while (cc_lex_peek_type(cc) == CC_TOK_STAR) {
                    cc_advance(cc);
                    deref_count++;
                }
                cc_token_t id = cc_next(cc);
                if (id.type != CC_TOK_IDENT) {
                    cc_error(cc, "sizeof: expected identifier after *");
                } else {
                    cc_symbol_t *sym = cc_sym_find(cc, id.text);
                    if (!sym) {
                        cc_error(cc, "sizeof: undefined symbol");
                    } else {
                        size = cc_sizeof_symbol_deref(cc, sym, deref_count);
                        if (size <= 0)
                            cc_error(cc, "sizeof: invalid dereference");
                    }
                }
            } else if (cc_is_type_or_typedef(cc, p)) {
                cc_type_t t = cc_parse_type(cc);
                int si = cc->declarator.struct_index;
                int type_array_count = cc->declarator.array_count;
                size = cc_type_size(cc, t, si);
                if (t == TYPE_STRUCT && !cc_struct_is_complete(cc, si))
                    cc_error(cc, "sizeof: incomplete struct");
                if (!cc->error && type_array_count > 0) {
                    int32_t array_size;
                    if (!cc_checked_array_bytes(cc, type_array_count, size, &array_size))
                        break;
                    size = array_size;
                }
            } else {
                uint32_t saved_code_pos = cc->code_pos;
                uint32_t saved_data_pos = cc->data_pos;
                int saved_sym_count = cc->sym_count;
                int saved_struct_count = cc->struct_count;
                int saved_local_offset = cc->local_offset;
                int saved_max_local_offset = cc->max_local_offset;
                int saved_scope_start = cc->scope_start;
                int saved_param_count = cc->param_count;
                int saved_patch_count = cc->patch_count;
                int saved_label_count = cc->label_count;
                int saved_control_depth = cc->control_depth;
                int saved_statement_depth = cc->statement_depth;
                uint32_t saved_entry_offset = cc->entry_offset;
                int saved_has_entry = cc->has_entry;
                int saved_typedef_count = cc->typedef_count;
                int saved_in_top_level = cc->in_top_level;
                int saved_main_called = cc->main_called_top_level;
                int saved_last_type_struct_index = cc->declarator.struct_index;
                cc_type_t operand_type;
                int operand_struct_index;
                int operand_array_object_size;

                /* Type-check the operand, then discard every emission side effect.
                 * A diagnostic from the operand remains active. A raw SIMD row may
                 * reach this exact expression boundary because sizeof does not decay
                 * an array operand. Recursive operators and calls still reject it. */
                int saved_sizeof_simd_row_depth = cc->sizeof_simd_row_depth;
                cc->sizeof_simd_row_depth = cc->expression_depth + 1;
                cc_parse_expression(cc, 1);
                cc->sizeof_simd_row_depth = saved_sizeof_simd_row_depth;
                operand_type = cc->expr.type;
                operand_struct_index = cc->expr.struct_index;
                operand_array_object_size = cc->expr.array_object_size;
                cc->code_pos = saved_code_pos;
                cc->data_pos = saved_data_pos;
                cc->sym_count = saved_sym_count;
                cc->struct_count = saved_struct_count;
                cc->local_offset = saved_local_offset;
                cc->max_local_offset = saved_max_local_offset;
                cc->scope_start = saved_scope_start;
                cc->param_count = saved_param_count;
                cc->patch_count = saved_patch_count;
                cc->label_count = saved_label_count;
                cc->control_depth = saved_control_depth;
                cc->statement_depth = saved_statement_depth;
                cc->entry_offset = saved_entry_offset;
                cc->has_entry = saved_has_entry;
                cc->typedef_count = saved_typedef_count;
                cc->in_top_level = saved_in_top_level;
                cc->main_called_top_level = saved_main_called;
                cc->declarator.struct_index = saved_last_type_struct_index;

                if (!cc->error) {
                    size = operand_array_object_size > 0
                               ? operand_array_object_size
                               : cc_type_size(cc, operand_type, operand_struct_index);
                    if (size <= 0)
                        cc_error(cc, "sizeof: operand has no object size");
                }
            }
            cc_expect(cc, CC_TOK_RPAREN);
            if (cc->error)
                break;
            if (size < 0)
                size = 0;
            cc_emit_mov_eax_imm(cc, (uint32_t)size);
            cc->expr.type = TYPE_UINT;
            cc->expr.struct_index = -1;
            cc->expr.indirect_lvalue = 0;
            cc->expr.direct_lvalue_sym = NULL;
            cc_reset_expr_subscript_metadata(cc);
            cc_clear_expr_callable_provenance(cc);
            cc_publish_integer_constant_expression(cc, (uint32_t)size, 1);
            break;
        }

        case CC_TOK_LPAREN: {
            /* Check for type cast: (int)expr, (char*)expr, (struct Foo*)expr */
            cc_token_t p = cc_lex_peek(cc);
            if (cc_is_type_or_typedef(cc, p)) {
                cc_type_t cast_type = cc_parse_type(cc);
                int cast_si = cc->declarator.struct_index;
                int cast_array_count = cc->declarator.array_count;
                uint32_t cast_const_qualifiers =
                    cc_is_object_pointer_type(cast_type)
                        ? cc->declarator.const_qualifiers & ~CC_CONST_OBJECT
                        : 0;
                cc_expect(cc, CC_TOK_RPAREN);
                cc_parse_primary(cc);
                if (cc_reject_incomplete_simd_row(cc))
                    break;
                cc_type_t src_type = cc->expr.type;
                int source_is_integer_constant = cc->expr.is_integer_constant_expression;
                uint32_t source_integer_constant = cc->expr.integer_constant_value;
                if (cc_is_halfword_type(cast_type) && !cc_is_integer_scalar_type(src_type) &&
                    !cc_is_wide_integer_type(src_type) && src_type != TYPE_FLOAT &&
                    src_type != TYPE_DOUBLE && !cc_is_object_pointer_type(src_type) &&
                    src_type != TYPE_FUNC_PTR) {
                    cc_error(
                        cc,
                        "halfword cast requires an arithmetic scalar or explicit address value");
                    break;
                }
                /* Integer <-> float <-> double explicit casts. Character values use
                 * the same EAX representation as integers after byte loads, so their
                 * FP conversions use the scalar integer CVT instructions too. */
                if (cc_is_wide_integer_type(src_type) || cc_is_wide_integer_type(cast_type)) {
                    if (cast_type != TYPE_VOID && !cc_coerce_wide_integer(cc, cast_type, src_type))
                        break;
                } else if (src_type != cast_type) {
                    if (cc_is_integer_scalar_type(cast_type) &&
                        cc_is_floating_scalar_type(src_type)) {
                        cc_coerce_fp_to_integer(cc, cast_type, src_type);
                    } else if (cast_type == TYPE_UINT && !cc_is_integer_scalar_type(src_type) &&
                               !cc_is_object_pointer_type(src_type) && src_type != TYPE_FUNC_PTR) {
                        cc_error(cc,
                                 "conversion to unsigned requires a scalar word or floating value");
                        break;
                    } else if ((src_type == TYPE_FLOAT || src_type == TYPE_DOUBLE) &&
                               (cc_is_object_pointer_type(cast_type) ||
                                cast_type == TYPE_FUNC_PTR)) {
                        cc_error(cc, "floating to pointer conversion is not supported");
                        break;
                    } else if (cc_is_arithmetic_scalar_type(src_type) &&
                               cc_is_floating_scalar_type(cast_type)) {
                        cc_emit_convert_scalar_to_fp(cc, src_type, cast_type, 0);
                    }
                    /* Any other type transition (int<->ptr, float<->ptr, etc.) is
                     * a pure retag; the bit pattern in EAX is reused as-is.  FP
                     * to/from pointer via a cast is NOT supported - intermediate
                     * (int) cast is required.*/
                }
                if (cast_array_count > 0) {
                    cc_error(cc, "cast target cannot be an array type");
                    break;
                }
                if (cc_is_halfword_type(cast_type) && !cc_is_floating_scalar_type(src_type))
                    cc_emit_normalize_halfword(cc, cast_type);
                cc_seed_pointer_subscript_metadata(cc, cast_type, cast_si);
                cc->expr.const_qualifiers = cast_const_qualifiers;
                cc->expr.type = cast_type;
                cc->expr.struct_index = cast_si;
                cc->expr.direct_lvalue_sym = NULL;
                cc_clear_expr_callable_provenance(cc);
                cc->expr.function_signature_erased = cast_type == TYPE_PTR;
                if (source_is_integer_constant && (cc_is_integer_scalar_type(cast_type))) {
                    uint32_t cast_value = source_integer_constant;
                    if (cast_type == TYPE_CHAR)
                        cast_value &= 0xffu;
                    else if (cc_is_halfword_type(cast_type)) {
                        cast_value &= 0xffffu;
                        if (cast_type == TYPE_SHORT && (cast_value & 0x8000u) != 0)
                            cast_value |= 0xffff0000u;
                    }
                    cc_publish_integer_constant_expression(cc, cast_value, cast_type == TYPE_UINT);
                }
                cc->expr.indirect_lvalue = 0;
            } else {
                int saved_sizeof_simd_row_depth = cc->sizeof_simd_row_depth;
                int saved_grouped_simd_row_depth = cc->grouped_simd_row_depth;
                if (cc->sizeof_simd_row_depth == cc->expression_depth)
                    cc->sizeof_simd_row_depth = cc->expression_depth + 1;
                cc->grouped_simd_row_depth = cc->expression_depth + 1;
                cc_parse_expression(cc, 1);
                cc->grouped_simd_row_depth = saved_grouped_simd_row_depth;
                cc->sizeof_simd_row_depth = saved_sizeof_simd_row_depth;
                cc_expect(cc, CC_TOK_RPAREN);
            }
            break;
        }

        case CC_TOK_STAR: {
            /* Dereference: *expr */
            cc_parse_primary(cc);
            if (cc_reject_incomplete_simd_row(cc))
                break;
            cc_type_t ptr_type = cc->expr.type;
            if (ptr_type == TYPE_FUNC_PTR) {
                /* C permits an explicit dereference before calling a function pointer.
                 * The pointer value is already the callable address. */
                cc->expr.indirect_lvalue = 0;
                cc->expr.direct_lvalue_sym = NULL;
                break;
            }
            cc_type_t object_type = cc_pointed_object_type(ptr_type);
            if (object_type == TYPE_VOID) {
                cc_error(cc, "dereference requires a supported pointer");
                return;
            }
            cc->expr.const_qualifiers >>= 1;
            (void)cc_emit_indirect_scalar_load(cc, object_type);
            cc->expr.indirect_lvalue = 1;
            cc->expr.direct_lvalue_sym = NULL;
            break;
        }

        case CC_TOK_AMP: {
            /* Address-of: grouped direct designators, &var, &record.field, or
             * &pointer->field. */
            int grouping_depth = 0;
            while (cc_match(cc, CC_TOK_LPAREN))
                grouping_depth++;
            cc_token_t id = cc_next(cc);
            if (id.type != CC_TOK_IDENT) {
                cc_error(cc, "expected variable after &");
                return;
            }
            cc_symbol_t *sym = cc_sym_find(cc, id.text);
            if (!sym) {
                cc_error(cc, "undefined variable for &");
                return;
            }
            while (grouping_depth > 0) {
                cc_expect(cc, CC_TOK_RPAREN);
                grouping_depth--;
            }
            if (cc->error)
                return;
            if (sym->kind == SYM_FUNC || sym->kind == SYM_KERNEL) {
                (void)cc_emit_function_address_value(cc, sym);
                cc->expr.struct_index = sym->struct_index;
                cc->expr.direct_lvalue_sym = NULL;
                cc->expr.indirect_lvalue = 0;
                cc->expr.simd_lane = 0;
                break;
            }
            if (sym->type == TYPE_FLOAT4 || sym->type == TYPE_DOUBLE2 ||
                (sym->is_array &&
                 (sym->array_elem_type == TYPE_FLOAT4 || sym->array_elem_type == TYPE_DOUBLE2))) {
                cc_error(cc, "SIMD pointer expressions are not supported");
                return;
            }
            cc_token_type_t designator = cc_lex_peek_type(cc);
            address_of_member = designator == CC_TOK_DOT || designator == CC_TOK_ARROW;
            cc->expr.const_qualifiers = sym->const_qualifiers << (designator != CC_TOK_ARROW);
            if (designator == CC_TOK_ARROW) {
                if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
                    cc_emit_load_local(cc, sym->offset);
                } else if (sym->kind == SYM_GLOBAL) {
                    cc_emit8(cc, 0xA1);
                    cc_emit32(cc, sym->address);
                } else {
                    cc_error(cc, "cannot take address of function member");
                    return;
                }
            } else if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
                cc_emit_lea_local(cc, sym->offset);
            } else if (sym->kind == SYM_GLOBAL) {
                cc_emit_mov_eax_imm(cc, sym->address);
            } else {
                cc_error(cc, "cannot take address of function");
                return;
            }
            if (designator == CC_TOK_ARROW) {
                cc->expr.type = sym->type;
            } else if (sym->is_array && designator == CC_TOK_LBRACK) {
                /* Keep the array's pointer-shaped type until its subscripts have
                 * produced the selected address. The postfix path must not load the
                 * final element for an address-of expression. */
                cc->expr.type = sym->type;
                address_of_array_element = 1;
            } else {
                cc->expr.type = cc_object_pointer_type(sym->type);
            }
            cc->expr.struct_index = sym->struct_index;
            cc->expr.direct_lvalue_sym = NULL;
            cc_clear_expr_callable_provenance(cc);
            cc->expr.indirect_lvalue = 0;
            cc->expr.simd_lane = 0;
            cc->expr.dim2 = (sym->is_array) ? sym->array_dim2 : 0;
            cc->expr.array_rank = sym->is_array ? sym->array_rank : 0;
            cc->expr.array_elem_type = sym->is_array ? sym->array_elem_type : TYPE_INT;
            if (sym->is_array && sym->array_elem_size > 0)
                cc->expr.elem_size = sym->array_elem_size;
            else if ((sym->type == TYPE_STRUCT || sym->type == TYPE_STRUCT_PTR) &&
                     sym->struct_index >= 0 && sym->struct_index < cc->struct_count)
                cc->expr.elem_size = cc->structs[sym->struct_index].total_size;
            else if (sym->type == TYPE_CHAR || sym->type == TYPE_CHAR_PTR)
                cc->expr.elem_size = 1;
            else if (cc_is_halfword_type(sym->type)) {
                cc->expr.elem_size = 2;
                cc->expr.array_elem_type = sym->type;
            } else if (sym->type == TYPE_FLOAT) {
                cc->expr.elem_size = 4;
                cc->expr.array_elem_type = TYPE_FLOAT;
            } else if (sym->type == TYPE_DOUBLE) {
                cc->expr.elem_size = 8;
                cc->expr.array_elem_type = TYPE_DOUBLE;
            } else if (sym->type == TYPE_UINT || sym->type == TYPE_UINT_PTR) {
                cc->expr.elem_size = 4;
                cc->expr.array_elem_type = TYPE_UINT;
            } else
                cc->expr.elem_size = 4;
            break;
        }

        case CC_TOK_NOT: {
            /* Logical NOT: !expr */
            cc_parse_primary(cc);
            int operand_is_integer_constant = cc->expr.is_integer_constant_expression;
            uint32_t operand_integer_constant = cc->expr.integer_constant_value;
            if (cc_reject_incomplete_simd_row(cc))
                break;
            if (cc->error || !cc_materialize_scalar_truth(cc, cc->expr.type))
                return;
            cc_emit_cmp_eax_zero(cc);
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x94);
            cc_emit8(cc, 0xC0); /* sete al */
            cc_emit_movzx_eax_al(cc);
            cc->expr.type = TYPE_INT;
            cc_reset_expr_subscript_metadata(cc);
            cc->expr.direct_lvalue_sym = NULL;
            cc_clear_expr_callable_provenance(cc);
            if (operand_is_integer_constant)
                cc_publish_integer_constant_expression(cc, operand_integer_constant == 0, 0);
            cc->expr.indirect_lvalue = 0;
            break;
        }

        case CC_TOK_BNOT: {
            /* Bitwise NOT: ~expr */
            cc_parse_primary(cc);
            int operand_is_integer_constant = cc->expr.is_integer_constant_expression;
            uint32_t operand_integer_constant = cc->expr.integer_constant_value;
            if (cc_reject_incomplete_simd_row(cc))
                break;
            cc_type_t operand_type = cc->expr.type;
            if (cc_is_wide_integer_type(operand_type)) {
                cc_emit_integer_xmm_op(cc, 0x76, 1, 1); /* pcmpeqd xmm1, xmm1 */
                cc_emit_integer_xmm_op(cc, 0xEF, 0, 1); /* pxor xmm0, xmm1 */
            } else if (cc_is_integer_scalar_type(operand_type)) {
                cc_emit8(cc, 0xF7);
                cc_emit8(cc, 0xD0); /* not eax */
                cc->expr.type = operand_type == TYPE_UINT ? TYPE_UINT : TYPE_INT;
            } else {
                cc_error(cc, "bitwise not requires an integer operand");
                return;
            }
            cc_reset_expr_subscript_metadata(cc);
            cc->expr.direct_lvalue_sym = NULL;
            cc_clear_expr_callable_provenance(cc);
            if (operand_is_integer_constant)
                cc_publish_integer_constant_expression(cc, ~operand_integer_constant,
                                                       operand_type == TYPE_UINT);
            cc->expr.indirect_lvalue = 0;
            break;
        }

        case CC_TOK_PLUS:
        case CC_TOK_MINUS: {
            /* Unary signs apply to arithmetic scalar operands. Floating results live
             * in XMM0, while integer results live in EAX. */
            int negate = tok.type == CC_TOK_MINUS;
            cc_parse_primary(cc);
            int operand_is_integer_constant = cc->expr.is_integer_constant_expression;
            uint32_t operand_integer_constant = cc->expr.integer_constant_value;
            int operand_integer_constant_is_unsigned = cc->expr.integer_constant_is_unsigned;
            if (cc->error)
                return;
            if (cc_reject_incomplete_simd_row(cc))
                return;

            if (cc->expr.type == TYPE_FLOAT) {
                if (negate)
                    cc_emit_negate_xmm0_scalar(cc, 0);
            } else if (cc->expr.type == TYPE_DOUBLE) {
                if (negate)
                    cc_emit_negate_xmm0_scalar(cc, 1);
            } else if (cc_is_wide_integer_type(cc->expr.type)) {
                if (negate) {
                    cc_emit_integer_xmm_op(cc, 0xEF, 1, 1); /* pxor xmm1, xmm1 */
                    cc_emit_integer_xmm_op(cc, 0xFB, 1, 0); /* psubq xmm1, xmm0 */
                    cc_emit_movaps_xmm_xmm(cc, 0, 1);
                }
            } else if (cc_is_integer_scalar_type(cc->expr.type)) {
                cc_type_t result_type = cc->expr.type == TYPE_UINT ? TYPE_UINT : TYPE_INT;
                if (negate) {
                    cc_emit8(cc, 0xF7);
                    cc_emit8(cc, 0xD8); /* neg eax */
                }
                cc->expr.type = result_type;
            } else {
                cc_error(cc, "unary sign requires an arithmetic scalar operand");
                return;
            }
            cc_reset_expr_subscript_metadata(cc);
            cc->expr.direct_lvalue_sym = NULL;
            cc_clear_expr_callable_provenance(cc);
            if (operand_is_integer_constant && (operand_integer_constant_is_unsigned || !negate ||
                                                operand_integer_constant != 0x80000000u)) {
                cc_publish_integer_constant_expression(
                    cc, negate ? 0u - operand_integer_constant : operand_integer_constant,
                    operand_integer_constant_is_unsigned);
            }
            cc->expr.indirect_lvalue = 0;
            break;
        }

        case CC_TOK_NEW: {
            cc_type_t alloc_type = cc_parse_type(cc);
            int alloc_si = cc->declarator.struct_index;
            int alloc_array_count = cc->declarator.array_count;
            int32_t elem_size = cc_type_size(cc, alloc_type, alloc_si);

            if (alloc_array_count > 0) {
                cc_error(cc, "new does not support typedef array types");
                return;
            }

            if (alloc_type == TYPE_FLOAT4 || alloc_type == TYPE_DOUBLE2) {
                cc_error(cc, "SIMD allocation with new is not supported");
                return;
            }

            if (alloc_type == TYPE_VOID || elem_size <= 0) {
                cc_error(cc, "invalid type for new");
                return;
            }

            if (alloc_type == TYPE_STRUCT && !cc_struct_is_complete(cc, alloc_si)) {
                cc_error(cc, "new of incomplete struct type");
                return;
            }

            if (cc_match(cc, CC_TOK_LBRACK)) {
                cc_parse_expression(cc, 1);
                cc_expect(cc, CC_TOK_RBRACK);

                if (elem_size == 1) {
                    /* no scale */
                } else if (elem_size == 2) {
                    cc_emit8(cc, 0xC1);
                    cc_emit8(cc, 0xE0);
                    cc_emit8(cc, 0x01); /* shl eax,1 */
                } else if (elem_size == 4) {
                    cc_emit8(cc, 0xC1);
                    cc_emit8(cc, 0xE0);
                    cc_emit8(cc, 0x02); /* shl eax,2 */
                } else {
                    cc_emit8(cc, 0x69);
                    cc_emit8(cc, 0xC0); /* imul eax,eax,imm32 */
                    cc_emit32(cc, (uint32_t)elem_size);
                }
            } else {
                cc_emit_mov_eax_imm(cc, (uint32_t)elem_size);
            }

            /* size in eax */
            cc_emit_push_eax(cc); /* save size */
            cc_emit_push_eax(cc); /* kmalloc(size) */

            {
                cc_symbol_t *kmalloc_sym = cc_sym_find(cc, "kmalloc");
                if (!kmalloc_sym || kmalloc_sym->kind != SYM_KERNEL) {
                    cc_error(cc, "kmalloc binding missing");
                    return;
                }
                cc_emit_call_abs(cc, kmalloc_sym->address);
            }
            cc_emit_add_esp(cc, 4);

            cc_emit_pop_ebx(cc);  /* ebx=size */
            cc_emit_push_eax(cc); /* preserve ptr as expression result */

            /* memset(ptr, 0, size) */
            cc_emit8(cc, 0x53);      /* push ebx (size) */
            cc_emit_push_imm(cc, 0); /* c = 0 */
            cc_emit_push_eax(cc);    /* ptr */
            {
                cc_symbol_t *memset_sym = cc_sym_find(cc, "memset");
                if (!memset_sym || memset_sym->kind != SYM_KERNEL) {
                    cc_error(cc, "memset binding missing");
                    return;
                }
                cc_emit_call_abs(cc, memset_sym->address);
            }
            cc_emit_add_esp(cc, 12);

            cc_emit_pop_eax(cc); /* ptr result */

            cc_reset_expr_subscript_metadata(cc);
            if (alloc_type == TYPE_CHAR) {
                cc->expr.type = TYPE_CHAR_PTR;
                cc->expr.elem_size = 1;
            } else if (alloc_type == TYPE_STRUCT) {
                cc->expr.type = TYPE_STRUCT_PTR;
                cc->expr.struct_index = alloc_si;
                cc->expr.elem_size = elem_size;
            } else {
                cc->expr.type = cc_object_pointer_type(alloc_type);
                cc->expr.elem_size = elem_size;
                cc->expr.array_elem_type = alloc_type;
            }
            cc->expr.direct_lvalue_sym = NULL;
            cc->expr.indirect_lvalue = 0;
            cc_clear_expr_callable_provenance(cc);

            break;
        }

        case CC_TOK_PLUSPLUS: {
            /* Prefix update parses one complete primary designator. Direct variables
             * use their symbol path. Derived word addresses stay in EDX.
             * The XMM value paths keep their addresses in EAX. */
            cc_parse_primary(cc);
            if (cc->error)
                return;
            if (cc_reject_incomplete_simd_row(cc))
                return;
            if (cc->expr.indirect_lvalue) {
                if (!cc_emit_indirect_update(cc, cc->expr.type, 0, 0))
                    return;
            } else if (cc->expr.direct_lvalue_sym) {
                if (!cc_emit_variable_update(cc, cc->expr.direct_lvalue_sym, 0, 0))
                    return;
                cc->expr.direct_lvalue_sym = NULL;
            } else {
                cc_error_update_target(cc);
                return;
            }
            break;
        }

        case CC_TOK_MINUSMINUS: {
            cc_parse_primary(cc);
            if (cc->error)
                return;
            if (cc_reject_incomplete_simd_row(cc))
                return;
            if (cc->expr.indirect_lvalue) {
                if (!cc_emit_indirect_update(cc, cc->expr.type, 1, 0))
                    return;
            } else if (cc->expr.direct_lvalue_sym) {
                if (!cc_emit_variable_update(cc, cc->expr.direct_lvalue_sym, 1, 0))
                    return;
                cc->expr.direct_lvalue_sym = NULL;
            } else {
                cc_error_update_target(cc);
                return;
            }
            break;
        }

        default:
            cc_error(cc, "expected expression");
            break;
    }

    /* Handle postfix operations: [index], .field, ->field, ++, -- */
    for (;;) {
        if (cc->error)
            return;
        cc_token_t next = cc_lex_peek(cc);

        if (next.type == CC_TOK_DOT &&
            (cc->expr.type == TYPE_FLOAT4 || cc->expr.type == TYPE_DOUBLE2)) {
            cc->expr.direct_lvalue_sym = NULL;
            cc->expr.indirect_lvalue = 0;
            if (!cc_extract_simd_lane(cc, cc->expr.type))
                return;
            continue;
        }

        /* Struct member access: expr.field or expr->field */
        if (next.type == CC_TOK_DOT || next.type == CC_TOK_ARROW) {
            if (cc_reject_incomplete_simd_row(cc))
                return;
            cc->expr.direct_lvalue_sym = NULL;
            cc->expr.indirect_lvalue = 0;
            cc_advance(cc); /* consume . or -> */
            cc_token_t field_tok = cc_next(cc);
            if (field_tok.type != CC_TOK_IDENT) {
                cc_error(cc, "expected field name");
                return;
            }
            int si = cc->expr.struct_index;
            cc_field_t *field = cc_find_field(cc, si, field_tok.text);

            /* Method call sugar: obj.Method(args) -> Class_Method(&obj, args)
             * or ptr->Method(args) -> Class_Method(ptr, args).*/
            if (!field && (cc->expr.type == TYPE_STRUCT || cc->expr.type == TYPE_STRUCT_PTR) &&
                cc_lex_peek_type(cc) == CC_TOK_LPAREN && si >= 0 && si < cc->struct_count) {
                char method_sym_name[CC_MAX_IDENT];
                cc_make_method_symbol(method_sym_name, cc->structs[si].name, field_tok.text);

                cc_symbol_t *msym = cc_sym_find(cc, method_sym_name);

                cc_advance(cc); /* consume '(' */

                /* First implicit argument is self pointer in eax. */
                int argc = 0;
                /* Track each stack width for layout and cleanup. */
                int arg_sizes[CC_MAX_PARAMS];
                int total_arg_bytes = 0;
                cc->expr.type = TYPE_STRUCT_PTR;
                if (!cc_emit_call_argument_push(cc, msym, argc, &arg_sizes[argc]))
                    return;
                total_arg_bytes += arg_sizes[argc];
                argc++;

                if (cc_lex_peek_type(cc) != CC_TOK_RPAREN) {
                    cc_parse_expression(cc, 1);
                    if (argc < CC_MAX_PARAMS) {
                        if (!cc_emit_call_argument_push(cc, msym, argc, &arg_sizes[argc]))
                            return;
                        total_arg_bytes += arg_sizes[argc];
                        argc++;
                    }

                    while (cc_match(cc, CC_TOK_COMMA)) {
                        cc_parse_expression(cc, 1);
                        if (argc >= CC_MAX_PARAMS) {
                            cc_error(cc, "too many call arguments");
                            break;
                        }
                        if (!cc_emit_call_argument_push(cc, msym, argc, &arg_sizes[argc]))
                            return;
                        total_arg_bytes += arg_sizes[argc];
                        argc++;
                    }
                }
                cc_expect(cc, CC_TOK_RPAREN);

                if (!cc_emit_cdecl_argument_layout(cc, arg_sizes, argc))
                    return;

                {
                    if (msym) {
                        if (msym->kind == SYM_FUNC && msym->is_defined) {
                            cc_emit_call_abs(cc, cc->code_base + (uint32_t)msym->offset);
                        } else if (msym->kind == SYM_KERNEL) {
                            cc_emit_call_abs(cc, msym->address);
                        } else if (msym->kind == SYM_FUNC) {
                            cc_emit_forward_call(cc, method_sym_name);
                        } else {
                            cc_error(cc, "not a method");
                            return;
                        }
                    } else {
                        cc_symbol_t *fsym = cc_sym_add(cc, method_sym_name, SYM_FUNC, TYPE_INT);
                        if (fsym) {
                            fsym->param_count = argc;
                            fsym->is_defined = 0;
                        }
                        cc_emit_forward_call(cc, method_sym_name);
                    }
                }

                if (total_arg_bytes > 0) {
                    cc_emit_add_esp(cc, (int32_t)total_arg_bytes);
                }

                /* Propagate floating and packed return types through XMM0. */
                {
                    cc_symbol_t *msym2 = cc_sym_find(cc, method_sym_name);
                    cc_type_t mret = TYPE_INT;
                    int mret_si = -1;
                    if (msym2 && (msym2->kind == SYM_FUNC || msym2->kind == SYM_KERNEL)) {
                        mret = msym2->type;
                        mret_si = msym2->struct_index;
                    }
                    cc->expr.type = mret;
                    if (cc_is_halfword_type(mret))
                        cc_emit_normalize_halfword(cc, mret);
                    else if (cc_is_wide_integer_type(mret))
                        cc_emit_accept_wide_result(cc);
                    cc_seed_pointer_subscript_metadata(cc, mret, mret_si);
                    cc->expr.const_qualifiers = cc_is_object_pointer_type(mret) && msym2
                                                    ? msym2->return_const_qualifiers
                                                    : 0;
                    cc->expr.direct_lvalue_sym = NULL;
                    cc->expr.indirect_lvalue = 0;
                    cc_clear_expr_callable_provenance(cc);
                }
                continue;
            }

            if (!field) {
                cc_error(cc, "unknown struct field");
                return;
            }
            uint32_t owner_qualifiers =
                cc->expr.const_qualifiers >> (cc->expr.type == TYPE_STRUCT_PTR);
            cc->expr.const_qualifiers =
                field->const_qualifiers | (owner_qualifiers & CC_CONST_OBJECT);

            /* eax = base address of struct; add field offset */
            if (field->offset > 0) {
                cc_emit8(cc, 0x05); /* add eax, imm32 */
                cc_emit32(cc, (uint32_t)field->offset);
            }
            cc_token_type_t after_field = cc_lex_peek_type(cc);
            if (address_of_member && after_field != CC_TOK_DOT && after_field != CC_TOK_ARROW &&
                after_field != CC_TOK_LBRACK) {
                cc_reset_expr_subscript_metadata(cc);
                cc->expr.const_qualifiers <<= 1;
                cc->expr.type = cc_object_pointer_type(field->type);
                cc->expr.struct_index = field->struct_index;
                address_of_member = 0;
                continue;
            }
            if (address_of_member && after_field == CC_TOK_LBRACK) {
                address_of_array_element = 1;
                address_of_member = 0;
            }
            cc_reset_expr_subscript_metadata(cc);
            /* Determine result: if field is a sub-struct, keep address */
            if (field->array_count > 0) {
                int32_t array_object_size;
                /* Array field: address is already in eax, treat as pointer */
                cc->expr.const_qualifiers <<= 1;
                cc->expr.type = cc_object_pointer_type(field->type);
                cc->expr.elem_size = cc_type_size(cc, field->type, field->struct_index);
                if (!cc_checked_array_bytes(cc, field->array_count, cc->expr.elem_size,
                                            &array_object_size))
                    return;
                cc->expr.array_object_size = array_object_size;
                cc->expr.array_elem_type = field->type;
                cc->expr.struct_index = field->struct_index;
                if (field->type == TYPE_FUNC_PTR && field->function_pointer_signature_handle >= 0)
                    cc_set_expr_function_signature_handle(cc,
                                                          field->function_pointer_signature_handle);
            } else if (field->type == TYPE_STRUCT) {
                cc->expr.type = TYPE_STRUCT;
                cc->expr.struct_index = field->struct_index;
            } else if (field->type == TYPE_STRUCT_PTR) {
                cc_emit_deref_dword(cc);
                cc->expr.type = TYPE_STRUCT_PTR;
                cc->expr.struct_index = field->struct_index;
            } else if (cc_is_simd_value_type(field->type)) {
                cc_error(cc, after_field == CC_TOK_PLUSPLUS || after_field == CC_TOK_MINUSMINUS
                                 ? "SIMD record-field increment or decrement is not "
                                   "supported"
                                 : "SIMD record-field values are not supported");
                return;
            } else {
                if (!cc_emit_indirect_scalar_load(cc, field->type))
                    return;
                if (field->type == TYPE_FUNC_PTR && field->function_pointer_signature_handle >= 0)
                    cc_set_expr_function_signature_handle(cc,
                                                          field->function_pointer_signature_handle);
                if (field->type == TYPE_FLOAT || field->type == TYPE_DOUBLE ||
                    cc_is_integer_scalar_type(field->type) || cc_is_wide_integer_type(field->type))
                    cc->expr.indirect_lvalue = 1;
            }
            continue;
        }

        if (next.type == CC_TOK_LPAREN && cc->expr.type == TYPE_FUNC_PTR &&
            cc->expr.function_signature_handle >= 0) {
            int signature_handle = cc->expr.function_signature_handle;
            if (!cc_emit_retained_postfix_call(cc, signature_handle))
                return;
            continue;
        }

        if (next.type == CC_TOK_LBRACK) {
            cc->expr.direct_lvalue_sym = NULL;
            cc->expr.indirect_lvalue = 0;
            /* Array subscript: expr[index] */
            cc_advance(cc);
            cc_type_t base_type = cc->expr.type;
            cc_type_t base_array_elem_type = cc->expr.array_elem_type;
            int base_elem_size = cc->expr.elem_size;
            int base_dim2 = cc->expr.dim2;
            int base_array_rank = cc->expr.array_rank;
            int base_si = cc->expr.struct_index;
            uint32_t base_const_qualifiers = cc->expr.const_qualifiers;
            int base_function_pointer_signature_handle = cc->expr.function_signature_handle;
            if (!cc_is_object_pointer_type(base_type)) {
                cc_error(cc, "subscript requires a pointer or array");
                return;
            }
            cc_emit_push_eax(cc); /* push base address */

            if (!cc_parse_runtime_subscript_index(cc))
                return;
            cc->expr.const_qualifiers = base_const_qualifiers >> (base_array_rank <= 1);

            /* Scale index by element size */
            if (base_elem_size <= 1) {
                /* no scaling for byte elements */
            } else if (base_elem_size == 2) {
                cc_emit8(cc, 0xC1);
                cc_emit8(cc, 0xE0);
                cc_emit8(cc, 0x01); /* shl eax, 1 */
            } else if (base_elem_size == 4) {
                cc_emit8(cc, 0xC1);
                cc_emit8(cc, 0xE0);
                cc_emit8(cc, 0x02); /* shl eax, 2 */
            } else {
                /* imul eax, eax, imm32 */
                cc_emit8(cc, 0x69);
                cc_emit8(cc, 0xC0);
                cc_emit32(cc, (uint32_t)base_elem_size);
            }

            cc_emit_pop_ebx(cc); /* pop base into ebx */
            cc_emit8(cc, 0x01);
            cc_emit8(cc, 0xD8); /* add eax, ebx */
            cc->expr.direct_lvalue_sym = NULL;
            cc->expr.indirect_lvalue = 0;

            /* Determine result type */
            if (base_type == TYPE_STRUCT_PTR) {
                /* Struct array/pointer subscript: address of element */
                cc->expr.type = TYPE_STRUCT;
                cc->expr.struct_index = base_si;
                cc->expr.elem_size = 4;
                cc->expr.dim2 = 0;
                cc->expr.array_rank = 0;
                cc->expr.array_object_size = 0;
                cc->expr.array_elem_type = TYPE_INT;
            } else if (base_array_elem_type == TYPE_FUNC_PTR) {
                if (!address_of_array_element)
                    cc_emit_deref_dword(cc);
                cc->expr.type = TYPE_FUNC_PTR;
                cc_reset_expr_subscript_metadata(cc);
            } else if (base_type == TYPE_CHAR_PTR && base_array_rank > 1) {
                /* Multi-D char first subscript: pointer to row. For 3D arrays
                 * the second-stride (dim2) becomes the new elem_size so the
                 * NEXT [j] scales correctly.*/
                cc->expr.type = TYPE_CHAR_PTR;
                cc->expr.elem_size = (base_dim2 > 0) ? base_dim2 : 1;
                cc->expr.dim2 = 0;
                cc->expr.array_rank = base_array_rank - 1;
                cc->expr.array_object_size = base_elem_size;
                cc->expr.array_elem_type = TYPE_CHAR;
            } else if (base_type == TYPE_CHAR_PTR) {
                if (!address_of_array_element) {
                    if (!cc_emit_indirect_scalar_load(cc, TYPE_CHAR))
                        return;
                    cc->expr.indirect_lvalue = 1;
                }
                cc->expr.type = TYPE_CHAR;
                cc->expr.elem_size = 0;
                cc->expr.dim2 = 0;
                cc->expr.array_rank = 0;
                cc->expr.array_object_size = 0;
                cc->expr.array_elem_type = TYPE_INT;
            } else if (base_array_elem_type == TYPE_FLOAT || base_array_elem_type == TYPE_DOUBLE ||
                       cc_is_wide_integer_type(base_array_elem_type)) {
                int scalar_size = cc_type_size(cc, base_array_elem_type, -1);
                if (base_array_rank > 1) {
                    cc->expr.type = base_type;
                    cc->expr.elem_size = (base_dim2 > 0) ? base_dim2 : scalar_size;
                    cc->expr.dim2 = 0;
                    cc->expr.array_rank = base_array_rank - 1;
                    cc->expr.array_object_size = base_elem_size;
                    cc->expr.array_elem_type = base_array_elem_type;
                } else {
                    if (address_of_array_element) {
                        cc->expr.type = base_array_elem_type;
                        cc_reset_expr_subscript_metadata(cc);
                    } else if (!cc_emit_indirect_scalar_load(cc, base_array_elem_type)) {
                        return;
                    } else {
                        cc->expr.indirect_lvalue = 1;
                    }
                }
            } else if (base_array_elem_type == TYPE_FLOAT4 ||
                       base_array_elem_type == TYPE_DOUBLE2) {
                int vector_size = cc_type_size(cc, base_array_elem_type, -1);
                if (base_array_rank > 1) {
                    cc->expr.type = base_type;
                    cc->expr.elem_size = (base_dim2 > 0) ? base_dim2 : vector_size;
                    cc->expr.dim2 = 0;
                    cc->expr.array_rank = base_array_rank - 1;
                    cc->expr.array_object_size = base_elem_size;
                    cc->expr.array_elem_type = base_array_elem_type;
                } else {
                    cc_emit_movups_xmm_eax(cc, 0);
                    cc->expr.type = base_array_elem_type;
                    cc->expr.elem_size = vector_size;
                    cc->expr.indirect_lvalue = 1;
                    cc->expr.dim2 = 0;
                    cc->expr.array_rank = 0;
                    cc->expr.array_object_size = 0;
                    cc->expr.array_elem_type = TYPE_INT;
                }
            } else if (cc_is_object_pointer_type(base_array_elem_type)) {
                /* Pointer slots retain their declared type. They must never enter
                 * the new integer-update path with an implicit byte-sized step. */
                if (!address_of_array_element &&
                    !cc_emit_indirect_scalar_load(cc, base_array_elem_type))
                    return;
                cc->expr.type = base_array_elem_type;
                cc->expr.indirect_lvalue = !address_of_array_element;
            } else if ((base_type == TYPE_SHORT_PTR || base_type == TYPE_USHORT_PTR) &&
                       base_array_rank > 1) {
                cc->expr.type = base_type;
                cc->expr.elem_size = base_dim2 > 0 ? base_dim2 : 2;
                cc->expr.dim2 = 0;
                cc->expr.array_rank = base_array_rank - 1;
                cc->expr.array_object_size = base_elem_size;
                cc->expr.array_elem_type = cc_pointed_object_type(base_type);
            } else if (base_type == TYPE_SHORT_PTR || base_type == TYPE_USHORT_PTR ||
                       cc_is_halfword_type(base_array_elem_type)) {
                cc_type_t element_type = cc_is_halfword_type(base_array_elem_type)
                                             ? base_array_elem_type
                                             : cc_pointed_object_type(base_type);
                if (!address_of_array_element) {
                    if (!cc_emit_indirect_scalar_load(cc, element_type))
                        return;
                    cc->expr.indirect_lvalue = 1;
                }
                cc->expr.type = element_type;
                cc->expr.elem_size = 0;
                cc->expr.dim2 = 0;
                cc->expr.array_rank = 0;
                cc->expr.array_object_size = 0;
                cc->expr.array_elem_type = TYPE_INT;
            } else if ((base_type == TYPE_INT_PTR || base_type == TYPE_UINT_PTR) &&
                       base_array_rank > 1) {
                /* Multi-D integer first subscript: pointer to row. */
                cc->expr.type = base_type;
                cc->expr.elem_size = (base_dim2 > 0) ? base_dim2 : 4;
                cc->expr.dim2 = 0;
                cc->expr.array_rank = base_array_rank - 1;
                cc->expr.array_object_size = base_elem_size;
                cc->expr.array_elem_type = base_type == TYPE_UINT_PTR ? TYPE_UINT : TYPE_INT;
            } else {
                cc_type_t integer_element_type =
                    base_array_elem_type == TYPE_UINT || base_type == TYPE_UINT_PTR ? TYPE_UINT
                                                                                    : TYPE_INT;
                if (!address_of_array_element) {
                    if (!cc_emit_indirect_scalar_load(cc, integer_element_type))
                        return;
                    cc->expr.indirect_lvalue = 1;
                }
                cc->expr.type = integer_element_type;
                cc->expr.elem_size = 0;
                cc->expr.dim2 = 0;
                cc->expr.array_rank = 0;
                cc->expr.array_object_size = 0;
                cc->expr.array_elem_type = TYPE_INT;
            }

            cc_expect(cc, CC_TOK_RBRACK);
            cc_clear_expr_callable_provenance(cc);
            if (cc->expr.type == TYPE_FUNC_PTR && base_function_pointer_signature_handle >= 0)
                cc_set_expr_function_signature_handle(cc, base_function_pointer_signature_handle);
            if (address_of_array_element && cc_lex_peek_type(cc) != CC_TOK_LBRACK) {
                cc_type_t selected_type = cc->expr.type;
                int selected_struct_index = cc->expr.struct_index;
                if (cc_is_halfword_type(selected_type) || selected_type == TYPE_CHAR ||
                    selected_type == TYPE_INT || selected_type == TYPE_UINT ||
                    selected_type == TYPE_FLOAT || selected_type == TYPE_DOUBLE ||
                    cc_is_wide_integer_type(selected_type) || selected_type == TYPE_STRUCT) {
                    cc->expr.type = cc_object_pointer_type(selected_type);
                    cc->expr.const_qualifiers <<= 1;
                    cc_seed_pointer_subscript_metadata(cc, cc->expr.type, selected_struct_index);
                } else {
                    cc_error(cc, "address of an array row is not supported");
                    return;
                }
                cc->expr.direct_lvalue_sym = NULL;
                cc->expr.indirect_lvalue = 0;
                address_of_array_element = 0;
            }
            continue;
        }

        if (next.type == CC_TOK_PLUSPLUS) {
            if (cc_reject_incomplete_simd_row(cc))
                return;
            cc_advance(cc);
            if (!cc->expr.direct_lvalue_sym && cc->expr.indirect_lvalue &&
                (cc->expr.type == TYPE_FLOAT || cc->expr.type == TYPE_DOUBLE ||
                 cc_is_integer_scalar_type(cc->expr.type) ||
                 cc_is_wide_integer_type(cc->expr.type) || cc_is_simd_value_type(cc->expr.type))) {
                if (!cc_emit_indirect_update(cc, cc->expr.type, 0, 1))
                    return;
                break;
            }
            if (!cc->expr.direct_lvalue_sym) {
                cc_error_update_target(cc);
                return;
            }
            if (!cc_emit_variable_update(cc, cc->expr.direct_lvalue_sym, 0, 1))
                return;
            cc->expr.direct_lvalue_sym = NULL;
            cc->expr.indirect_lvalue = 0;
            break;
        }

        if (next.type == CC_TOK_MINUSMINUS) {
            if (cc_reject_incomplete_simd_row(cc))
                return;
            cc_advance(cc);
            if (!cc->expr.direct_lvalue_sym && cc->expr.indirect_lvalue &&
                (cc->expr.type == TYPE_FLOAT || cc->expr.type == TYPE_DOUBLE ||
                 cc_is_integer_scalar_type(cc->expr.type) ||
                 cc_is_wide_integer_type(cc->expr.type) || cc_is_simd_value_type(cc->expr.type))) {
                if (!cc_emit_indirect_update(cc, cc->expr.type, 1, 1))
                    return;
                break;
            }
            if (!cc->expr.direct_lvalue_sym) {
                cc_error_update_target(cc);
                return;
            }
            if (!cc_emit_variable_update(cc, cc->expr.direct_lvalue_sym, 1, 1))
                return;
            cc->expr.direct_lvalue_sym = NULL;
            cc->expr.indirect_lvalue = 0;
            break;
        }

        break;
    }
}
