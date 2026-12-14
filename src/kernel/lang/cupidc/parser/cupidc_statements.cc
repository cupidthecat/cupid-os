/**
 * @file cupidc_statements.cc
 * @brief Parse blocks, branches, loops and return statements.
 *
 * Each loop or switch tracks its own branch targets so nested break and
 * continue statements reach the right block.
 */

#include "cupidc_callbacks.h"
#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "cupidc_types.h"
#include "cupidc_values.h"
#include "string.h"

static void cc_parse_block(cc_state_t *cc);

static cc_token_type_t cc_statement_token_type(cc_state_t *cc) {
    cc_token_t tok = cc_lex_peek(cc);
    return tok.type;
}

static void cc_consume_statement_keyword(cc_state_t *cc) {
    cc_advance(cc);
}

static void cc_parse_if(cc_state_t *cc) {
    cc_expect(cc, CC_TOK_LPAREN);
    cc_parse_expression(cc, 1);
    if (cc->error || !cc_materialize_scalar_truth(cc, cc->expr.type))
        return;
    cc_expect(cc, CC_TOK_RPAREN);

    /* test eax, eax; je else_label */
    cc_emit_cmp_eax_zero(cc);
    uint32_t else_patch = cc_emit_jcc_placeholder(cc, 0x84); /* je */

    cc_parse_statement(cc);

    if (cc_statement_token_type(cc) == CC_TOK_ELSE) {
        cc_advance(cc);
        uint32_t end_patch = cc_emit_jmp_placeholder(cc);
        cc_patch_jump(cc, else_patch);
        cc_parse_statement(cc);
        cc_patch_jump(cc, end_patch);
    } else {
        cc_patch_jump(cc, else_patch);
    }
}

static int cc_begin_control(cc_state_t *cc, cc_control_kind_t kind, uint32_t continue_target) {
    int depth = cc->control_depth;

    if (depth >= CC_MAX_CONTROL_DEPTH) {
        cc_error(cc, "control nesting too deep");
        return 0;
    }

    cc->break_counts[depth] = 0;
    cc->control_kinds[depth] = kind;
    cc->continue_targets[depth] = continue_target;
    cc->control_depth = depth + 1;
    return 1;
}

static void cc_finish_control(cc_state_t *cc, int depth) {
    if (depth < CC_MAX_CONTROL_DEPTH && cc->control_depth > depth) {
        for (int i = 0; i < cc->break_counts[depth]; i++) {
            cc_patch_jump(cc, cc->break_patches[depth][i]);
        }
        cc->break_counts[depth] = 0;
    }
    cc->control_depth = depth;
}

static void cc_parse_while(cc_state_t *cc) {
    uint32_t loop_start = cc->code_pos;

    /* Push loop context */
    int old_depth = cc->control_depth;
    if (!cc_begin_control(cc, CC_CONTROL_LOOP, loop_start))
        return;

    cc_expect(cc, CC_TOK_LPAREN);
    cc_parse_expression(cc, 1);
    if (cc->error || !cc_materialize_scalar_truth(cc, cc->expr.type))
        return;
    cc_expect(cc, CC_TOK_RPAREN);

    cc_emit_cmp_eax_zero(cc);
    uint32_t exit_patch = cc_emit_jcc_placeholder(cc, 0x84); /* je */

    cc_parse_statement(cc);

    /* jmp loop_start */
    cc_emit8(cc, 0xE9);
    int32_t rel = (int32_t)(loop_start - (cc->code_pos + 4));
    cc_emit32(cc, (uint32_t)rel);

    cc_patch_jump(cc, exit_patch);

    /* Patch all break targets */
    cc_finish_control(cc, old_depth);
}

static void cc_parse_for_initializer(cc_state_t *cc) {
    if (cc_lex_peek_type(cc) != CC_TOK_SEMICOLON) {
        if (cc_is_type_or_typedef(cc, cc_lex_peek(cc))) {
            cc_type_t type = cc_parse_type(cc);
            cc_parse_declaration(cc, type);
            /* declaration already consumed semicolon */
        } else {
            /* Expression statement */
            cc_lexer_checkpoint_t checkpoint;
            cc_checkpoint_lexer(cc, &checkpoint);
            cc_token_t id = cc_next(cc);
            if (id.type == CC_TOK_IDENT && cc_is_assignment_op(cc_lex_peek_type(cc))) {
                cc_parse_assignment(cc, id.text);
            } else {
                cc_restore_lexer(cc, &checkpoint);
                cc_parse_expression(cc, 1);
            }
            cc_expect(cc, CC_TOK_SEMICOLON);
        }
    } else {
        cc_advance(cc); /* consume ';' */
    }
}

static void cc_parse_for_increment(cc_state_t *cc) {
    if (cc_lex_peek_type(cc) != CC_TOK_RPAREN) {
        cc_lexer_checkpoint_t checkpoint;
        cc_checkpoint_lexer(cc, &checkpoint);
        cc_token_t id = cc_next(cc);
        if (id.type == CC_TOK_IDENT && cc_is_assignment_op(cc_lex_peek_type(cc))) {
            cc_parse_assignment(cc, id.text);
        } else if (id.type == CC_TOK_IDENT && cc_lex_peek_type(cc) == CC_TOK_PLUSPLUS) {
            cc_advance(cc);
            cc_symbol_t *sym = cc_sym_find(cc, id.text);
            cc_emit_variable_update(cc, sym, 0, 0);
        } else if (id.type == CC_TOK_IDENT && cc_lex_peek_type(cc) == CC_TOK_MINUSMINUS) {
            cc_advance(cc);
            cc_symbol_t *sym = cc_sym_find(cc, id.text);
            cc_emit_variable_update(cc, sym, 1, 0);
        } else {
            cc_restore_lexer(cc, &checkpoint);
            cc_parse_expression(cc, 1);
        }
    }
}

static void cc_parse_for(cc_state_t *cc) {
    cc_expect(cc, CC_TOK_LPAREN);
    int old_depth = cc->control_depth;
    if (old_depth >= CC_MAX_CONTROL_DEPTH) {
        cc_error(cc, "control nesting too deep");
        return;
    }

    cc_parse_for_initializer(cc);

    uint32_t cond_start = cc->code_pos;

    /* Push loop context */
    /* Condition */
    uint32_t exit_patch = 0;
    if (cc_statement_token_type(cc) != CC_TOK_SEMICOLON) {
        cc_parse_expression(cc, 1);
        if (cc->error || !cc_materialize_scalar_truth(cc, cc->expr.type))
            return;
        cc_emit_cmp_eax_zero(cc);
        exit_patch = cc_emit_jcc_placeholder(cc, 0x84); /* je */
    }
    cc_expect(cc, CC_TOK_SEMICOLON);

    /* Save increment expression position - we'll emit a jmp over it */
    uint32_t inc_jump = cc_emit_jmp_placeholder(cc);
    uint32_t inc_start = cc->code_pos;

    /* Set continue target to increment */
    if (!cc_begin_control(cc, CC_CONTROL_LOOP, inc_start))
        return;

    cc_parse_for_increment(cc);
    cc_expect(cc, CC_TOK_RPAREN);

    /* Jump back to condition */
    cc_emit8(cc, 0xE9);
    {
        int32_t rel = (int32_t)(cond_start - (cc->code_pos + 4));
        cc_emit32(cc, (uint32_t)rel);
    }

    /* Patch the jump over increment to body start */
    cc_patch_jump(cc, inc_jump);

    /* Body */
    cc_parse_statement(cc);

    /* After body, jump to increment */
    cc_emit8(cc, 0xE9);
    {
        int32_t rel = (int32_t)(inc_start - (cc->code_pos + 4));
        cc_emit32(cc, (uint32_t)rel);
    }

    /* Patch exit */
    if (exit_patch) {
        cc_patch_jump(cc, exit_patch);
    }

    /* Patch all break targets */
    cc_finish_control(cc, old_depth);
}

static void cc_parse_return(cc_state_t *cc) {
    if (cc_lex_peek_type(cc) == CC_TOK_SEMICOLON &&
        cc_is_simd_value_type(cc->current_return_type)) {
        cc_error(cc, "SIMD return requires a matching float4 or double2 value");
        return;
    }
    if (cc_lex_peek_type(cc) != CC_TOK_SEMICOLON) {
        cc_parse_expression(cc, 1);
        if (cc_is_object_pointer_type(cc->current_return_type) &&
            cc_is_object_pointer_type(cc->expr.type)) {
            uint32_t discarded = cc->expr.const_qualifiers & ~cc->current_return_const_qualifiers;
            if (discarded & (CC_CONST_OBJECT << 1)) {
                cc_error(cc, "return discards const qualification from pointer target");
                return;
            }
        }
        if ((cc->current_return_type == TYPE_FLOAT4 || cc->current_return_type == TYPE_DOUBLE2 ||
             cc->expr.type == TYPE_FLOAT4 || cc->expr.type == TYPE_DOUBLE2) &&
            cc->expr.type != cc->current_return_type) {
            cc_error(cc, "SIMD return requires a matching float4 or double2 value");
            return;
        }
        if (cc_cdecl_slot_size(cc->current_return_type) > 0 &&
            !cc_coerce_cdecl_argument(cc, cc->current_return_type))
            return;
        if (cc_is_wide_integer_type(cc->current_return_type))
            cc_emit_wide_return(cc);
    }
    cc_expect(cc, CC_TOK_SEMICOLON);

    /* Emit epilogue (function cleanup + ret) */
    cc_emit_epilogue(cc);
}

static void cc_parse_do(cc_state_t *cc) {
    /* The condition follows the body, so continue uses a patched trampoline. */
    uint32_t body_entry_patch = cc_emit_jmp_placeholder(cc);
    uint32_t continue_target = cc->code_pos;
    uint32_t condition_patch = cc_emit_jmp_placeholder(cc);
    uint32_t loop_start = cc->code_pos;
    int old_depth = cc->control_depth;

    cc_patch_jump(cc, body_entry_patch);
    if (!cc_begin_control(cc, CC_CONTROL_LOOP, continue_target))
        return;

    cc_parse_statement(cc);
    if (!cc->error) {
        cc_expect(cc, CC_TOK_WHILE);
        cc_expect(cc, CC_TOK_LPAREN);
        cc_patch_jump(cc, condition_patch);
        cc_parse_expression(cc, 1);
        if (cc->error || !cc_materialize_scalar_truth(cc, cc->expr.type))
            return;
        cc_expect(cc, CC_TOK_RPAREN);
        cc_expect(cc, CC_TOK_SEMICOLON);
        cc_emit_cmp_eax_zero(cc);
        cc_emit8(cc, 0x0F);
        cc_emit8(cc, 0x85); /* jne rel32 */
        {
            int32_t rel = (int32_t)(loop_start - (cc->code_pos + 4));
            cc_emit32(cc, (uint32_t)rel);
        }
    }

    cc_finish_control(cc, old_depth);
}

typedef struct {
    uint64_t bits;
    uint32_t target;
} cc_switch_case_t;

typedef struct cc_switch_scope {
    struct cc_switch_scope *parent;
    cc_switch_case_t *cases;
    uint32_t count;
    uint32_t capacity;
    uint32_t default_target;
    cc_type_t type;
} cc_switch_scope_t;

static int cc_register_switch_label(cc_state_t *cc, cc_token_type_t label) {
    cc_switch_scope_t *scope = cc->switch_scope;
    cc_advance(cc);
    if (!scope) {
        cc_error(cc, "case or default outside switch");
        return 0;
    }
    if (label == CC_TOK_DEFAULT) {
        if (!cc_expect(cc, CC_TOK_COLON))
            return 0;
        if (scope->default_target != 0) {
            cc_error(cc, "duplicate default label");
            return 0;
        }
        scope->default_target = cc->code_pos;
        return 1;
    }

    cc_const_int_value_t value;
    if (!cc_parse_const_int_value_expr(cc, &value) || !cc_expect(cc, CC_TOK_COLON))
        return 0;
    uint64_t bits = cc_const_int(value.bits, scope->type).bits;
    for (uint32_t i = 0; i < scope->count; i++) {
        if (scope->cases[i].bits == bits) {
            cc_error(cc, "duplicate switch case value");
            return 0;
        }
    }
    if (scope->count == scope->capacity) {
        /* Each case emits more than eight dispatch bytes. */
        if (scope->capacity >= CC_MAX_CODE / 8u) {
            cc_error(cc, "switch dispatch exceeds code capacity");
            return 0;
        }
        uint32_t capacity = scope->capacity ? scope->capacity * 2u : 8u;
        cc_switch_case_t *cases = NULL;
        if (cc->allocate_scratch && cc->release_scratch)
            cases = cc->allocate_scratch(capacity * sizeof(*cases));
        if (!cases) {
            cc_error(cc, "out of memory for switch cases");
            return 0;
        }
        if (scope->cases) {
            memcpy(cases, scope->cases, scope->count * sizeof(*cases));
            cc->release_scratch(scope->cases);
        }
        scope->cases = cases;
        scope->capacity = capacity;
    }
    cc_switch_case_t entry = {bits, cc->code_pos};
    scope->cases[scope->count++] = entry;
    return 1;
}

static void cc_emit_switch_dispatch(cc_state_t *cc, const cc_switch_scope_t *scope) {
    int wide = cc_is_wide_integer_type(scope->type);
    for (uint32_t i = 0; i < scope->count; i++) {
        const cc_switch_case_t *entry = &scope->cases[i];
        cc_emit8(cc, 0x3D); /* cmp eax, low */
        cc_emit32(cc, (uint32_t)entry->bits);
        uint32_t next_case = 0;
        if (wide) {
            next_case = cc_emit_jcc_placeholder(cc, 0x85); /* jne */
            cc_emit8(cc, 0x81);                            /* cmp edx, high */
            cc_emit8(cc, 0xFA);
            cc_emit32(cc, (uint32_t)(entry->bits >> 32));
        }
        uint32_t match = cc_emit_jcc_placeholder(cc, 0x84); /* je */
        cc_patch_code32(cc, match, entry->target - (match + 4u));
        if (next_case)
            cc_patch_jump(cc, next_case);
    }
    if (scope->default_target != 0) {
        uint32_t fallback = cc_emit_jmp_placeholder(cc);
        cc_patch_code32(cc, fallback, scope->default_target - (fallback + 4u));
    }
}

static void cc_parse_switch(cc_state_t *cc) {
    cc_expect(cc, CC_TOK_LPAREN);
    cc_parse_expression(cc, 1);
    cc_expect(cc, CC_TOK_RPAREN);
    if (cc->error)
        return;
    cc_type_t type = cc->expr.type;
    if (!cc_is_integer_scalar_type(type) && !cc_is_wide_integer_type(type)) {
        cc_error(cc, "switch selector requires an integer");
        return;
    }
    if (cc_is_wide_integer_type(type))
        cc_emit_wide_return(cc); /* place the selector in EDX:EAX */
    else if (type != TYPE_UINT)
        type = TYPE_INT;

    int old_depth = cc->control_depth;
    if (!cc_begin_control(cc, CC_CONTROL_SWITCH, 0))
        return;
    cc_switch_scope_t scope = {cc->switch_scope, NULL, 0, 0, 0, type};
    /* The entry jump carries the selector to dispatch. The body uses no
     * selector slot, and fallthrough can go directly to the next label. */
    uint32_t dispatch = cc_emit_jmp_placeholder(cc);
    cc->switch_scope = &scope;
    cc_parse_statement(cc);
    cc->switch_scope = scope.parent;
    if (!cc->error) {
        uint32_t leave = cc_emit_jmp_placeholder(cc);
        cc_patch_jump(cc, dispatch);
        cc_emit_switch_dispatch(cc, &scope);
        cc_patch_jump(cc, leave);
    }
    if (scope.cases)
        cc->release_scratch(scope.cases);
    cc_finish_control(cc, old_depth);
}

static void cc_parse_simple_statement(cc_state_t *cc);

void cc_parse_statement(cc_state_t *cc) {
    cc_token_type_t type;

    if (cc->error)
        return;
    if (cc->statement_depth >= CC_MAX_STATEMENT_DEPTH) {
        cc_error(cc, "statement nesting too deep");
        return;
    }

    cc->statement_depth++;
    type = cc_statement_token_type(cc);
    while (type == CC_TOK_CASE || type == CC_TOK_DEFAULT) {
        if (!cc_register_switch_label(cc, type)) {
            cc->statement_depth--;
            return;
        }
        type = cc_statement_token_type(cc);
        if (type == CC_TOK_RBRACE) {
            cc->statement_depth--;
            return;
        }
    }
    switch (type) {
        case CC_TOK_IF:
            cc_consume_statement_keyword(cc);
            cc_parse_if(cc);
            break;
        case CC_TOK_WHILE:
            cc_consume_statement_keyword(cc);
            cc_parse_while(cc);
            break;
        case CC_TOK_FOR:
            cc_consume_statement_keyword(cc);
            cc_parse_for(cc);
            break;
        case CC_TOK_DO:
            cc_consume_statement_keyword(cc);
            cc_parse_do(cc);
            break;
        case CC_TOK_SWITCH:
            cc_consume_statement_keyword(cc);
            cc_parse_switch(cc);
            break;
        case CC_TOK_LBRACE:
            cc_consume_statement_keyword(cc);
            cc_parse_block(cc);
            break;
        default:
            cc_parse_simple_statement(cc);
            break;
    }
    cc->statement_depth--;
}

static void cc_parse_simple_statement(cc_state_t *cc) {
    if (cc->error)
        return;

    cc_token_t tok = cc_lex_peek(cc);

    if (tok.type == CC_TOK_STATIC) {
        cc_advance(cc); /* drop storage class in function scope */
        cc_token_t next_tok = cc_lex_peek(cc);
        if (!cc_is_type_or_typedef(cc, next_tok)) {
            cc_error(cc, "expected type after static");
            return;
        }
        cc_type_t type = cc_parse_type(cc);
        if (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
            cc_named_function_pointer_declarator_t declarator;
            if (!cc_parse_named_function_pointer_declarator(
                    cc, type, cc->declarator.struct_index, cc->declarator.array_count,
                    cc->declarator.const_qualifiers, &declarator))
                return;
            (void)cc_parse_data_backed_raw_function_pointer_declaration(cc, &declarator, 1);
            return;
        }
        cc_parse_static_local_declaration(cc, type);
        return;
    }

    /* Variable declaration (including typedef aliases) */
    if (cc_is_type_or_typedef(cc, tok)) {
        cc_type_t type = cc_parse_type(cc);
        int function_pointer_return_struct_index = cc->declarator.struct_index;
        int function_pointer_return_array_count = cc->declarator.array_count;
        cc_skip_attributes(cc);

        /* Check for function pointer: type (*name)(params) */
        if (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
            cc_named_function_pointer_declarator_t declarator;
            int32_t local_slot;
            cc_symbol_t *sym;
            if (!cc_parse_named_function_pointer_declarator(
                    cc, type, function_pointer_return_struct_index,
                    function_pointer_return_array_count, cc->declarator.const_qualifiers,
                    &declarator))
                return;
            if (declarator.array_count != 0) {
                (void)cc_parse_automatic_raw_function_pointer_array_declaration(cc, &declarator);
                return;
            }
            if (!cc_reserve_local_frame(cc, 4, 4, &local_slot))
                return;
            sym = cc_sym_add(cc, declarator.name.text, SYM_LOCAL, TYPE_FUNC_PTR);
            if (sym) {
                sym->offset = local_slot;
                cc_apply_named_function_pointer_declarator(sym, &declarator);
            }
            if (!cc_parse_function_pointer_local_initializer(cc, sym, local_slot))
                return;
            cc_expect(cc, CC_TOK_SEMICOLON);
            return;
        }

        cc_parse_declaration(cc, type);
        return;
    }

    switch (tok.type) {
        case CC_TOK_RETURN:
            cc_advance(cc);
            cc_parse_return(cc);
            break;

        case CC_TOK_BREAK:
            cc_advance(cc);
            if (cc->control_depth <= 0) {
                cc_error(cc, "break outside loop or switch");
            } else {
                int idx = cc->control_depth - 1;
                uint32_t patch = cc_emit_jmp_placeholder(cc);
                if (cc->break_counts[idx] < CC_MAX_BREAKS_PER_CONTROL) {
                    cc->break_patches[idx][cc->break_counts[idx]] = patch;
                    cc->break_counts[idx]++;
                } else {
                    cc_error(cc, "too many break statements in control construct");
                }
            }
            cc_expect(cc, CC_TOK_SEMICOLON);
            break;

        case CC_TOK_CONTINUE:
            cc_advance(cc);
            {
                int idx = cc->control_depth - 1;
                while (idx >= 0 && cc->control_kinds[idx] != CC_CONTROL_LOOP)
                    idx--;
                if (idx < 0) {
                    cc_error(cc, "continue outside loop");
                } else {
                    uint32_t target = cc->continue_targets[idx];
                    cc_emit8(cc, 0xE9);
                    int32_t rel = (int32_t)(target - (cc->code_pos + 4));
                    cc_emit32(cc, (uint32_t)rel);
                }
            }
            cc_expect(cc, CC_TOK_SEMICOLON);
            break;

        case CC_TOK_GOTO: {
            cc_advance(cc);
            cc_token_t label_tok = cc_next(cc);
            if (label_tok.type != CC_TOK_IDENT) {
                cc_error(cc, "expected label after goto");
                break;
            }
            cc_record_goto(cc, label_tok.text, cc_emit_jmp_placeholder(cc));
            cc_expect(cc, CC_TOK_SEMICOLON);
            break;
        }

        case CC_TOK_DEL: {
            cc_advance(cc); /* consume del */
            cc_token_t id = cc_next(cc);
            if (id.type != CC_TOK_IDENT) {
                cc_error(cc, "del expects a pointer variable");
                break;
            }

            cc_symbol_t *sym = cc_sym_find(cc, id.text);
            if (!sym) {
                cc_error(cc, "undefined variable");
                break;
            }

            if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
                cc_emit_load_local(cc, sym->offset);
            } else if (sym->kind == SYM_GLOBAL) {
                cc_emit8(cc, 0xA1);
                cc_emit32(cc, sym->address);
            } else {
                cc_error(cc, "del expects a variable");
                break;
            }

            cc_emit_push_eax(cc);
            {
                cc_symbol_t *kfree_sym = cc_sym_find(cc, "kfree");
                if (!kfree_sym || kfree_sym->kind != SYM_KERNEL) {
                    cc_error(cc, "kfree binding missing");
                    break;
                }
                cc_emit_call_abs(cc, kfree_sym->address);
            }
            cc_emit_add_esp(cc, 4);

            cc_emit_mov_eax_imm(cc, 0);
            if (sym->kind == SYM_LOCAL || sym->kind == SYM_PARAM) {
                cc_emit_store_local(cc, sym->offset);
            } else if (sym->kind == SYM_GLOBAL) {
                cc_emit8(cc, 0xA3);
                cc_emit32(cc, sym->address);
            }

            cc_expect(cc, CC_TOK_SEMICOLON);
            break;
        }

        case CC_TOK_ASM:
            cc_advance(cc);
            cc_parse_asm_block(cc);
            break;

        case CC_TOK_SEMICOLON:
            cc_advance(cc); /* empty statement */
            break;

        case CC_TOK_STAR: {
            /* Dereference assignment: *ptr = val; */
            cc_advance(cc);
            cc_parse_deref_assignment(cc);
            cc_expect(cc, CC_TOK_SEMICOLON);
            break;
        }

        case CC_TOK_IDENT: {
            cc_token_t id = cc_next(cc);
            cc_token_t next = cc_lex_peek(cc);

            /* Local label: name: */
            if (next.type == CC_TOK_COLON) {
                cc_advance(cc);
                cc_define_label(cc, id.text);
            }
            /* Assignment */
            else if (cc_is_assignment_op(next.type)) {
                cc_parse_assignment(cc, id.text);
                cc_expect(cc, CC_TOK_SEMICOLON);
            }
            /* Struct member assignment: var.field = expr or var->field = expr */
            else if (next.type == CC_TOK_DOT || next.type == CC_TOK_ARROW) {
                cc_symbol_t *sym = cc_sym_find(cc, id.text);
                if (!sym) {
                    cc_error(cc, "undefined variable");
                    break;
                }
                if (cc_is_simd_value_type(sym->type)) {
                    cc_lexer_checkpoint_t checkpoint;
                    cc_checkpoint_lexer(cc, &checkpoint);
                    cc_advance(cc); /* consume '.' */
                    cc_token_t lane = cc_next(cc);
                    cc_token_type_t lane_op = cc_lex_peek_type(cc);
                    cc_restore_lexer(cc, &checkpoint);
                    if (lane.type == CC_TOK_IDENT &&
                        (lane_op == CC_TOK_PLUSPLUS || lane_op == CC_TOK_MINUSMINUS)) {
                        cc_error(cc, "SIMD lane increment or decrement is not supported");
                        break;
                    }
                }

                /* Method-call statement sugar: obj.Method(args); / ptr->Method(args); */
                {
                    cc_lexer_checkpoint_t saved_lexer;
                    cc_checkpoint_lexer(cc, &saved_lexer);

                    cc_token_t dot_or_arrow_tok = cc_next(cc);
                    cc_token_t member_tok = cc_next(cc);
                    int is_method_stmt =
                        ((dot_or_arrow_tok.type == CC_TOK_DOT ||
                          dot_or_arrow_tok.type == CC_TOK_ARROW) &&
                         member_tok.type == CC_TOK_IDENT && cc_lex_peek_type(cc) == CC_TOK_LPAREN &&
                         sym->struct_index >= 0 && sym->struct_index < cc->struct_count &&
                         (sym->type == TYPE_STRUCT || sym->type == TYPE_STRUCT_PTR) &&
                         !cc_find_field(cc, sym->struct_index, member_tok.text));

                    cc_restore_lexer(cc, &saved_lexer);

                    if (is_method_stmt) {
                        char method_sym_name[CC_MAX_IDENT];
                        cc_make_method_symbol(method_sym_name, cc->structs[sym->struct_index].name,
                                              member_tok.text);
                        cc_symbol_t *method_sym = cc_sym_find(cc, method_sym_name);

                        /* Load object/self pointer into eax. */
                        if (sym->kind == SYM_GLOBAL) {
                            if (sym->type == TYPE_STRUCT)
                                cc_emit_mov_eax_imm(cc, sym->address);
                            else {
                                cc_emit8(cc, 0xA1);
                                cc_emit32(cc, sym->address);
                            }
                        } else if (sym->type == TYPE_STRUCT) {
                            cc_emit_lea_local(cc, sym->offset);
                        } else {
                            cc_emit_load_local(cc, sym->offset);
                        }

                        cc_advance(cc); /* consume . or -> */
                        cc_advance(cc); /* consume method name */
                        cc_expect(cc, CC_TOK_LPAREN);

                        {
                            int argc = 0;
                            /* Track each stack width for layout and cleanup. */
                            int arg_sizes[CC_MAX_PARAMS];
                            int total_arg_bytes = 0;

                            cc->expr.type = TYPE_STRUCT_PTR;
                            if (!cc_emit_call_argument_push(cc, method_sym, argc, &arg_sizes[argc]))
                                return;
                            total_arg_bytes += arg_sizes[argc];
                            argc++;

                            if (cc_lex_peek_type(cc) != CC_TOK_RPAREN) {
                                cc_parse_expression(cc, 1);
                                if (argc < CC_MAX_PARAMS) {
                                    if (!cc_emit_call_argument_push(cc, method_sym, argc,
                                                                    &arg_sizes[argc]))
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
                                    if (!cc_emit_call_argument_push(cc, method_sym, argc,
                                                                    &arg_sizes[argc]))
                                        return;
                                    total_arg_bytes += arg_sizes[argc];
                                    argc++;
                                }
                            }
                            cc_expect(cc, CC_TOK_RPAREN);

                            if (!cc_emit_cdecl_argument_layout(cc, arg_sizes, argc))
                                return;

                            {
                                cc_symbol_t *msym = method_sym;
                                if (msym) {
                                    if (msym->kind == SYM_FUNC && msym->is_defined) {
                                        cc_emit_call_abs(cc,
                                                         cc->code_base + (uint32_t)msym->offset);
                                    } else if (msym->kind == SYM_KERNEL) {
                                        cc_emit_call_abs(cc, msym->address);
                                    } else if (msym->kind == SYM_FUNC) {
                                        cc_emit_forward_call(cc, method_sym_name);
                                    } else {
                                        cc_error(cc, "not a method");
                                        break;
                                    }
                                } else {
                                    cc_symbol_t *fsym =
                                        cc_sym_add(cc, method_sym_name, SYM_FUNC, TYPE_INT);
                                    if (fsym) {
                                        fsym->param_count = argc;
                                        fsym->is_defined = 0;
                                    }
                                    cc_emit_forward_call(cc, method_sym_name);
                                }
                            }

                            if (total_arg_bytes > 0)
                                cc_emit_add_esp(cc, (int32_t)total_arg_bytes);
                        }

                        if (!cc->error && cc_match(cc, CC_TOK_LBRACK)) {
                            cc->expr.type = method_sym ? method_sym->type : TYPE_INT;
                            cc->expr.const_qualifiers =
                                method_sym ? method_sym->return_const_qualifiers : 0;
                            cc_parse_call_result_subscript_mutation(cc);
                        }
                        cc_expect(cc, CC_TOK_SEMICOLON);
                        break;
                    }
                }

                /* Load base address: LEA for local struct, load imm for global */
                if (sym->kind == SYM_GLOBAL) {
                    if (sym->type == TYPE_STRUCT) {
                        cc_emit_mov_eax_imm(cc, sym->address);
                    } else {
                        /* Pointer: load value */
                        cc_emit8(cc, 0xA1);
                        cc_emit32(cc, sym->address);
                    }
                } else if (sym->type == TYPE_STRUCT) {
                    cc_emit_lea_local(cc, sym->offset);
                } else {
                    cc_emit_load_local(cc, sym->offset);
                }
                int si = sym->struct_index;
                /* Traverse member and indexed-record chains once, retaining the final
                 * slot address for the assignment below. */
                cc_type_t ftype = TYPE_INT;
                int function_pointer_signature_handle = -1;
                uint32_t destination_qualifiers =
                    sym->const_qualifiers >> (sym->type == TYPE_STRUCT_PTR);
                if (!cc_parse_member_lvalue_chain(cc, si, &ftype,
                                                  &function_pointer_signature_handle,
                                                  &destination_qualifiers))
                    break;

                /* Expect assignment operator */
                cc_token_t assign_op = cc_lex_peek(cc);
                if (assign_op.type == CC_TOK_LPAREN && ftype == TYPE_FUNC_PTR &&
                    function_pointer_signature_handle >= 0) {
                    cc_emit_deref_dword(cc);
                    cc->expr.type = TYPE_FUNC_PTR;
                    cc_set_expr_function_signature_handle(cc, function_pointer_signature_handle);
                    if (!cc_emit_retained_postfix_call(cc, function_pointer_signature_handle))
                        break;
                    if (cc_match(cc, CC_TOK_LBRACK))
                        cc_parse_call_result_subscript_mutation(cc);
                    cc_expect(cc, CC_TOK_SEMICOLON);
                    break;
                }
                if (assign_op.type == CC_TOK_PLUSPLUS || assign_op.type == CC_TOK_MINUSMINUS) {
                    int decrement = cc_advance(cc) == CC_TOK_MINUSMINUS;
                    if (ftype != TYPE_FLOAT && ftype != TYPE_DOUBLE &&
                        !cc_is_integer_scalar_type(ftype) && !cc_is_wide_integer_type(ftype)) {
                        cc_error(cc, "indirect increment or decrement is not supported");
                        break;
                    }
                    cc->expr.const_qualifiers = destination_qualifiers;
                    if (!cc_emit_indirect_scalar_load(cc, ftype))
                        break;
                    cc->expr.indirect_lvalue = 1;
                    if (!cc_emit_indirect_update(cc, ftype, decrement, 0))
                        break;
                    cc_expect(cc, CC_TOK_SEMICOLON);
                    break;
                }
                if (!cc_is_assignment_op(assign_op.type)) {
                    if (ftype != TYPE_STRUCT)
                        (void)cc_emit_indirect_scalar_load(cc, ftype);
                    cc_expect(cc, CC_TOK_SEMICOLON);
                    break;
                }
                cc_advance(cc);       /* consume assignment op */
                cc_emit_push_eax(cc); /* save field address */
                cc->expr.const_qualifiers = destination_qualifiers;
                (void)cc_finish_indirect_assignment(
                    cc, ftype, assign_op.type,
                    "bitwise or shift compound assignment requires an integer lvalue",
                    function_pointer_signature_handle);
                cc_expect(cc, CC_TOK_SEMICOLON);
            }
            /* Array subscript assignment */
            else if (next.type == CC_TOK_LBRACK) {
                cc_advance(cc); /* consume '[' */
                cc_parse_subscript_assignment(cc, id.text);
                cc_expect(cc, CC_TOK_SEMICOLON);
            }
            /* Post-increment */
            else if (next.type == CC_TOK_PLUSPLUS) {
                cc_advance(cc);
                cc_symbol_t *sym = cc_sym_find(cc, id.text);
                cc_emit_variable_update(cc, sym, 0, 0);
                cc_expect(cc, CC_TOK_SEMICOLON);
            }
            /* Post-decrement */
            else if (next.type == CC_TOK_MINUSMINUS) {
                cc_advance(cc);
                cc_symbol_t *sym = cc_sym_find(cc, id.text);
                cc_emit_variable_update(cc, sym, 1, 0);
                cc_expect(cc, CC_TOK_SEMICOLON);
            }
            /* Expression statement (function call, etc.) */
            else {
                /* We already consumed the identifier, so set it back as
                 * current and parse as expression*/
                cc_parse_ident_expr(cc);
                if (next.type == CC_TOK_LPAREN && !cc->error && cc_match(cc, CC_TOK_LBRACK))
                    cc_parse_call_result_subscript_mutation(cc);
                cc_expect(cc, CC_TOK_SEMICOLON);
            }
            break;
        }

        default:
            cc_parse_expression(cc, 1);
            cc_expect(cc, CC_TOK_SEMICOLON);
            break;
    }
}

static void cc_parse_block(cc_state_t *cc) {
    int saved_scope = cc->sym_count;
    int saved_offset = cc->local_offset;

    while (!cc->error && cc_statement_token_type(cc) != CC_TOK_RBRACE &&
           cc_statement_token_type(cc) != CC_TOK_EOF) {
        cc_parse_statement(cc);
    }

    cc_expect(cc, CC_TOK_RBRACE);

    /* Restore scope (pop local variables) */
    cc->sym_count = saved_scope;
    cc->local_offset = saved_offset;
}
