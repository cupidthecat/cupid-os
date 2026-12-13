/**
 * @file cupidc_calls.cc
 * @brief Resolve identifiers and emit intrinsic and cdecl calls.
 *
 * Ordinary calls lay out arguments on the stack. Packed intrinsics use XMM
 * registers and emit their instructions directly.
 */

#include "cupidc_callbacks.h"
#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "cupidc_types.h"
#include "cupidc_values.h"
#include "string.h"

/* Private CupidC passes ordinary values in complete cdecl stack slots.
 * Aggregates still need a separate ABI before they can cross a boundary. */
int32_t cc_cdecl_slot_size(cc_type_t type) {
    switch (type) {
        case TYPE_INT:
        case TYPE_UINT:
        case TYPE_SHORT:
        case TYPE_USHORT:
        case TYPE_SHORT_PTR:
        case TYPE_USHORT_PTR:
        case TYPE_I64_PTR:
        case TYPE_U64_PTR:
        case TYPE_CHAR:
        case TYPE_PTR:
        case TYPE_INT_PTR:
        case TYPE_UINT_PTR:
        case TYPE_CHAR_PTR:
        case TYPE_STRUCT_PTR:
        case TYPE_FUNC_PTR:
        case TYPE_FLOAT_PTR:
        case TYPE_DOUBLE_PTR:
        case TYPE_FLOAT:
            return 4;
        case TYPE_DOUBLE:
        case TYPE_I64:
        case TYPE_U64:
            return 8;
        case TYPE_FLOAT4:
        case TYPE_DOUBLE2:
            return 16;
        default:
            return 0;
    }
}

static int cc_emit_cdecl_argument_push(cc_state_t *cc, cc_type_t type, int *slot_size) {
    int size;

    if (cc->error)
        return 0;

    size = cc_cdecl_slot_size(type);
    if (size == 0) {
        cc_error(cc, "cdecl call argument type is not supported");
        return 0;
    }

    if (type == TYPE_FLOAT) {
        cc_emit_push_xmm_float(cc, 0);
    } else if (type == TYPE_DOUBLE || cc_is_wide_integer_type(type)) {
        cc_emit_push_xmm_double(cc, 0);
    } else if (type == TYPE_FLOAT4 || type == TYPE_DOUBLE2) {
        cc_emit_push_xmm_vector(cc, 0);
    } else {
        cc_emit_push_eax(cc);
    }
    *slot_size = size;
    return 1;
}

/* Apply the conversions required by a known fixed parameter before its
 * value is assigned a cdecl slot. Calls without parsed parameter metadata
 * retain the existing source-width behavior. */
int cc_coerce_cdecl_argument(cc_state_t *cc, cc_type_t target_type) {
    cc_type_t source_type = cc->expr.type;

    if (cc_cdecl_slot_size(source_type) == 0) {
        cc_error(cc, "cdecl call argument type is not supported");
        return 0;
    }
    if (source_type == target_type)
        return 1;
    if (cc_is_wide_integer_type(target_type) || cc_is_wide_integer_type(source_type))
        return cc_coerce_wide_integer(cc, target_type, source_type);
    if (cc_is_integer_scalar_type(target_type) && cc_is_floating_scalar_type(source_type)) {
        cc_coerce_fp_to_integer(cc, target_type, source_type);
        return 1;
    }
    if ((cc_is_integer_scalar_type(source_type) || cc_is_floating_scalar_type(source_type)) &&
        cc_is_floating_scalar_type(target_type)) {
        cc_emit_convert_scalar_to_fp(cc, source_type, target_type, 0);
    } else if ((cc_is_integer_scalar_type(source_type)) &&
               (cc_is_integer_scalar_type(target_type))) {
        /* Both private integer spellings use one four-byte cdecl slot. */
    } else if ((cc_is_integer_scalar_type(source_type) || cc_is_object_pointer_type(source_type) ||
                source_type == TYPE_FUNC_PTR) &&
               (cc_is_object_pointer_type(target_type) || target_type == TYPE_FUNC_PTR)) {
        /* Represented pointers and integer null forms share a four-byte slot. */
    } else if (cc_is_object_pointer_type(source_type) &&
               (target_type == TYPE_INT || target_type == TYPE_UINT)) {
        /* Cupid word parameters may carry represented object addresses. */
    } else {
        cc_error(cc, "cdecl argument type does not match fixed parameter");
        return 0;
    }

    if (cc_is_halfword_type(target_type))
        cc_emit_normalize_halfword(cc, target_type);
    cc->expr.type = target_type;
    return 1;
}

static int cc_symbol_has_cdecl_parameter_metadata(const cc_symbol_t *symbol) {
    if (!symbol || !symbol->has_param_types)
        return 0;
    if (symbol->kind == SYM_FUNC || symbol->kind == SYM_KERNEL)
        return 1;
    return (symbol->kind == SYM_LOCAL || symbol->kind == SYM_PARAM || symbol->kind == SYM_GLOBAL) &&
           symbol->type == TYPE_FUNC_PTR;
}

static int cc_validate_named_call_arity(cc_state_t *cc, const cc_symbol_t *symbol,
                                        int argument_count) {
    if (!cc_symbol_has_cdecl_parameter_metadata(symbol) ||
        (symbol->kind != SYM_KERNEL && symbol->type != TYPE_FUNC_PTR))
        return 1;
    if (argument_count < symbol->param_count) {
        cc_error(cc, symbol->kind == SYM_KERNEL ? "kernel binding call has too few arguments"
                                                : "function-pointer call has too few arguments");
        return 0;
    }
    if (!symbol->is_variadic && argument_count > symbol->param_count) {
        cc_error(cc, symbol->kind == SYM_KERNEL ? "kernel binding call has too many arguments"
                                                : "function-pointer call has too many arguments");
        return 0;
    }
    return 1;
}

int cc_emit_call_argument_push(cc_state_t *cc, cc_symbol_t *callee, int argument_index,
                               int *slot_size) {
    cc_type_t slot_type = cc->expr.type;
    int has_parameter_metadata = cc_symbol_has_cdecl_parameter_metadata(callee);
    int has_fixed_parameter = has_parameter_metadata && argument_index < callee->param_count;
    if (has_fixed_parameter) {
        slot_type = (cc_type_t)callee->param_types[argument_index];
        if (slot_type == TYPE_FUNC_PTR && !cc_validate_function_pointer_argument_value(
                                              cc, callee->param_struct_indices[argument_index]))
            return 0;
        if (!cc_coerce_cdecl_argument(cc, slot_type))
            return 0;
    } else if (has_parameter_metadata && callee->is_variadic &&
               argument_index >= callee->param_count) {
        /* C's default argument promotions apply beyond the fixed prefix. */
        if (slot_type == TYPE_FLOAT) {
            cc_emit_convert_scalar_to_fp(cc, TYPE_FLOAT, TYPE_DOUBLE, 0);
            slot_type = TYPE_DOUBLE;
            cc->expr.type = TYPE_DOUBLE;
        } else if (slot_type == TYPE_CHAR || cc_is_halfword_type(slot_type)) {
            slot_type = TYPE_INT;
            cc->expr.type = TYPE_INT;
        }
    }
    if ((slot_type == TYPE_FLOAT4 || slot_type == TYPE_DOUBLE2) && !has_fixed_parameter) {
        cc_error(cc, "SIMD call arguments require a fixed parameter type");
        return 0;
    }
    return cc_emit_cdecl_argument_push(cc, slot_type, slot_size);
}

int cc_bind_cdecl_parameter(cc_state_t *cc, const char *name, cc_type_t type, int struct_index,
                            uint32_t const_qualifiers, int function_pointer_signature_handle,
                            int32_t offset) {
    int slot_size = cc_cdecl_slot_size(type);
    cc_symbol_t *symbol;

    if (slot_size == 0) {
        cc_error(cc, "cdecl parameter type is not supported");
        return 0;
    }

    symbol = cc_sym_add(cc, name, SYM_PARAM, type);
    if (!symbol)
        return 0;
    symbol->offset = offset;
    symbol->const_qualifiers = const_qualifiers;
    symbol->struct_index = struct_index;
    if (type == TYPE_FUNC_PTR)
        (void)cc_copy_function_pointer_signature_handle(cc, function_pointer_signature_handle,
                                                        symbol);
    return slot_size;
}

/* SSE packed intrinsics (_mm_*_ps)
 *
 *  Recognized by identifier at call-expression parse time and inlined
 *  as a single SSE instruction (no function-call overhead). See
 *  src/kernel/cpu/simd_intrin.h for the user-facing declarations.
 **/

/* Flag bits for cc_intrin_t.flags */
#define CC_INTR_COMMUT 0x01   /* op is commutative: xmm0 <op>= xmm1 */
#define CC_INTR_SWAP 0x02     /* swap operands before emitting (gt/ge) */
#define CC_INTR_RET_INT 0x04  /* result type is int (movemask) */
#define CC_INTR_SET1 0x08     /* _mm_set1_{ps,pd}: scalar broadcast */
#define CC_INTR_MOVEMASK 0x10 /* _mm_movemask_ps: MOVMSKPS xmm->EAX */
#define CC_INTR_PD 0x20       /* double-precision packed (double2) */

typedef struct {
    const char *name;
    uint8_t prefix; /* 0x66, 0xF3, 0xF2, or 0x00 (none) */
    uint8_t opcode; /* primary SSE opcode after 0x0F */
    uint8_t arity;  /* 1 = unary (sqrt/set1/movemask), 2 = binary */
    int8_t imm8;    /* -1 = no imm; 0..7 = CMPPS predicate to append */
    uint8_t flags;  /* CC_INTR_* bitmask */
} cc_intrin_t;

static const cc_intrin_t cc_intrin_table[] = {
    /* Arithmetic (ADDPS/SUBPS/MULPS/DIVPS/MINPS/MAXPS), all 0x0F xx.
     * MINPS and MAXPS keep source order because NaN and signed zero select
     * the second machine operand. */
    {"_mm_add_ps", 0x00, 0x58, 2, -1, 0},
    {"_mm_sub_ps", 0x00, 0x5C, 2, -1, 0},
    {"_mm_mul_ps", 0x00, 0x59, 2, -1, 0},
    {"_mm_div_ps", 0x00, 0x5E, 2, -1, 0},
    {"_mm_min_ps", 0x00, 0x5D, 2, -1, 0},
    {"_mm_max_ps", 0x00, 0x5F, 2, -1, 0},
    {"_mm_sqrt_ps", 0x00, 0x51, 1, -1, 0},

    /* Bitwise (ANDPS/ORPS/XORPS) - all commutative. */
    {"_mm_and_ps", 0x00, 0x54, 2, -1, CC_INTR_COMMUT},
    {"_mm_or_ps", 0x00, 0x56, 2, -1, CC_INTR_COMMUT},
    {"_mm_xor_ps", 0x00, 0x57, 2, -1, CC_INTR_COMMUT},

    /* Compare (CMPPS 0x0F C2 /r ib). Predicates:
     *   0=eq, 1=lt, 2=le, 3=unord, 4=neq, 5=nlt, 6=nle, 7=ord.
     * Commutative in the sense that operand ordering doesn't change the
     * lane-wise result for eq/neq.  cmpgt/cmpge are synthesised by
     * swapping operands and reusing cmplt/cmple.*/
    {"_mm_cmpeq_ps", 0x00, 0xC2, 2, 0, CC_INTR_COMMUT},
    {"_mm_cmplt_ps", 0x00, 0xC2, 2, 1, 0},
    {"_mm_cmple_ps", 0x00, 0xC2, 2, 2, 0},
    {"_mm_cmpneq_ps", 0x00, 0xC2, 2, 4, CC_INTR_COMMUT},
    {"_mm_cmpgt_ps", 0x00, 0xC2, 2, 1, CC_INTR_SWAP},
    {"_mm_cmpge_ps", 0x00, 0xC2, 2, 2, CC_INTR_SWAP},

    /* Broadcast + movemask (special codegen paths). */
    {"_mm_set1_ps", 0x00, 0x00, 1, -1, CC_INTR_SET1},
    {"_mm_movemask_ps", 0x00, 0x50, 1, -1, CC_INTR_MOVEMASK | CC_INTR_RET_INT},

    /* Double-precision packed counterparts.
     * Same opcodes as the _ps ops but with a 0x66 operand-size prefix.
     * Arg and result type is double2 (two 64-bit lanes).*/
    {"_mm_add_pd", 0x66, 0x58, 2, -1, CC_INTR_PD},
    {"_mm_sub_pd", 0x66, 0x5C, 2, -1, CC_INTR_PD},
    {"_mm_mul_pd", 0x66, 0x59, 2, -1, CC_INTR_PD},
    {"_mm_div_pd", 0x66, 0x5E, 2, -1, CC_INTR_PD},
    {"_mm_sqrt_pd", 0x66, 0x51, 1, -1, CC_INTR_PD},
    {"_mm_min_pd", 0x66, 0x5D, 2, -1, CC_INTR_PD},
    {"_mm_max_pd", 0x66, 0x5F, 2, -1, CC_INTR_PD},
    /* Bitwise double-precision (ANDPD/ORPD/XORPD share opcodes with _ps
     * variants; the 0x66 prefix selects the pd form).*/
    {"_mm_and_pd", 0x66, 0x54, 2, -1, CC_INTR_COMMUT | CC_INTR_PD},
    {"_mm_or_pd", 0x66, 0x56, 2, -1, CC_INTR_COMMUT | CC_INTR_PD},
    {"_mm_xor_pd", 0x66, 0x57, 2, -1, CC_INTR_COMMUT | CC_INTR_PD},
    /* Broadcast: scalar double into both lanes via SHUFPD xmm0,xmm0,0. */
    {"_mm_set1_pd", 0x66, 0x00, 1, -1, CC_INTR_SET1 | CC_INTR_PD},

    {NULL, 0, 0, 0, 0, 0}};

/* Look up name in the intrinsic table.  Returns NULL if not an intrinsic.
 * Requires the name to start with "_mm_" to keep the hot path cheap.*/
static const cc_intrin_t *cc_intrin_lookup(const char *name) {
    if (name[0] != '_' || name[1] != 'm' || name[2] != 'm' || name[3] != '_')
        return NULL;
    for (int idx = 0; cc_intrin_table[idx].name; idx++) {
        if (strcmp(cc_intrin_table[idx].name, name) == 0)
            return &cc_intrin_table[idx];
    }
    return NULL;
}

/* Spill XMM0 into 16 bytes at [ESP].  Caller must pair with xmm_restore. */
void cc_intr_spill_xmm0(cc_state_t *cc) {
    /* sub esp, 16 */
    cc_emit8(cc, 0x83);
    cc_emit8(cc, 0xEC);
    cc_emit8(cc, 16);
    /* movups [esp], xmm0 : 0F 11 04 24 */
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, 0x04);
    cc_emit8(cc, 0x24);
}

/* Restore spilled 16 bytes from [ESP] into XMM1 and release the slot. */
void cc_intr_restore_xmm1(cc_state_t *cc) {
    /* movups xmm1, [esp] : 0F 10 0C 24 */
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10);
    cc_emit8(cc, 0x0C);
    cc_emit8(cc, 0x24);
    /* add esp, 16 */
    cc_emit8(cc, 0x83);
    cc_emit8(cc, 0xC4);
    cc_emit8(cc, 16);
}

/* Emit a two-register SSE op with ModR/M mod=11, reg=dst, r/m=src. */
void cc_intr_emit_op_rr(cc_state_t *cc, uint8_t prefix, uint8_t opcode, int dst, int src,
                        int imm8) {
    if (prefix)
        cc_emit8(cc, prefix);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, opcode);
    cc_emit8(cc, (uint8_t)(0xC0 | ((dst & 7) << 3) | (src & 7)));
    if (imm8 >= 0)
        cc_emit8(cc, (uint8_t)imm8);
}

/* Parse + emit a recognised intrinsic call.  The caller has already
 * consumed the identifier and the opening '('.  This function parses
 * the argument list up to and including ')', emits the correct SSE
 * bytes, and records the result type. Vector results stay in XMM0.
 *
 * Calling convention inside the intrinsic body:
 *   - Each argument evaluated via cc_parse_expression leaves its
 *     float4 result in XMM0 (see cc_parse_ident_expr / variable load).
 *   - Two-arg intrinsics spill arg0 onto 16 bytes of stack, evaluate
 *     arg1 into XMM0, and reload arg0 into XMM1. Result lands in XMM0.
 */
static void cc_emit_intrinsic(cc_state_t *cc, const cc_intrin_t *intr) {
    /* Parse arg 0. */
    cc_parse_expression(cc, 1);
    if (cc->error)
        return;

    /* pd intrinsics carry CC_INTR_PD and return double2; _ps intrinsics
     * return float4. Movemask is handled explicitly below.*/
    int is_pd = (intr->flags & CC_INTR_PD) != 0;
    cc_type_t vec_type = is_pd ? TYPE_DOUBLE2 : TYPE_FLOAT4;

    /* _mm_set1_{ps,pd} takes a scalar float/int/double and broadcasts;
     * everything else takes a vector (float4/double2) first argument.*/
    if (intr->flags & CC_INTR_SET1) {
        if (!cc_is_arithmetic_scalar_type(cc->expr.type)) {
            cc_error(cc, is_pd ? "_mm_set1_pd requires a double/float/integer scalar argument"
                               : "_mm_set1_ps requires a float/integer scalar argument");
            return;
        }
        cc_emit_convert_scalar_to_fp(cc, cc->expr.type, is_pd ? TYPE_DOUBLE : TYPE_FLOAT, 0);
        if (is_pd)
            cc_emit8(cc, 0x66);
        cc_emit8(cc, 0x0F);
        cc_emit8(cc, 0xC6); /* shufps/shufpd xmm0, xmm0, 0 */
        cc_emit8(cc, 0xC0);
        cc_emit8(cc, 0x00);
        cc_expect(cc, CC_TOK_RPAREN);
        cc->expr.type = vec_type;
        return;
    }

    /* All other intrinsics expect a SIMD vector first argument matching
     * their precision (float4 for _ps, double2 for _pd).*/
    if (cc->expr.type != vec_type) {
        cc_error(cc, is_pd ? "_mm_*_pd intrinsic expects a double2 argument"
                           : "_mm_*_ps intrinsic expects a float4 argument");
        return;
    }

    if (intr->arity == 1) {
        /* Unary: XMM0 = OP(XMM0).  Covers sqrt_ps/pd and movemask_ps. */
        if (intr->flags & CC_INTR_MOVEMASK) {
            /* MOVMSKPS eax, xmm0 : 0F 50 /r, reg=EAX=0, r/m=xmm0=0 -> 0xC0.
             * Result is a 4-bit sign mask in EAX - type becomes int.*/
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x50);
            cc_emit8(cc, 0xC0);
            cc_expect(cc, CC_TOK_RPAREN);
            cc->expr.type = TYPE_INT;
            return;
        }
        /* SQRTPS xmm0, xmm0 : 0F 51 C0   (or SQRTPD: 66 0F 51 C0) */
        cc_intr_emit_op_rr(cc, intr->prefix, intr->opcode, 0, 0, intr->imm8);
        cc_expect(cc, CC_TOK_RPAREN);
        cc->expr.type = vec_type;
        return;
    }

    /* Binary: spill arg0 (in XMM0), parse arg1, reload into XMM1. */
    cc_intr_spill_xmm0(cc);
    cc_expect(cc, CC_TOK_COMMA);
    cc_parse_expression(cc, 1);
    if (cc->error)
        return;
    if (cc->expr.type != vec_type) {
        cc_error(cc, is_pd ? "_mm_*_pd intrinsic second arg must be double2"
                           : "_mm_*_ps intrinsic second arg must be float4");
        return;
    }
    cc_intr_restore_xmm1(cc);
    /* Now XMM0 = arg1, XMM1 = arg0. */

    int dst, src;
    if (intr->flags & CC_INTR_COMMUT) {
        /* Commutative: xmm0 <op>= xmm1 - result directly in XMM0. */
        dst = 0;
        src = 1;
    } else if (intr->flags & CC_INTR_SWAP) {
        /* cmpgt(a,b) == cmplt(b,a): XMM1 (old arg0=a) vs XMM0 (arg1=b).
         * After swap we want the "a vs b" semantics mapped onto cmplt of
         * b and a, so compute (XMM0 op XMM1) directly and leave result
         * in XMM0.  That is: XMM0 op= XMM1 using the base opcode.*/
        dst = 0;
        src = 1;
    } else {
        /* Non-commutative (sub, div, cmplt, cmple, cmpneq-strict).
         * _mm_sub_ps(a, b) = a - b.  XMM1 holds a, XMM0 holds b. So
         * we compute XMM1 <op>= XMM0 (writing into XMM1), then move
         * XMM1 into XMM0 via MOVAPS so callers see the usual
         * XMM0-accumulator convention.*/
        dst = 1;
        src = 0;
    }

    cc_intr_emit_op_rr(cc, intr->prefix, intr->opcode, dst, src, intr->imm8);

    if (dst == 1) {
        /* MOVAPS xmm0, xmm1 : 0F 28 C1 (ModR/M mod=11, reg=xmm0=0, r/m=xmm1=1). */
        cc_emit8(cc, 0x0F);
        cc_emit8(cc, 0x28);
        cc_emit8(cc, 0xC1);
    }

    cc_expect(cc, CC_TOK_RPAREN);
    cc->expr.type = (intr->flags & CC_INTR_RET_INT) ? TYPE_INT : vec_type;
}

int cc_extract_simd_lane(cc_state_t *cc, cc_type_t vector_type) {
    cc_advance(cc); /* consume '.' */
    cc_token_t field_token = cc_next(cc);
    if (field_token.type != CC_TOK_IDENT) {
        cc_error(cc, "expected SIMD lane name after '.'");
        return 0;
    }

    char field = field_token.text[0];
    if (field == '\0' || field_token.text[1] != '\0') {
        cc_error(cc, "invalid SIMD lane name");
        return 0;
    }

    if (vector_type == TYPE_FLOAT4) {
        int lane;
        if (field == 'x')
            lane = 0;
        else if (field == 'y')
            lane = 1;
        else if (field == 'z')
            lane = 2;
        else if (field == 'w')
            lane = 3;
        else {
            cc_error(cc, "float4 lane must be .x, .y, .z, or .w");
            return 0;
        }
        if (lane != 0) {
            uint8_t immediate = (uint8_t)(lane | (lane << 2) | (lane << 4) | (lane << 6));
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0xC6); /* SHUFPS */
            cc_emit8(cc, 0xC0);
            cc_emit8(cc, immediate);
        }
        cc->expr.type = TYPE_FLOAT;
        cc->expr.elem_size = 4;
    } else {
        if (field == 'y') {
            cc_emit8(cc, 0x66);
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0xC6); /* SHUFPD */
            cc_emit8(cc, 0xC0);
            cc_emit8(cc, 0x01);
        } else if (field != 'x') {
            cc_error(cc, "double2 lane must be .x or .y");
            return 0;
        }
        cc->expr.type = TYPE_DOUBLE;
        cc->expr.elem_size = 8;
    }

    cc->expr.struct_index = -1;
    cc->expr.dim2 = 0;
    cc->expr.array_rank = 0;
    cc->expr.array_elem_type = TYPE_INT;
    cc->expr.simd_lane = 1;
    return 1;
}

int cc_emit_function_address_value(cc_state_t *cc, cc_symbol_t *symbol) {
    if (!symbol || (symbol->kind != SYM_FUNC && symbol->kind != SYM_KERNEL)) {
        cc_error(cc, "function address requires a function");
        return 0;
    }

    if (symbol->kind == SYM_KERNEL) {
        cc_emit_mov_eax_imm(cc, symbol->address);
    } else if (symbol->is_defined) {
        cc_emit_mov_eax_imm(cc, cc->code_base + (uint32_t)symbol->offset);
    } else {
        cc_emit8(cc, 0xB8); /* mov eax, imm32 */
        if (!cc_record_function_patch(cc, symbol->name, cc->code_pos, CC_PATCH_CODE_ABSOLUTE))
            return 0;
        cc_emit32(cc, 0);
    }

    cc->expr.type = TYPE_FUNC_PTR;
    cc_set_expr_function_signature(cc, symbol);
    return !cc->error;
}

int cc_emit_retained_postfix_call(cc_state_t *cc, int signature_handle) {
    cc_symbol_t callee;
    int argc = 0;
    int arg_sizes[CC_MAX_PARAMS];
    int total_arg_bytes = 0;
    int return_struct_index;
    cc_type_t return_type;

    memset(&callee, 0, sizeof(callee));
    callee.kind = SYM_LOCAL;
    callee.type = TYPE_FUNC_PTR;
    if (!cc_copy_function_pointer_signature_handle(cc, signature_handle, &callee)) {
        cc_error(cc, "invalid function-pointer field signature");
        return 0;
    }
    return_type = callee.function_pointer_return_type;
    return_struct_index = callee.struct_index;

    /* Keep the selected field value below the arguments. Argument layout only
     * permutes the source arguments at the top of the stack. */
    cc_emit_push_eax(cc);
    cc_advance(cc); /* consume '(' */
    if (cc_lex_peek_type(cc) != CC_TOK_RPAREN) {
        for (;;) {
            if (argc >= CC_MAX_PARAMS) {
                cc_error(cc, "too many call arguments");
                return 0;
            }
            cc_parse_expression(cc, 1);
            if (!cc_emit_call_argument_push(cc, &callee, argc, &arg_sizes[argc]))
                return 0;
            total_arg_bytes += arg_sizes[argc];
            argc++;
            if (!cc_match(cc, CC_TOK_COMMA))
                break;
        }
    }
    cc_expect(cc, CC_TOK_RPAREN);
    if (cc->error)
        return 0;
    if (!cc_validate_named_call_arity(cc, &callee, argc) ||
        !cc_emit_cdecl_argument_layout(cc, arg_sizes, argc))
        return 0;

    /* mov eax, [esp + total_arg_bytes]; call eax */
    cc_emit8(cc, 0x8B);
    cc_emit8(cc, 0x84);
    cc_emit8(cc, 0x24);
    cc_emit32(cc, (uint32_t)total_arg_bytes);
    cc_emit8(cc, 0xFF);
    cc_emit8(cc, 0xD0);
    cc_emit_add_esp(cc, (int32_t)total_arg_bytes + 4);

    cc->expr.type = return_type;
    if (cc_is_halfword_type(return_type))
        cc_emit_normalize_halfword(cc, return_type);
    else if (cc_is_wide_integer_type(return_type))
        cc_emit_accept_wide_result(cc);
    cc_seed_pointer_subscript_metadata(cc, return_type, return_struct_index);
    cc->expr.const_qualifiers = callee.return_const_qualifiers;
    cc->expr.direct_lvalue_sym = NULL;
    cc->expr.indirect_lvalue = 0;
    cc_clear_expr_callable_provenance(cc);
    return !cc->error;
}

void cc_parse_ident_expr(cc_state_t *cc) {
    char name[CC_MAX_IDENT];
    int i = 0;
    cc_reset_expr_subscript_metadata(cc);
    cc_clear_expr_callable_provenance(cc);
    while (cc->cur.text[i] && i < CC_MAX_IDENT - 1) {
        name[i] = cc->cur.text[i];
        i++;
    }
    name[i] = '\0';

    /* Function call? */
    if (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
        /* Short-circuit recognised SSE intrinsics (`_mm_*_ps`).
         * These inline as a single SSE opcode instead of a call.  Keep this
         * check before any argument parsing so we don't push-then-discard.*/
        const cc_intrin_t *intr = cc_intrin_lookup(name);
        if (intr) {
            cc_advance(cc); /* consume '(' */
            cc_emit_intrinsic(cc, intr);
            cc_reset_expr_subscript_metadata(cc);
            cc->expr.direct_lvalue_sym = NULL;
            cc_clear_expr_callable_provenance(cc);
            cc->expr.indirect_lvalue = 0;
            return;
        }
        cc_symbol_t *call_sym = cc_sym_find(cc, name);
        if (call_sym &&
            (call_sym->kind == SYM_LOCAL || call_sym->kind == SYM_PARAM ||
             call_sym->kind == SYM_GLOBAL) &&
            call_sym->type == TYPE_FUNC_PTR && !cc_symbol_has_cdecl_parameter_metadata(call_sym) &&
            cc_is_simd_value_type(call_sym->function_pointer_return_type)) {
            cc_error(cc, "SIMD function-pointer returns are not supported");
            return;
        }
        cc_advance(cc); /* consume '(' */

        /* Evaluate arguments in source order and retain their stack widths. */
        int argc = 0;
        int arg_sizes[CC_MAX_PARAMS];
        int total_arg_bytes = 0;

        if (cc_lex_peek_type(cc) != CC_TOK_RPAREN) {
            /* Parse first argument */
            cc_parse_expression(cc, 1);
            if (!cc_emit_call_argument_push(cc, call_sym, argc, &arg_sizes[argc]))
                return;
            total_arg_bytes += arg_sizes[argc];
            argc++;

            while (cc_match(cc, CC_TOK_COMMA)) {
                cc_parse_expression(cc, 1);
                if (argc >= CC_MAX_PARAMS) {
                    cc_error(cc, "too many call arguments");
                    break;
                }
                if (!cc_emit_call_argument_push(cc, call_sym, argc, &arg_sizes[argc]))
                    return;
                total_arg_bytes += arg_sizes[argc];
                argc++;
            }
        }
        cc_expect(cc, CC_TOK_RPAREN);

        if (!cc_validate_named_call_arity(cc, call_sym, argc))
            return;

        if (!cc_emit_cdecl_argument_layout(cc, arg_sizes, argc))
            return;

        /* Builtins: Print(fmt, ...) and PrintLine(fmt, ...) */
        if (strcmp(name, "Print") == 0 || strcmp(name, "PrintLine") == 0) {
            if (argc <= 0) {
                cc_error(cc, "Print/PrintLine require at least a format argument");
                return;
            }

            cc_symbol_t *printf_sym =
                cc_sym_find(cc, (strcmp(name, "Print") == 0) ? "__cc_Print" : "__cc_PrintLine");
            if (!printf_sym || printf_sym->kind != SYM_KERNEL) {
                cc_error(cc, "Print builtin binding missing");
                return;
            }

            cc_emit_call_abs(cc, printf_sym->address);
            cc_emit_add_esp(cc, (int32_t)total_arg_bytes);

            cc->expr.type = TYPE_VOID;
            cc_reset_expr_subscript_metadata(cc);
            return;
        }

        /* Look up function */
        cc_symbol_t *sym = call_sym;
        /* Remember callee's return type so we can set cc->expr.type
         * correctly after cleanup (default is TYPE_INT for unknown/forward refs).*/
        cc_type_t call_ret_type = TYPE_INT;
        int call_ret_struct_index = -1;
        if (sym && (sym->kind == SYM_FUNC || sym->kind == SYM_KERNEL)) {
            call_ret_type = sym->type;
            call_ret_struct_index = sym->struct_index;
        } else if (sym &&
                   (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM || sym->kind == SYM_GLOBAL) &&
                   sym->type == TYPE_FUNC_PTR) {
            call_ret_type = sym->function_pointer_return_type;
            call_ret_struct_index = sym->struct_index;
        }
        if (sym) {
            /* HolyC-style auto-main: if the user explicitly calls main() at the
             * top level, suppress the post-parse auto-call so main doesn't run
             * twice. Only flag for SYM_FUNC (a kernel binding called "main"
             * would be unusual and shouldn't toggle this).*/
            if (cc->in_top_level && sym->kind == SYM_FUNC && strcmp(name, "main") == 0) {
                cc->main_called_top_level = 1;
            }
            if (sym->kind == SYM_KERNEL) {
                cc_emit_call_abs(cc, sym->address);
            } else if (sym->kind == SYM_FUNC) {
                if (sym->is_defined) {
                    /* Direct call to known address */
                    uint32_t target = cc->code_base + (uint32_t)sym->offset;
                    cc_emit_call_abs(cc, target);
                } else {
                    /* Forward reference - add patch */
                    cc_emit_forward_call(cc, name);
                }
            } else if ((sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM ||
                        sym->kind == SYM_GLOBAL) &&
                       !sym->is_array && (sym->type == TYPE_FUNC_PTR || sym->type == TYPE_PTR)) {
                /* Call through stored pointer (e.g. void* + cast pattern). */
                if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
                    cc_emit_load_local(cc, sym->offset);
                } else {
                    cc_emit8(cc, 0xA1); /* mov eax, [addr] */
                    cc_emit32(cc, sym->address);
                }
                cc_emit8(cc, 0xFF);
                cc_emit8(cc, 0xD0); /* call eax */
            } else {
                cc_error(cc, "not a function");
            }
        } else {
            /* Unknown function - create forward ref */
            if (cc->in_top_level && strcmp(name, "main") == 0) {
                cc->main_called_top_level = 1;
            }
            cc_symbol_t *fsym = cc_sym_add(cc, name, SYM_FUNC, TYPE_INT);
            if (fsym) {
                fsym->param_count = argc;
                fsym->is_defined = 0;
            }
            cc_emit_forward_call(cc, name);
        }

        /* Clean up the complete outgoing area. Four, eight, and sixteen-byte
         * slots all contribute their actual width to total_arg_bytes. */
        if (total_arg_bytes > 0) {
            cc_emit_add_esp(cc, (int32_t)total_arg_bytes);
        }

        if (strcmp(name, "print") == 0 || strcmp(name, "println") == 0) {
            cc->expr.type = TYPE_VOID;
        } else {
            /* Floating and packed results live in XMM0. The wide integer
             * result arrives in EDX:EAX and moves to the expression lane. */
            cc->expr.type = call_ret_type;
            if (cc_is_halfword_type(call_ret_type))
                cc_emit_normalize_halfword(cc, call_ret_type);
            else if (cc_is_wide_integer_type(call_ret_type))
                cc_emit_accept_wide_result(cc);
            if (call_ret_type == TYPE_FLOAT || call_ret_type == TYPE_DOUBLE ||
                call_ret_type == TYPE_FLOAT4 || call_ret_type == TYPE_DOUBLE2) {
            }
        }
        cc_seed_pointer_subscript_metadata(cc, cc->expr.type, call_ret_struct_index);
        cc->expr.const_qualifiers =
            cc_is_object_pointer_type(cc->expr.type) && sym ? sym->return_const_qualifiers : 0;
        cc->expr.direct_lvalue_sym = NULL;
        cc_clear_expr_callable_provenance(cc);
        cc->expr.indirect_lvalue = 0;
        return;
    }

    /* Variable reference */
    cc_symbol_t *sym = cc_sym_find(cc, name);
    if (!sym) {
        cc_error(cc, "undefined variable");
        return;
    }

    if (sym->type == TYPE_FUNC_PTR)
        cc_set_expr_function_signature(cc, sym);

    if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
        if (sym->is_array || sym->type == TYPE_STRUCT) {
            /* Arrays and structs: load the base address via LEA, not the value */
            cc_emit_lea_local(cc, sym->offset);
        } else if (sym->type == TYPE_FLOAT) {
            /* Load float local into XMM0. */
            cc_emit_movss_xmm_local(cc, 0, sym->offset);
        } else if (sym->type == TYPE_DOUBLE || cc_is_wide_integer_type(sym->type)) {
            cc_emit_movsd_xmm_local(cc, 0, sym->offset);
        } else if (sym->type == TYPE_FLOAT4 || sym->type == TYPE_DOUBLE2) {
            /* Load 16-byte SIMD local into XMM0 via MOVUPS.
             * (MOVUPS instead of MOVAPS because EBP-relative offsets aren't
             * guaranteed 16-aligned under the prologue - see
             * cc_emit_movups_xmm_local comment.)
             *
             * If the next token is '.', extract a scalar element
             * (.x/.y/.z/.w for float4, .x/.y for double2) and leave that
             * scalar in XMM0's low lane.  SHUFPS imm8 = lane*0x55 broadcasts
             * a given 32-bit lane into position 0 (and the other three, but
             * scalar math only reads the low lane).  SHUFPD imm8 = 0x01
             * swaps the two 64-bit lanes of double2.*/
            cc_emit_movups_xmm_local(cc, 0, sym->offset);
            cc->expr.type = sym->type;
            cc->expr.struct_index = sym->struct_index;
            cc->expr.elem_size = 16;

            if (cc_lex_peek_type(cc) == CC_TOK_DOT && !cc_extract_simd_lane(cc, sym->type))
                return;
            return;
        } else if (cc_is_halfword_type(sym->type)) {
            cc_emit_load_local_halfword(cc, sym->offset, sym->type);
        } else {
            cc_emit_load_local(cc, sym->offset);
        }
        cc->expr.type = sym->type;
        cc->expr.struct_index = sym->struct_index;
        cc->expr.dim2 = (sym->is_array) ? sym->array_dim2 : 0;
        cc->expr.array_rank = sym->is_array ? sym->array_rank : 0;
        cc->expr.array_elem_type = sym->is_array ? sym->array_elem_type : TYPE_INT;
        cc->expr.array_object_size = sym->is_array ? sym->array_object_size : 0;
        if (sym->is_array && sym->array_elem_size > 0)
            cc->expr.elem_size = sym->array_elem_size;
        else if ((sym->type == TYPE_STRUCT_PTR || sym->type == TYPE_STRUCT) &&
                 sym->struct_index >= 0 && sym->struct_index < cc->struct_count)
            cc->expr.elem_size = cc->structs[sym->struct_index].total_size;
        else if (sym->type == TYPE_SHORT_PTR || sym->type == TYPE_USHORT_PTR) {
            cc->expr.elem_size = 2;
            cc->expr.array_elem_type = cc_pointed_object_type(sym->type);
        } else if (sym->type == TYPE_CHAR_PTR || sym->type == TYPE_CHAR)
            cc->expr.elem_size = 1;
        else if (sym->type == TYPE_FLOAT_PTR) {
            cc->expr.elem_size = 4;
            cc->expr.array_elem_type = TYPE_FLOAT;
        } else if (sym->type == TYPE_DOUBLE_PTR || cc_is_wide_pointer_type(sym->type)) {
            cc->expr.elem_size = 8;
            cc->expr.array_elem_type = cc_pointed_object_type(sym->type);
        } else if (sym->type == TYPE_UINT_PTR) {
            cc->expr.elem_size = 4;
            cc->expr.array_elem_type = TYPE_UINT;
        } else if (cc_is_simd_value_type(sym->type)) {
            cc->expr.elem_size = 16;
        } else
            cc->expr.elem_size = 4;
    } else if (sym->kind == SYM_GLOBAL) {
        if (sym->is_array || sym->type == TYPE_STRUCT) {
            /* Arrays/structs: load the base address as immediate */
            cc_emit_mov_eax_imm(cc, sym->address);
        } else if (sym->type == TYPE_FLOAT) {
            cc_emit_movss_xmm_disp32(cc, 0, sym->address);
        } else if (sym->type == TYPE_DOUBLE || cc_is_wide_integer_type(sym->type)) {
            cc_emit_movsd_xmm_disp32(cc, 0, sym->address);
        } else if (sym->type == TYPE_FLOAT4 || sym->type == TYPE_DOUBLE2) {
            cc_emit_movups_xmm_disp32(cc, 0, sym->address);
        } else if (cc_is_halfword_type(sym->type)) {
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, sym->type == TYPE_SHORT ? 0xBF : 0xB7);
            cc_emit8(cc, 0x05);
            cc_emit32(cc, sym->address);
        } else {
            /* Scalar: load value from memory */
            cc_emit8(cc, 0xA1); /* mov eax, [addr] */
            cc_emit32(cc, sym->address);
        }
        cc->expr.type = sym->type;
        cc->expr.struct_index = sym->struct_index;
        cc->expr.dim2 = (sym->is_array) ? sym->array_dim2 : 0;
        cc->expr.array_rank = sym->is_array ? sym->array_rank : 0;
        cc->expr.array_elem_type = sym->is_array ? sym->array_elem_type : TYPE_INT;
        cc->expr.array_object_size = sym->is_array ? sym->array_object_size : 0;
        if (sym->is_array && sym->array_elem_size > 0)
            cc->expr.elem_size = sym->array_elem_size;
        else if ((sym->type == TYPE_STRUCT_PTR || sym->type == TYPE_STRUCT) &&
                 sym->struct_index >= 0 && sym->struct_index < cc->struct_count)
            cc->expr.elem_size = cc->structs[sym->struct_index].total_size;
        else if (sym->type == TYPE_SHORT_PTR || sym->type == TYPE_USHORT_PTR) {
            cc->expr.elem_size = 2;
            cc->expr.array_elem_type = cc_pointed_object_type(sym->type);
        } else if (sym->type == TYPE_CHAR_PTR || sym->type == TYPE_CHAR)
            cc->expr.elem_size = 1;
        else if (sym->type == TYPE_FLOAT_PTR) {
            cc->expr.elem_size = 4;
            cc->expr.array_elem_type = TYPE_FLOAT;
        } else if (sym->type == TYPE_DOUBLE_PTR || cc_is_wide_pointer_type(sym->type)) {
            cc->expr.elem_size = 8;
            cc->expr.array_elem_type = cc_pointed_object_type(sym->type);
        } else if (sym->type == TYPE_UINT_PTR) {
            cc->expr.elem_size = 4;
            cc->expr.array_elem_type = TYPE_UINT;
        } else if (cc_is_simd_value_type(sym->type)) {
            cc->expr.elem_size = 16;
        } else
            cc->expr.elem_size = 4;
    } else if (sym->kind == SYM_FUNC || sym->kind == SYM_KERNEL) {
        (void)cc_emit_function_address_value(cc, sym);
    }
    if (sym->is_array && sym->array_elem_type == TYPE_FUNC_PTR &&
        sym->function_pointer_signature_handle >= 0)
        cc_set_expr_function_signature_handle(cc, sym->function_pointer_signature_handle);
}
