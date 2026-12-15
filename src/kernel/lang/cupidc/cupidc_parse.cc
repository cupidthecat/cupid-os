/**
 * @file cupidc_parse.cc
 * @brief Parse complete programs and interactive shell submissions.
 *
 * A program commits its definitions together. The REPL keeps symbols and
 * emitted code across successful lines.
 */

#include "cupidc_callbacks.h"
#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "cupidc_types.h"
#include "cupidc_values.h"
#include "serial.h"
#include "string.h"

/* Top-Level Program Parsing */

void cc_parse_program(cc_state_t *cc) {
    uint32_t program_code_checkpoint = cc->code_pos;
    uint32_t program_data_checkpoint = cc->data_pos;
    int program_patch_checkpoint = cc->patch_count;
    int program_symbol_checkpoint = cc->sym_count;
    int program_typedef_checkpoint = cc->typedef_count;
    int program_raw_function_pointer_signature_checkpoint =
        cc->raw_function_pointer_signature_count;
    uint32_t program_entry_checkpoint = cc->entry_offset;
    int program_has_entry_checkpoint = cc->has_entry;
    int program_local_offset_checkpoint = cc->local_offset;
    int program_max_local_offset_checkpoint = cc->max_local_offset;
    int program_param_count_checkpoint = cc->param_count;
    cc_type_t program_return_type_checkpoint = cc->current_return_type;
    uint32_t program_return_const_checkpoint = cc->current_return_const_qualifiers;
    int program_scope_start_checkpoint = cc->scope_start;
    int program_in_top_level_checkpoint = cc->in_top_level;
    int program_main_called_checkpoint = cc->main_called_top_level;
    int program_label_count_checkpoint = cc->label_count;
    int program_control_depth_checkpoint = cc->control_depth;
    int program_statement_depth_checkpoint = cc->statement_depth;
    cc->struct_count = 0;

    if (!cc_begin_program_symbol_transaction(cc, program_symbol_checkpoint))
        return;

    /* Pass 1: collect top-level function symbols for use-before-define. */
    cc_prescan_functions(cc);

    int has_top_level_statements = 0;
    int top_level_started = 0;
    uint32_t top_level_offset = 0;
    uint32_t top_level_sub_esp_pos = 0;
    uint32_t parse_iter = 0;
    /* Buffer of additional error messages so parser can keep reporting
     * after the first failure. Top-level recovery skips past the failing
     * declaration and resumes; cc->error gets cleared so subsequent
     * errors are not muted by the early-return in cc_error.*/
    int extra_errors = 0;

    while (cc_lex_peek_type(cc) != CC_TOK_EOF) {
        /* Top-level error recovery: skip the rest of the offending
         * declaration (until next ';' or matching '}') and resume parsing
         * so a single bad line doesn't hide the rest of the program.*/
        if (cc->error) {
            extra_errors = extra_errors + 1;
            int brace_depth = 0;
            while (cc_lex_peek_type(cc) != CC_TOK_EOF) {
                cc_token_t st = cc_lex_peek(cc);
                if (st.type == CC_TOK_LBRACE) {
                    brace_depth = brace_depth + 1;
                    cc_advance(cc);
                    continue;
                }
                if (st.type == CC_TOK_RBRACE) {
                    if (brace_depth > 0) {
                        brace_depth = brace_depth - 1;
                        cc_advance(cc);
                        if (brace_depth == 0)
                            break;
                        continue;
                    }
                    cc_advance(cc);
                    break;
                }
                if (st.type == CC_TOK_SEMICOLON && brace_depth == 0) {
                    cc_advance(cc);
                    break;
                }
                cc_advance(cc);
            }
            cc->error = 0;
            /* Bound recovery to a reasonable count so a corrupt file can't
             * hold the kernel parser hostage. After ~16 errors we stop and
             * surface the diagnostic; cc->error stays 1 so the caller bails.*/
            if (extra_errors > 16) {
                cc->error = 1;
                break;
            }
            continue;
        }
        parse_iter++;
        if ((parse_iter & 2047u) == 0u) {
            cc_token_t pt = cc_lex_peek(cc);
            serial_printf("[cupidc] parse iter=%u line=%d tok=%d\n", parse_iter, pt.line,
                          (int)pt.type);
        }
        if (parse_iter > 500000u) {
            cc_error(cc, "parser runaway");
            break;
        }

        cc_token_t tok = cc_lex_peek(cc);
        if (tok.type == CC_TOK_STATIC) {
            /* File-scope static is accepted; linkage is not distinguished. */
            cc_advance(cc);
            tok = cc_lex_peek(cc);
        }

        if (tok.type == CC_TOK_ENUM) {
            if (cc_parse_enum_definition(cc))
                cc_expect(cc, CC_TOK_SEMICOLON);
            continue;
        }

        /* Typedef: typedef <type> <alias>; */
        if (tok.type == CC_TOK_TYPEDEF) {
            cc_advance(cc); /* consume 'typedef' */
            if (!cc_parse_typedef_declaration(cc, 1))
                break;
            continue;
        }

        /* Class definition: class Name { fields... methods... }; */
        if (tok.type == CC_TOK_CLASS) {
            cc_advance(cc); /* consume 'class' */
            cc_token_t name_tok = cc_next(cc);
            if (name_tok.type != CC_TOK_IDENT) {
                cc_error(cc, "expected class name");
                break;
            }
            int sidx = cc_get_or_add_struct_tag(cc, name_tok.text);
            if (sidx < 0)
                break;

            cc_struct_def_t *sd = &cc->structs[sidx];
            if (sd->is_complete) {
                cc_error(cc, "redefinition of class");
                break;
            }
            sd->field_count = 0;
            sd->total_size = 0;
            sd->align = 1;
            sd->is_complete = 0;

            cc_expect(cc, CC_TOK_LBRACE);

            {
                int32_t field_offset = 0;
                int32_t struct_align = 1;
                int has_array_return_method = 0;

                while (!cc->error && cc_lex_peek_type(cc) != CC_TOK_RBRACE &&
                       cc_lex_peek_type(cc) != CC_TOK_EOF) {
                    if (!cc_is_type_or_typedef(cc, cc_lex_peek(cc))) {
                        cc_error(cc, "expected class field or method declaration");
                        break;
                    }

                    /* Look ahead: <type> <name> '(' => method, else field */
                    cc_lexer_checkpoint_t saved_lexer;
                    cc_checkpoint_lexer(cc, &saved_lexer);

                    cc_parse_type(cc);
                    cc_token_t member_name = cc_next(cc);
                    cc_token_t after_member = cc_lex_peek(cc);
                    int member_is_raw_callback = member_name.type == CC_TOK_LPAREN;

                    cc_restore_lexer(cc, &saved_lexer);

                    if (member_name.type != CC_TOK_IDENT && !member_is_raw_callback) {
                        cc_error(cc, "expected class member name");
                        break;
                    }

                    if (!member_is_raw_callback && after_member.type == CC_TOK_LPAREN) {
                        cc_type_t mret = cc_parse_type(cc);
                        int mret_array_count = cc->declarator.array_count;
                        int mret_struct_index = cc->declarator.struct_index;
                        uint32_t mret_const_qualifiers = cc->declarator.const_qualifiers;
                        cc_token_t mname = cc_next(cc);
                        if (mname.type != CC_TOK_IDENT) {
                            cc_error(cc, "expected method name");
                            break;
                        }
                        cc_parse_class_method(cc, sidx, mret, mret_struct_index,
                                              mret_const_qualifiers, mname.text);
                        if (cc->error)
                            break;
                        if (mret_array_count > 0)
                            has_array_return_method = 1;
                        continue;
                    }

                    if (sd->field_count >= CC_MAX_FIELDS) {
                        cc_error(cc, "too many fields in class");
                        break;
                    }

                    {
                        cc_type_t ftype = cc_parse_type(cc);
                        int fsi = cc->declarator.struct_index;
                        int ftype_array_count = cc->declarator.array_count;
                        uint32_t field_const_qualifiers = cc->declarator.const_qualifiers;
                        int function_pointer_signature_handle =
                            cc_last_type_function_pointer_signature_handle(cc, ftype);
                        if (cc->error)
                            break;
                        cc_token_t fname;
                        if (!cc_parse_record_field_declarator(
                                cc, &ftype, &fsi, &ftype_array_count, &fname,
                                &function_pointer_signature_handle, &field_const_qualifiers))
                            break;

                        cc_field_t *f = &sd->fields[sd->field_count++];
                        int fi = 0;
                        while (fname.text[fi] && fi < CC_MAX_IDENT - 1) {
                            f->name[fi] = fname.text[fi];
                            fi++;
                        }
                        f->name[fi] = '\0';
                        f->type = ftype;
                        f->struct_index = fsi;
                        f->array_count = ftype_array_count;
                        f->const_qualifiers = field_const_qualifiers;
                        if (cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
                            if (ftype_array_count > 0) {
                                cc_error(cc,
                                         "array declarator after typedef array is not supported");
                                break;
                            }
                            cc_advance(cc);
                            int32_t array_count;
                            if (!cc_parse_const_int_expr(cc, &array_count)) {
                                cc_error(cc, "expected array size");
                                break;
                            }
                            if (array_count <= 0) {
                                cc_error(cc, "array size must be positive");
                                break;
                            }
                            f->array_count = array_count;
                            cc_expect(cc, CC_TOK_RBRACK);
                        }
                        cc_retain_field_function_pointer_signature(
                            f, function_pointer_signature_handle);

                        if (f->array_count > 0 && (ftype == TYPE_FLOAT4 || ftype == TYPE_DOUBLE2)) {
                            cc_error(cc, "SIMD struct field arrays are not supported");
                            break;
                        }

                        if (ftype == TYPE_STRUCT && !cc_struct_is_complete(cc, fsi)) {
                            cc_error(cc, "field has incomplete struct type");
                            break;
                        }

                        {
                            int32_t elem_size = cc_type_size(cc, ftype, fsi);
                            int32_t field_align = cc_type_align(cc, ftype, fsi);
                            int32_t fsize = elem_size;
                            if (f->array_count > 0 &&
                                !cc_checked_array_bytes(cc, f->array_count, elem_size, &fsize))
                                break;

                            int32_t next_field_offset;
                            if (!cc_checked_record_field_layout(cc, field_offset, fsize,
                                                                field_align, &f->offset,
                                                                &next_field_offset))
                                break;
                            field_offset = next_field_offset;
                            if (field_align > struct_align)
                                struct_align = field_align;
                        }

                        cc_expect(cc, CC_TOK_SEMICOLON);
                    }
                }

                if (cc->error)
                    break;
                cc_expect(cc, CC_TOK_RBRACE);
                if (cc->error)
                    break;
                cc_expect(cc, CC_TOK_SEMICOLON);
                if (cc->error)
                    break;

                int32_t final_offset;
                int32_t final_size;
                if (!cc_checked_record_field_layout(cc, field_offset, 0, struct_align,
                                                    &final_offset, &final_size))
                    break;
                sd->align = struct_align;
                sd->total_size = final_size;
                sd->is_complete = 1;
                if (has_array_return_method) {
                    cc_error(cc, "method return type cannot be an array");
                    break;
                }
            }

            serial_printf("[cupidc] Defined class '%s': %d fields, %d bytes\n", sd->name,
                          sd->field_count, sd->total_size);
            continue;
        }

        /* Struct definition: struct Name { fields... }; */
        if (tok.type == CC_TOK_STRUCT) {
            /* Peek further: struct Name { -> definition, struct Name var -> decl */
            cc_lexer_checkpoint_t saved_lexer;
            cc_checkpoint_lexer(cc, &saved_lexer);

            cc_advance(cc); /* consume 'struct' */
            cc_token_t sname = cc_next(cc);
            cc_token_t after = cc_lex_peek(cc);
            (void)sname;

            /* Restore lexer state */
            cc_restore_lexer(cc, &saved_lexer);

            if (after.type == CC_TOK_LBRACE) {
                /* Struct definition */
                cc_advance(cc); /* consume 'struct' */
                cc_token_t name_tok = cc_next(cc);
                if (name_tok.type != CC_TOK_IDENT) {
                    cc_error(cc, "expected struct name");
                    break;
                }
                int sidx = cc_get_or_add_struct_tag(cc, name_tok.text);
                if (sidx < 0) {
                    break;
                }
                cc_struct_def_t *sd = &cc->structs[sidx];
                if (sd->is_complete) {
                    cc_error(cc, "redefinition of struct");
                    break;
                }
                sd->field_count = 0;
                sd->total_size = 0;
                sd->align = 1;
                sd->is_complete = 0;

                cc_expect(cc, CC_TOK_LBRACE);

                int32_t field_offset = 0;
                int32_t struct_align = 1;
                while (!cc->error && cc_lex_peek_type(cc) != CC_TOK_RBRACE &&
                       cc_lex_peek_type(cc) != CC_TOK_EOF) {
                    if (sd->field_count >= CC_MAX_FIELDS) {
                        cc_error(cc, "too many fields in struct");
                        break;
                    }
                    cc_type_t ftype = cc_parse_type(cc);
                    int fsi = cc->declarator.struct_index;
                    int ftype_array_count = cc->declarator.array_count;
                    uint32_t field_const_qualifiers = cc->declarator.const_qualifiers;
                    int function_pointer_signature_handle =
                        cc_last_type_function_pointer_signature_handle(cc, ftype);
                    if (cc->error)
                        break;
                    cc_token_t fname;
                    if (!cc_parse_record_field_declarator(
                            cc, &ftype, &fsi, &ftype_array_count, &fname,
                            &function_pointer_signature_handle, &field_const_qualifiers))
                        break;
                    cc_field_t *f = &sd->fields[sd->field_count++];
                    int fi = 0;
                    while (fname.text[fi] && fi < CC_MAX_IDENT - 1) {
                        f->name[fi] = fname.text[fi];
                        fi++;
                    }
                    f->name[fi] = '\0';
                    f->type = ftype;
                    f->struct_index = fsi;
                    f->array_count = ftype_array_count;
                    f->const_qualifiers = field_const_qualifiers;
                    /* Check for array field: name[N] */
                    if (cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
                        if (ftype_array_count > 0) {
                            cc_error(cc, "array declarator after typedef array is not supported");
                            break;
                        }
                        cc_advance(cc); /* consume '[' */
                        int32_t array_count;
                        if (!cc_parse_const_int_expr(cc, &array_count)) {
                            cc_error(cc, "expected array size");
                            break;
                        }
                        if (array_count <= 0) {
                            cc_error(cc, "array size must be positive");
                            break;
                        }
                        f->array_count = array_count;
                        cc_expect(cc, CC_TOK_RBRACK);
                    }
                    cc_retain_field_function_pointer_signature(f,
                                                               function_pointer_signature_handle);

                    if (f->array_count > 0 && (ftype == TYPE_FLOAT4 || ftype == TYPE_DOUBLE2)) {
                        cc_error(cc, "SIMD struct field arrays are not supported");
                        break;
                    }

                    if (ftype == TYPE_STRUCT && !cc_struct_is_complete(cc, fsi)) {
                        cc_error(cc, "field has incomplete struct type");
                        break;
                    }

                    /* Compute field size/alignment with natural padding. */
                    int32_t elem_size = cc_type_size(cc, ftype, fsi);
                    int32_t field_align = cc_type_align(cc, ftype, fsi);
                    int32_t fsize = elem_size;
                    if (f->array_count > 0 &&
                        !cc_checked_array_bytes(cc, f->array_count, elem_size, &fsize))
                        break;

                    int32_t next_field_offset;
                    if (!cc_checked_record_field_layout(cc, field_offset, fsize, field_align,
                                                        &f->offset, &next_field_offset))
                        break;
                    field_offset = next_field_offset;
                    if (field_align > struct_align)
                        struct_align = field_align;

                    cc_expect(cc, CC_TOK_SEMICOLON);
                }
                if (cc->error)
                    break;
                cc_expect(cc, CC_TOK_RBRACE);
                if (cc->error)
                    break;
                cc_expect(cc, CC_TOK_SEMICOLON);
                if (cc->error)
                    break;

                int32_t final_offset;
                int32_t final_size;
                if (!cc_checked_record_field_layout(cc, field_offset, 0, struct_align,
                                                    &final_offset, &final_size))
                    break;
                sd->align = struct_align;
                sd->total_size = final_size;
                sd->is_complete = 1;

                serial_printf("[cupidc] Defined struct '%s': %d fields, %d bytes\n", sd->name,
                              sd->field_count, sd->total_size);
                continue;
            }
            if (after.type == CC_TOK_SEMICOLON) {
                /* Forward tag declaration: struct Name; */
                cc_advance(cc); /* consume 'struct' */
                cc_token_t name_tok = cc_next(cc);
                if (name_tok.type != CC_TOK_IDENT) {
                    cc_error(cc, "expected struct name");
                    break;
                }
                cc_expect(cc, CC_TOK_SEMICOLON);
                if (cc_get_or_add_struct_tag(cc, name_tok.text) < 0)
                    break;
                continue;
            }
            /* Otherwise fall through: struct Name used as a type for
             * a function return or global variable - handled below*/
        }

        if (cc_is_type_or_typedef(cc, tok)) {
            /* Could be function or global variable */
            /* Look ahead: type name ( -> function, type name ; -> global */
            /* Save lexer state */
            cc_lexer_checkpoint_t saved_lexer;
            cc_checkpoint_lexer(cc, &saved_lexer);

            cc_type_t type = cc_parse_type(cc);
            cc_skip_attributes(cc);
            cc_token_t name_tok = cc_next(cc);
            cc_token_t after = cc_lex_peek(cc);

            /* Restore lexer state */
            cc_restore_lexer(cc, &saved_lexer);

            if (after.type == CC_TOK_LPAREN) {
                /* If we're in implicit top-level execution mode, emitted function
                 * bodies must be skipped by __start so execution doesn't fall-through
                 * into them as straight-line code.*/
                uint32_t skip_func_jmp = 0;
                int has_skip_jmp = 0;
                if (top_level_started) {
                    skip_func_jmp = cc_emit_jmp_placeholder(cc);
                    has_skip_jmp = 1;
                }

                cc_parse_function(cc);

                if (has_skip_jmp) {
                    cc_patch_jump(cc, skip_func_jmp);
                }
            } else {
                /* Global variable declaration */
                (void)type;
                (void)name_tok;
                cc_type_t gtype = cc_parse_type(cc);
                int gtype_si = cc->declarator.struct_index;
                int gtype_array_count = cc->declarator.array_count;
                uint32_t gtype_const_qualifiers = cc->declarator.const_qualifiers;
                int gtype_typedef_index = cc->declarator.typedef_index;
                int has_raw_function_pointer_declarator = 0;
                cc_named_function_pointer_declarator_t raw_function_pointer;
                cc_token_t gname;
                cc_skip_attributes(cc);
                if (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
                    if (!cc_parse_named_function_pointer_declarator(
                            cc, gtype, gtype_si, gtype_array_count, gtype_const_qualifiers,
                            &raw_function_pointer))
                        break;
                    if (raw_function_pointer.array_count != 0) {
                        if (!cc_parse_data_backed_raw_function_pointer_declaration(
                                cc, &raw_function_pointer, 1))
                            break;
                        continue;
                    }
                    has_raw_function_pointer_declarator = 1;
                    gname = raw_function_pointer.name;
                    gtype = TYPE_FUNC_PTR;
                    gtype_si = raw_function_pointer.signature.return_struct_index;
                    gtype_array_count = 0;
                    gtype_typedef_index = -1;
                } else {
                    gname = cc_next(cc);
                    if (gname.type != CC_TOK_IDENT) {
                        cc_error(cc, "expected variable name");
                        break;
                    }
                }

                /* Global array: type name[size]; or name[M][N]; */
                if (gtype_array_count > 0 || cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
                    if (!cc_declare_array(cc, gname.text, gtype, gtype_si, gtype_const_qualifiers,
                                          gtype_array_count, 0))
                        break;
                    cc_expect(cc, CC_TOK_SEMICOLON);
                }
                /* Global struct variable */
                else if (gtype == TYPE_STRUCT && gtype_si >= 0) {
                    if (!cc_struct_is_complete(cc, gtype_si)) {
                        cc_error(cc, "incomplete struct type");
                        break;
                    }
                    int32_t ssize = cc->structs[gtype_si].total_size;
                    int32_t alloc_size = cc_align_up(ssize, 4);
                    cc_symbol_t *gsym = cc_sym_add(cc, gname.text, SYM_GLOBAL, TYPE_STRUCT);
                    if (gsym) {
                        if (!cc_data_reserve(cc, (uint32_t)alloc_size))
                            break;
                        gsym->address = cc->data_base + cc->data_pos;
                        gsym->const_qualifiers = gtype_const_qualifiers;
                        gsym->struct_index = gtype_si;
                        memset(cc->data + cc->data_pos, 0, (size_t)alloc_size);
                        cc->data_pos += (uint32_t)alloc_size;
                    }
                    if (cc_match(cc, CC_TOK_EQ)) {
                        if (!cc_skip_brace_initializer(cc))
                            break;
                    }
                    cc_expect(cc, CC_TOK_SEMICOLON);
                }
                /* Global scalar or whole-vector variable */
                else {
                    int32_t scalar_size = cc_type_size(cc, gtype, gtype_si);
                    if (scalar_size <= 0 || (scalar_size > 8 && !cc_is_simd_value_type(gtype))) {
                        cc_error(cc, "global scalar type is not supported");
                        break;
                    }
                    scalar_size = cc_align_up(scalar_size, 4);
                    cc_symbol_t *gsym = cc_sym_add(cc, gname.text, SYM_GLOBAL, gtype);
                    if (gsym) {
                        if (!cc_data_reserve(cc, (uint32_t)scalar_size))
                            break;
                        gsym->address = cc->data_base + cc->data_pos;
                        gsym->const_qualifiers = gtype_const_qualifiers;
                        gsym->struct_index = gtype_si;
                        if (has_raw_function_pointer_declarator)
                            cc_apply_named_function_pointer_declarator(gsym, &raw_function_pointer);
                        else if (gtype == TYPE_FUNC_PTR)
                            (void)cc_copy_function_pointer_typedef_signature(
                                cc, gtype_typedef_index, gsym);
                        memset(cc->data + cc->data_pos, 0, (size_t)scalar_size);
                        cc->data_pos += (uint32_t)scalar_size;

                        /* Handle initializer: int x = 42; int y = -1; char *s = "hi"; */
                        if (cc_match(cc, CC_TOK_EQ)) {
                            uint32_t addr_off = gsym->address - cc->data_base;
                            if (gtype == TYPE_FUNC_PTR) {
                                if (!cc_parse_global_function_pointer_initializer(cc, gsym,
                                                                                  addr_off, 0))
                                    break;
                                cc_expect(cc, CC_TOK_SEMICOLON);
                                continue;
                            }
                            if (!cc_parse_static_scalar_initializer(cc, addr_off, gtype, 1))
                                break;
                        }
                    }
                    cc_expect(cc, CC_TOK_SEMICOLON);
                }
            }
        } else {
            /* Top-level executable statement (HolyC-style script mode).
             * We compile these into an implicit __start() thunk and execute it.
             */
            if (!top_level_started) {
                cc_symbol_t *start_sym = cc_sym_find(cc, "__start");
                if (!start_sym) {
                    start_sym = cc_sym_add(cc, "__start", SYM_FUNC, TYPE_VOID);
                }
                if (start_sym && !cc_snapshot_program_symbol(cc, start_sym))
                    break;
                if (start_sym) {
                    start_sym->kind = SYM_FUNC;
                    start_sym->type = TYPE_VOID;
                    start_sym->offset = (int32_t)cc->code_pos;
                    start_sym->is_defined = 1;
                    start_sym->param_count = 0;
                    memset(start_sym->param_types, 0, sizeof(start_sym->param_types));
                    memset(start_sym->param_struct_indices, -1,
                           sizeof(start_sym->param_struct_indices));
                    start_sym->has_param_types = 1;
                    start_sym->function_signature_is_provisional = 0;
                    start_sym->is_variadic = 0;
                }

                top_level_offset = cc->code_pos;
                cc->local_offset = 0;
                cc->max_local_offset = 0;
                cc->param_count = 0;
                cc_labels_reset(cc);

                cc_emit_prologue(cc);
                top_level_sub_esp_pos = cc->code_pos;
                cc_emit_sub_esp(cc, 256); /* placeholder, patched at end */

                top_level_started = 1;
            }

            has_top_level_statements = 1;
            cc->in_top_level = 1;
            cc_parse_statement(cc);
            cc->in_top_level = 0;
        }
    }

    /* If recovery accumulated errors, surface that to the caller. */
    if (extra_errors > 0) {
        cc->error = 1;
        serial_printf("[cupidc] %d additional error(s) suppressed during recovery\n", extra_errors);
    }

    if (!cc->error && top_level_started) {
        cc_resolve_labels(cc);

        /* If main() exists and the user did NOT already invoke it from a
         * top-level statement, run it after top-level for legacy programs that
         * defined main but didn't call it. Skipping when the user *did* call
         * main themselves prevents the body from running twice.*/
        cc_symbol_t *main_sym = cc_sym_find(cc, "main");
        if (main_sym && main_sym->kind == SYM_FUNC && main_sym->is_defined &&
            !cc->main_called_top_level) {
            uint32_t target = cc->code_base + (uint32_t)main_sym->offset;
            cc_emit_call_abs(cc, target);
        }

        /* Default return from implicit __start. */
        cc_emit_mov_eax_imm(cc, 0);
        cc_emit_epilogue(cc);

        /* Patch stack allocation for locals used by top-level statements. */
        int32_t locals_size = -cc->max_local_offset;
        if (locals_size < 0)
            locals_size = 0;
        locals_size = (locals_size + 15) & ~15;
        if (locals_size == 0)
            locals_size = 16;
        cc_patch_code32(cc, top_level_sub_esp_pos + 2, (uint32_t)locals_size);

        /* Drop top-level locals/params while preserving globals/functions. */
        {
            int write_i = 0;
            int read_i;
            for (read_i = 0; read_i < cc->sym_count; read_i++) {
                cc_symbol_t *s = &cc->symbols[read_i];
                if (s->kind == SYM_LOCAL || s->kind == SYM_PARAM) {
                    continue;
                }
                if (write_i != read_i) {
                    cc->symbols[write_i] = cc->symbols[read_i];
                }
                write_i++;
            }
            if (write_i != cc->sym_count) {
                cc->sym_count = write_i;
                cc_sym_reindex(cc);
            }
        }
    }

    if (!cc->error && has_top_level_statements) {
        cc->entry_offset = top_level_offset;
        cc->has_entry = 1;
    }

    /* A failed source must not revisit or rewrite committed patch sites. */
    cc_resolve_function_patches(cc, program_patch_checkpoint, 1);
    if (cc->error) {
        cc_finish_program_symbol_transaction(cc, 1);
        cc->code_pos = program_code_checkpoint;
        cc->data_pos = program_data_checkpoint;
        cc->patch_count = program_patch_checkpoint;
        cc->sym_count = program_symbol_checkpoint;
        cc->typedef_count = program_typedef_checkpoint;
        cc->raw_function_pointer_signature_count =
            program_raw_function_pointer_signature_checkpoint;
        cc->entry_offset = program_entry_checkpoint;
        cc->has_entry = program_has_entry_checkpoint;
        cc->local_offset = program_local_offset_checkpoint;
        cc->max_local_offset = program_max_local_offset_checkpoint;
        cc->param_count = program_param_count_checkpoint;
        cc->current_return_type = program_return_type_checkpoint;
        cc->current_return_const_qualifiers = program_return_const_checkpoint;
        cc->scope_start = program_scope_start_checkpoint;
        cc->in_top_level = program_in_top_level_checkpoint;
        cc->main_called_top_level = program_main_called_checkpoint;
        cc->label_count = program_label_count_checkpoint;
        cc->control_depth = program_control_depth_checkpoint;
        cc->statement_depth = program_statement_depth_checkpoint;
    } else {
        cc_finish_program_symbol_transaction(cc, 0);
    }
}

/*  *  REPL Line Parsing - TempleOS-style direct statement compilation
 **/

static int cc_repl_try_zero_arg_call(cc_state_t *cc, int *is_expr) {
    cc_lexer_checkpoint_t saved_lexer;
    cc_checkpoint_lexer(cc, &saved_lexer);
    cc_token_t ident_tok;
    cc_token_t after_tok;
    cc_symbol_t *sym;

    if (cc_lex_peek_type(cc) != CC_TOK_IDENT)
        return 0;

    ident_tok = cc_next(cc);
    after_tok = cc_lex_peek(cc);

    cc_restore_lexer(cc, &saved_lexer);

    if (after_tok.type != CC_TOK_SEMICOLON && after_tok.type != CC_TOK_EOF)
        return 0;

    sym = cc_sym_find(cc, ident_tok.text);
    if (!sym || sym->param_count != 0)
        return 0;
    if (sym->kind != SYM_FUNC && sym->kind != SYM_KERNEL)
        return 0;

    cc_advance(cc); /* consume identifier */

    if (sym->kind == SYM_KERNEL) {
        cc_emit_call_abs(cc, sym->address);
        cc->expr.type = TYPE_VOID;
        *is_expr = 0;
    } else {
        if (sym->is_defined) {
            uint32_t target = cc->code_base + (uint32_t)sym->offset;
            cc_emit_call_abs(cc, target);
        } else {
            cc_emit_forward_call(cc, ident_tok.text);
        }
        cc->expr.type = sym->type;
        *is_expr = sym->type != TYPE_VOID;
    }

    if (cc_lex_peek_type(cc) == CC_TOK_SEMICOLON)
        cc_advance(cc);
    return 1;
}

void cc_repl_checkpoint_structs(repl_state_t *state) {
    if (!state || !state->cc)
        return;

    state->struct_committed = state->cc->struct_count;
    memcpy(state->structs_committed, state->cc->structs, sizeof(state->structs_committed));
}

void cc_repl_restore_structs(repl_state_t *state) {
    if (!state || !state->cc)
        return;

    memcpy(state->cc->structs, state->structs_committed, sizeof(state->structs_committed));
    state->cc->struct_count = state->struct_committed;
}

void cc_parse_repl_line(cc_state_t *cc, int *is_expr) {
    *is_expr = 0;

    if (cc->error || cc_lex_peek_type(cc) == CC_TOK_EOF)
        return;

    cc_token_t tok = cc_lex_peek(cc);

    /* Static qualifier */
    if (tok.type == CC_TOK_STATIC) {
        cc_advance(cc);
        tok = cc_lex_peek(cc);
    }

    if (tok.type == CC_TOK_ENUM) {
        if (cc_parse_enum_definition(cc))
            (void)cc_match(cc, CC_TOK_SEMICOLON);
        return;
    }

    /* Typedef: typedef <type> <alias>; */
    if (tok.type == CC_TOK_TYPEDEF) {
        cc_advance(cc);
        (void)cc_parse_typedef_declaration(cc, 0);
        return;
    }

    /* Struct definition: struct Name { fields... }; */
    if (tok.type == CC_TOK_STRUCT) {
        cc_lexer_checkpoint_t saved_lexer;
        cc_checkpoint_lexer(cc, &saved_lexer);

        cc_advance(cc);
        cc_token_t sname = cc_next(cc);
        cc_token_t after = cc_lex_peek(cc);
        (void)sname;

        cc_restore_lexer(cc, &saved_lexer);

        if (after.type == CC_TOK_LBRACE) {
            cc_advance(cc);
            cc_token_t name_tok = cc_next(cc);
            if (name_tok.type != CC_TOK_IDENT) {
                cc_error(cc, "expected struct name");
                return;
            }
            int sidx = cc_get_or_add_struct_tag(cc, name_tok.text);
            if (sidx < 0)
                return;
            cc_struct_def_t *sd = &cc->structs[sidx];
            if (sd->is_complete) {
                cc_error(cc, "redefinition of struct");
                return;
            }
            sd->field_count = 0;
            sd->total_size = 0;
            sd->align = 1;
            sd->is_complete = 0;

            cc_expect(cc, CC_TOK_LBRACE);
            int32_t field_offset = 0;
            int32_t struct_align = 1;
            while (!cc->error && cc_lex_peek_type(cc) != CC_TOK_RBRACE &&
                   cc_lex_peek_type(cc) != CC_TOK_EOF) {
                if (sd->field_count >= CC_MAX_FIELDS) {
                    cc_error(cc, "too many fields in struct");
                    return;
                }
                cc_type_t ftype = cc_parse_type(cc);
                int fsi = cc->declarator.struct_index;
                int ftype_array_count = cc->declarator.array_count;
                uint32_t field_const_qualifiers = cc->declarator.const_qualifiers;
                int function_pointer_signature_handle =
                    cc_last_type_function_pointer_signature_handle(cc, ftype);
                cc_token_t fname;
                if (!cc_parse_record_field_declarator(cc, &ftype, &fsi, &ftype_array_count, &fname,
                                                      &function_pointer_signature_handle,
                                                      &field_const_qualifiers))
                    return;
                cc_field_t *f = &sd->fields[sd->field_count++];
                int fi = 0;
                while (fname.text[fi] && fi < CC_MAX_IDENT - 1) {
                    f->name[fi] = fname.text[fi];
                    fi++;
                }
                f->name[fi] = '\0';
                f->type = ftype;
                f->struct_index = fsi;
                f->array_count = ftype_array_count;
                f->const_qualifiers = field_const_qualifiers;
                if (cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
                    if (ftype_array_count > 0) {
                        cc_error(cc, "array declarator after typedef array is not supported");
                        return;
                    }
                    cc_advance(cc);
                    int32_t array_count;
                    if (!cc_parse_const_int_expr(cc, &array_count)) {
                        cc_error(cc, "expected array size");
                        return;
                    }
                    if (array_count <= 0) {
                        cc_error(cc, "array size must be positive");
                        return;
                    }
                    f->array_count = array_count;
                    cc_expect(cc, CC_TOK_RBRACK);
                }
                cc_retain_field_function_pointer_signature(f, function_pointer_signature_handle);
                if (ftype == TYPE_STRUCT && !cc_struct_is_complete(cc, fsi)) {
                    cc_error(cc, "field has incomplete struct type");
                    return;
                }
                if (f->array_count > 0 && (ftype == TYPE_FLOAT4 || ftype == TYPE_DOUBLE2)) {
                    cc_error(cc, "SIMD struct field arrays are not supported");
                    return;
                }
                int32_t elem_size = cc_type_size(cc, ftype, fsi);
                int32_t field_align_val = cc_type_align(cc, ftype, fsi);
                int32_t fsize = elem_size;
                if (f->array_count > 0 &&
                    !cc_checked_array_bytes(cc, f->array_count, elem_size, &fsize))
                    return;
                int32_t next_field_offset;
                if (!cc_checked_record_field_layout(cc, field_offset, fsize, field_align_val,
                                                    &f->offset, &next_field_offset))
                    return;
                field_offset = next_field_offset;
                if (field_align_val > struct_align)
                    struct_align = field_align_val;
                cc_expect(cc, CC_TOK_SEMICOLON);
            }
            cc_expect(cc, CC_TOK_RBRACE);
            if (cc_lex_peek_type(cc) == CC_TOK_SEMICOLON)
                cc_advance(cc);
            int32_t final_offset;
            int32_t final_size;
            if (!cc_checked_record_field_layout(cc, field_offset, 0, struct_align, &final_offset,
                                                &final_size))
                return;
            sd->align = struct_align;
            sd->total_size = final_size;
            sd->is_complete = 1;
            return;
        }
        if (after.type == CC_TOK_SEMICOLON) {
            cc_advance(cc);
            cc_token_t name_tok = cc_next(cc);
            if (name_tok.type != CC_TOK_IDENT) {
                cc_error(cc, "expected struct name");
                return;
            }
            cc_expect(cc, CC_TOK_SEMICOLON);
            cc_get_or_add_struct_tag(cc, name_tok.text);
            return;
        }
        /* Fall through - struct used as type for variable or function */
    }

    /* Check if line starts with a type (function def or global var) */
    if (cc_is_type_or_typedef(cc, tok)) {
        cc_lexer_checkpoint_t saved_lexer;
        cc_checkpoint_lexer(cc, &saved_lexer);

        cc_type_t type = cc_parse_type(cc);
        cc_skip_attributes(cc);
        cc_token_t name_tok = cc_next(cc);
        cc_token_t after = cc_lex_peek(cc);

        cc_restore_lexer(cc, &saved_lexer);

        if (after.type == CC_TOK_LPAREN) {
            cc_parse_function(cc);

            cc_resolve_function_patches(cc, 0, 0);
            return;
        }

        (void)type;
        (void)name_tok;
        cc_type_t gtype = cc_parse_type(cc);
        int gtype_si = cc->declarator.struct_index;
        int gtype_array_count = cc->declarator.array_count;
        uint32_t gtype_const_qualifiers = cc->declarator.const_qualifiers;
        int gtype_typedef_index = cc->declarator.typedef_index;
        int has_raw_function_pointer_declarator = 0;
        cc_named_function_pointer_declarator_t raw_function_pointer;
        cc_token_t gname;
        cc_skip_attributes(cc);
        if (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
            if (!cc_parse_named_function_pointer_declarator(cc, gtype, gtype_si, gtype_array_count,
                                                            gtype_const_qualifiers,
                                                            &raw_function_pointer))
                return;
            if (raw_function_pointer.array_count != 0) {
                (void)cc_parse_data_backed_raw_function_pointer_declaration(
                    cc, &raw_function_pointer, 0);
                return;
            }
            has_raw_function_pointer_declarator = 1;
            gname = raw_function_pointer.name;
            gtype = TYPE_FUNC_PTR;
            gtype_si = raw_function_pointer.signature.return_struct_index;
            gtype_array_count = 0;
            gtype_typedef_index = -1;
        } else {
            gname = cc_next(cc);
            if (gname.type != CC_TOK_IDENT) {
                cc_error(cc, "expected variable name");
                return;
            }
        }

        if (gtype_array_count > 0 || cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
            if (!cc_declare_array(cc, gname.text, gtype, gtype_si, gtype_const_qualifiers,
                                  gtype_array_count, 0))
                return;
            cc_expect(cc, CC_TOK_SEMICOLON);
            return;
        }

        if (gtype == TYPE_STRUCT && gtype_si >= 0) {
            if (!cc_struct_is_complete(cc, gtype_si)) {
                cc_error(cc, "incomplete struct type");
                return;
            }
            int32_t ssize = cc->structs[gtype_si].total_size;
            int32_t alloc_size = cc_align_up(ssize, 4);
            cc_symbol_t *gsym = cc_sym_add(cc, gname.text, SYM_GLOBAL, TYPE_STRUCT);
            if (gsym) {
                if (!cc_data_reserve(cc, (uint32_t)alloc_size))
                    return;
                gsym->address = cc->data_base + cc->data_pos;
                gsym->const_qualifiers = gtype_const_qualifiers;
                gsym->struct_index = gtype_si;
                memset(cc->data + cc->data_pos, 0, (size_t)alloc_size);
                cc->data_pos += (uint32_t)alloc_size;
            }
            if (cc_match(cc, CC_TOK_EQ)) {
                if (!cc_skip_brace_initializer(cc))
                    return;
            }
            if (cc_lex_peek_type(cc) == CC_TOK_SEMICOLON)
                cc_advance(cc);
            return;
        }

        {
            int32_t scalar_size = cc_type_size(cc, gtype, gtype_si);
            if (scalar_size <= 0 || (scalar_size > 8 && !cc_is_simd_value_type(gtype))) {
                cc_error(cc, "global scalar type is not supported");
                return;
            }
            scalar_size = cc_align_up(scalar_size, 4);
            cc_symbol_t *gsym = cc_sym_add(cc, gname.text, SYM_GLOBAL, gtype);
            if (gsym) {
                if (!cc_data_reserve(cc, (uint32_t)scalar_size))
                    return;
                gsym->address = cc->data_base + cc->data_pos;
                gsym->const_qualifiers = gtype_const_qualifiers;
                gsym->struct_index = gtype_si;
                if (has_raw_function_pointer_declarator)
                    cc_apply_named_function_pointer_declarator(gsym, &raw_function_pointer);
                else if (gtype == TYPE_FUNC_PTR)
                    (void)cc_copy_function_pointer_typedef_signature(cc, gtype_typedef_index, gsym);
                memset(cc->data + cc->data_pos, 0, (size_t)scalar_size);
                cc->data_pos += (uint32_t)scalar_size;

                if (cc_match(cc, CC_TOK_EQ)) {
                    uint32_t addr_off = gsym->address - cc->data_base;
                    if (gtype == TYPE_FUNC_PTR) {
                        if (!cc_parse_global_function_pointer_initializer(cc, gsym, addr_off, 0))
                            return;
                        if (cc_lex_peek_type(cc) == CC_TOK_SEMICOLON)
                            cc_advance(cc);
                        return;
                    }
                    if (!cc_parse_static_scalar_initializer(cc, addr_off, gtype, 0))
                        return;
                }
            }
            if (cc_lex_peek_type(cc) == CC_TOK_SEMICOLON)
                cc_advance(cc);
            return;
        }
    }

    /* Statement / Expression: emit executable code */
    {
        cc->entry_offset = cc->code_pos;
        cc->has_entry = 1;

        cc_emit_prologue(cc);
        uint32_t sub_esp_pos = cc->code_pos;
        cc_emit_sub_esp(cc, 256);

        int saved_scope = cc->sym_count;
        cc->local_offset = 0;
        cc->max_local_offset = 0;
        cc->param_count = 0;

        int last_was_expr = 0;

        while (!cc->error && cc_lex_peek_type(cc) != CC_TOK_EOF) {
            last_was_expr = 0;
            cc_token_t next = cc_lex_peek(cc);

            if (cc_is_type_or_typedef(cc, next)) {
                cc_parse_statement(cc);
                continue;
            }

            if (next.type == CC_TOK_IF || next.type == CC_TOK_WHILE || next.type == CC_TOK_FOR ||
                next.type == CC_TOK_DO || next.type == CC_TOK_SWITCH ||
                next.type == CC_TOK_LBRACE) {
                cc_parse_statement(cc);
                continue;
            }

            if (cc_repl_try_zero_arg_call(cc, &last_was_expr))
                continue;

            cc_parse_expression(cc, 1);
            last_was_expr = 1;
            if (cc_lex_peek_type(cc) == CC_TOK_SEMICOLON)
                cc_advance(cc);
        }

        *is_expr = last_was_expr && cc->expr.type != TYPE_VOID && cc->expr.type != TYPE_FUNC_PTR;

        int32_t locals_size = -cc->max_local_offset;
        if (locals_size < 0)
            locals_size = 0;
        locals_size = (locals_size + 15) & ~15;
        if (locals_size == 0)
            locals_size = 16;
        cc_patch_code32(cc, sub_esp_pos + 2, (uint32_t)locals_size);

        cc_emit_epilogue(cc);

        cc->sym_count = saved_scope;

        cc_resolve_function_patches(cc, 0, 0);
    }
}
