/**
 * @file cupidc_inline_asm.cc
 * @brief Parse inline x86 assembly and its operands.
 *
 * The shell accepts a small instruction set with register and memory operands
 * inside an assembly block.
 */

#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "string.h"

/* Inline Assembly Parser */

/* Parse a register name, returns register number (0-7) or -1 */
static int cc_parse_reg(const char *text) {
    if (strcmp(text, "eax") == 0)
        return 0;
    if (strcmp(text, "ecx") == 0)
        return 1;
    if (strcmp(text, "edx") == 0)
        return 2;
    if (strcmp(text, "ebx") == 0)
        return 3;
    if (strcmp(text, "esp") == 0)
        return 4;
    if (strcmp(text, "ebp") == 0)
        return 5;
    if (strcmp(text, "esi") == 0)
        return 6;
    if (strcmp(text, "edi") == 0)
        return 7;
    if (strcmp(text, "al") == 0)
        return 0;
    if (strcmp(text, "cl") == 0)
        return 1;
    if (strcmp(text, "dl") == 0)
        return 2;
    if (strcmp(text, "bl") == 0)
        return 3;
    return -1;
}

/* Parse an XMM register name (xmm0..xmm7). Returns 0-7 or -1. */
static int cc_parse_xmm_reg(const char *text) {
    if (text[0] != 'x' || text[1] != 'm' || text[2] != 'm' || text[3] == '\0' || text[4] != '\0')
        return -1;
    if (text[3] < '0' || text[3] > '7')
        return -1;
    return text[3] - '0';
}

/* Memory operand resolved from [ident] syntax in inline asm.
 *   is_local=1 : [ebp + offset] addressing (local/param)
 *   is_local=0 : absolute [disp32] addressing (global/kernel)
 */
typedef struct {
    int is_local;
    int32_t offset;   /* ebp-relative offset when is_local=1 */
    uint32_t address; /* absolute address when is_local=0 */
    int ok;
} cc_asm_mem_t;

/* Parse "[ identifier ]" and resolve it to either ebp-relative or absolute
 * addressing via the symbol table. Size-prefix keywords `dword`/`qword`/
 * `word` are accepted (and ignored) before the '[', e.g. `fld qword [x]`,
 * to remain source-compatible with code written for the standalone CupidASM.
 */
static cc_asm_mem_t cc_parse_asm_mem(cc_state_t *cc) {
    cc_asm_mem_t mem;
    mem.is_local = 0;
    mem.offset = 0;
    mem.address = 0;
    mem.ok = 0;

    /* Optional size-prefix keyword: dword / qword / word (ignored). */
    cc_token_t p = cc_lex_peek(cc);
    if (p.type == CC_TOK_IDENT && (strcmp(p.text, "dword") == 0 || strcmp(p.text, "qword") == 0 ||
                                   strcmp(p.text, "word") == 0 || strcmp(p.text, "byte") == 0)) {
        cc_advance(cc);
    }

    if (!cc_match(cc, CC_TOK_LBRACK)) {
        cc_error(cc, "expected '[' for memory operand");
        return mem;
    }
    cc_token_t id = cc_next(cc);
    if (id.type != CC_TOK_IDENT) {
        cc_error(cc, "expected identifier inside '[' ... ']'");
        return mem;
    }
    if (!cc_expect(cc, CC_TOK_RBRACK))
        return mem;

    cc_symbol_t *sym = cc_sym_find(cc, id.text);
    if (!sym) {
        cc_error(cc, "unknown symbol in inline asm memory operand");
        return mem;
    }
    if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
        mem.is_local = 1;
        mem.offset = sym->offset;
    } else {
        mem.is_local = 0;
        mem.address = sym->address;
    }
    mem.ok = 1;
    return mem;
}

/* Emit a ModR/M byte + displacement for `[ebp + disp32]` or `[disp32]`
 * addressing, parameterized by the ModR/M reg field (XMM index for SSE,
 * opcode-extension digit for x87).*/
static void cc_asm_emit_mem_modrm(cc_state_t *cc, int reg_field, const cc_asm_mem_t *mem) {
    if (mem->is_local) {
        /* mod=10, reg=reg_field, r/m=101 (EBP) + disp32 */
        cc_emit8(cc, (uint8_t)(0x85 | ((reg_field & 7) << 3)));
        cc_emit32(cc, (uint32_t)mem->offset);
    } else {
        /* mod=00, reg=reg_field, r/m=101 (disp32) */
        cc_emit8(cc, (uint8_t)(0x05 | ((reg_field & 7) << 3)));
        cc_emit32(cc, mem->address);
    }
}

/* Emit the SSE "xmm, xmm" form: <prefix> 0F <opcode> modrm(11, dst, src).
 * prefix=0x00 means no legacy prefix (PS variant).*/
static void cc_asm_emit_sse_rr(cc_state_t *cc, uint8_t prefix, uint8_t opcode, int xmm_dst,
                               int xmm_src) {
    if (prefix)
        cc_emit8(cc, prefix);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, opcode);
    cc_emit8(cc, (uint8_t)(0xC0 | ((xmm_dst & 7) << 3) | (xmm_src & 7)));
}

/* Emit an SSE "xmm, [mem]" or "[mem], xmm" form.
 *   <prefix> 0F <opcode> <modrm+disp>
 */
static void cc_asm_emit_sse_mem(cc_state_t *cc, uint8_t prefix, uint8_t opcode, int xmm,
                                const cc_asm_mem_t *mem) {
    if (prefix)
        cc_emit8(cc, prefix);
    cc_emit8(cc, 0x0F);
    cc_emit8(cc, opcode);
    cc_asm_emit_mem_modrm(cc, xmm, mem);
}

/* Try to encode a FPU/SSE opcode. Returns 1 if matched (and either
 * encoded or errored), 0 if the mnemonic wasn't one we handle here so the
 * caller can fall through to the integer dispatcher.*/
static int cc_parse_asm_fpu_opcode(cc_state_t *cc, const char *mn) {
    /* No-operand x87 / FPU state-control */
    if (strcmp(mn, "fsin") == 0) {
        cc_emit8(cc, 0xD9);
        cc_emit8(cc, 0xFE);
        return 1;
    }
    if (strcmp(mn, "fcos") == 0) {
        cc_emit8(cc, 0xD9);
        cc_emit8(cc, 0xFF);
        return 1;
    }
    if (strcmp(mn, "fsqrt") == 0) {
        cc_emit8(cc, 0xD9);
        cc_emit8(cc, 0xFA);
        return 1;
    }
    if (strcmp(mn, "fabs") == 0) {
        cc_emit8(cc, 0xD9);
        cc_emit8(cc, 0xE1);
        return 1;
    }
    if (strcmp(mn, "fchs") == 0) {
        cc_emit8(cc, 0xD9);
        cc_emit8(cc, 0xE0);
        return 1;
    }
    /* FINIT = FWAIT + FNINIT: 9B DB E3 (3 bytes) */
    if (strcmp(mn, "finit") == 0) {
        cc_emit8(cc, 0x9B);
        cc_emit8(cc, 0xDB);
        cc_emit8(cc, 0xE3);
        return 1;
    }
    if (strcmp(mn, "fninit") == 0) {
        cc_emit8(cc, 0xDB);
        cc_emit8(cc, 0xE3);
        return 1;
    }

    /* x87 memory-operand opcodes (m32fp only).
     * Matches standalone CupidASM behavior: no size-prefix keyword
     * support, so FLD/FST/FSTP always emit the D9 base (m32fp single-precision).
     */
    if (strcmp(mn, "fld") == 0 || strcmp(mn, "fst") == 0 || strcmp(mn, "fstp") == 0) {
        cc_asm_mem_t mem = cc_parse_asm_mem(cc);
        if (!mem.ok)
            return 1;
        cc_emit8(cc, 0xD9);
        int digit = (strcmp(mn, "fld") == 0) ? 0 : (strcmp(mn, "fst") == 0 ? 2 : 3);
        cc_asm_emit_mem_modrm(cc, digit, &mem);
        return 1;
    }

    /* MXCSR save/restore (mem32).
     * STMXCSR m32 = 0F AE /3   |   LDMXCSR m32 = 0F AE /2
     * Required by the #XF provocation drill so user-space CupidC
     * can unmask SIMD FP exceptions before deliberately dividing by zero.
     */
    if (strcmp(mn, "stmxcsr") == 0 || strcmp(mn, "ldmxcsr") == 0) {
        cc_asm_mem_t mem = cc_parse_asm_mem(cc);
        if (!mem.ok)
            return 1;
        cc_emit8(cc, 0x0F);
        cc_emit8(cc, 0xAE);
        int digit = (strcmp(mn, "stmxcsr") == 0) ? 3 : 2;
        cc_asm_emit_mem_modrm(cc, digit, &mem);
        return 1;
    }

    /* SSE scalar "xmm, xmm" opcodes */
    struct {
        const char *mn;
        uint8_t prefix;
        uint8_t op;
    } sse_rr[] = {
        {"addss", 0xF3, 0x58},
        {"addsd", 0xF2, 0x58},
        {"subss", 0xF3, 0x5C},
        {"subsd", 0xF2, 0x5C},
        {"mulss", 0xF3, 0x59},
        {"mulsd", 0xF2, 0x59},
        {"divss", 0xF3, 0x5E},
        {"divsd", 0xF2, 0x5E},
        {"sqrtss", 0xF3, 0x51},
        {"sqrtsd", 0xF2, 0x51},
        {"minss", 0xF3, 0x5D},
        {"maxss", 0xF3, 0x5F},
        /* Packed */
        {"addps", 0x00, 0x58},
        {"addpd", 0x66, 0x58},
        {"subps", 0x00, 0x5C},
        {"subpd", 0x66, 0x5C},
        {"mulps", 0x00, 0x59},
        {"mulpd", 0x66, 0x59},
        {"divps", 0x00, 0x5E},
        {"divpd", 0x66, 0x5E},
        {"sqrtps", 0x00, 0x51},
        {"sqrtpd", 0x66, 0x51},
        {"andps", 0x00, 0x54},
        {"orps", 0x00, 0x56},
        {"xorps", 0x00, 0x57},
    };

    for (unsigned i = 0; i < sizeof(sse_rr) / sizeof(sse_rr[0]); i++) {
        if (strcmp(mn, sse_rr[i].mn) == 0) {
            cc_token_t dst = cc_next(cc);
            int dreg = cc_parse_xmm_reg(dst.text);
            if (dreg < 0) {
                cc_error(cc, "expected XMM register");
                return 1;
            }
            cc_expect(cc, CC_TOK_COMMA);
            cc_token_t src = cc_next(cc);
            int sreg = cc_parse_xmm_reg(src.text);
            if (sreg < 0) {
                cc_error(cc, "expected XMM register");
                return 1;
            }
            cc_asm_emit_sse_rr(cc, sse_rr[i].prefix, sse_rr[i].op, dreg, sreg);
            return 1;
        }
    }

    /* MOVSS / MOVSD / MOVUPS / MOVAPS: bidirectional mem<->xmm.
     * Shape: peek first operand; if it's an XMM reg the direction is load
     * (xmm <- [mem]) with opcode 0x10; if it's '[' or a size-prefix keyword
     * the direction is store ([mem] <- xmm) with opcode 0x11.*/
    struct {
        const char *mn;
        uint8_t prefix;
    } mov_variants[] = {
        {"movss", 0xF3},  {"movsd", 0xF2},  {"movups", 0x00},
        {"movupd", 0x66}, {"movaps", 0x00}, {"movapd", 0x66},
    };

    for (unsigned i = 0; i < sizeof(mov_variants) / sizeof(mov_variants[0]); i++) {
        if (strcmp(mn, mov_variants[i].mn) == 0) {
            uint8_t prefix = mov_variants[i].prefix;
            cc_token_t first = cc_lex_peek(cc);
            int dst_is_xmm = (first.type == CC_TOK_IDENT && cc_parse_xmm_reg(first.text) >= 0);
            if (dst_is_xmm) {
                /* xmm, [mem]  -- load, opcode 0x10 */
                cc_advance(cc); /* consume xmm name */
                int xmm = cc_parse_xmm_reg(first.text);
                cc_expect(cc, CC_TOK_COMMA);
                cc_asm_mem_t mem = cc_parse_asm_mem(cc);
                if (!mem.ok)
                    return 1;
                /* MOVAPS reg<->reg would use 0x28, but the mem-form uses 0x10. */
                uint8_t op = (strcmp(mn, "movaps") == 0 || strcmp(mn, "movapd") == 0) ? 0x28 : 0x10;
                cc_asm_emit_sse_mem(cc, prefix, op, xmm, &mem);
            } else {
                /* [mem], xmm  -- store, opcode 0x11 */
                cc_asm_mem_t mem = cc_parse_asm_mem(cc);
                if (!mem.ok)
                    return 1;
                cc_expect(cc, CC_TOK_COMMA);
                cc_token_t src = cc_next(cc);
                int xmm = cc_parse_xmm_reg(src.text);
                if (xmm < 0) {
                    cc_error(cc, "expected XMM register");
                    return 1;
                }
                uint8_t op = (strcmp(mn, "movaps") == 0 || strcmp(mn, "movapd") == 0) ? 0x29 : 0x11;
                cc_asm_emit_sse_mem(cc, prefix, op, xmm, &mem);
            }
            return 1;
        }
    }

    return 0;
}

void cc_parse_asm_block(cc_state_t *cc) {
    cc_expect(cc, CC_TOK_LBRACE);

    while (!cc->error && cc_lex_peek_type(cc) != CC_TOK_RBRACE &&
           cc_lex_peek_type(cc) != CC_TOK_EOF) {
        cc_token_t instr = cc_next(cc);
        if (instr.type != CC_TOK_IDENT) {
            cc_error(cc, "expected assembly instruction");
            return;
        }

        /* No-operand instructions */
        if (strcmp(instr.text, "cli") == 0) {
            cc_emit8(cc, 0xFA);
        } else if (strcmp(instr.text, "sti") == 0) {
            cc_emit8(cc, 0xFB);
        } else if (strcmp(instr.text, "hlt") == 0) {
            cc_emit8(cc, 0xF4);
        } else if (strcmp(instr.text, "nop") == 0) {
            cc_emit_nop(cc);
        } else if (strcmp(instr.text, "ret") == 0) {
            cc_emit_ret(cc);
        } else if (strcmp(instr.text, "iret") == 0) {
            cc_emit8(cc, 0xCF);
        } else if (strcmp(instr.text, "pushad") == 0) {
            cc_emit8(cc, 0x60);
        } else if (strcmp(instr.text, "popad") == 0) {
            cc_emit8(cc, 0x61);
        } else if (strcmp(instr.text, "cdq") == 0) {
            cc_emit8(cc, 0x99);

            /* push reg / push imm */
        } else if (strcmp(instr.text, "push") == 0) {
            cc_token_t operand = cc_next(cc);
            int reg = cc_parse_reg(operand.text);
            if (reg >= 0) {
                cc_emit8(cc, (uint8_t)(0x50 + reg));
            } else if (operand.type == CC_TOK_NUMBER) {
                cc_emit_push_imm(cc, (uint32_t)operand.int_value);
            }

            /* pop reg */
        } else if (strcmp(instr.text, "pop") == 0) {
            cc_token_t operand = cc_next(cc);
            int reg = cc_parse_reg(operand.text);
            if (reg >= 0) {
                cc_emit8(cc, (uint8_t)(0x58 + reg));
            }

            /* mov reg, imm / mov reg, reg */
        } else if (strcmp(instr.text, "mov") == 0) {
            cc_token_t dst = cc_next(cc);
            cc_expect(cc, CC_TOK_COMMA);
            cc_token_t src = cc_next(cc);

            int dreg = cc_parse_reg(dst.text);
            int sreg = cc_parse_reg(src.text);

            if (dreg >= 0 && src.type == CC_TOK_NUMBER) {
                cc_emit8(cc, (uint8_t)(0xB8 + dreg));
                cc_emit32(cc, (uint32_t)src.int_value);
            } else if (dreg >= 0 && sreg >= 0) {
                cc_emit8(cc, 0x89);
                cc_emit8(cc, (uint8_t)(0xC0 + sreg * 8 + dreg));
            }

            /* add reg, reg / add reg, imm */
        } else if (strcmp(instr.text, "add") == 0) {
            cc_token_t dst = cc_next(cc);
            cc_expect(cc, CC_TOK_COMMA);
            cc_token_t src = cc_next(cc);
            int dreg = cc_parse_reg(dst.text);
            int sreg = cc_parse_reg(src.text);
            if (dreg >= 0 && sreg >= 0) {
                cc_emit8(cc, 0x01);
                cc_emit8(cc, (uint8_t)(0xC0 + sreg * 8 + dreg));
            } else if (dreg == 0 && src.type == CC_TOK_NUMBER) {
                cc_emit8(cc, 0x05);
                cc_emit32(cc, (uint32_t)src.int_value);
            } else if (dreg >= 0 && src.type == CC_TOK_NUMBER) {
                cc_emit8(cc, 0x81);
                cc_emit8(cc, (uint8_t)(0xC0 + dreg));
                cc_emit32(cc, (uint32_t)src.int_value);
            }

            /* sub reg, reg / sub reg, imm */
        } else if (strcmp(instr.text, "sub") == 0) {
            cc_token_t dst = cc_next(cc);
            cc_expect(cc, CC_TOK_COMMA);
            cc_token_t src = cc_next(cc);
            int dreg = cc_parse_reg(dst.text);
            int sreg = cc_parse_reg(src.text);
            if (dreg >= 0 && sreg >= 0) {
                cc_emit8(cc, 0x29);
                cc_emit8(cc, (uint8_t)(0xC0 + sreg * 8 + dreg));
            } else if (dreg == 0 && src.type == CC_TOK_NUMBER) {
                cc_emit8(cc, 0x2D);
                cc_emit32(cc, (uint32_t)src.int_value);
            } else if (dreg >= 0 && src.type == CC_TOK_NUMBER) {
                cc_emit8(cc, 0x81);
                cc_emit8(cc, (uint8_t)(0xE8 + dreg));
                cc_emit32(cc, (uint32_t)src.int_value);
            }

            /* int imm8 (software interrupt) */
        } else if (strcmp(instr.text, "int") == 0) {
            cc_token_t operand = cc_next(cc);
            cc_emit8(cc, 0xCD);
            cc_emit8(cc, (uint8_t)operand.int_value);

            /* inc reg */
        } else if (strcmp(instr.text, "inc") == 0) {
            cc_token_t operand = cc_next(cc);
            int reg = cc_parse_reg(operand.text);
            if (reg >= 0)
                cc_emit8(cc, (uint8_t)(0x40 + reg));

            /* dec reg */
        } else if (strcmp(instr.text, "dec") == 0) {
            cc_token_t operand = cc_next(cc);
            int reg = cc_parse_reg(operand.text);
            if (reg >= 0)
                cc_emit8(cc, (uint8_t)(0x48 + reg));

            /* xor reg, reg */
        } else if (strcmp(instr.text, "xor") == 0) {
            cc_token_t dst = cc_next(cc);
            cc_expect(cc, CC_TOK_COMMA);
            cc_token_t src = cc_next(cc);
            int dreg = cc_parse_reg(dst.text);
            int sreg = cc_parse_reg(src.text);
            if (dreg >= 0 && sreg >= 0) {
                cc_emit8(cc, 0x31);
                cc_emit8(cc, (uint8_t)(0xC0 + sreg * 8 + dreg));
            }

            /* call reg / call imm */
        } else if (strcmp(instr.text, "call") == 0) {
            cc_token_t operand = cc_next(cc);
            int reg = cc_parse_reg(operand.text);
            if (reg >= 0) {
                cc_emit8(cc, 0xFF);
                cc_emit8(cc, (uint8_t)(0xD0 + reg));
            } else if (operand.type == CC_TOK_NUMBER) {
                cc_emit_call_abs(cc, (uint32_t)operand.int_value);
            }

            /* cmp reg, reg / cmp reg, imm */
        } else if (strcmp(instr.text, "cmp") == 0) {
            cc_token_t dst = cc_next(cc);
            cc_expect(cc, CC_TOK_COMMA);
            cc_token_t src = cc_next(cc);
            int dreg = cc_parse_reg(dst.text);
            int sreg = cc_parse_reg(src.text);
            if (dreg >= 0 && sreg >= 0) {
                cc_emit8(cc, 0x39);
                cc_emit8(cc, (uint8_t)(0xC0 + sreg * 8 + dreg));
            } else if (dreg == 0 && src.type == CC_TOK_NUMBER) {
                cc_emit8(cc, 0x3D);
                cc_emit32(cc, (uint32_t)src.int_value);
            }

            /* out dx, al */
        } else if (strcmp(instr.text, "out") == 0) {
            cc_advance(cc); /* dx */
            cc_expect(cc, CC_TOK_COMMA);
            cc_advance(cc); /* al */
            cc_emit8(cc, 0xEE);

            /* in al, dx */
        } else if (strcmp(instr.text, "in") == 0) {
            cc_advance(cc); /* al */
            cc_expect(cc, CC_TOK_COMMA);
            cc_advance(cc); /* dx */
            cc_emit8(cc, 0xEC);

        } else if (cc_parse_asm_fpu_opcode(cc, instr.text)) {
            /* FPU/SSE opcode handled (x87 + SSE scalar + SSE packed). */
        } else {
            /* Unknown instruction - skip to semicolon */
            cc_error(cc, "unknown assembly instruction");
        }

        /* Consume optional semicolon between asm instructions */
        cc_match(cc, CC_TOK_SEMICOLON);
    }

    cc_expect(cc, CC_TOK_RBRACE);
}
