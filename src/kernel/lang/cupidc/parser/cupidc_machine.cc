/**
 * @file cupidc_machine.cc
 * @brief Emit i386 instructions and scalar conversions for shell programs.
 *
 * Integer expressions leave a word in EAX. Floating point, wide integer and
 * packed expressions use XMM0.
 */

#include "cupidc_machine.h"
#include "cupidc_values.h"

/* x86 Machine Code Emission Helpers */

/* Current code address (base + position) */
static uint32_t cc_code_addr(cc_state_t *cc) {
    return cc->code_base + cc->code_pos;
}

/* mov eax, [ebp + offset] (load local/param) */
void cc_emit_load_local(cc_state_t *cc, int32_t offset) {
    cc_emit8(cc, 0x8B); /* mov eax, [ebp+disp32] */
    cc_emit8(cc, 0x85);
    cc_emit32(cc, (uint32_t)offset);
}

/* mov [ebp + offset], eax (store local/param) */
void cc_emit_store_local(cc_state_t *cc, int32_t offset) {
    cc_emit8(cc, 0x89); /* mov [ebp+disp32], eax */
    cc_emit8(cc, 0x85);
    cc_emit32(cc, (uint32_t)offset);
}

/* push eax */
void cc_emit_push_eax(cc_state_t *cc) {
    cc_emit8(cc, 0x50);
}

/* pop eax */
void cc_emit_pop_eax(cc_state_t *cc) {
    cc_emit8(cc, 0x58);
}

/* pop ebx */
void cc_emit_pop_ebx(cc_state_t *cc) {
    cc_emit8(cc, 0x5B);
}

/* call absolute address */
void cc_emit_call_abs(cc_state_t *cc, uint32_t addr) {
    uint32_t from = cc_code_addr(cc) + 5;
    int32_t rel = (int32_t)(addr - from);
    cc_emit8(cc, 0xE8);
    cc_emit32(cc, (uint32_t)rel);
}

void cc_emit_forward_call(cc_state_t *cc, const char *name) {
    cc_emit8(cc, 0xE8);
    cc_record_function_patch(cc, name, cc->code_pos, CC_PATCH_CODE_RELATIVE);
    cc_emit32(cc, 0);
}

/* Function prologue: push ebp; mov ebp, esp; and esp, -16.
 *
 * Unconditionally 16-byte align ESP so subsequent MOVAPS/MOVDQA
 * (used for SIMD, and potentially also for libm) is safe.  Cost is 3
 * extra bytes per function; in exchange we don't need to track whether
 * a given function touches SSE.  Local-frame size is rounded up to a
 * multiple of 16 (see cc_emit_sub_esp patching) so ESP stays 16-aligned
 * after the SUB ESP, <local_frame>.*/
void cc_emit_prologue(cc_state_t *cc) {
    cc_emit8(cc, 0x55); /* push ebp */
    cc_emit8(cc, 0x89); /* mov ebp, esp */
    cc_emit8(cc, 0xE5);
    cc_emit8(cc, 0x83); /* and esp, 0xFFFFFFF0 */
    cc_emit8(cc, 0xE4);
    cc_emit8(cc, 0xF0);
}

/* Function epilogue: mov esp, ebp; pop ebp; ret */
void cc_emit_epilogue(cc_state_t *cc) {
    cc_emit8(cc, 0x89); /* mov esp, ebp */
    cc_emit8(cc, 0xEC);
    cc_emit8(cc, 0x5D); /* pop ebp */
    cc_emit8(cc, 0xC3); /* ret */
}

/* cmp eax, 0 */
void cc_emit_cmp_eax_zero(cc_state_t *cc) {
    cc_emit8(cc, 0x83);
    cc_emit8(cc, 0xF8);
    cc_emit8(cc, 0x00);
}

/* ret */
void cc_emit_ret(cc_state_t *cc) {
    cc_emit8(cc, 0xC3);
}

/* nop */
void cc_emit_nop(cc_state_t *cc) {
    cc_emit8(cc, 0x90);
}

int cc_is_halfword_type(cc_type_t type) {
    return type == TYPE_SHORT || type == TYPE_USHORT;
}

int cc_is_integer_scalar_type(cc_type_t type) {
    return type == TYPE_INT || type == TYPE_UINT || type == TYPE_CHAR || cc_is_halfword_type(type);
}

/* Wide integers use the low 64 bits of XMM0 inside expressions. This
 * transport leaves EAX available for derived object addresses. */
int cc_is_wide_integer_type(cc_type_t type) {
    return type == TYPE_I64 || type == TYPE_U64;
}

int cc_is_floating_scalar_type(cc_type_t type) {
    return type == TYPE_FLOAT || type == TYPE_DOUBLE;
}

int cc_is_wide_pointer_type(cc_type_t type) {
    return type == TYPE_I64_PTR || type == TYPE_U64_PTR;
}

void cc_emit_deref_halfword(cc_state_t *cc, cc_type_t type) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, type == TYPE_SHORT ? 0xBF : 0xB7);
    cc_emit8(cc, 0x00); /* movsx/movzx eax, word [eax] */
}

void cc_emit_store_halfword_ptr(cc_state_t *cc) {
    cc_emit8(cc, 0x66);
    cc_emit8(cc, 0x89);
    cc_emit8(cc, 0x18); /* mov word [eax], bx */
}

void cc_emit_load_local_halfword(cc_state_t *cc, int32_t offset, cc_type_t type) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, type == TYPE_SHORT ? 0xBF : 0xB7);
    cc_emit8(cc, 0x85);
    cc_emit32(cc, (uint32_t)offset);
}

void cc_emit_store_local_halfword(cc_state_t *cc, int32_t offset) {
    cc_emit8(cc, 0x66);
    cc_emit8(cc, 0x89);
    cc_emit8(cc, 0x85);
    cc_emit32(cc, (uint32_t)offset);
}

void cc_emit_load_halfword_symbol(cc_state_t *cc, cc_symbol_t *sym) {
    if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
        cc_emit_load_local_halfword(cc, sym->offset, sym->type);
    } else {
        cc_emit8(cc, 0x0F);
        cc_emit8(cc, sym->type == TYPE_SHORT ? 0xBF : 0xB7);
        cc_emit8(cc, 0x05);
        cc_emit32(cc, sym->address);
    }
}

void cc_emit_store_halfword_symbol(cc_state_t *cc, cc_symbol_t *sym) {
    cc_emit_normalize_halfword(cc, sym->type);
    if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
        cc_emit_store_local_halfword(cc, sym->offset);
    } else {
        cc_emit8(cc, 0x66);
        cc_emit8(cc, 0xA3);
        cc_emit32(cc, sym->address);
    }
}

/* mov [eax], bl (store byte through pointer) */
void cc_emit_store_byte_ptr(cc_state_t *cc) {
    cc_emit8(cc, 0x88); /* mov [eax], bl */
    cc_emit8(cc, 0x18);
}

/* mov [eax], ebx (store dword through pointer) */
void cc_emit_store_dword_ptr(cc_state_t *cc) {
    cc_emit8(cc, 0x89); /* mov [eax], ebx */
    cc_emit8(cc, 0x18);
}

/* mov eax, [eax] (dereference dword pointer) */
void cc_emit_deref_dword(cc_state_t *cc) {
    cc_emit8(cc, 0x8B);
    cc_emit8(cc, 0x00);
}

/* movzx eax, byte [eax] (dereference byte pointer) */
void cc_emit_deref_byte(cc_state_t *cc) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0xB6);
    cc_emit8(cc, 0x00);
}

/* lea eax, [ebp + offset] (address of local) */
void cc_emit_lea_local(cc_state_t *cc, int32_t offset) {
    cc_emit8(cc, 0x8D); /* lea eax, [ebp+disp32] */
    cc_emit8(cc, 0x85);
    cc_emit32(cc, (uint32_t)offset);
}

/* SSE Scalar FP Codegen Helpers
 *
 * Scalar float/double arithmetic. Strategy:
 *  - XMM0 is the FP "accumulator" mirroring EAX in the integer code path.
 *  - For binops, the left operand is spilled to the stack as 8 bytes
 *    (sub esp,8; movsd [esp], xmm0), the right operand is evaluated into
 *    XMM0, then the left is reloaded into XMM1 and the SSE op produces
 *    the result back in XMM0.  This mirrors push/pop EAX/EBX flow.
 *  - MOVSS is used for float, MOVSD for double.  Both only require
 *    natural-width alignment so no AND ESP,-16 is needed for scalar.
 *
 * The 8-byte spill slot is used for float and double alike to keep ESP
 * 4-byte aligned regardless of type.  Stack in this compiler is never
 * guaranteed to be more than 4-byte aligned.  MOVSD is fine with 8-byte
 * aligned addresses; 4-byte alignment may generate #GP on some models,
 * but QEMU (and all x86 we target) tolerates misaligned MOVSD.
 */

/* Emit a ModR/M byte for [ebp + disp32] form:
 *   mod=10 (disp32), reg=xmm, r/m=101 (EBP) -> 0x85 | (xmm<<3)
 */
static uint8_t cc_xmm_modrm_ebp(int xmm) {
    return (uint8_t)(0x85 | ((xmm & 7) << 3));
}

/* Emit a ModR/M byte for [disp32] form (mod=00, r/m=101):
 *   0x05 | (xmm<<3)
 */
static uint8_t cc_xmm_modrm_disp32(int xmm) {
    return (uint8_t)(0x05 | ((xmm & 7) << 3));
}

/* MOVSS/MOVSD xmm, [disp32] - load from absolute data-segment address. */
void cc_emit_movss_xmm_disp32(cc_state_t *cc, int xmm, uint32_t addr) {
    cc_emit8(cc, 0xF3); /* SS prefix */
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10); /* MOVSS xmm, m32 */
    cc_emit8(cc, cc_xmm_modrm_disp32(xmm));
    cc_emit32(cc, addr);
}

void cc_emit_movsd_xmm_disp32(cc_state_t *cc, int xmm, uint32_t addr) {
    cc_emit8(cc, 0xF2); /* SD prefix */
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10); /* MOVSD xmm, m64 */
    cc_emit8(cc, cc_xmm_modrm_disp32(xmm));
    cc_emit32(cc, addr);
}

/* MOVUPS xmm, [disp32] and MOVUPS [disp32], xmm. Direct global, block-static,
 * and persistent REPL vectors use unaligned moves just like automatic SIMD
 * objects and indexed leaves. */
void cc_emit_movups_xmm_disp32(cc_state_t *cc, int xmm, uint32_t addr) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10);
    cc_emit8(cc, cc_xmm_modrm_disp32(xmm));
    cc_emit32(cc, addr);
}

void cc_emit_movups_disp32_xmm(cc_state_t *cc, int xmm, uint32_t addr) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, cc_xmm_modrm_disp32(xmm));
    cc_emit32(cc, addr);
}

/* MOVSS/MOVSD [disp32], xmm - store to an absolute data address. */
void cc_emit_movss_disp32_xmm(cc_state_t *cc, int xmm, uint32_t addr) {
    cc_emit8(cc, 0xF3);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, cc_xmm_modrm_disp32(xmm));
    cc_emit32(cc, addr);
}

void cc_emit_movsd_disp32_xmm(cc_state_t *cc, int xmm, uint32_t addr) {
    cc_emit8(cc, 0xF2);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, cc_xmm_modrm_disp32(xmm));
    cc_emit32(cc, addr);
}

/* MOVSS/MOVSD xmm, [ebp + disp32] - load FP local/param into XMM reg. */
void cc_emit_movss_xmm_local(cc_state_t *cc, int xmm, int32_t offset) {
    cc_emit8(cc, 0xF3);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10);
    cc_emit8(cc, cc_xmm_modrm_ebp(xmm));
    cc_emit32(cc, (uint32_t)offset);
}

void cc_emit_movsd_xmm_local(cc_state_t *cc, int xmm, int32_t offset) {
    cc_emit8(cc, 0xF2);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10);
    cc_emit8(cc, cc_xmm_modrm_ebp(xmm));
    cc_emit32(cc, (uint32_t)offset);
}

/* MOVSS/MOVSD [ebp + disp32], xmm - store XMM reg into FP local/param. */
void cc_emit_movss_local_xmm(cc_state_t *cc, int xmm, int32_t offset) {
    cc_emit8(cc, 0xF3);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11); /* MOVSS m32, xmm */
    cc_emit8(cc, cc_xmm_modrm_ebp(xmm));
    cc_emit32(cc, (uint32_t)offset);
}

void cc_emit_movsd_local_xmm(cc_state_t *cc, int xmm, int32_t offset) {
    cc_emit8(cc, 0xF2);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11); /* MOVSD m64, xmm */
    cc_emit8(cc, cc_xmm_modrm_ebp(xmm));
    cc_emit32(cc, (uint32_t)offset);
}

/* MOVSS/MOVSD xmm, [eax] and MOVSS/MOVSD [eax], xmm. Fixed floating
 * arrays keep their computed element address in EAX, so these forms let
 * subscripting preserve the scalar SSE value lane used everywhere else. */
void cc_emit_movss_xmm_eax(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF3);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10);
    cc_emit8(cc, (uint8_t)((xmm & 7) << 3));
}

void cc_emit_movsd_xmm_eax(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF2);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10);
    cc_emit8(cc, (uint8_t)((xmm & 7) << 3));
}

void cc_emit_movss_eax_xmm(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF3);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, (uint8_t)((xmm & 7) << 3));
}

void cc_emit_movsd_eax_xmm(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF2);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, (uint8_t)((xmm & 7) << 3));
}

/* MOVUPS xmm, [eax] and MOVUPS [eax], xmm keep vector array access safe
 * for storage that does not promise sixteen-byte alignment. */
void cc_emit_movups_xmm_eax(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10);
    cc_emit8(cc, (uint8_t)((xmm & 7) << 3));
}

void cc_emit_movups_eax_xmm(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, (uint8_t)((xmm & 7) << 3));
}

/* MOVSS/MOVSD [esp], xmm  and  MOVSS/MOVSD xmm, [esp].
 * ModR/M: mod=00, reg=xmm, r/m=100 (SIB) + SIB byte 0x24 ([esp]).
 */
void cc_emit_movss_esp_xmm(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF3);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, (uint8_t)(0x04 | ((xmm & 7) << 3)));
    cc_emit8(cc, 0x24);
}

void cc_emit_movsd_esp_xmm(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0xF2);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, (uint8_t)(0x04 | ((xmm & 7) << 3)));
    cc_emit8(cc, 0x24);
}

/* Negate a scalar in XMM0 by flipping its IEEE-754 sign bit. This preserves
 * signed zero, NaN payloads, and every other payload bit. */
void cc_emit_negate_xmm0_scalar(cc_state_t *cc, int is_double) {
    cc_emit8(cc, 0x83); /* sub esp, 8 */
    cc_emit8(cc, 0xEC);
    cc_emit8(cc, 0x08);
    if (is_double)
        cc_emit_movsd_esp_xmm(cc, 0);
    else
        cc_emit_movss_esp_xmm(cc, 0);

    cc_emit8(cc, 0x81); /* xor dword ptr [esp + sign_word], 0x80000000 */
    if (is_double) {
        cc_emit8(cc, 0x74);
        cc_emit8(cc, 0x24);
        cc_emit8(cc, 0x04);
    } else {
        cc_emit8(cc, 0x34);
        cc_emit8(cc, 0x24);
    }
    cc_emit32(cc, 0x80000000u);

    if (is_double)
        cc_emit_movsd_xmm_esp(cc, 0);
    else
        cc_emit_movss_xmm_esp(cc, 0);
    cc_emit8(cc, 0x83); /* add esp, 8 */
    cc_emit8(cc, 0xC4);
    cc_emit8(cc, 0x08);
}

/* Push an XMM float onto the stack: SUB ESP,4 + MOVSS [ESP], xmm.
 * Used by function-call arg-push loop when arg is TYPE_FLOAT.*/
void cc_emit_push_xmm_float(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0x83); /* sub esp, 4 */
    cc_emit8(cc, 0xEC);
    cc_emit8(cc, 0x04);
    cc_emit8(cc, 0xF3); /* movss [esp], xmm */
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, (uint8_t)(0x04 | ((xmm & 7) << 3)));
    cc_emit8(cc, 0x24);
}

/* Place one complete packed value in an unaligned-safe cdecl stack slot. */
void cc_emit_push_xmm_vector(cc_state_t *cc, int xmm) {
    cc_emit8(cc, 0x83); /* sub esp, 16 */
    cc_emit8(cc, 0xEC);
    cc_emit8(cc, 0x10);
    cc_emit8(cc, 0x0F); /* movups [esp], xmm */
    cc_emit8(cc, 0x11);
    cc_emit8(cc, (uint8_t)(0x04 | ((xmm & 7) << 3)));
    cc_emit8(cc, 0x24);
}

/* MOVUPS xmm, [ebp + disp32] - unaligned 16-byte load of SIMD local/param.
 * Encoding: 0F 10 /r with ModR/M mod=10, reg=xmm, r/m=101 (EBP) + disp32.
 * Materializes a float4/double2 local into XMM0.
 * Uses MOVUPS (0F 10) rather than MOVAPS (0F 28) because
 * [ebp + disp] alignment isn't guaranteed - the prologue does
 * `push ebp; mov ebp, esp; and esp, -16`, which aligns ESP but leaves
 * EBP holding the pre-AND value (which is off by 4 from the aligned
 * boundary because of the PUSH EBP). MOVUPS tolerates unaligned
 * addresses and is cheap on modern x86, so it's the safer choice.*/
void cc_emit_movups_xmm_local(cc_state_t *cc, int xmm, int32_t offset) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x10);
    cc_emit8(cc, cc_xmm_modrm_ebp(xmm));
    cc_emit32(cc, (uint32_t)offset);
}

/* MOVUPS [ebp + disp32], xmm - unaligned 16-byte store of SIMD XMM reg.
 * Encoding: 0F 11 /r with ModR/M mod=10, reg=xmm, r/m=101 (EBP) + disp32.
 * Reserved for full-vector stores; init-list codegen currently
 * stores element-by-element via MOVSS/MOVSD.
 * See cc_emit_movups_xmm_local for why we use MOVUPS, not MOVAPS.*/
void cc_emit_movups_local_xmm(cc_state_t *cc, int xmm, int32_t offset) {
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, 0x11);
    cc_emit8(cc, cc_xmm_modrm_ebp(xmm));
    cc_emit32(cc, (uint32_t)offset);
}

uint8_t cc_fp_arithmetic_opcode(cc_token_type_t op) {
    switch (op) {
        case CC_TOK_PLUS:
            return 0x58; /* add */
        case CC_TOK_MINUS:
            return 0x5C; /* sub */
        case CC_TOK_STAR:
            return 0x59; /* mul */
        case CC_TOK_SLASH:
            return 0x5E; /* div */
        default:
            return 0;
    }
}

uint64_t cc_wide_literal_value(const cc_token_t *token) {
    return ((uint64_t)token->int_high << 32) | (uint32_t)token->int_value;
}

int cc_coerce_wide_integer(cc_state_t *cc, cc_type_t target, cc_type_t source) {
    if (cc_is_wide_integer_type(target)) {
        if (cc_is_integer_scalar_type(source))
            cc_emit_widen_word(cc, source, 0);
        else if (source == TYPE_FLOAT || source == TYPE_DOUBLE)
            cc_emit_fp_to_integer(cc, target, source);
        else if (!cc_is_wide_integer_type(source)) {
            cc_error(cc, "wide integer conversion requires an arithmetic scalar operand");
            return 0;
        }
    } else if (target == TYPE_FLOAT || target == TYPE_DOUBLE) {
        cc_emit_convert_scalar_to_fp(cc, source, target, 0);
    } else if (cc_is_integer_scalar_type(target)) {
        cc_emit_movd_from_xmm(cc, 0, 0);
        if (cc_is_halfword_type(target))
            cc_emit_normalize_halfword(cc, target);
        else if (target == TYPE_CHAR)
            cc_emit_movzx_eax_al(cc);
    } else {
        cc_error(cc, "wide integer conversion requires an arithmetic scalar destination");
        return 0;
    }
    cc->expr.type = target;
    return 1;
}

void cc_coerce_fp_to_integer(cc_state_t *cc, cc_type_t target_type, cc_type_t source_type) {
    cc_emit_fp_to_integer(cc, target_type, source_type);
    cc->expr.type = target_type;
}

int cc_coerce_integer_conversion(cc_state_t *cc, cc_type_t target_type, cc_type_t source_type) {
    if (cc_is_wide_integer_type(target_type) || cc_is_wide_integer_type(source_type))
        return cc_coerce_wide_integer(cc, target_type, source_type);
    if (cc_is_integer_scalar_type(target_type) && cc_is_floating_scalar_type(source_type))
        cc_coerce_fp_to_integer(cc, target_type, source_type);
    else if (cc_is_halfword_type(target_type))
        return cc_coerce_cdecl_argument(cc, target_type);
    return 1;
}

int cc_coerce_integer_assignment(cc_state_t *cc, cc_type_t target_type, cc_type_t source_type,
                                 cc_token_type_t operation) {
    if (operation != CC_TOK_EQ &&
        (cc_is_wide_integer_type(target_type) || cc_is_wide_integer_type(source_type))) {
        cc_error(cc, "wide integer compound assignment is not supported");
        return 0;
    }
    if (cc_is_integer_scalar_type(target_type) && cc_is_floating_scalar_type(source_type) &&
        operation != CC_TOK_EQ)
        return 1;
    if (cc_is_halfword_type(target_type) && operation != CC_TOK_EQ) {
        if (!cc_is_integer_scalar_type(source_type)) {
            cc_error(cc, "halfword compound assignment requires an integer operand");
            return 0;
        }
        return 1;
    }
    return cc_coerce_integer_conversion(cc, target_type, source_type);
}

/* Arguments are evaluated and pushed from left to right. This leaves their
 * cdecl blocks in reverse order at ESP. Reorder the complete stack words in
 * place while retaining the low-to-high word order inside each value. */
int cc_emit_cdecl_argument_layout(cc_state_t *cc, const int *argument_sizes, int argument_count) {
    int current_words[CC_MAX_PARAMS * 4];
    int target_words[CC_MAX_PARAMS * 4];
    int word_count = 0;
    int argument;
    int destination;

    if (argument_count < 0 || argument_count > CC_MAX_PARAMS) {
        cc_error(cc, "invalid cdecl argument count");
        return 0;
    }

    for (argument = 0; argument < argument_count; argument++) {
        int size = argument_sizes[argument];
        int word;
        if (size != 4 && size != 8 && size != 16) {
            cc_error(cc, "cdecl argument must occupy four, eight, or sixteen bytes");
            return 0;
        }
        for (word = 0; word < size / 4; word++) {
            target_words[word_count++] = argument * 4 + word;
        }
    }

    destination = 0;
    for (argument = argument_count - 1; argument >= 0; argument--) {
        int word;
        for (word = 0; word < argument_sizes[argument] / 4; word++) {
            current_words[destination++] = argument * 4 + word;
        }
    }

    for (destination = 0; destination < word_count; destination++) {
        int source = destination;
        while (source < word_count && current_words[source] != target_words[destination]) {
            source++;
        }
        if (source >= word_count) {
            cc_error(cc, "cdecl argument layout is inconsistent");
            return 0;
        }
        if (source != destination) {
            int destination_offset = destination * 4;
            int source_offset = source * 4;
            int saved_word = current_words[destination];

            cc_emit8(cc, 0x8B);
            cc_emit8(cc, 0x8C);
            cc_emit8(cc, 0x24);
            cc_emit32(cc, (uint32_t)destination_offset);
            cc_emit8(cc, 0x8B);
            cc_emit8(cc, 0x94);
            cc_emit8(cc, 0x24);
            cc_emit32(cc, (uint32_t)source_offset);
            cc_emit8(cc, 0x89);
            cc_emit8(cc, 0x94);
            cc_emit8(cc, 0x24);
            cc_emit32(cc, (uint32_t)destination_offset);
            cc_emit8(cc, 0x89);
            cc_emit8(cc, 0x8C);
            cc_emit8(cc, 0x24);
            cc_emit32(cc, (uint32_t)source_offset);

            current_words[destination] = current_words[source];
            current_words[source] = saved_word;
        }
    }
    return 1;
}
