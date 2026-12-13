/**
 * @file cupidc_elf.cc
 * @brief Emit shell CupidC arithmetic, fix up addresses and write ELF files.
 *
 * The JIT and ELF writer share instruction encoders and fixups for calls, function
 * pointers and local jumps. Only saved programs need the ELF wrapper.
 * The loader maps code at CC_AOT_CODE_BASE and nonempty data at
 * CC_AOT_DATA_BASE.
 */

#include "cupidc.h"
#include "exec.h"
#include "kernel.h"
#include "serial.h"
#include "string.h"
#include "vfs.h"

void cc_emit8(cc_state_t *cc, uint8_t b) {
    if (cc->error)
        return;
    if (cc->code_pos >= CC_MAX_CODE) {
        cc_error(cc, "code section overflow");
        return;
    }
    cc->code[cc->code_pos++] = b;
}

/* A partial rel32 would leave a patch offset with no complete field. */
void cc_emit32(cc_state_t *cc, uint32_t v) {
    if (cc->error)
        return;
    if (cc->code_pos > CC_MAX_CODE - 4u) {
        cc_error(cc, "code section overflow");
        return;
    }
    uint8_t *out = cc->code + cc->code_pos;
    out[0] = (uint8_t)v;
    out[1] = (uint8_t)(v >> 8);
    out[2] = (uint8_t)(v >> 16);
    out[3] = (uint8_t)(v >> 24);
    cc->code_pos += 4;
}

/* jmp rel32 (unconditional) - returns offset for patching */
uint32_t cc_emit_jmp_placeholder(cc_state_t *cc) {
    cc_emit8(cc, 0xE9);
    uint32_t patch_pos = cc->code_pos;
    cc_emit32(cc, 0);
    return patch_pos;
}

/* jcc rel32 (conditional jump) - returns offset for patching */
uint32_t cc_emit_jcc_placeholder(cc_state_t *cc, uint8_t cond) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, cond);
    uint32_t patch_pos = cc->code_pos;
    cc_emit32(cc, 0);
    return patch_pos;
}

/* Patch a relative jump/call target to the current code position */
void cc_patch_jump(cc_state_t *cc, uint32_t patch_pos) {
    uint32_t target = cc->code_pos;
    uint32_t from = patch_pos + 4; /* instruction after the rel32 */
    int32_t rel = (int32_t)(target - from);
    cc_patch_code32(cc, patch_pos, (uint32_t)rel);
}

/* add esp, imm (clean up stack args).  Uses imm8 form when possible, else
 * imm32.  Callers may pass >127 when args include doubles.*/
void cc_emit_add_esp(cc_state_t *cc, int32_t val) {
    if (val == 0)
        return;
    if (val >= -128 && val <= 127) {
        cc_emit8(cc, 0x83);
        cc_emit8(cc, 0xC4);
        cc_emit8(cc, (uint8_t)(val & 0xFF));
    } else {
        cc_emit8(cc, 0x81);
        cc_emit8(cc, 0xC4);
        cc_emit32(cc, (uint32_t)val);
    }
}

/* movzx eax, al (zero-extend byte to dword) */
void cc_emit_movzx_eax_al(cc_state_t *cc) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0xB6);
    cc_emit8(cc, 0xC0);
}

void cc_emit_integer_xmm_op(cc_state_t *cc, uint8_t opcode, int dest, int src) {
    cc_emit8(cc, 0x66);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, opcode);
    cc_emit8(cc, (uint8_t)(0xC0 | (dest << 3) | src));
}

void cc_emit_movd_from_xmm(cc_state_t *cc, int dest, int src) {
    cc_emit_integer_xmm_op(cc, 0x7E, src, dest);
}

void cc_emit_widen_word(cc_state_t *cc, cc_type_t type, int xmm) {
    cc_emit_integer_xmm_op(cc, 0x6E, xmm, 0); /* movd xmm, eax */
    if (type == TYPE_UINT || type == TYPE_CHAR || type == TYPE_USHORT)
        return;
    cc_emit8(cc, 0x99); /* cdq */
    cc_emit_integer_xmm_op(cc, 0x6E, 2, 2); /* movd xmm2, edx */
    cc_emit_integer_xmm_op(cc, 0x62, xmm, 2); /* punpckldq xmm, xmm2 */
}

void cc_emit_shift_right_wide_immediate(cc_state_t *cc, int xmm, int bits) {
    cc_emit_integer_xmm_op(cc, 0x73, 2, xmm); /* psrlq xmm, imm8 */
    cc_emit8(cc, (uint8_t)bits);
}

/* i386 cdecl returns an eight-byte integer in EDX:EAX. */
void cc_emit_accept_wide_result(cc_state_t *cc) {
    cc_emit_integer_xmm_op(cc, 0x6E, 0, 0); /* movd xmm0, eax */
    cc_emit_integer_xmm_op(cc, 0x6E, 2, 2); /* movd xmm2, edx */
    cc_emit_integer_xmm_op(cc, 0x62, 0, 2); /* punpckldq xmm0, xmm2 */
}

void cc_emit_wide_return(cc_state_t *cc) {
    cc_emit_movd_from_xmm(cc, 0, 0);
    cc_emit_shift_right_wide_immediate(cc, 0, 32);
    cc_emit_movd_from_xmm(cc, 2, 0);
}

/* Push an XMM double onto the stack: SUB ESP,8 + MOVSD [ESP], xmm.
 * Used by function-call arg-push loop when arg is TYPE_DOUBLE.*/
void cc_emit_push_xmm_double(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0x83); /* sub esp, 8 */
    cc_emit8(cc, 0xEC);
    cc_emit8(cc, 0x08);
    cc_emit8(cc, 0xF2); /* movsd [esp], xmm */
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, (uint8_t)(0x04 | ((xmm & 7) << 3)));
    cc_emit8(cc, 0x24);
}

/* MOVAPS xmm_dst, xmm_src: 0F 28 /r (mod=11).  Used to move an
 * FP return value into XMM0 before emitting the epilogue.*/
void cc_emit_movaps_xmm_xmm(cc_state_t *cc, int dst, int src) {
    if (dst == src)
        return;
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x28);
    cc_emit8(cc, (uint8_t)(0xC0 | ((dst & 7) << 3) | (src & 7)));
}

/* Compare the scalar left operand in XMM1 with the right operand in XMM0.
 * UCOMISS and UCOMISD report an unordered comparison by setting PF, ZF, and
 * CF. The parity checks below keep NaN unequal to every value, including
 * itself, while making every ordered relation false. */
void cc_emit_compare_xmm1_xmm0(cc_state_t *cc, int is_double, cc_token_type_t op) {
    if (is_double)
        cc_emit8(cc, 0x66);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x2E); /* UCOMISS/UCOMISD xmm1, xmm0 */
    cc_emit8(cc, 0xC8);

    switch (op) {
        case CC_TOK_EQEQ:
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x94);
            cc_emit8(cc, 0xC0); /* sete al */
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x9B);
            cc_emit8(cc, 0xC2); /* setnp dl */
            cc_emit8(cc, 0x20);
            cc_emit8(cc, 0xD0); /* and al, dl */
            break;
        case CC_TOK_NE:
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x95);
            cc_emit8(cc, 0xC0); /* setne al */
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x9A);
            cc_emit8(cc, 0xC2); /* setp dl */
            cc_emit8(cc, 0x08);
            cc_emit8(cc, 0xD0); /* or al, dl */
            break;
        case CC_TOK_LT:
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x92);
            cc_emit8(cc, 0xC0); /* setb al */
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x9B);
            cc_emit8(cc, 0xC2); /* setnp dl */
            cc_emit8(cc, 0x20);
            cc_emit8(cc, 0xD0); /* and al, dl */
            break;
        case CC_TOK_GT:
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x97);
            cc_emit8(cc, 0xC0); /* seta al */
            break;
        case CC_TOK_LE:
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x96);
            cc_emit8(cc, 0xC0); /* setbe al */
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x9B);
            cc_emit8(cc, 0xC2); /* setnp dl */
            cc_emit8(cc, 0x20);
            cc_emit8(cc, 0xD0); /* and al, dl */
            break;
        case CC_TOK_GE:
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x93);
            cc_emit8(cc, 0xC0); /* setae al */
            break;
        default:
            return;
    }
    cc_emit_movzx_eax_al(cc);
}

/* Convert the scalar floating value in XMM0 to C truth in EAX.
 * UCOMISS/UCOMISD sets ZF for either signed zero and PF for unordered
 * operands. Combining SETNE with SETP therefore makes both zero encodings
 * false while keeping every nonzero value, including NaN, true. */
void cc_emit_scalar_truth_xmm0(cc_state_t *cc, int is_double) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x57);
    cc_emit8(cc, 0xC9); /* xorps xmm1, xmm1 */

    if (is_double)
        cc_emit8(cc, 0x66);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x2E);
    cc_emit8(cc, 0xC1); /* ucomiss/ucomisd xmm0, xmm1 */

    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x95);
    cc_emit8(cc, 0xC0); /* setne al */
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x9A);
    cc_emit8(cc, 0xC2); /* setp dl */
    cc_emit8(cc, 0x08);
    cc_emit8(cc, 0xD0); /* or al, dl */
    cc_emit_movzx_eax_al(cc);
}

/* SETcc compares the low words as unsigned when the high words tie. */
static uint8_t integer_condition(cc_token_type_t op, int is_unsigned) {
    switch (op) {
        case CC_TOK_EQEQ: return 0x94;
        case CC_TOK_NE: return 0x95;
        case CC_TOK_LT: return is_unsigned ? 0x92 : 0x9C;
        case CC_TOK_LE: return is_unsigned ? 0x96 : 0x9E;
        case CC_TOK_GT: return is_unsigned ? 0x97 : 0x9F;
        case CC_TOK_GE: return is_unsigned ? 0x93 : 0x9D;
        default: return 0;
    }
}

static void emit_setcc(cc_state_t *cc, uint8_t condition) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, condition);
    cc_emit8(cc, 0xC0); /* setcc al */
}

static void emit_wide_comparison(cc_state_t *cc, cc_token_type_t op, int is_unsigned) {
    /* Compare high words first. Tied high words make the low-word comparison
     * unsigned regardless of the operands' signedness. */
    cc_emit_movd_from_xmm(cc, 3, 1); /* left low in EBX */
    cc_emit_movd_from_xmm(cc, 1, 0); /* right low in ECX */
    cc_emit_shift_right_wide_immediate(cc, 1, 32);
    cc_emit_shift_right_wide_immediate(cc, 0, 32);
    cc_emit_movd_from_xmm(cc, 0, 1); /* left high in EAX */
    cc_emit_movd_from_xmm(cc, 2, 0); /* right high in EDX */
    cc_emit8(cc, 0x39);
    cc_emit8(cc, 0xD0); /* cmp eax, edx */
    uint32_t different_high_words = cc_emit_jcc_placeholder(cc, 0x85);
    cc_emit8(cc, 0x39);
    cc_emit8(cc, 0xCB); /* cmp ebx, ecx */
    emit_setcc(cc, integer_condition(op, 1));
    uint32_t done = cc_emit_jmp_placeholder(cc);
    cc_patch_jump(cc, different_high_words);
    emit_setcc(cc, integer_condition(op, is_unsigned));
    cc_patch_jump(cc, done);
    cc_emit_movzx_eax_al(cc);
}

static void emit_wide_multiply(cc_state_t *cc) {
    /* Keep the low product and the low words of both cross products. */
    cc_emit_movaps_xmm_xmm(cc, 2, 1);
    cc_emit_movaps_xmm_xmm(cc, 3, 0);
    cc_emit_shift_right_wide_immediate(cc, 2, 32);
    cc_emit_shift_right_wide_immediate(cc, 3, 32);
    cc_emit_integer_xmm_op(cc, 0xF4, 2, 0); /* pmuludq */
    cc_emit_integer_xmm_op(cc, 0xF4, 3, 1);
    cc_emit_integer_xmm_op(cc, 0xD4, 2, 3); /* paddq */
    cc_emit_integer_xmm_op(cc, 0x73, 6, 2); /* psllq xmm2, 32 */
    cc_emit8(cc, 32);
    cc_emit_integer_xmm_op(cc, 0xF4, 1, 0);
    cc_emit_integer_xmm_op(cc, 0xD4, 1, 2);
}

static void emit_wide_sign_mask(cc_state_t *cc, int dest, int src) {
    cc_emit_movaps_xmm_xmm(cc, dest, src);
    cc_emit_integer_xmm_op(cc, 0x72, 4, dest); /* psrad dest, 31 */
    cc_emit8(cc, 31);
    cc_emit_integer_xmm_op(cc, 0x70, dest, dest); /* pshufd dest, dest, 0x55 */
    cc_emit8(cc, 0x55);
}

/* With an all-zero or all-one mask, (value XOR mask) - mask changes the
 * sign exactly when needed. INT64_MIN has a valid unsigned magnitude. */
static void emit_wide_apply_sign(cc_state_t *cc, int value, int mask) {
    cc_emit_integer_xmm_op(cc, 0xEF, value, mask); /* pxor */
    cc_emit_integer_xmm_op(cc, 0xFB, value, mask); /* psubq */
}

static void emit_wide_shift(cc_state_t *cc, cc_token_type_t op, int is_unsigned) {
    if (op == CC_TOK_SHL) {
        cc_emit_integer_xmm_op(cc, 0xF3, 1, 0); /* psllq xmm1, xmm0 */
    } else if (is_unsigned) {
        cc_emit_integer_xmm_op(cc, 0xD3, 1, 0); /* psrlq xmm1, xmm0 */
    } else {
        /* Complement a negative value around the logical shift. XMM2
         * repeats the sign bit of the high word across both words. */
        emit_wide_sign_mask(cc, 2, 1);
        cc_emit_integer_xmm_op(cc, 0xEF, 1, 2);
        cc_emit_integer_xmm_op(cc, 0xD3, 1, 0);
        cc_emit_integer_xmm_op(cc, 0xEF, 1, 2);
    }
}

/* XMM1 holds the dividend and XMM0 the divisor. Compute unsigned magnitudes
 * in registers, then restore the quotient or remainder sign on the result. */
static void emit_wide_division(cc_state_t *cc, int remainder, int is_unsigned) {
    if (!is_unsigned) {
        emit_wide_sign_mask(cc, 4, 1);
        emit_wide_sign_mask(cc, 3, 0);
        emit_wide_apply_sign(cc, 1, 4);
        emit_wide_apply_sign(cc, 0, 3);
        if (!remainder)
            cc_emit_integer_xmm_op(cc, 0xEF, 4, 3); /* quotient sign is the XOR */
    }

    cc_emit8(cc, 0x53); /* push ebx */
    cc_emit8(cc, 0x56); /* push esi */
    cc_emit_push_xmm_double(cc, 0); /* divisor at [esp] and [esp+4] */
    cc_emit_movd_from_xmm(cc, 3, 1); /* dividend low word in EBX */
    cc_emit_shift_right_wide_immediate(cc, 1, 32);
    cc_emit_movd_from_xmm(cc, 0, 1); /* dividend high word in EAX */

    cc_emit8(cc, 0x83); /* cmp dword [esp+4], 0 */
    cc_emit8(cc, 0x7C);
    cc_emit8(cc, 0x24);
    cc_emit8(cc, 0x04);
    cc_emit8(cc, 0);
    uint32_t wide_divisor = cc_emit_jcc_placeholder(cc, 0x85);
    cc_emit8(cc, 0x31); /* xor edx, edx */
    cc_emit8(cc, 0xD2);
    cc_emit8(cc, 0xF7); /* div dword [esp]: quotient high and partial remainder */
    cc_emit8(cc, 0x34);
    cc_emit8(cc, 0x24);
    if (!remainder) {
        cc_emit8(cc, 0x89); /* mov ecx, eax */
        cc_emit8(cc, 0xC1);
    }
    cc_emit8(cc, 0x89); /* mov eax, ebx */
    cc_emit8(cc, 0xD8);
    cc_emit8(cc, 0xF7); /* div dword [esp]: quotient low and remainder */
    cc_emit8(cc, 0x34);
    cc_emit8(cc, 0x24);
    if (remainder) {
        cc_emit8(cc, 0x89); /* mov eax, edx */
        cc_emit8(cc, 0xD0);
        cc_emit8(cc, 0x31); /* xor edx, edx */
        cc_emit8(cc, 0xD2);
    } else {
        cc_emit8(cc, 0x89); /* mov edx, ecx */
        cc_emit8(cc, 0xCA);
    }
    uint32_t done = cc_emit_jmp_placeholder(cc);

    /* A divisor with a high word exceeds the dividend's first 32 bits.
     * Start the restoring loop with those bits as its initial remainder;
     * the remaining 32 rounds then build the entire one-word quotient. */
    cc_patch_jump(cc, wide_divisor);
    cc_emit8(cc, 0x31); /* xor edx, edx */
    cc_emit8(cc, 0xD2);
    cc_emit8(cc, 0xBE); /* mov esi, 32 */
    cc_emit32(cc, 32);
    uint32_t next_bit = cc->code_pos;
    cc_emit8(cc, 0x01); /* add ebx, ebx */
    cc_emit8(cc, 0xDB);
    cc_emit8(cc, 0x11); /* adc eax, eax */
    cc_emit8(cc, 0xC0);
    cc_emit8(cc, 0x11); /* adc edx, edx */
    cc_emit8(cc, 0xD2);

    cc_emit8(cc, 0x3B); /* cmp edx, [esp+4] */
    cc_emit8(cc, 0x54);
    cc_emit8(cc, 0x24);
    cc_emit8(cc, 0x04);
    uint32_t high_above = cc_emit_jcc_placeholder(cc, 0x87);
    uint32_t high_below = cc_emit_jcc_placeholder(cc, 0x82);
    cc_emit8(cc, 0x3B); /* cmp eax, [esp] */
    cc_emit8(cc, 0x04);
    cc_emit8(cc, 0x24);
    uint32_t low_below = cc_emit_jcc_placeholder(cc, 0x82);
    cc_patch_jump(cc, high_above);
    cc_emit8(cc, 0x2B); /* sub eax, [esp] */
    cc_emit8(cc, 0x04);
    cc_emit8(cc, 0x24);
    cc_emit8(cc, 0x1B); /* sbb edx, [esp+4] */
    cc_emit8(cc, 0x54);
    cc_emit8(cc, 0x24);
    cc_emit8(cc, 0x04);
    cc_emit8(cc, 0x43); /* inc ebx */
    cc_patch_jump(cc, high_below);
    cc_patch_jump(cc, low_below);
    cc_emit8(cc, 0x4E); /* dec esi */
    cc_emit8(cc, 0x0F); /* jnz next_bit */
    cc_emit8(cc, 0x85);
    cc_emit32(cc, next_bit - (cc->code_pos + 4u));

    if (!remainder) {
        cc_emit8(cc, 0x89); /* mov eax, ebx */
        cc_emit8(cc, 0xD8);
        cc_emit8(cc, 0x31); /* xor edx, edx */
        cc_emit8(cc, 0xD2);
    }
    cc_patch_jump(cc, done);
    cc_emit_add_esp(cc, 8);
    cc_emit8(cc, 0x5E); /* pop esi */
    cc_emit8(cc, 0x5B); /* pop ebx */
    cc_emit_accept_wide_result(cc);
    if (!is_unsigned)
        emit_wide_apply_sign(cc, 0, 4);
    cc_emit_movaps_xmm_xmm(cc, 1, 0);
}

/* Both ordinary and compound operators arrive with EBX on the left
 * and EAX on the right. Return the value in EAX. */
void cc_emit_word_operation(cc_state_t *cc, cc_token_type_t op, cc_type_t operation_type) {
    int is_unsigned = operation_type == TYPE_UINT;
    switch (op) {
        case CC_TOK_PLUS:
            cc_emit8(cc, 0x01);
            cc_emit8(cc, 0xD8); /* add eax, ebx */
            break;
        case CC_TOK_MINUS:
            /* ebx - eax: sub ebx, eax then mov eax, ebx */
            cc_emit8(cc, 0x29);
            cc_emit8(cc, 0xC3); /* sub ebx, eax */
            cc_emit8(cc, 0x89);
            cc_emit8(cc, 0xD8); /* mov eax, ebx */
            break;
        case CC_TOK_STAR:
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0xAF); /* imul eax, ebx */
            cc_emit8(cc, 0xC3);
            break;
        case CC_TOK_SLASH:
        case CC_TOK_PERCENT:
        case CC_TOK_SHL:
        case CC_TOK_SHR:
            cc_emit8(cc, 0x89);
            cc_emit8(cc, 0xC1); /* mov ecx, eax */
            cc_emit8(cc, 0x89);
            cc_emit8(cc, 0xD8); /* mov eax, ebx */
            if (op == CC_TOK_SHL || op == CC_TOK_SHR) {
                cc_emit8(cc, 0xD3);
                cc_emit8(cc, op == CC_TOK_SHL ? 0xE0 : (is_unsigned ? 0xE8 : 0xF8));
                break;
            }
            if (is_unsigned) {
                cc_emit8(cc, 0x31);
                cc_emit8(cc, 0xD2); /* xor edx, edx */
            } else {
                cc_emit8(cc, 0x99); /* cdq */
            }
            cc_emit8(cc, 0xF7);
            cc_emit8(cc, is_unsigned ? 0xF1 : 0xF9); /* div / idiv ecx */
            if (op == CC_TOK_PERCENT) {
                cc_emit8(cc, 0x89);
                cc_emit8(cc, 0xD0); /* mov eax, edx */
            }
            break;
        case CC_TOK_AMP:
            cc_emit8(cc, 0x21);
            cc_emit8(cc, 0xD8); /* and eax, ebx */
            break;
        case CC_TOK_BOR:
            cc_emit8(cc, 0x09);
            cc_emit8(cc, 0xD8); /* or eax, ebx */
            break;
        case CC_TOK_BXOR:
            cc_emit8(cc, 0x31);
            cc_emit8(cc, 0xD8); /* xor eax, ebx */
            break;
        default: {
            uint8_t condition = integer_condition(op, is_unsigned);
            if (!condition) {
                cc_error(cc, "unsupported operator");
                return;
            }
            cc_emit8(cc, 0x39);
            cc_emit8(cc, 0xC3); /* cmp ebx, eax */
            emit_setcc(cc, condition);
            cc_emit_movzx_eax_al(cc);
            break;
        }
    }
}

/* Both operands are ready in XMM1 (left) and XMM0 (right). The original
 * types determine signedness after promotion. */
cc_type_t cc_emit_wide_operation(cc_state_t *cc, cc_token_type_t op,
                                 cc_type_t left, cc_type_t right) {
    int shift = op == CC_TOK_SHL || op == CC_TOK_SHR;
    int is_unsigned = shift ? left == TYPE_U64 || left == TYPE_UINT
                            : left == TYPE_U64 || right == TYPE_U64;
    switch (op) {
        case CC_TOK_PLUS: cc_emit_integer_xmm_op(cc, 0xD4, 1, 0); break; /* paddq */
        case CC_TOK_MINUS: cc_emit_integer_xmm_op(cc, 0xFB, 1, 0); break; /* psubq */
        case CC_TOK_AMP: cc_emit_integer_xmm_op(cc, 0xDB, 1, 0); break; /* pand */
        case CC_TOK_BOR: cc_emit_integer_xmm_op(cc, 0xEB, 1, 0); break; /* por */
        case CC_TOK_BXOR: cc_emit_integer_xmm_op(cc, 0xEF, 1, 0); break; /* pxor */
        case CC_TOK_STAR:
            emit_wide_multiply(cc);
            break;
        case CC_TOK_SLASH:
        case CC_TOK_PERCENT:
            emit_wide_division(cc, op == CC_TOK_PERCENT, is_unsigned);
            break;
        case CC_TOK_SHL:
        case CC_TOK_SHR:
            emit_wide_shift(cc, op, is_unsigned);
            break;
        default:
            if (integer_condition(op, is_unsigned)) {
                emit_wide_comparison(cc, op, is_unsigned);
                return TYPE_INT;
            }
            cc_error(cc, "operator is not supported for wide integers");
            return TYPE_VOID;
    }
    cc_emit_movaps_xmm_xmm(cc, 0, 1);
    return is_unsigned ? TYPE_U64 : TYPE_I64;
}

/* mov eax, imm32 */
void cc_emit_mov_eax_imm(cc_state_t *cc, uint32_t val) {
    cc_emit8(cc, 0xB8);
    cc_emit32(cc, val);
}

/* push imm32 */
void cc_emit_push_imm(cc_state_t *cc, uint32_t val) {
    cc_emit8(cc, 0x68);
    cc_emit32(cc, val);
}

/* sub esp, imm32 (allocate locals) */
void cc_emit_sub_esp(cc_state_t *cc, uint32_t val) {
    if (val == 0)
        return;
    cc_emit8(cc, 0x81);
    cc_emit8(cc, 0xEC);
    cc_emit32(cc, val);
}

/* Both halfword types use a normalized EAX value and a full cdecl slot. */
void cc_emit_normalize_halfword(cc_state_t *cc, cc_type_t type) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, type == TYPE_SHORT ? 0xBF : 0xB7);
    cc_emit8(cc, 0xC0); /* movsx/movzx eax, ax */
}

void cc_emit_movss_xmm_esp(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF3);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10);
    cc_emit8(cc, (uint8_t)(0x04 | ((xmm & 7) << 3)));
    cc_emit8(cc, 0x24);
}

void cc_emit_movsd_xmm_esp(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF2);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10);
    cc_emit8(cc, (uint8_t)(0x04 | ((xmm & 7) << 3)));
    cc_emit8(cc, 0x24);
}

/* ADDSS/SUBSS/MULSS/DIVSS  and  SD variants: xmm_dst OP= xmm_src.
 * Prefix 0xF3 (SS) or 0xF2 (SD), then 0x0F + op_byte + ModR/M.
 * ModR/M: mod=11, reg=dst, r/m=src -> 0xC0 | (dst<<3) | src.
 */
void cc_emit_sse_scalar_op(cc_state_t *cc, int is_double, uint8_t op_byte, int xmm_dst,
                               int xmm_src) {
    cc_emit8(cc, is_double ? 0xF2 : 0xF3);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, op_byte);
    cc_emit8(cc, (uint8_t)(0xC0 | ((xmm_dst & 7) << 3) | (xmm_src & 7)));
}

/* int <-> float <-> double conversion helpers.
 *
 * All six conversion opcodes share a common layout:
 *   <prefix> 0F <op> <ModR/M>
 * where prefix selects SS (0xF3) or SD (0xF2) variants.  ModR/M uses
 * mod=11 (register-direct) throughout.
 *
 *   CVTSI2SS xmm, eax     F3 0F 2A /r   int (EAX)       -> float (xmm)
 *   CVTSI2SD xmm, eax     F2 0F 2A /r   int (EAX)       -> double (xmm)
 *   CVTTSS2SI eax, xmm    F3 0F 2C /r   float (xmm)     -> int (EAX), trunc
 *   CVTTSD2SI eax, xmm    F2 0F 2C /r   double (xmm)    -> int (EAX), trunc
 *   CVTSS2SD xmm_d, xmm_s F3 0F 5A /r   float (xmm_s)   -> double (xmm_d)
 *   CVTSD2SS xmm_d, xmm_s F2 0F 5A /r   double (xmm_s)  -> float (xmm_d)
 *
 * The truncating SI variants (CVTTSS2SI / CVTTSD2SI) are used rather
 * than the rounding ones (CVTSS2SI / CVTSD2SI) to match C semantics:
 * `(int)3.7` must yield 3, not the current-rounding-mode result.
 */

/* CVTSI2SS xmm, EAX - int in EAX to float in xmm. */
static void emit_cvtsi2ss(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF3);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x2A);
    /* ModR/M: mod=11, reg=xmm, r/m=000 (EAX). */
    cc_emit8(cc, (uint8_t)(0xC0 | ((xmm & 7) << 3) | 0));
}

/* CVTSI2SD xmm, EAX - int in EAX to double in xmm. */
static void emit_cvtsi2sd(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF2);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x2A);
    cc_emit8(cc, (uint8_t)(0xC0 | ((xmm & 7) << 3) | 0));
}

/* CVTTSS2SI EAX, xmm - truncating float to int (EAX). */
static void emit_cvttss2si(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF3);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x2C);
    /* ModR/M: mod=11, reg=000 (EAX), r/m=xmm. */
    cc_emit8(cc, (uint8_t)(0xC0 | (0 << 3) | (xmm & 7)));
}

/* CVTTSD2SI EAX, xmm - truncating double to int (EAX). */
static void emit_cvttsd2si(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF2);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x2C);
    cc_emit8(cc, (uint8_t)(0xC0 | (0 << 3) | (xmm & 7)));
}

/* Convert a scalar floating value in XMM0 to one unsigned i386 word.
 * Values below 2^31 fit the signed truncation instruction directly. For the
 * upper half, subtract the exact scalar value 2^31, truncate the remainder,
 * and restore bit 31. C defines this conversion for values in (-1, 2^32). */
static void emit_cvtfp_to_ui32(cc_state_t *cc, int is_double) {
    uint32_t lower_half_patch;
    uint32_t done_patch;

    cc_emit_mov_eax_imm(cc, 0x40000000u);
    if (is_double)
        emit_cvtsi2sd(cc, 1);
    else
        emit_cvtsi2ss(cc, 1);
    cc_emit_sse_scalar_op(cc, is_double, 0x58, 1, 1); /* xmm1 = 2^31 */

    if (is_double)
        cc_emit8(cc, 0x66);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x2E);
    cc_emit8(cc, 0xC1);                                   /* ucomiss/ucomisd xmm0, xmm1 */
    lower_half_patch = cc_emit_jcc_placeholder(cc, 0x82); /* jb */

    cc_emit_sse_scalar_op(cc, is_double, 0x5C, 0, 1);
    if (is_double)
        emit_cvttsd2si(cc, 0);
    else
        emit_cvttss2si(cc, 0);
    cc_emit8(cc, 0x35); /* xor eax, 0x80000000 */
    cc_emit32(cc, 0x80000000u);
    done_patch = cc_emit_jmp_placeholder(cc);

    cc_patch_jump(cc, lower_half_patch);
    if (is_double)
        emit_cvttsd2si(cc, 0);
    else
        emit_cvttss2si(cc, 0);
    cc_patch_jump(cc, done_patch);
}

/* CVTSS2SD xmm_dst, xmm_src - float to double (scalar, in XMM). */
static void emit_cvtss2sd(cc_state_t *cc, int xmm_dst, int xmm_src) {
    cc_emit8(cc, 0xF3);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x5A);
    cc_emit8(cc, (uint8_t)(0xC0 | ((xmm_dst & 7) << 3) | (xmm_src & 7)));
}

/* CVTSD2SS xmm_dst, xmm_src - double to float (scalar, in XMM). */
static void emit_cvtsd2ss(cc_state_t *cc, int xmm_dst, int xmm_src) {
    cc_emit8(cc, 0xF2);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x5A);
    cc_emit8(cc, (uint8_t)(0xC0 | ((xmm_dst & 7) << 3) | (xmm_src & 7)));
}

/* Convert the full uint32_t range without treating bit 31 as a sign bit.
 * Halving first leaves a signed-positive value that CVTSI2SD can represent
 * exactly. Reattaching the low bit in double precision reconstructs the
 * original integer exactly. XMM7 is private scratch for this short sequence. */
static void emit_cvtui32_to_sd(cc_state_t *cc, int xmm_dst) {
    cc_emit8(cc, 0x89);
    cc_emit8(cc, 0xC2); /* mov edx, eax */
    cc_emit8(cc, 0xD1);
    cc_emit8(cc, 0xE8); /* shr eax, 1 */
    cc_emit8(cc, 0x83);
    cc_emit8(cc, 0xE2);
    cc_emit8(cc, 0x01); /* and edx, 1 */
    emit_cvtsi2sd(cc, xmm_dst);
    cc_emit_sse_scalar_op(cc, 1, 0x58, xmm_dst, xmm_dst);
    cc_emit8(cc, 0x89);
    cc_emit8(cc, 0xD0); /* mov eax, edx */
    emit_cvtsi2sd(cc, 7);
    cc_emit_sse_scalar_op(cc, 1, 0x58, xmm_dst, 7);
}

static void emit_cvtui32_to_ss(cc_state_t *cc, int xmm_dst) {
    emit_cvtui32_to_sd(cc, xmm_dst);
    emit_cvtsd2ss(cc, xmm_dst, xmm_dst);
}

static void emit_x87_stack_operand(cc_state_t *cc, uint8_t opcode, int operation,
                                    uint8_t offset) {
    cc_emit8(cc, opcode);
    cc_emit8(cc, (uint8_t)((offset ? 0x44 : 0x04) | (operation << 3)));
    cc_emit8(cc, 0x24);
    if (offset)
        cc_emit8(cc, offset);
}

/* The low half of the scratch word retains the caller's control word. */
static void emit_set_x87_control_bits(cc_state_t *cc, uint16_t bits) {
    cc_emit_sub_esp(cc, 4);
    emit_x87_stack_operand(cc, 0xD9, 7, 0); /* fnstcw [esp] */
    cc_emit8(cc, 0x66); /* mov ax, [esp] */
    cc_emit8(cc, 0x8B);
    cc_emit8(cc, 0x04);
    cc_emit8(cc, 0x24);
    cc_emit8(cc, 0x66); /* or ax, bits */
    cc_emit8(cc, 0x0D);
    cc_emit8(cc, (uint8_t)bits);
    cc_emit8(cc, (uint8_t)(bits >> 8));
    cc_emit8(cc, 0x66); /* mov [esp+2], ax */
    cc_emit8(cc, 0x89);
    cc_emit8(cc, 0x44);
    cc_emit8(cc, 0x24);
    cc_emit8(cc, 2);
    emit_x87_stack_operand(cc, 0xD9, 5, 2); /* fldcw [esp+2] */
}

static void emit_restore_x87_control(cc_state_t *cc) {
    emit_x87_stack_operand(cc, 0xD9, 5, 0); /* fldcw [esp] */
    cc_emit_add_esp(cc, 4);
}

/* FILD loads all 64 bits exactly. Correct an unsigned input in extended
 * precision, then round once at the destination width. */
static void emit_wide_to_fp(cc_state_t *cc, int is_unsigned, int is_double, int xmm) {
    cc_emit_push_xmm_double(cc, xmm);
    emit_x87_stack_operand(cc, 0xDF, 5, 0); /* fild qword [esp] */
    if (is_unsigned) {
        cc_emit8(cc, 0x83); /* cmp dword [esp+4], 0 */
        cc_emit8(cc, 0x7C);
        cc_emit8(cc, 0x24);
        cc_emit8(cc, 4);
        cc_emit8(cc, 0);
        uint32_t corrected = cc_emit_jcc_placeholder(cc, 0x89); /* jns */
        emit_set_x87_control_bits(cc, 0x0300); /* 64-bit significand */
        cc_emit_push_imm(cc, 0x43f00000u); /* high word of binary64 2^64 */
        cc_emit_push_imm(cc, 0);
        emit_x87_stack_operand(cc, 0xDC, 0, 0); /* fadd qword [esp] */
        cc_emit_add_esp(cc, 8);
        emit_restore_x87_control(cc);
        cc_patch_jump(cc, corrected);
    }
    emit_x87_stack_operand(cc, is_double ? 0xDD : 0xD9, 3, 0); /* fstp [esp] */
    if (is_double)
        cc_emit_movsd_xmm_esp(cc, xmm);
    else
        cc_emit_movss_xmm_esp(cc, xmm);
    cc_emit_add_esp(cc, 8);
}

/* Split unsigned results at 2^63 so signed FISTP can truncate either half. */
static void emit_fp_to_wide(cc_state_t *cc, int is_unsigned, int is_double) {
    if (is_unsigned) {
        cc_emit_mov_eax_imm(cc, is_double ? 0x43e00000u : 0x5f000000u); /* 2^63 */
        cc_emit_integer_xmm_op(cc, 0x6E, 1, 0); /* movd xmm1, eax */
        if (is_double) {
            cc_emit_integer_xmm_op(cc, 0x73, 6, 1); /* psllq xmm1, 32 */
            cc_emit8(cc, 32);
        }
        cc_emit8(cc, 0x31); /* xor edx, edx */
        cc_emit8(cc, 0xD2);
        if (is_double)
            cc_emit8(cc, 0x66);
        cc_emit8(cc, 0x0F); /* ucomiss/ucomisd xmm0, xmm1 */
        cc_emit8(cc, 0x2E);
        cc_emit8(cc, 0xC1);
        uint32_t lower_half = cc_emit_jcc_placeholder(cc, 0x82); /* jb */
        cc_emit_sse_scalar_op(cc, is_double, 0x5C, 0, 1); /* subtract 2^63 exactly */
        cc_emit8(cc, 0xBA); /* mov edx, 0x80000000 */
        cc_emit32(cc, 0x80000000u);
        cc_patch_jump(cc, lower_half);
    }

    cc_emit_push_xmm_double(cc, 0); /* eight bytes for either input and the result */
    emit_x87_stack_operand(cc, is_double ? 0xDD : 0xD9, 0, 0); /* fld [esp] */
    emit_set_x87_control_bits(cc, 0x0c00); /* truncate toward zero */
    emit_x87_stack_operand(cc, 0xDF, 7, 4); /* fistp qword [esp+4] */
    emit_restore_x87_control(cc);
    if (is_unsigned) {
        cc_emit8(cc, 0x09); /* or [esp+4], edx */
        cc_emit8(cc, 0x54);
        cc_emit8(cc, 0x24);
        cc_emit8(cc, 4);
    }
    cc_emit_movsd_xmm_esp(cc, 0);
    cc_emit_add_esp(cc, 8);
}

static void cc_emit_integer_to_fp(cc_state_t *cc, cc_type_t source_type, cc_type_t target_type,
                                  int xmm_dst) {
    if (source_type == TYPE_I64 || source_type == TYPE_U64) {
        emit_wide_to_fp(cc, source_type == TYPE_U64, target_type == TYPE_DOUBLE, xmm_dst);
    } else if (source_type == TYPE_UINT) {
        if (target_type == TYPE_DOUBLE)
            emit_cvtui32_to_sd(cc, xmm_dst);
        else
            emit_cvtui32_to_ss(cc, xmm_dst);
    } else if (target_type == TYPE_DOUBLE) {
        emit_cvtsi2sd(cc, xmm_dst);
    } else {
        emit_cvtsi2ss(cc, xmm_dst);
    }
}

void cc_emit_convert_scalar_to_fp(cc_state_t *cc, cc_type_t source, cc_type_t target,
                                      int xmm) {
    if (source == target)
        return;
    if (source == TYPE_FLOAT)
        emit_cvtss2sd(cc, xmm, xmm);
    else if (source == TYPE_DOUBLE)
        emit_cvtsd2ss(cc, xmm, xmm);
    else
        cc_emit_integer_to_fp(cc, source, target, xmm);
}

/* Input in XMM0. Narrow integers return in EAX, wide ones in XMM0. */
void cc_emit_fp_to_integer(cc_state_t *cc, cc_type_t target_type, cc_type_t source_type) {
    if (target_type == TYPE_U64 || target_type == TYPE_I64) {
        emit_fp_to_wide(cc, target_type == TYPE_U64, source_type == TYPE_DOUBLE);
    } else if (target_type == TYPE_UINT) {
        emit_cvtfp_to_ui32(cc, source_type == TYPE_DOUBLE);
    } else {
        if (source_type == TYPE_DOUBLE)
            emit_cvttsd2si(cc, 0);
        else
            emit_cvttss2si(cc, 0);
        if (target_type == TYPE_SHORT || target_type == TYPE_USHORT)
            cc_emit_normalize_halfword(cc, target_type);
        else if (target_type == TYPE_CHAR)
            cc_emit_movzx_eax_al(cc);
    }
}

/* Add or subtract one from the scalar floating value in XMM0. Converting the
 * integer constant in EAX avoids a data-segment literal and gives XMM1 the
 * exact 1.0 value for either width. */
void cc_emit_update_xmm0_scalar(cc_state_t *cc, int is_double, int decrement) {
    cc_emit_mov_eax_imm(cc, 1);
    if (is_double)
        emit_cvtsi2sd(cc, 1);
    else
        emit_cvtsi2ss(cc, 1);
    cc_emit_sse_scalar_op(cc, is_double, decrement ? 0x5C : 0x58, 0, 1);
}

/* Add or subtract a packed 1.0 from every lane in XMM0. The conversion and
 * shuffle avoid a data literal while producing the exact scalar one for both
 * vector widths. */
void cc_emit_update_xmm0_vector(cc_state_t *cc, cc_type_t vector_type, int decrement) {
    int is_double = vector_type == TYPE_DOUBLE2;

    cc_emit_mov_eax_imm(cc, 1);
    if (is_double)
        emit_cvtsi2sd(cc, 1);
    else
        emit_cvtsi2ss(cc, 1);
    if (is_double)
        cc_emit8(cc, 0x66);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0xC6); /* shufps/shufpd xmm1, xmm1, 0 */
    cc_emit8(cc, 0xC9);
    cc_emit8(cc, 0x00);
    if (is_double)
        cc_emit8(cc, 0x66);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, decrement ? 0x5C : 0x58); /* subps/subpd or addps/addpd */
    cc_emit8(cc, 0xC1);
}

int cc_data_reserve(cc_state_t *cc, uint32_t bytes) {
    if (cc->data_pos > CC_MAX_DATA || bytes > CC_MAX_DATA - cc->data_pos) {
        cc_error(cc, "data section overflow");
        return 0;
    }
    return 1;
}

/* Emit raw bytes into the data segment and return the absolute address.
 * Returns 0 and sets error on overflow.*/
uint32_t cc_emit_data_bytes(cc_state_t *cc, const uint8_t *bytes, uint32_t n) {
    /* 4-byte align the data position so float/double live on natural
     * alignment where possible.*/
    cc->data_pos = (cc->data_pos + 3u) & ~3u;
    if (!cc_data_reserve(cc, n))
        return 0;
    uint32_t addr = cc->data_base + cc->data_pos;
    for (uint32_t i = 0; i < n; i++) {
        cc->data[cc->data_pos++] = bytes[i];
    }
    return addr;
}

int cc_write_constant_bytes(cc_state_t *cc, uint32_t offset, uint32_t width,
                            uint64_t bits) {
    if (offset > cc->data_pos || width > cc->data_pos - offset) {
        cc_error(cc, "initializer is outside its data storage");
        return 0;
    }
    for (uint32_t i = 0; i < width; i++)
        cc->data[offset + i] = (uint8_t)(bits >> (8u * i));
    return 1;
}

int cc_patch_data32(cc_state_t *cc, uint32_t offset, uint32_t value) {
    if (offset > cc->data_pos || cc->data_pos - offset < 4u) {
        cc_error(cc, "data patch is outside initialized storage");
        return 0;
    }
    cc->data[offset] = (uint8_t)(value & 0xFF);
    cc->data[offset + 1] = (uint8_t)((value >> 8) & 0xFF);
    cc->data[offset + 2] = (uint8_t)((value >> 16) & 0xFF);
    cc->data[offset + 3] = (uint8_t)((value >> 24) & 0xFF);
    return 1;
}

void cc_patch_code32(cc_state_t *cc, uint32_t offset, uint32_t value) {
    if (offset > cc->code_pos || cc->code_pos - offset < 4u) {
        cc_error(cc, "code patch is outside emitted instructions");
        return;
    }
    cc->code[offset] = (uint8_t)(value & 0xFF);
    cc->code[offset + 1] = (uint8_t)((value >> 8) & 0xFF);
    cc->code[offset + 2] = (uint8_t)((value >> 16) & 0xFF);
    cc->code[offset + 3] = (uint8_t)((value >> 24) & 0xFF);
}

int cc_record_function_patch(cc_state_t *cc, const char *name, uint32_t offset,
                             cc_patch_kind_t kind) {
    if (cc->patch_count >= CC_MAX_PATCHES) {
        cc_error(cc, kind == CC_PATCH_DATA_ABSOLUTE ? "too many function address fixups"
                                                    : "too many forward function references");
        return 0;
    }
    cc_patch_t *patch = &cc->patches[cc->patch_count++];
    patch->buffer_offset = offset;
    patch->kind = kind;
    int i = 0;
    while (i < CC_MAX_IDENT - 1 && name[i]) {
        patch->name[i] = name[i];
        i++;
    }
    patch->name[i] = '\0';
    return 1;
}

static void cc_apply_function_patch(cc_state_t *cc, const cc_patch_t *patch, uint32_t target) {
    if (patch->kind == CC_PATCH_DATA_ABSOLUTE) {
        (void)cc_patch_data32(cc, patch->buffer_offset, target);
        return;
    }
    if (patch->kind == CC_PATCH_CODE_ABSOLUTE) {
        cc_patch_code32(cc, patch->buffer_offset, target);
    } else if (patch->kind == CC_PATCH_CODE_RELATIVE) {
        uint32_t from = cc->code_base + patch->buffer_offset + 4;
        int32_t relative = (int32_t)(target - from);
        cc_patch_code32(cc, patch->buffer_offset, (uint32_t)relative);
    } else {
        cc_error(cc, "function patch has an invalid kind");
    }
}

void cc_resolve_function_patches(cc_state_t *cc, int first, int require_all) {
    for (int i = first; !cc->error && i < cc->patch_count; i++) {
        cc_patch_t *p = &cc->patches[i];
        cc_symbol_t *sym = cc_sym_find(cc, p->name);
        if (sym && sym->kind == SYM_FUNC && sym->is_defined) {
            uint32_t target = cc->code_base + (uint32_t)sym->offset;
            cc_apply_function_patch(cc, p, target);
        } else if (sym && sym->kind == SYM_KERNEL) {
            uint32_t target = sym->address;
            cc_apply_function_patch(cc, p, target);
        } else if (require_all) {
            serial_printf("[cupidc] Unresolved symbol: %s\n", p->name);
            /* Build descriptive error with symbol name */
            if (!cc->error) {
                cc->error = 1;
                int ei = 0;
                const char *pre = "CupidC Error: unresolved function '";
                int j = 0;
                while (pre[j] && ei < 100)
                    cc->error_msg[ei++] = pre[j++];
                j = 0;
                while (p->name[j] && ei < 120)
                    cc->error_msg[ei++] = p->name[j++];
                cc->error_msg[ei++] = '\'';
                cc->error_msg[ei++] = '\n';
                cc->error_msg[ei] = '\0';
            }
        }
    }
}

void cc_labels_reset(cc_state_t *cc) {
    cc->label_count = 0;
}

static cc_label_t *cc_label_find(cc_state_t *cc, const char *name) {
    for (int i = 0; i < cc->label_count; i++) {
        if (strcmp(cc->labels[i].name, name) == 0)
            return &cc->labels[i];
    }
    return NULL;
}

static cc_label_t *cc_label_get(cc_state_t *cc, const char *name) {
    cc_label_t *lbl = cc_label_find(cc, name);
    if (lbl)
        return lbl;
    if (cc->label_count >= CC_MAX_LABELS) {
        cc_error(cc, "too many labels");
        return NULL;
    }
    lbl = &cc->labels[cc->label_count++];
    memset(lbl, 0, sizeof(*lbl));
    int i = 0;
    while (name[i] && i < CC_MAX_IDENT - 1) {
        lbl->name[i] = name[i];
        i++;
    }
    lbl->name[i] = '\0';
    return lbl;
}

static void cc_patch_goto_to(cc_state_t *cc, uint32_t patch_pos, uint32_t target_pos) {
    int32_t rel = (int32_t)(target_pos - (patch_pos + 4));
    cc_patch_code32(cc, patch_pos, (uint32_t)rel);
}

void cc_define_label(cc_state_t *cc, const char *name) {
    cc_label_t *lbl = cc_label_get(cc, name);
    if (!lbl)
        return;
    if (lbl->is_defined) {
        cc_error(cc, "duplicate label");
        return;
    }
    lbl->is_defined = 1;
    lbl->code_offset = cc->code_pos;
    for (int i = 0; i < lbl->patch_count; i++) {
        cc_patch_goto_to(cc, lbl->patches[i], lbl->code_offset);
    }
}

void cc_record_goto(cc_state_t *cc, const char *name, uint32_t patch_pos) {
    cc_label_t *lbl = cc_label_get(cc, name);
    if (!lbl)
        return;
    if (lbl->is_defined) {
        cc_patch_goto_to(cc, patch_pos, lbl->code_offset);
    } else if (lbl->patch_count < CC_MAX_LABEL_PATCHES) {
        lbl->patches[lbl->patch_count++] = patch_pos;
    } else {
        cc_error(cc, "too many gotos to label");
    }
}

void cc_resolve_labels(cc_state_t *cc) {
    for (int i = 0; i < cc->label_count; i++) {
        if (!cc->labels[i].is_defined) {
            cc_error(cc, "unresolved goto label");
            return;
        }
    }
}

/* Fixed CupidC AOT arena accepted by kernel/lang/exec.cc. */
#define ELF_LOAD_ADDR CC_AOT_CODE_BASE
#define ELF_DATA_ADDR CC_AOT_DATA_BASE

/* Keep writing while a filesystem accepts only part of a chunk. */
static int write_elf_bytes(int fd, const void *data, uint32_t size) {
    const uint8_t *bytes = (const uint8_t *)data;
    while (size != 0u) {
        int written = vfs_write(fd, bytes, size);
        if (written < 0)
            return written;
        if (written == 0 || (uint32_t)written > size)
            return VFS_EIO;
        bytes += written;
        size -= (uint32_t)written;
    }
    return 0;
}

int cc_write_elf(cc_state_t *cc, const char *path) {
    if (!cc || !path || cc->code_pos == 0)
        return -1;

    /*
     * Layout:
     *   Offset 0x00: ELF header (52 bytes)
     *   Offset 0x34: Program header 1 - code (32 bytes)
     *   Offset 0x54: optional program header 2 - data (32 bytes)
     *   After the final program header: padding to 0x80
     *   Offset 0x80: code section
     *   Offset 0x80 + code_size (aligned): data section
     */

    uint32_t code_offset = 0x80; /* file offset of code */
    uint32_t code_size = cc->code_pos;
    uint32_t data_offset = code_offset + code_size;
    /* Align data offset to 4 bytes */
    data_offset = (data_offset + 3) & ~3u;
    uint32_t data_size = cc->data_pos;
    uint32_t total_file_size = data_offset + data_size;

    /* Virtual addresses */
    uint32_t code_vaddr = ELF_LOAD_ADDR;
    uint32_t data_vaddr = ELF_DATA_ADDR;

    /* Entry point virtual address */
    uint32_t entry_vaddr = code_vaddr + cc->entry_offset;

    /* Build ELF header */
    elf32_ehdr_t ehdr;
    memset(&ehdr, 0, sizeof(ehdr));
    ehdr.e_ident[0] = ELF_MAGIC_0;
    ehdr.e_ident[1] = ELF_MAGIC_1;
    ehdr.e_ident[2] = ELF_MAGIC_2;
    ehdr.e_ident[3] = ELF_MAGIC_3;
    ehdr.e_ident[4] = ELF_CLASS_32; /* 32-bit */
    ehdr.e_ident[5] = ELF_DATA_LSB; /* little-endian */
    ehdr.e_ident[6] = 1;            /* EV_CURRENT */
    ehdr.e_type = ELF_TYPE_EXEC;
    ehdr.e_machine = ELF_MACHINE_386;
    ehdr.e_version = 1;
    ehdr.e_entry = entry_vaddr;
    ehdr.e_phoff = 52; /* immediately after ehdr */
    ehdr.e_ehsize = 52;
    ehdr.e_phentsize = 32;
    ehdr.e_phnum = (data_size > 0) ? 2 : 1;

    /* Build program headers */
    elf32_phdr_t phdr_code;
    memset(&phdr_code, 0, sizeof(phdr_code));
    phdr_code.p_type = ELF_PT_LOAD;
    phdr_code.p_offset = code_offset;
    phdr_code.p_vaddr = code_vaddr;
    phdr_code.p_paddr = code_vaddr;
    phdr_code.p_filesz = code_size;
    phdr_code.p_memsz = code_size;
    phdr_code.p_flags = 0x5; /* PF_R | PF_X */
    phdr_code.p_align = 0x4;

    elf32_phdr_t phdr_data;
    memset(&phdr_data, 0, sizeof(phdr_data));
    phdr_data.p_type = ELF_PT_LOAD;
    phdr_data.p_offset = data_offset;
    phdr_data.p_vaddr = data_vaddr;
    phdr_data.p_paddr = data_vaddr;
    phdr_data.p_filesz = data_size;
    phdr_data.p_memsz = data_size;
    phdr_data.p_flags = 0x6; /* PF_R | PF_W */
    phdr_data.p_align = 0x4;

    /* Write the file */
    int fd = vfs_open(path, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0) {
        serial_printf("[cupidc] Cannot create output file: %s (err=%d)\n", path, fd);
        return fd;
    }

    uint8_t header[0x80] = {0};
    memcpy(header, &ehdr, sizeof(ehdr));
    memcpy(header + sizeof(ehdr), &phdr_code, sizeof(phdr_code));
    if (data_size > 0)
        memcpy(header + sizeof(ehdr) + sizeof(phdr_code), &phdr_data, sizeof(phdr_data));

    const uint8_t padding[3] = {0};
    int result = write_elf_bytes(fd, header, code_offset);
    if (result == 0)
        result = write_elf_bytes(fd, cc->code, code_size);
    if (result == 0)
        result = write_elf_bytes(fd, padding, data_offset - code_offset - code_size);
    if (result == 0 && data_size > 0)
        result = write_elf_bytes(fd, cc->data, data_size);
    int close_result = vfs_close(fd);
    if (result < 0 || close_result < 0) {
        int error = result < 0 ? result : close_result;
        serial_printf("[cupidc] Cannot finish ELF: %s (expected %u bytes, err=%d)\n",
                      path, total_file_size, error);
        return error;
    }

    serial_printf("[cupidc] Wrote ELF: %s (%u bytes code, %u bytes data, "
                  "entry=0x%x, total=%u bytes)\n",
                  path, code_size, data_size, entry_vaddr, total_file_size);

    return 0;
}
