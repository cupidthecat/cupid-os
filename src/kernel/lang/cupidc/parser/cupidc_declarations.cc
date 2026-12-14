/**
 * @file cupidc_declarations.cc
 * @brief Parse local declarations, array bounds and initializers.
 *
 * Local variables take space in the current frame. Static locals and their
 * initializers live in the program data buffer.
 */

#include "cupidc_callbacks.h"
#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "cupidc_types.h"
#include "cupidc_values.h"
#include "string.h"

/* Statement Parsing */

int cc_skip_brace_initializer(cc_state_t *cc) {
    if (!cc_match(cc, CC_TOK_LBRACE)) {
        cc_error(cc, "expected '{' in initializer");
        return 0;
    }
    int depth = 1;
    while (!cc->error && depth > 0) {
        cc_token_t t = cc_next(cc);
        if (t.type == CC_TOK_LBRACE)
            depth++;
        else if (t.type == CC_TOK_RBRACE)
            depth--;
        else if (t.type == CC_TOK_EOF) {
            cc_error(cc, "unterminated initializer list");
            return 0;
        }
    }
    return !cc->error;
}

static int cc_convert_local_initializer(cc_state_t *cc, cc_type_t type) {
    if (cc->error)
        return 0;
    if (cc_is_floating_scalar_type(type)) {
        if (!cc_is_arithmetic_scalar_type(cc->expr.type)) {
            cc_error(cc, type == TYPE_FLOAT ? "float initializer requires an arithmetic scalar"
                                              " (non-scalar initializer not supported)"
                                            : "double initializer requires an arithmetic scalar"
                                              " (non-scalar initializer not supported)");
            return 0;
        }
        cc_emit_convert_scalar_to_fp(cc, cc->expr.type, type, 0);
        return !cc->error;
    }
    return cc_coerce_integer_conversion(cc, type, cc->expr.type);
}

static void cc_store_local_initializer(cc_state_t *cc, cc_type_t type, int32_t slot, int packed) {
    if (type == TYPE_FLOAT)
        cc_emit_movss_local_xmm(cc, 0, slot);
    else if (type == TYPE_DOUBLE || cc_is_wide_integer_type(type))
        cc_emit_movsd_local_xmm(cc, 0, slot);
    else if (cc_is_halfword_type(type))
        cc_emit_store_local_halfword(cc, slot);
    else if (type == TYPE_CHAR && packed) {
        cc_emit8(cc, 0x88);
        cc_emit8(cc, 0x85);
        cc_emit32(cc, (uint32_t)slot); /* mov byte [ebp + slot], al */
    } else
        cc_emit_store_local(cc, slot);
}

static int cc_initialize_local_scalar(cc_state_t *cc, cc_type_t type, int32_t slot) {
    if (cc_match(cc, CC_TOK_EQ)) {
        cc_parse_expression(cc, 1);
        if (!cc_convert_local_initializer(cc, type))
            return 0;
    } else if (cc_is_floating_scalar_type(type) || cc_is_wide_integer_type(type)) {
        cc_emit8(cc, 0x0F);
        cc_emit8(cc, 0x57);
        cc_emit8(cc, 0xC0); /* xorps xmm0, xmm0 */
    } else {
        cc_emit_mov_eax_imm(cc, 0);
    }
    cc_store_local_initializer(cc, type, slot, 0);
    return !cc->error;
}

static void cc_zero_local_array_tail(cc_state_t *cc, int32_t slot, int32_t bytes) {
    if (bytes == 0)
        return;
    cc_emit8(cc, 0x57); /* push edi */
    cc_emit8(cc, 0x8D);
    cc_emit8(cc, 0xBD);
    cc_emit32(cc, (uint32_t)slot); /* lea edi, [ebp + slot] */
    cc_emit8(cc, 0xB9);
    cc_emit32(cc, (uint32_t)bytes); /* mov ecx, bytes */
    cc_emit8(cc, 0x31);
    cc_emit8(cc, 0xC0); /* xor eax, eax */
    cc_emit8(cc, 0xFC); /* cld */
    cc_emit8(cc, 0xF3);
    cc_emit8(cc, 0xAA); /* rep stosb */
    cc_emit8(cc, 0x5F); /* pop edi */
}

/* Each stride is the size of one child at that depth. The last stride
 * is the scalar width, even when an inner bound is one. */
typedef struct {
    cc_type_t type;
    int rank;
    int32_t stride[3];
    int local;
    int measuring;
} cc_array_layout_t;

/* An omitted bound needs a lexer-only pass before we reserve storage.
 * Commas in function arguments and subscripts belong to the expression. */
static int cc_scan_array_expression(cc_state_t *cc) {
    int depth = 0;
    int seen = 0;
    while (!cc->error) {
        cc_token_type_t t = cc_lex_peek_type(cc);
        if (!depth && (t == CC_TOK_COMMA || t == CC_TOK_RBRACE))
            break;
        if (t == CC_TOK_EOF || t == CC_TOK_SEMICOLON || t == CC_TOK_RBRACE) {
            cc_error(cc, "unterminated array initializer");
            return 0;
        }
        if (t == CC_TOK_LPAREN || t == CC_TOK_LBRACK)
            depth++;
        if (t == CC_TOK_RPAREN || t == CC_TOK_RBRACK) {
            if (!depth) {
                cc_error(cc, "unmatched delimiter in array initializer");
                return 0;
            }
            depth--;
        }
        cc_advance(cc);
        seen = 1;
    }
    if (!seen)
        cc_error(cc, "expected array initializer expression");
    return seen && !cc->error;
}

/* A literal followed by a subscript or operator starts an expression. */
static int cc_array_string_item(cc_state_t *cc) {
    if (cc_lex_peek_type(cc) != CC_TOK_STRING)
        return 0;
    cc_lexer_checkpoint_t checkpoint;
    cc_checkpoint_lexer(cc, &checkpoint);
    do {
        cc_advance(cc);
    } while (!cc->error && cc_lex_peek_type(cc) == CC_TOK_STRING);
    cc_token_type_t next = cc_lex_peek_type(cc);
    cc_restore_lexer(cc, &checkpoint);
    return next == CC_TOK_COMMA || next == CC_TOK_RBRACE;
}

static int cc_array_scalar(cc_state_t *cc, cc_array_layout_t *layout, int32_t offset) {
    if (!layout->local && cc_lex_peek_type(cc) == CC_TOK_STRING) {
        cc_error(cc, "array initializer requires an arithmetic scalar");
        return 0;
    }
    if (layout->measuring)
        return cc_scan_array_expression(cc);
    if (!layout->local)
        return cc_parse_static_scalar_initializer(cc, (uint32_t)offset, layout->type, 0);
    cc_parse_expression(cc, 1);
    if (cc->error)
        return 0;
    if (!cc_is_arithmetic_scalar_type(cc->expr.type)) {
        cc_error(cc, "array initializer requires an arithmetic scalar");
        return 0;
    }
    if (!cc_convert_local_initializer(cc, layout->type))
        return 0;
    cc_store_local_initializer(cc, layout->type, offset, 1);
    return !cc->error;
}

/* A fixed character array may omit just the final terminator. Static
 * storage is already clear. Copy automatic strings on each execution. */
static int32_t cc_array_string(cc_state_t *cc, cc_array_layout_t *layout, int32_t offset,
                               int32_t capacity) {
    int32_t length = 0;
    uint32_t start = cc->data_pos;
    do {
        cc_token_t part = cc_next(cc);
        int32_t bytes = (int32_t)part.int_value;
        if (bytes > capacity - length) {
            cc_error(cc, "string initializer too long for character array");
            return -1;
        }
        if (!layout->measuring) {
            if (layout->local) {
                if (!cc_data_reserve(cc, (uint32_t)bytes))
                    return -1;
                memcpy(cc->data + cc->data_pos, part.text, (size_t)bytes);
                cc->data_pos += (uint32_t)bytes;
            } else {
                memcpy(cc->data + offset + length, part.text, (size_t)bytes);
            }
        }
        length += bytes;
    } while (!cc->error && cc_lex_peek_type(cc) == CC_TOK_STRING);
    if (layout->measuring)
        return length < capacity ? length + 1 : length;
    if (layout->local) {
        if (length) {
            cc_emit8(cc, 0x56); /* push esi */
            cc_emit8(cc, 0x57); /* push edi */
            cc_emit8(cc, 0xBE);
            cc_emit32(cc, cc->data_base + start); /* mov esi, literal */
            cc_emit8(cc, 0x8D);
            cc_emit8(cc, 0xBD);
            cc_emit32(cc, (uint32_t)offset); /* lea edi, [ebp + offset] */
            cc_emit8(cc, 0xB9);
            cc_emit32(cc, (uint32_t)length); /* mov ecx, length */
            cc_emit8(cc, 0xFC);              /* cld */
            cc_emit8(cc, 0xF3);
            cc_emit8(cc, 0xA4); /* rep movsb */
            cc_emit8(cc, 0x5F); /* pop edi */
            cc_emit8(cc, 0x5E); /* pop esi */
        }
        cc_zero_local_array_tail(cc, offset + length, capacity - length);
    }
    return capacity;
}

/* Explicit braces own the next aligned subarray. With braces elided,
 * advance one scalar at a time. Recursion stops at the scalar level. */
static int32_t cc_array_list(cc_state_t *cc, cc_array_layout_t *layout, int depth, int32_t offset,
                             int32_t capacity) {
    int32_t width = layout->stride[layout->rank - 1];
    int32_t used = 0;
    int braced = cc_match(cc, CC_TOK_LBRACE);
    if (layout->type == TYPE_CHAR && depth == layout->rank - 1 &&
        ((!braced && cc_lex_peek_type(cc) == CC_TOK_STRING) || cc_array_string_item(cc))) {
        used = cc_array_string(cc, layout, offset, capacity);
        if (used < 0)
            return -1;
        if (braced) {
            cc_match(cc, CC_TOK_COMMA);
            if (!cc_expect(cc, CC_TOK_RBRACE))
                return -1;
        }
        return used;
    }
    if (!braced) {
        cc_error(cc, layout->local ? "automatic array initializer requires a brace list"
                                   : "static array initializer requires a brace list");
        return -1;
    }
    while (!cc->error && cc_lex_peek_type(cc) != CC_TOK_RBRACE) {
        if (used == capacity) {
            cc_error(cc, layout->local ? "too many automatic array initializer elements"
                         : cc_is_floating_scalar_type(layout->type)
                             ? "too many floating array initializers"
                             : "too many integer array initializers");
            return -1;
        }
        cc_token_type_t t = cc_lex_peek_type(cc);
        int child = depth;
        while (child < layout->rank && used % layout->stride[child])
            child++;
        if (t == CC_TOK_LBRACE) {
            if (child == layout->rank) {
                cc_error(cc, "too many braces around array element");
                return -1;
            }
            int32_t size = layout->stride[child];
            if (cc_array_list(cc, layout, child + 1, offset + used, size) < 0)
                return -1;
            used += size;
        } else if (t == CC_TOK_STRING && layout->type == TYPE_CHAR && child < layout->rank - 1 &&
                   cc_array_string_item(cc)) {
            int32_t size = layout->stride[layout->rank - 2];
            if (cc_array_string(cc, layout, offset + used, size) < 0)
                return -1;
            used += size;
        } else {
            if (!cc_array_scalar(cc, layout, offset + used))
                return -1;
            used += width;
        }
        if (!cc_match(cc, CC_TOK_COMMA))
            break;
    }
    if (!cc_expect(cc, CC_TOK_RBRACE))
        return -1;
    if (layout->local && !layout->measuring)
        cc_zero_local_array_tail(cc, offset + used, capacity - used);
    return used;
}

static int32_t cc_infer_array_count(cc_state_t *cc, cc_array_layout_t *layout) {
    cc_lexer_checkpoint_t checkpoint;
    cc_checkpoint_lexer(cc, &checkpoint);
    if (!cc_is_arithmetic_scalar_type(layout->type) || !cc_match(cc, CC_TOK_EQ)) {
        cc_error(cc, "expected array size or arithmetic array initializer");
        return 0;
    }
    int32_t row = layout->stride[0];
    int32_t limit = (0x7ffffffc / row) * row;
    layout->measuring = 1;
    int32_t used = cc_array_list(cc, layout, 0, 0, limit);
    layout->measuring = 0;
    if (!used)
        cc_error(cc, "cannot infer array size from empty initializer");
    if (used <= 0 || cc->error)
        return 0;
    cc_restore_lexer(cc, &checkpoint);
    return 1 + (used - 1) / row;
}

int cc_declare_array(cc_state_t *cc, const char *name, cc_type_t type, int si, uint32_t qualifiers,
                     int alias_count, int local) {
    cc_array_layout_t layout;
    int32_t bounds[3];
    layout.type = type;
    layout.local = local;
    layout.measuring = 0;
    layout.rank = 0;
    if (alias_count) {
        if (cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
            cc_error(cc, "array declarator after typedef array is not supported");
            return 0;
        }
        bounds[layout.rank++] = alias_count;
    } else {
        do {
            if (layout.rank == 3) {
                cc_error(cc, "array supports at most three dimensions");
                return 0;
            }
            if (!cc_expect(cc, CC_TOK_LBRACK))
                return 0;
            int32_t bound = 0;
            if (layout.rank || cc_lex_peek_type(cc) != CC_TOK_RBRACK) {
                if (!cc_parse_const_int_expr(cc, &bound)) {
                    cc_error(cc, "expected array size");
                    return 0;
                }
                if (bound <= 0) {
                    cc_error(cc, "array size must be positive");
                    return 0;
                }
            }
            if (!cc_expect(cc, CC_TOK_RBRACK))
                return 0;
            bounds[layout.rank++] = bound;
        } while (cc_lex_peek_type(cc) == CC_TOK_LBRACK);
    }
    if (type == TYPE_STRUCT) {
        if (layout.rank > 1) {
            cc_error(cc, "struct arrays support one dimension");
            return 0;
        }
        if (!cc_struct_is_complete(cc, si)) {
            cc_error(cc, "array of incomplete struct type");
            return 0;
        }
    }
    int32_t bytes = cc_type_size(cc, type, si);
    if (bytes <= 0) {
        cc_error(cc, "invalid array element type");
        return 0;
    }
    for (int i = layout.rank - 1; i >= 0; i--) {
        layout.stride[i] = bytes;
        if (!bounds[i]) {
            bounds[i] = cc_infer_array_count(cc, &layout);
            if (!bounds[i])
                return 0;
        }
        if (!cc_checked_array_bytes(cc, bounds[i], bytes, &bytes))
            return 0;
    }
    int32_t allocation = (bytes + 3) & ~3;
    int32_t offset;
    if (local) {
        int32_t align = cc_type_align(cc, type, si);
        if (!cc_reserve_local_frame(cc, allocation, align < 4 ? 4 : align, &offset))
            return 0;
    } else {
        if (!cc_data_reserve(cc, (uint32_t)allocation))
            return 0;
        offset = (int32_t)cc->data_pos;
        memset(cc->data + offset, 0, (size_t)allocation);
        cc->data_pos += (uint32_t)allocation;
    }
    cc_symbol_t *sym =
        cc_sym_add(cc, name, local ? SYM_LOCAL : SYM_GLOBAL, cc_object_pointer_type(type));
    if (!sym)
        return 0;
    if (local)
        sym->offset = offset;
    else
        sym->address = cc->data_base + (uint32_t)offset;
    sym->is_array = 1;
    sym->const_qualifiers = qualifiers;
    sym->struct_index = si;
    sym->array_elem_size = layout.stride[0];
    sym->array_object_size = bytes;
    sym->array_rank = layout.rank;
    sym->array_dim2 = layout.rank == 3 ? layout.stride[1] : 0;
    sym->array_elem_type = type;
    if (!cc_match(cc, CC_TOK_EQ))
        return 1;
    if (!cc_is_arithmetic_scalar_type(type)) {
        cc_error(cc, "array initializer requires an arithmetic element type");
        return 0;
    }
    return cc_array_list(cc, &layout, 0, offset, bytes) >= 0 && !cc->error;
}

/* static local vars are lowered to data-backed globals with local scope. */
void cc_parse_static_local_declaration(cc_state_t *cc, cc_type_t type) {
    int type_struct_index = cc->declarator.struct_index;
    int type_array_count = cc->declarator.array_count;
    uint32_t type_const_qualifiers = cc->declarator.const_qualifiers;
    cc_skip_attributes(cc);
    cc_token_t name_tok = cc_next(cc);
    if (name_tok.type != CC_TOK_IDENT) {
        cc_error(cc, "expected variable name");
        return;
    }

    if (type_array_count > 0 || cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
        if (!cc_declare_array(cc, name_tok.text, type, type_struct_index, type_const_qualifiers,
                              type_array_count, 0))
            return;
        cc_expect(cc, CC_TOK_SEMICOLON);
        return;
    }

    if (type == TYPE_STRUCT) {
        if (type_struct_index < 0 || type_struct_index >= cc->struct_count) {
            cc_error(cc, "invalid struct type");
            return;
        }
        if (!cc_struct_is_complete(cc, type_struct_index)) {
            cc_error(cc, "incomplete struct type");
            return;
        }
        int32_t ssize = cc->structs[type_struct_index].total_size;
        int32_t alloc_size = cc_align_up(ssize, 4);
        cc_symbol_t *sym = cc_sym_add(cc, name_tok.text, SYM_GLOBAL, TYPE_STRUCT);
        if (sym) {
            if (!cc_data_reserve(cc, (uint32_t)alloc_size))
                return;
            sym->address = cc->data_base + cc->data_pos;
            sym->const_qualifiers = type_const_qualifiers;
            sym->struct_index = type_struct_index;
            memset(cc->data + cc->data_pos, 0, (size_t)alloc_size);
            cc->data_pos += (uint32_t)alloc_size;
        }
        if (cc_match(cc, CC_TOK_EQ)) {
            if (!cc_skip_brace_initializer(cc))
                return;
        }
        cc_expect(cc, CC_TOK_SEMICOLON);
        return;
    }

    int32_t scalar_size = cc_type_size(cc, type, type_struct_index);
    if (scalar_size <= 0 || (scalar_size > 8 && !cc_is_simd_value_type(type))) {
        cc_error(cc, "static scalar type is not supported");
        return;
    }
    scalar_size = cc_align_up(scalar_size, 4);
    cc_symbol_t *sym = cc_sym_add(cc, name_tok.text, SYM_GLOBAL, type);
    if (sym) {
        if (!cc_data_reserve(cc, (uint32_t)scalar_size))
            return;
        sym->address = cc->data_base + cc->data_pos;
        sym->const_qualifiers = type_const_qualifiers;
        sym->struct_index = type_struct_index;
        memset(cc->data + cc->data_pos, 0, (size_t)scalar_size);
        cc->data_pos += (uint32_t)scalar_size;
    }

    if (cc_match(cc, CC_TOK_EQ)) {
        if (cc_lex_peek_type(cc) == CC_TOK_LBRACE) {
            if (!cc_skip_brace_initializer(cc))
                return;
        } else {
            cc_parse_expression(cc, 1);
            if (!cc_coerce_integer_conversion(cc, type, cc->expr.type))
                return;
            if (sym) {
                if (cc_is_wide_integer_type(type)) {
                    cc_emit_movsd_disp32_xmm(cc, 0, sym->address);
                } else if (type == TYPE_FLOAT || type == TYPE_DOUBLE) {
                    if (!cc_coerce_fp_assignment(cc, type))
                        return;
                    if (type == TYPE_DOUBLE)
                        cc_emit_movsd_disp32_xmm(cc, 0, sym->address);
                    else
                        cc_emit_movss_disp32_xmm(cc, 0, sym->address);
                } else {
                    cc_emit8(cc, 0xA3); /* mov [addr], eax */
                    cc_emit32(cc, sym->address);
                }
            }
        }
    }

    cc_expect(cc, CC_TOK_SEMICOLON);
}

void cc_parse_declaration(cc_state_t *cc, cc_type_t type) {
    int type_struct_index = cc->declarator.struct_index;
    int type_array_count = cc->declarator.array_count;
    uint32_t type_const_qualifiers = cc->declarator.const_qualifiers;
    int type_typedef_index = cc->declarator.typedef_index;
    int type_has_function_pointer_signature = 0;
    cc_skip_attributes(cc);
    cc_token_t name_tok = cc_next(cc);
    if (name_tok.type != CC_TOK_IDENT) {
        cc_error(cc, "expected variable name");
        return;
    }

    /* Check for array declaration: type name[size] or name[M][N].
     * Also supports comma-separated array decls of the same base type, e.g.
     *   char keyC[64], keyD[64];
     * Mixing array and scalar in one statement is not supported.*/
    if (type_array_count > 0 || cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
        while (1) {
            if (!cc_declare_array(cc, name_tok.text, type, type_struct_index, type_const_qualifiers,
                                  type_array_count, 1))
                return;
            if (!cc_match(cc, CC_TOK_COMMA))
                break;
            name_tok = cc_next(cc);
            if (name_tok.type != CC_TOK_IDENT) {
                cc_error(cc, "expected variable name");
                return;
            }
            if (!type_array_count && cc_lex_peek_type(cc) != CC_TOK_LBRACK) {
                cc_error(cc, "expected array size for additional declarator");
                return;
            }
        }
        cc_expect(cc, CC_TOK_SEMICOLON);
        return;
    }

    /* Struct variable: allocate full struct size on stack */
    if (type == TYPE_STRUCT) {
        if (type_struct_index < 0 || type_struct_index >= cc->struct_count) {
            cc_error(cc, "invalid struct type");
            return;
        }
        if (!cc_struct_is_complete(cc, type_struct_index)) {
            cc_error(cc, "incomplete struct type");
            return;
        }
        int32_t ssize = cc->structs[type_struct_index].total_size;
        int32_t alloc_size = cc_align_up(ssize, 4);
        int32_t local_slot;
        int32_t struct_align = cc->structs[type_struct_index].align;
        if (struct_align < 4)
            struct_align = 4;
        if (!cc_reserve_local_frame(cc, alloc_size, struct_align, &local_slot))
            return;
        cc_symbol_t *sym = cc_sym_add(cc, name_tok.text, SYM_LOCAL, TYPE_STRUCT);
        if (sym) {
            sym->offset = local_slot;
            sym->const_qualifiers = type_const_qualifiers;
            sym->struct_index = type_struct_index;
        }
        /* Zero-initialize the struct */
        cc_emit_lea_local(cc, local_slot);
        cc_emit_push_eax(cc);
        cc_emit_push_imm(cc, 0);
        cc_emit_push_imm(cc, (uint32_t)alloc_size);
        /* Call memset(addr, 0, size) - push in reverse for cdecl */
        /* Actually we need: memset(ptr, val, size) with ptr first */
        /* Re-order: push size, push 0, push addr */
        cc_emit_add_esp(cc, 12); /* undo the pushes */
        cc_emit_lea_local(cc, local_slot);
        cc_emit_push_imm(cc, (uint32_t)alloc_size);
        cc_emit_push_imm(cc, 0);
        cc_emit_push_eax(cc);
        {
            cc_symbol_t *ms = cc_sym_find(cc, "memset");
            if (ms && ms->kind == SYM_KERNEL) {
                cc_emit_call_abs(cc, ms->address);
            }
        }
        cc_emit_add_esp(cc, 12);
        if (cc_match(cc, CC_TOK_EQ)) {
            /* Compatibility: parse list form, keep memset zero-init semantics. */
            if (!cc_skip_brace_initializer(cc))
                return;
        }
        cc_expect(cc, CC_TOK_SEMICOLON);
        return;
    }

    /* SIMD variables (float4/double2): 16-byte aligned 16-byte slot.
     * The prologue guarantees ESP is 16-byte aligned on entry
     * (AND ESP,-16), so rounding the frame offset DOWN to a multiple of
     * 16 keeps [ebp + offset] aligned for MOVAPS.*/
    if (type == TYPE_FLOAT4 || type == TYPE_DOUBLE2) {
        int32_t local_slot;
        if (!cc_reserve_local_frame(cc, 16, 16, &local_slot))
            return;
        cc_symbol_t *sym = cc_sym_add(cc, name_tok.text, SYM_LOCAL, type);
        if (sym) {
            sym->offset = local_slot;
            sym->const_qualifiers = type_const_qualifiers;
            sym->struct_index = -1;
        }

        int expected_count = (type == TYPE_FLOAT4) ? 4 : 2;
        int elem_size = (type == TYPE_FLOAT4) ? 4 : 8;
        cc_type_t elem_type = (type == TYPE_FLOAT4) ? TYPE_FLOAT : TYPE_DOUBLE;

        if (cc_lex_peek_type(cc) == CC_TOK_EQ) {
            cc_advance(cc); /* consume '=' */
            cc_expect(cc, CC_TOK_LBRACE);
            for (int i = 0; i < expected_count && !cc->error; i++) {
                cc_parse_expression(cc, 1);
                if (!cc_is_arithmetic_scalar_type(cc->expr.type)) {
                    cc_error(cc, elem_type == TYPE_FLOAT
                                     ? "float4 initializer element must be an arithmetic scalar"
                                     : "double2 initializer element must be an arithmetic scalar");
                    return;
                }
                cc_emit_convert_scalar_to_fp(cc, cc->expr.type, elem_type, 0);
                if (elem_type == TYPE_FLOAT)
                    cc_emit_movss_local_xmm(cc, 0, local_slot + i * elem_size);
                else
                    cc_emit_movsd_local_xmm(cc, 0, local_slot + i * elem_size);
                if (i < expected_count - 1)
                    cc_expect(cc, CC_TOK_COMMA);
            }
            cc_expect(cc, CC_TOK_RBRACE);
        } else {
            /* Zero-initialize: XORPS xmm0,xmm0 then MOVSS/MOVSD to each lane. */
            cc_emit8(cc, 0x0F);
            cc_emit8(cc, 0x57);
            cc_emit8(cc, 0xC0); /* XORPS xmm0, xmm0 */
            for (int i = 0; i < expected_count; i++) {
                if (elem_type == TYPE_FLOAT)
                    cc_emit_movss_local_xmm(cc, 0, local_slot + i * elem_size);
                else
                    cc_emit_movsd_local_xmm(cc, 0, local_slot + i * elem_size);
            }
        }

        cc_expect(cc, CC_TOK_SEMICOLON);
        return;
    }

    /* Regular variable - allocate stack slot sized to the type. */
    int local_size = type == TYPE_DOUBLE || cc_is_wide_integer_type(type) ? 8 : 4;
    int32_t local_slot;
    if (!cc_reserve_local_frame(cc, local_size, 4, &local_slot))
        return;
    cc_symbol_t *sym = cc_sym_add(cc, name_tok.text, SYM_LOCAL, type);
    if (sym) {
        sym->offset = local_slot;
        sym->const_qualifiers = type_const_qualifiers;
        sym->struct_index = type_struct_index;
        if (type == TYPE_FUNC_PTR)
            type_has_function_pointer_signature =
                cc_copy_function_pointer_typedef_signature(cc, type_typedef_index, sym);
    }

    if (type == TYPE_FUNC_PTR && type_has_function_pointer_signature) {
        if (!cc_parse_function_pointer_local_initializer(cc, sym, local_slot))
            return;
        while (cc_match(cc, CC_TOK_COMMA)) {
            cc_token_t next_name = cc_next(cc);
            int32_t next_local_slot;
            cc_symbol_t *next_symbol;

            if (next_name.type != CC_TOK_IDENT) {
                cc_error(cc, "expected variable name after ','");
                return;
            }
            if (!cc_reserve_local_frame(cc, 4, 4, &next_local_slot))
                return;
            next_symbol = cc_sym_add(cc, next_name.text, SYM_LOCAL, TYPE_FUNC_PTR);
            if (next_symbol) {
                next_symbol->offset = next_local_slot;
                next_symbol->const_qualifiers = type_const_qualifiers;
                next_symbol->struct_index = type_struct_index;
                (void)cc_copy_function_pointer_typedef_signature(cc, type_typedef_index,
                                                                 next_symbol);
            }
            if (!cc_parse_function_pointer_local_initializer(cc, next_symbol, next_local_slot))
                return;
        }
        cc_expect(cc, CC_TOK_SEMICOLON);
        return;
    }

    if (!cc_initialize_local_scalar(cc, type, local_slot))
        return;

    while (cc_lex_peek_type(cc) == CC_TOK_COMMA) {
        if (type == TYPE_STRUCT)
            break;
        cc_advance(cc); /* consume ',' */
        cc_token_t next_name = cc_next(cc);
        if (next_name.type != CC_TOK_IDENT) {
            cc_error(cc, "expected variable name after ','");
            return;
        }
        int32_t next_local_slot;
        if (!cc_reserve_local_frame(cc, local_size, 4, &next_local_slot))
            return;
        cc_symbol_t *sym2 = cc_sym_add(cc, next_name.text, SYM_LOCAL, type);
        if (sym2) {
            sym2->offset = next_local_slot;
            sym2->const_qualifiers = type_const_qualifiers;
            sym2->struct_index = type_struct_index;
        }
        if (!cc_initialize_local_scalar(cc, type, next_local_slot))
            return;
    }

    cc_expect(cc, CC_TOK_SEMICOLON);
}
