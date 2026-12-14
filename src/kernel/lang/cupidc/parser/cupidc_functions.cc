/**
 * @file cupidc_functions.cc
 * @brief Scan function headers and compile function and method bodies.
 *
 * The first pass records names for forward calls. Parsing a definition binds
 * its parameters and measures the stack frame.
 */

#include "cupidc_callbacks.h"
#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "cupidc_types.h"
#include "cupidc_values.h"
#include "string.h"

static int cc_is_prescan_type_token(cc_token_type_t t) {
    return t == CC_TOK_INT || t == CC_TOK_CHAR || t == CC_TOK_VOID || t == CC_TOK_U0 ||
           t == CC_TOK_U8 || t == CC_TOK_U16 || t == CC_TOK_U32 || t == CC_TOK_U64 ||
           t == CC_TOK_I8 || t == CC_TOK_I16 || t == CC_TOK_I32 || t == CC_TOK_I64 ||
           t == CC_TOK_FLOAT || t == CC_TOK_DOUBLE || t == CC_TOK_FLOAT4 || t == CC_TOK_DOUBLE2 ||
           t == CC_TOK_BOOL || t == CC_TOK_STRUCT || t == CC_TOK_LONG || t == CC_TOK_SHORT ||
           t == CC_TOK_SIGNED || t == CC_TOK_UNSIGNED;
}

static void cc_prescan_add_function(cc_state_t *cc, const char *name) {
    cc_symbol_t *sym = cc_sym_find(cc, name);
    if (sym && !cc_snapshot_program_symbol(cc, sym))
        return;
    if (!sym) {
        sym = cc_sym_add(cc, name, SYM_FUNC, TYPE_INT);
    }
    if (sym && sym->kind != SYM_KERNEL) {
        sym->kind = SYM_FUNC;
        if (!sym->is_defined) {
            sym->offset = 0;
            sym->address = 0;
            if (!sym->has_param_types && !sym->function_signature_is_provisional)
                sym->param_count = 0;
        }
    }
}

void cc_prescan_functions(cc_state_t *cc) {
    cc_lexer_checkpoint_t saved_lexer;
    cc_checkpoint_lexer(cc, &saved_lexer);

    cc_lex_init(cc, cc->source);

    int brace_depth = 0;

    while (!cc->error) {
        cc_token_type_t type = cc_lex_advance(cc);
        if (type == CC_TOK_EOF || type == CC_TOK_ERROR)
            break;

        if (type == CC_TOK_LBRACE) {
            brace_depth++;
            continue;
        }
        if (type == CC_TOK_RBRACE) {
            if (brace_depth > 0)
                brace_depth--;
            continue;
        }
        if (brace_depth != 0)
            continue;

        while (type == CC_TOK_CONST || type == CC_TOK_UNSIGNED || type == CC_TOK_SIGNED ||
               type == CC_TOK_LONG || type == CC_TOK_SHORT || type == CC_TOK_VOLATILE ||
               type == CC_TOK_EXTERN || type == CC_TOK_INLINE || type == CC_TOK_REGISTER ||
               type == CC_TOK_RESTRICT) {
            type = cc_lex_advance(cc);
        }

        if (!cc_is_prescan_type_token(type))
            continue;

        if (type == CC_TOK_STRUCT && cc_lex_advance(cc) != CC_TOK_IDENT)
            continue;

        do {
            type = cc_lex_advance(cc);
        } while (type == CC_TOK_STAR);

        if (type != CC_TOK_IDENT || cc_lex_peek_type(cc) != CC_TOK_LPAREN)
            continue;
        cc_prescan_add_function(cc, cc->cur.text);
        cc_lex_advance(cc);

        int paren_depth = 1;
        while (paren_depth > 0) {
            type = cc_lex_advance(cc);
            if (type == CC_TOK_EOF || type == CC_TOK_ERROR)
                break;
            if (type == CC_TOK_LPAREN)
                paren_depth++;
            else if (type == CC_TOK_RPAREN)
                paren_depth--;
        }
    }

    cc_restore_lexer(cc, &saved_lexer);
}

/* Function Parsing */

void cc_parse_function(cc_state_t *cc) {
    uint32_t function_code_checkpoint = cc->code_pos;
    uint32_t function_data_checkpoint = cc->data_pos;
    int function_patch_checkpoint = cc->patch_count;
    cc_type_t ret_type = cc_parse_type(cc);
    cc_type_t saved_return_type = cc->current_return_type;
    uint32_t saved_return_const_qualifiers = cc->current_return_const_qualifiers;
    uint32_t return_const_qualifiers =
        cc_pointer_result_qualifiers(ret_type, cc->declarator.const_qualifiers);
    int ret_struct_index = cc->declarator.struct_index;
    int ret_array_count = cc->declarator.array_count;
    int symbol_count_before_registration;
    int saved_scope;
    uint32_t saved_entry_offset = cc->entry_offset;
    int saved_has_entry = cc->has_entry;
    int saved_label_count = cc->label_count;
    int saved_control_depth = cc->control_depth;
    int saved_statement_depth = cc->statement_depth;
    int had_prior_symbol = 0;
    int had_prior_signature = 0;
    int prior_signature_was_provisional = 0;
    int function_signature_transaction_active = 0;
    cc_symbol_t prior_function_symbol;
    if (ret_type == TYPE_STRUCT && ret_array_count == 0) {
        cc_error(cc, "struct return unsupported; use pointer-out parameter");
        return;
    }
    cc_skip_attributes(cc);

    cc_token_t name_tok = cc_next(cc);
    if (name_tok.type != CC_TOK_IDENT) {
        cc_error(cc, "expected function name");
        return;
    }

    /* Register function symbol */
    symbol_count_before_registration = cc->sym_count;
    cc_symbol_t *func_sym = cc_sym_find(cc, name_tok.text);
    if (func_sym && !cc_snapshot_program_symbol(cc, func_sym))
        return;
    if (func_sym) {
        prior_function_symbol = *func_sym;
        had_prior_symbol = 1;
    }
    if (!func_sym) {
        func_sym = cc_sym_add(cc, name_tok.text, SYM_FUNC, ret_type);
    }
    if (func_sym && func_sym->kind == SYM_FUNC &&
        (func_sym->function_signature_is_provisional || func_sym->has_param_types)) {
        had_prior_signature = 1;
        prior_signature_was_provisional = func_sym->function_signature_is_provisional;
    }
    if (func_sym) {
        func_sym->kind = SYM_FUNC;
        func_sym->type = ret_type;
        func_sym->struct_index = ret_struct_index;
        func_sym->return_const_qualifiers = return_const_qualifiers;
        func_sym->offset = (int32_t)cc->code_pos;
        func_sym->is_defined = 1;
        func_sym->has_param_types = 1;
        func_sym->function_signature_is_provisional = 0;
        func_sym->is_variadic = 0;
        memset(func_sym->param_types, 0, sizeof(func_sym->param_types));
        memset(func_sym->param_struct_indices, -1, sizeof(func_sym->param_struct_indices));
    }

    /* Is this main()? */
    if (strcmp(name_tok.text, "main") == 0) {
        cc->entry_offset = cc->code_pos;
        cc->has_entry = 1;
    }

    /* Save scope state */
    saved_scope = cc->sym_count;
    cc_expect(cc, CC_TOK_LPAREN);
    if (cc->error)
        goto function_failure;

    cc->local_offset = 0;
    cc->max_local_offset = 0;
    cc->param_count = 0;

    /* Parse parameters */
    if (cc_lex_peek_type(cc) != CC_TOK_RPAREN) {
        int param_offset = 8; /* first param at [ebp+8] */

        if (cc_lex_peek_type(cc) == CC_TOK_ELLIPSIS) {
            cc_advance(cc); /* variadic-only parameter list */
            if (func_sym)
                func_sym->is_variadic = 1;
        } else {
            cc_type_t ptype = cc_parse_type(cc);
            int psi = cc->declarator.struct_index;
            int ptype_array_count = cc->declarator.array_count;
            uint32_t ptype_const_qualifiers = cc->declarator.const_qualifiers;
            int ptype_typedef_index = cc->declarator.typedef_index;

            /* Special-case: foo(void) */
            if (!(ptype == TYPE_VOID && cc_lex_peek_type(cc) == CC_TOK_RPAREN)) {
                cc_named_parameter_declarator_t parameter;
                if (!cc_parse_named_free_function_parameter(cc, ptype, psi, ptype_array_count,
                                                            ptype_const_qualifiers,
                                                            ptype_typedef_index, &parameter))
                    goto function_failure;
                /* `T name[N]` decays to a pointer per C99 section 6.7.5.3p7. Consume
                 * the dimension (its value is irrelevant - we only track the
                 * pointer type).*/
                ptype = parameter.type;
                psi = parameter.struct_index;
                ptype_const_qualifiers = parameter.const_qualifiers;
                ptype_typedef_index = parameter.function_pointer_signature_handle;
                if (cc->param_count >= CC_MAX_PARAMS) {
                    cc_error(cc, "too many parameters");
                    goto function_failure;
                }
                if (func_sym)
                    func_sym->param_types[cc->param_count] = (uint8_t)ptype;
                if (func_sym && ptype == TYPE_STRUCT_PTR)
                    func_sym->param_struct_indices[cc->param_count] = (int8_t)psi;
                if (func_sym && ptype == TYPE_FUNC_PTR && ptype_typedef_index >= 0)
                    func_sym->param_struct_indices[cc->param_count] = (int8_t)ptype_typedef_index;
                {
                    int slot_size = cc_bind_cdecl_parameter(cc, parameter.name.text, ptype, psi,
                                                            ptype_const_qualifiers,
                                                            ptype_typedef_index, param_offset);
                    if (slot_size == 0)
                        goto function_failure;
                    param_offset += slot_size;
                }
                cc->param_count++;
            }

            while (cc_match(cc, CC_TOK_COMMA)) {
                if (cc_lex_peek_type(cc) == CC_TOK_ELLIPSIS) {
                    cc_advance(cc); /* consume ... and finish param list */
                    if (func_sym)
                        func_sym->is_variadic = 1;
                    break;
                }
                ptype = cc_parse_type(cc);
                psi = cc->declarator.struct_index;
                ptype_array_count = cc->declarator.array_count;
                ptype_const_qualifiers = cc->declarator.const_qualifiers;
                ptype_typedef_index = cc->declarator.typedef_index;
                cc_named_parameter_declarator_t parameter;
                if (!cc_parse_named_free_function_parameter(cc, ptype, psi, ptype_array_count,
                                                            ptype_const_qualifiers,
                                                            ptype_typedef_index, &parameter))
                    goto function_failure;
                ptype = parameter.type;
                psi = parameter.struct_index;
                ptype_const_qualifiers = parameter.const_qualifiers;
                ptype_typedef_index = parameter.function_pointer_signature_handle;
                if (cc->param_count >= CC_MAX_PARAMS) {
                    cc_error(cc, "too many parameters");
                    goto function_failure;
                }
                if (func_sym)
                    func_sym->param_types[cc->param_count] = (uint8_t)ptype;
                if (func_sym && ptype == TYPE_STRUCT_PTR)
                    func_sym->param_struct_indices[cc->param_count] = (int8_t)psi;
                if (func_sym && ptype == TYPE_FUNC_PTR && ptype_typedef_index >= 0)
                    func_sym->param_struct_indices[cc->param_count] = (int8_t)ptype_typedef_index;
                {
                    int slot_size = cc_bind_cdecl_parameter(cc, parameter.name.text, ptype, psi,
                                                            ptype_const_qualifiers,
                                                            ptype_typedef_index, param_offset);
                    if (slot_size == 0)
                        goto function_failure;
                    param_offset += slot_size;
                }
                cc->param_count++;
            }
        }
    }

    cc_expect(cc, CC_TOK_RPAREN);
    if (cc->error)
        goto function_failure;

    if (func_sym) {
        func_sym->param_count = cc->param_count;
    }

    if (had_prior_signature) {
        int signature_matches =
            prior_function_symbol.type == ret_type &&
            prior_function_symbol.return_const_qualifiers == return_const_qualifiers &&
            (ret_type != TYPE_STRUCT_PTR || prior_function_symbol.struct_index == ret_struct_index);
        if (signature_matches && prior_function_symbol.has_param_types) {
            signature_matches = func_sym && func_sym->has_param_types &&
                                prior_function_symbol.param_count == func_sym->param_count &&
                                prior_function_symbol.is_variadic == func_sym->is_variadic;
            for (int parameter_index = 0;
                 signature_matches && parameter_index < prior_function_symbol.param_count;
                 parameter_index++) {
                signature_matches =
                    prior_function_symbol.param_types[parameter_index] ==
                        func_sym->param_types[parameter_index] &&
                    (prior_function_symbol.param_types[parameter_index] != TYPE_STRUCT_PTR ||
                     prior_function_symbol.param_struct_indices[parameter_index] ==
                         func_sym->param_struct_indices[parameter_index]) &&
                    (prior_function_symbol.param_types[parameter_index] != TYPE_FUNC_PTR ||
                     (prior_signature_was_provisional
                          ? cc_function_pointer_signature_handles_match(
                                cc, prior_function_symbol.param_struct_indices[parameter_index],
                                func_sym->param_struct_indices[parameter_index])
                          : cc_function_pointer_signature_handles_equal(
                                cc, prior_function_symbol.param_struct_indices[parameter_index],
                                func_sym->param_struct_indices[parameter_index])));
            }
        }
        if (!signature_matches) {
            cc_error(cc,
                     prior_signature_was_provisional
                         ? "function definition does not match prior function-pointer initializer"
                         : "function declaration does not match prior declaration");
            goto function_failure;
        }
    }

    /* Forward function declaration: `T name(params);` with no body. The
     * symbol is registered with is_defined=0 so a later definition fills
     * in the offset, and use sites compile via the forward-reference
     * patch table (cc->patches). The cupidc prescan already discovers
     * top-level functions, but explicit forward decls let authors write
     * mutually-recursive helpers and split sigs from bodies.*/
    if (cc_lex_peek_type(cc) == CC_TOK_SEMICOLON) {
        cc_advance(cc);
        if (func_sym) {
            if (had_prior_symbol &&
                (prior_function_symbol.kind == SYM_KERNEL || prior_function_symbol.is_defined ||
                 (prior_function_symbol.has_param_types &&
                  !prior_function_symbol.function_signature_is_provisional))) {
                *func_sym = prior_function_symbol;
            } else {
                func_sym->is_defined = 0;
                func_sym->offset = 0;
            }
        }
        cc->sym_count = saved_scope;
        if (ret_array_count > 0) {
            cc_error(cc, "function return type cannot be an array");
            goto function_failure;
        }
        return;
    }

    if (had_prior_symbol && prior_function_symbol.is_defined) {
        cc_error(cc, "redefinition of function");
        goto function_failure;
    }

    if (!cc_begin_function_signature_transaction(cc))
        goto function_failure;
    function_signature_transaction_active = 1;

    cc_labels_reset(cc);
    cc->current_return_type = ret_type;
    cc->current_return_const_qualifiers = return_const_qualifiers;

    /* Emit function prologue */
    cc_emit_prologue(cc);

    /* Reserve space for locals (we'll patch this after parsing the body) */
    uint32_t sub_esp_pos = cc->code_pos;
    cc_emit_sub_esp(cc, 256); /* placeholder - generous allocation */

    /* Parse body */
    cc_expect(cc, CC_TOK_LBRACE);
    if (cc->error)
        goto function_failure;

    while (!cc->error && cc_lex_peek_type(cc) != CC_TOK_RBRACE &&
           cc_lex_peek_type(cc) != CC_TOK_EOF) {
        cc_parse_statement(cc);
    }
    cc_expect(cc, CC_TOK_RBRACE);
    if (cc->error)
        goto function_failure;
    cc_resolve_labels(cc);
    if (cc->error)
        goto function_failure;

    /* Patch the sub esp with actual local space used */
    int32_t locals_size = -cc->max_local_offset;
    if (locals_size < 0)
        locals_size = 0;
    /* Round up to 16-byte alignment */
    locals_size = (locals_size + 15) & ~15;
    if (locals_size == 0)
        locals_size = 16; /* minimum */
    /* Patch: sub esp, imm32 at sub_esp_pos+2 */
    cc_patch_code32(cc, sub_esp_pos + 2, (uint32_t)locals_size);

    /* Emit default epilogue (in case no return statement) */
    cc_emit_mov_eax_imm(cc, 0);
    cc_emit_epilogue(cc);

    /* The registered function is already part of the saved scope. */
    cc->sym_count = saved_scope;
    cc->current_return_type = saved_return_type;
    cc->current_return_const_qualifiers = saved_return_const_qualifiers;
    if (ret_array_count > 0) {
        cc_error(cc, "function return type cannot be an array");
        goto function_failure;
    }
    cc_finish_function_signature_transaction(cc, 0);
    function_signature_transaction_active = 0;
    return;

function_failure:
    if (function_signature_transaction_active)
        cc_finish_function_signature_transaction(cc, 1);
    if (had_prior_symbol && func_sym)
        *func_sym = prior_function_symbol;
    cc->code_pos = function_code_checkpoint;
    cc->data_pos = function_data_checkpoint;
    cc->patch_count = function_patch_checkpoint;
    cc->sym_count = had_prior_symbol ? saved_scope : symbol_count_before_registration;
    cc->entry_offset = saved_entry_offset;
    cc->has_entry = saved_has_entry;
    cc->label_count = saved_label_count;
    cc->control_depth = saved_control_depth;
    cc->statement_depth = saved_statement_depth;
    cc->local_offset = 0;
    cc->max_local_offset = 0;
    cc->param_count = 0;
    cc->current_return_type = saved_return_type;
    cc->current_return_const_qualifiers = saved_return_const_qualifiers;
}

void cc_parse_class_method(cc_state_t *cc, int class_index, cc_type_t ret_type,
                           int ret_struct_index, uint32_t return_const_qualifiers,
                           const char *method_name) {
    uint32_t method_code_checkpoint = cc->code_pos;
    uint32_t method_data_checkpoint = cc->data_pos;
    int method_patch_checkpoint = cc->patch_count;
    int method_symbol_checkpoint = cc->sym_count;
    cc_type_t saved_return_type = cc->current_return_type;
    uint32_t saved_return_const_qualifiers = cc->current_return_const_qualifiers;
    return_const_qualifiers = cc_pointer_result_qualifiers(ret_type, return_const_qualifiers);
    int saved_local_offset = cc->local_offset;
    int saved_max_local_offset = cc->max_local_offset;
    int saved_param_count = cc->param_count;
    int saved_scope_start = cc->scope_start;
    int saved_label_count = cc->label_count;
    int saved_control_depth = cc->control_depth;
    int saved_statement_depth = cc->statement_depth;
    int had_prior_symbol = 0;
    int signature_transaction_active = 0;
    cc_symbol_t prior_function_symbol;
    char full_name[CC_MAX_IDENT];
    cc_make_method_symbol(full_name, cc->structs[class_index].name, method_name);

    cc_symbol_t *func_sym = cc_sym_find(cc, full_name);
    if (func_sym && !cc_snapshot_program_symbol(cc, func_sym))
        return;
    if (func_sym) {
        prior_function_symbol = *func_sym;
        had_prior_symbol = 1;
    }
    if (!func_sym) {
        func_sym = cc_sym_add(cc, full_name, SYM_FUNC, ret_type);
    }
    if (func_sym) {
        func_sym->kind = SYM_FUNC;
        func_sym->type = ret_type;
        func_sym->struct_index = ret_struct_index;
        func_sym->return_const_qualifiers = return_const_qualifiers;
        func_sym->offset = (int32_t)cc->code_pos;
        func_sym->is_defined = 1;
        func_sym->has_param_types = 1;
        func_sym->is_variadic = 0;
        memset(func_sym->param_types, 0, sizeof(func_sym->param_types));
        memset(func_sym->param_struct_indices, -1, sizeof(func_sym->param_struct_indices));
    }

    cc_expect(cc, CC_TOK_LPAREN);
    if (cc->error)
        goto method_failure;

    int saved_scope = cc->sym_count;
    cc->local_offset = 0;
    cc->max_local_offset = 0;
    cc->param_count = 0;

    /* Implicit self parameter at [ebp+8]. */
    {
        if (func_sym)
            func_sym->param_types[0] = (uint8_t)TYPE_STRUCT_PTR;
        if (func_sym)
            func_sym->param_struct_indices[0] = (int8_t)class_index;
        if (cc_bind_cdecl_parameter(cc, "self", TYPE_STRUCT_PTR, class_index, 0, -1, 8) == 0)
            goto method_failure;
        cc->param_count = 1;
    }

    if (cc_lex_peek_type(cc) != CC_TOK_RPAREN) {
        int param_offset = 12; /* after implicit self */

        if (cc_lex_peek_type(cc) == CC_TOK_ELLIPSIS) {
            cc_advance(cc);
            if (func_sym)
                func_sym->is_variadic = 1;
        } else {
            cc_type_t ptype = cc_parse_type(cc);
            int psi = cc->declarator.struct_index;
            int ptype_array_count = cc->declarator.array_count;
            uint32_t ptype_const_qualifiers = cc->declarator.const_qualifiers;
            int ptype_typedef_index = cc->declarator.typedef_index;

            if (!(ptype == TYPE_VOID && cc_lex_peek_type(cc) == CC_TOK_RPAREN)) {
                cc_token_t pname = cc_next(cc);
                if (pname.type != CC_TOK_IDENT) {
                    cc_error(cc, "expected parameter name");
                    goto method_failure;
                }
                ptype_const_qualifiers <<=
                    (ptype_array_count > 0 || cc_lex_peek_type(cc) == CC_TOK_LBRACK);
                ptype = cc_adjust_array_parameter_declarator(cc, ptype, ptype_array_count);
                if (cc->error)
                    goto method_failure;
                if (cc->param_count >= CC_MAX_PARAMS) {
                    cc_error(cc, "too many parameters");
                    goto method_failure;
                }
                if (func_sym)
                    func_sym->param_types[cc->param_count] = (uint8_t)ptype;
                if (func_sym && ptype == TYPE_STRUCT_PTR)
                    func_sym->param_struct_indices[cc->param_count] = (int8_t)psi;
                if (func_sym && ptype == TYPE_FUNC_PTR && ptype_typedef_index >= 0 &&
                    ptype_typedef_index < cc->typedef_count &&
                    cc->typedef_function_pointer_signature_valid[ptype_typedef_index])
                    func_sym->param_struct_indices[cc->param_count] = (int8_t)ptype_typedef_index;
                {
                    int slot_size =
                        cc_bind_cdecl_parameter(cc, pname.text, ptype, psi, ptype_const_qualifiers,
                                                ptype_typedef_index, param_offset);
                    if (slot_size == 0)
                        goto method_failure;
                    param_offset += slot_size;
                }
                cc->param_count++;
            }

            while (cc_match(cc, CC_TOK_COMMA)) {
                if (cc_lex_peek_type(cc) == CC_TOK_ELLIPSIS) {
                    cc_advance(cc);
                    if (func_sym)
                        func_sym->is_variadic = 1;
                    break;
                }
                ptype = cc_parse_type(cc);
                psi = cc->declarator.struct_index;
                ptype_array_count = cc->declarator.array_count;
                ptype_const_qualifiers = cc->declarator.const_qualifiers;
                ptype_typedef_index = cc->declarator.typedef_index;
                cc_token_t pname = cc_next(cc);
                if (pname.type != CC_TOK_IDENT) {
                    cc_error(cc, "expected parameter name");
                    goto method_failure;
                }
                ptype_const_qualifiers <<=
                    (ptype_array_count > 0 || cc_lex_peek_type(cc) == CC_TOK_LBRACK);
                ptype = cc_adjust_array_parameter_declarator(cc, ptype, ptype_array_count);
                if (cc->error)
                    goto method_failure;
                if (cc->param_count >= CC_MAX_PARAMS) {
                    cc_error(cc, "too many parameters");
                    goto method_failure;
                }
                if (func_sym)
                    func_sym->param_types[cc->param_count] = (uint8_t)ptype;
                if (func_sym && ptype == TYPE_STRUCT_PTR)
                    func_sym->param_struct_indices[cc->param_count] = (int8_t)psi;
                if (func_sym && ptype == TYPE_FUNC_PTR && ptype_typedef_index >= 0 &&
                    ptype_typedef_index < cc->typedef_count &&
                    cc->typedef_function_pointer_signature_valid[ptype_typedef_index])
                    func_sym->param_struct_indices[cc->param_count] = (int8_t)ptype_typedef_index;
                {
                    int slot_size =
                        cc_bind_cdecl_parameter(cc, pname.text, ptype, psi, ptype_const_qualifiers,
                                                ptype_typedef_index, param_offset);
                    if (slot_size == 0)
                        goto method_failure;
                    param_offset += slot_size;
                }
                cc->param_count++;
            }
        }
    }

    cc_expect(cc, CC_TOK_RPAREN);
    if (cc->error)
        goto method_failure;

    if (func_sym) {
        func_sym->param_count = cc->param_count;
    }

    if (had_prior_symbol && prior_function_symbol.is_defined) {
        cc_error(cc, "redefinition of class method");
        goto method_failure;
    }
    if (!cc_begin_function_signature_transaction(cc))
        goto method_failure;
    signature_transaction_active = 1;

    cc->current_return_type = ret_type;
    cc->current_return_const_qualifiers = return_const_qualifiers;
    cc_emit_prologue(cc);
    {
        uint32_t sub_esp_pos = cc->code_pos;
        cc_emit_sub_esp(cc, 256);

        cc_expect(cc, CC_TOK_LBRACE);
        if (cc->error)
            goto method_failure;
        while (!cc->error && cc_lex_peek_type(cc) != CC_TOK_RBRACE &&
               cc_lex_peek_type(cc) != CC_TOK_EOF) {
            cc_parse_statement(cc);
        }
        cc_expect(cc, CC_TOK_RBRACE);
        if (cc->error)
            goto method_failure;

        {
            int32_t locals_size = -cc->max_local_offset;
            if (locals_size < 0)
                locals_size = 0;
            locals_size = (locals_size + 15) & ~15;
            if (locals_size == 0)
                locals_size = 16;
            cc_patch_code32(cc, sub_esp_pos + 2, (uint32_t)locals_size);
        }
    }

    cc_emit_mov_eax_imm(cc, 0);
    cc_emit_epilogue(cc);

    cc->sym_count = saved_scope;
    cc->current_return_type = saved_return_type;
    cc->current_return_const_qualifiers = saved_return_const_qualifiers;
    cc_finish_function_signature_transaction(cc, 0);
    return;

method_failure:
    if (signature_transaction_active)
        cc_finish_function_signature_transaction(cc, 1);
    if (had_prior_symbol && func_sym)
        *func_sym = prior_function_symbol;
    cc->code_pos = method_code_checkpoint;
    cc->data_pos = method_data_checkpoint;
    cc->patch_count = method_patch_checkpoint;
    cc->sym_count = method_symbol_checkpoint;
    cc->local_offset = saved_local_offset;
    cc->max_local_offset = saved_max_local_offset;
    cc->param_count = saved_param_count;
    cc->scope_start = saved_scope_start;
    cc->label_count = saved_label_count;
    cc->control_depth = saved_control_depth;
    cc->statement_depth = saved_statement_depth;
    cc->current_return_type = saved_return_type;
    cc->current_return_const_qualifiers = saved_return_const_qualifiers;
}
