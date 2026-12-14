/**
 * @file cupidc_callbacks.cc
 * @brief Parse and check function pointer declarators and initializers.
 *
 * Named and anonymous callback declarations carry a signature handle through
 * arguments, assignments and initializers.
 */

#include "cupidc_callbacks.h"
#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "cupidc_types.h"
#include "cupidc_values.h"
#include "string.h"

static int cc_skip_balanced_declarator_tokens(cc_state_t *cc, cc_token_type_t open,
                                              cc_token_type_t close) {
    int depth = 1;
    if (cc_lex_peek_type(cc) != open) {
        cc_error(cc, "expected declarator delimiter");
        return 0;
    }
    cc_advance(cc);
    while (depth > 0 && !cc->error) {
        cc_token_t token = cc_next(cc);
        if (token.type == open)
            depth++;
        else if (token.type == close)
            depth--;
        else if (token.type == CC_TOK_EOF) {
            cc_error(cc, "unexpected EOF in function-pointer declarator");
            return 0;
        }
    }
    return !cc->error;
}

static int cc_parse_function_pointer_signature_depth(cc_state_t *cc,
                                                     uint8_t param_types[CC_MAX_PARAMS],
                                                     int8_t param_struct_indices[CC_MAX_PARAMS],
                                                     int *param_count, int *has_param_types,
                                                     int *is_variadic, int signature_depth);
static int
cc_intern_raw_function_pointer_signature(cc_state_t *cc,
                                         const cc_function_pointer_signature_t *signature);

static int cc_parse_function_pointer_parameter_type(cc_state_t *cc, cc_type_t *out_type,
                                                    int8_t *out_struct_index, int signature_depth) {
    cc_type_t parameter_type = cc_parse_type(cc);
    int parameter_struct_index = cc->declarator.struct_index;
    int typedef_array_count = cc->declarator.array_count;
    uint32_t parameter_const_qualifiers = cc->declarator.const_qualifiers;
    int function_pointer_signature_handle =
        cc_last_type_function_pointer_signature_handle(cc, parameter_type);
    if (cc->error)
        return 0;

    if (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
        int pointer_depth = 0;
        cc_advance(cc);
        while (cc_lex_peek_type(cc) == CC_TOK_STAR) {
            cc_advance(cc);
            pointer_depth++;
            while (cc_is_type_prefix(cc_lex_peek_type(cc))) {
                if (cc_lex_peek_type(cc) == CC_TOK_ATTRIBUTE)
                    cc_skip_attributes(cc);
                else
                    cc_advance(cc);
            }
        }
        if (pointer_depth == 0) {
            cc_error(cc, "function-pointer parameter declarator requires '*'");
            return 0;
        }
        if (cc_lex_peek_type(cc) == CC_TOK_IDENT)
            cc_advance(cc); /* optional parameter name */
        cc_expect(cc, CC_TOK_RPAREN);
        if (cc->error)
            return 0;

        if (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
            cc_function_pointer_signature_t nested_signature;
            if (pointer_depth != 1) {
                cc_error(cc, "function-pointer parameter declarator requires exactly one '*'");
                return 0;
            }
            if (signature_depth >= CC_MAX_FUNCTION_POINTER_SIGNATURE_DEPTH) {
                cc_error(cc, "function-pointer signature nesting is too deep");
                return 0;
            }
            if (parameter_type == TYPE_STRUCT) {
                cc_error(cc, "function-pointer struct result is not supported; use pointer result");
                return 0;
            }
            if (typedef_array_count > 0) {
                cc_error(cc, "function-pointer array result is not supported");
                return 0;
            }
            memset(&nested_signature, 0, sizeof(nested_signature));
            nested_signature.return_type = parameter_type;
            nested_signature.return_struct_index =
                parameter_type == TYPE_STRUCT_PTR ? parameter_struct_index : -1;
            nested_signature.return_const_qualifiers =
                cc_pointer_result_qualifiers(parameter_type, parameter_const_qualifiers);
            memset(nested_signature.param_struct_indices, -1,
                   sizeof(nested_signature.param_struct_indices));
            if (!cc_parse_function_pointer_signature_depth(
                    cc, nested_signature.param_types, nested_signature.param_struct_indices,
                    &nested_signature.param_count, &nested_signature.has_param_types,
                    &nested_signature.is_variadic, signature_depth + 1))
                return 0;
            function_pointer_signature_handle =
                cc_intern_raw_function_pointer_signature(cc, &nested_signature);
            if (function_pointer_signature_handle < 0)
                return 0;
            parameter_type = TYPE_FUNC_PTR;
        } else {
            parameter_type = cc_apply_pointer_declarator(cc, parameter_type, pointer_depth);
            if (cc->error)
                return 0;
            /* Pointer-to-array parameters also occupy one pointer slot. */
            while (cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
                if (!cc_skip_balanced_declarator_tokens(cc, CC_TOK_LBRACK, CC_TOK_RBRACK))
                    return 0;
            }
        }
    } else {
        if (cc_lex_peek_type(cc) == CC_TOK_IDENT)
            cc_advance(cc); /* optional parameter name */
        parameter_type =
            cc_adjust_array_parameter_declarator(cc, parameter_type, typedef_array_count);
        if (cc->error)
            return 0;
    }

    if (cc_lex_peek_type(cc) == CC_TOK_ATTRIBUTE)
        cc_skip_attributes(cc);
    if (cc_cdecl_slot_size(parameter_type) == 0) {
        cc_error(cc, "function-pointer parameter type is not supported");
        return 0;
    }
    if (parameter_type == TYPE_FUNC_PTR &&
        !cc_validate_function_pointer_parameter_signature(cc, function_pointer_signature_handle,
                                                          signature_depth + 1))
        return 0;
    *out_type = parameter_type;
    *out_struct_index = parameter_type == TYPE_STRUCT_PTR ? (int8_t)parameter_struct_index
                        : parameter_type == TYPE_FUNC_PTR
                            ? (int8_t)function_pointer_signature_handle
                            : (int8_t)-1;
    return 1;
}

static int cc_parse_function_pointer_signature_depth(cc_state_t *cc,
                                                     uint8_t param_types[CC_MAX_PARAMS],
                                                     int8_t param_struct_indices[CC_MAX_PARAMS],
                                                     int *param_count, int *has_param_types,
                                                     int *is_variadic, int signature_depth) {
    cc_lexer_checkpoint_t checkpoint;
    *param_count = 0;
    *has_param_types = 0;
    *is_variadic = 0;
    memset(param_types, 0, CC_MAX_PARAMS * sizeof(param_types[0]));
    memset(param_struct_indices, -1, CC_MAX_PARAMS * sizeof(param_struct_indices[0]));

    cc_expect(cc, CC_TOK_LPAREN);
    if (cc->error)
        return 0;
    if (cc_lex_peek_type(cc) == CC_TOK_RPAREN) {
        cc_advance(cc); /* C's empty, unprototyped parameter list */
        return 1;
    }

    /* A sole void is a complete zero-parameter prototype. */
    if (cc_lex_peek_type(cc) == CC_TOK_VOID) {
        cc_type_t void_type;
        cc_checkpoint_lexer(cc, &checkpoint);
        void_type = cc_parse_type(cc);
        if (!cc->error && void_type == TYPE_VOID && cc_lex_peek_type(cc) == CC_TOK_RPAREN) {
            cc_advance(cc);
            *has_param_types = 1;
            return 1;
        }
        cc_restore_lexer(cc, &checkpoint);
    }

    while (!cc->error) {
        cc_type_t parameter_type;
        int8_t parameter_struct_index;
        if (cc_lex_peek_type(cc) == CC_TOK_ELLIPSIS) {
            cc_advance(cc);
            *has_param_types = 1;
            *is_variadic = 1;
            cc_expect(cc, CC_TOK_RPAREN);
            return !cc->error;
        }
        if (*param_count >= CC_MAX_PARAMS) {
            cc_error(cc, "too many function-pointer parameters");
            return 0;
        }
        if (!cc_parse_function_pointer_parameter_type(cc, &parameter_type, &parameter_struct_index,
                                                      signature_depth))
            return 0;
        param_types[*param_count] = (uint8_t)parameter_type;
        param_struct_indices[*param_count] = parameter_struct_index;
        (*param_count)++;
        *has_param_types = 1;

        if (cc_lex_peek_type(cc) == CC_TOK_RPAREN) {
            cc_advance(cc);
            return 1;
        }
        cc_expect(cc, CC_TOK_COMMA);
        if (cc->error)
            return 0;
    }
    return 0;
}

static int cc_parse_function_pointer_signature(cc_state_t *cc, uint8_t param_types[CC_MAX_PARAMS],
                                               int8_t param_struct_indices[CC_MAX_PARAMS],
                                               int *param_count, int *has_param_types,
                                               int *is_variadic) {
    return cc_parse_function_pointer_signature_depth(cc, param_types, param_struct_indices,
                                                     param_count, has_param_types, is_variadic, 0);
}

int cc_parse_named_function_pointer_declarator(cc_state_t *cc, cc_type_t return_type,
                                               int return_struct_index, int return_array_count,
                                               uint32_t return_const_qualifiers,
                                               cc_named_function_pointer_declarator_t *declarator) {
    if (!declarator)
        return 0;
    memset(declarator, 0, sizeof(*declarator));
    declarator->signature.return_type = return_type;
    declarator->signature.return_struct_index =
        return_type == TYPE_STRUCT_PTR ? return_struct_index : -1;
    declarator->signature.return_const_qualifiers =
        cc_pointer_result_qualifiers(return_type, return_const_qualifiers);
    memset(declarator->signature.param_struct_indices, -1,
           sizeof(declarator->signature.param_struct_indices));

    cc_expect(cc, CC_TOK_LPAREN);
    if (cc->error)
        return 0;
    cc_expect(cc, CC_TOK_STAR);
    if (cc->error)
        return 0;
    declarator->const_qualifiers = cc_parse_pointer_qualifiers(cc);
    declarator->name = cc_next(cc);
    if (declarator->name.type != CC_TOK_IDENT) {
        cc_error(cc, "expected function pointer name");
        return 0;
    }
    if (cc_match(cc, CC_TOK_LBRACK)) {
        int32_t array_count;
        declarator->array_count = -1;
        if (cc_lex_peek_type(cc) != CC_TOK_RBRACK) {
            if (!cc_parse_const_int_expr(cc, &array_count)) {
                cc_error(cc, "expected raw function-pointer array size");
                return 0;
            }
            if (array_count <= 0) {
                cc_error(cc, "raw function-pointer array size must be positive");
                return 0;
            }
            declarator->array_count = array_count;
        }
        cc_expect(cc, CC_TOK_RBRACK);
        if (cc->error)
            return 0;
        if (cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
            cc_error(cc, "raw function-pointer arrays support one dimension");
            return 0;
        }
    }
    cc_expect(cc, CC_TOK_RPAREN);
    if (cc->error)
        return 0;
    if (return_type == TYPE_STRUCT) {
        cc_error(cc, "function-pointer struct result is not supported; use pointer result");
        return 0;
    }
    if (return_array_count > 0) {
        cc_error(cc, "function-pointer array result is not supported");
        return 0;
    }
    return cc_parse_function_pointer_signature(
        cc, declarator->signature.param_types, declarator->signature.param_struct_indices,
        &declarator->signature.param_count, &declarator->signature.has_param_types,
        &declarator->signature.is_variadic);
}

void cc_apply_named_function_pointer_declarator(
    cc_symbol_t *symbol, const cc_named_function_pointer_declarator_t *declarator) {
    if (!symbol || !declarator)
        return;
    symbol->const_qualifiers = declarator->const_qualifiers;
    symbol->function_pointer_return_type = declarator->signature.return_type;
    symbol->struct_index = declarator->signature.return_struct_index;
    symbol->return_const_qualifiers = declarator->signature.return_const_qualifiers;
    symbol->param_count = declarator->signature.param_count;
    memcpy(symbol->param_types, declarator->signature.param_types, sizeof(symbol->param_types));
    memcpy(symbol->param_struct_indices, declarator->signature.param_struct_indices,
           sizeof(symbol->param_struct_indices));
    symbol->has_param_types = declarator->signature.has_param_types;
    symbol->is_variadic = declarator->signature.is_variadic;
}

static int cc_raw_function_pointer_signatures_equal(cc_state_t *cc,
                                                    const cc_function_pointer_signature_t *left,
                                                    const cc_function_pointer_signature_t *right) {
    int parameter_index;
    if (left->return_type != right->return_type ||
        left->return_struct_index != right->return_struct_index ||
        left->return_const_qualifiers != right->return_const_qualifiers ||
        left->param_count != right->param_count ||
        left->has_param_types != right->has_param_types || left->is_variadic != right->is_variadic)
        return 0;
    for (parameter_index = 0; parameter_index < left->param_count; parameter_index++) {
        if (left->param_types[parameter_index] != right->param_types[parameter_index])
            return 0;
        if (left->param_types[parameter_index] == TYPE_STRUCT_PTR &&
            left->param_struct_indices[parameter_index] !=
                right->param_struct_indices[parameter_index])
            return 0;
        if (left->param_types[parameter_index] == TYPE_FUNC_PTR &&
            !cc_function_pointer_signature_handles_equal(
                cc, left->param_struct_indices[parameter_index],
                right->param_struct_indices[parameter_index]))
            return 0;
        if (left->param_types[parameter_index] != TYPE_STRUCT_PTR &&
            left->param_types[parameter_index] != TYPE_FUNC_PTR &&
            left->param_struct_indices[parameter_index] !=
                right->param_struct_indices[parameter_index])
            return 0;
    }
    return 1;
}

static int
cc_intern_raw_function_pointer_signature(cc_state_t *cc,
                                         const cc_function_pointer_signature_t *signature) {
    int index;
    for (index = 0; index < cc->raw_function_pointer_signature_count; index++) {
        if (cc_raw_function_pointer_signatures_equal(
                cc, &cc->raw_function_pointer_signatures[index], signature))
            return CC_RAW_FUNCTION_POINTER_SIGNATURE_BASE + index;
    }
    if (cc->raw_function_pointer_signature_count >= CC_MAX_RAW_FUNCTION_POINTER_SIGNATURES) {
        cc_error(cc, "too many raw function-pointer signatures");
        return -1;
    }
    index = cc->raw_function_pointer_signature_count++;
    cc->raw_function_pointer_signatures[index] = *signature;
    return CC_RAW_FUNCTION_POINTER_SIGNATURE_BASE + index;
}

int cc_retain_kernel_binding_callback_signature(cc_state_t *cc,
                                                const cc_function_pointer_signature_t *signature) {
    if (!cc)
        return -1;
    if (!cc_validate_kernel_binding_signature(cc, signature))
        return -1;
    return cc_intern_raw_function_pointer_signature(cc, signature);
}

int cc_parse_raw_function_pointer_field(cc_state_t *cc, cc_type_t return_type,
                                        int return_struct_index, int return_array_count,
                                        cc_token_t *field_name, int *signature_handle,
                                        uint32_t *field_qualifiers) {
    cc_named_function_pointer_declarator_t declarator;

    if (!field_name || !signature_handle)
        return 0;
    if (!cc_parse_named_function_pointer_declarator(cc, return_type, return_struct_index,
                                                    return_array_count, *field_qualifiers,
                                                    &declarator))
        return 0;
    if (declarator.array_count != 0) {
        cc_error(cc, "raw function-pointer arrays are not supported; use a callback typedef");
        return 0;
    }
    *field_name = declarator.name;
    *field_qualifiers = declarator.const_qualifiers;
    *signature_handle = cc_intern_raw_function_pointer_signature(cc, &declarator.signature);
    return *signature_handle >= 0;
}

int cc_parse_named_free_function_parameter(cc_state_t *cc, cc_type_t base_type, int struct_index,
                                           int typedef_array_count, uint32_t const_qualifiers,
                                           int typedef_index,
                                           cc_named_parameter_declarator_t *parameter) {
    if (!parameter)
        return 0;
    memset(parameter, 0, sizeof(*parameter));
    parameter->type = base_type;
    parameter->struct_index = struct_index;
    parameter->const_qualifiers = const_qualifiers;
    parameter->function_pointer_signature_handle = typedef_index;

    if (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
        cc_named_function_pointer_declarator_t declarator;
        if (!cc_parse_named_function_pointer_declarator(
                cc, base_type, struct_index, typedef_array_count, const_qualifiers, &declarator))
            return 0;
        if (declarator.array_count != 0) {
            cc_error(cc, "raw function-pointer array parameters are not supported");
            return 0;
        }
        parameter->name = declarator.name;
        parameter->type = TYPE_FUNC_PTR;
        parameter->const_qualifiers = declarator.const_qualifiers;
        parameter->struct_index = declarator.signature.return_struct_index;
        parameter->function_pointer_signature_handle =
            cc_intern_raw_function_pointer_signature(cc, &declarator.signature);
        return parameter->function_pointer_signature_handle >= 0;
    }

    parameter->name = cc_next(cc);
    if (parameter->name.type != CC_TOK_IDENT) {
        cc_error(cc, "expected parameter name");
        return 0;
    }
    parameter->const_qualifiers <<=
        (typedef_array_count > 0 || cc_lex_peek_type(cc) == CC_TOK_LBRACK);
    parameter->type = cc_adjust_array_parameter_declarator(cc, base_type, typedef_array_count);
    return !cc->error;
}

/* Parse the declaration tail after a consumed typedef token. Program parsing
 * requires the terminator; the REPL keeps its existing optional terminator. */
int cc_parse_typedef_declaration(cc_state_t *cc, int require_semicolon) {
    cc_type_t declared_type = cc_parse_type(cc);
    cc_type_t base_type = cc->declarator.base;
    int struct_index = cc->declarator.struct_index;
    int array_count = cc->declarator.array_count;
    uint32_t qualifiers = cc->declarator.const_qualifiers;
    uint32_t base_qualifiers = cc->declarator.base_const_qualifiers;
    int pointer_depth;
    int semicolon_consumed = 0;

    if (cc->error)
        return 0;
    pointer_depth = cc->declarator.pointer_depth;

    if (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
        uint8_t parameter_types[CC_MAX_PARAMS];
        int8_t parameter_struct_indices[CC_MAX_PARAMS];
        int parameter_count;
        int has_parameter_types;
        int is_variadic;
        int alias_index;
        uint32_t return_const_qualifiers = cc_pointer_result_qualifiers(declared_type, qualifiers);
        cc_token_t alias_tok;

        cc_advance(cc);
        cc_expect(cc, CC_TOK_STAR);
        qualifiers = cc_parse_pointer_qualifiers(cc);
        alias_tok = cc_next(cc);
        if (alias_tok.type != CC_TOK_IDENT) {
            cc_error(cc, "expected function-pointer typedef name");
            return 0;
        }
        cc_expect(cc, CC_TOK_RPAREN);
        if (declared_type == TYPE_STRUCT) {
            cc_error(cc, "function-pointer struct result is not supported; use pointer result");
            return 0;
        }
        if (array_count > 0) {
            cc_error(cc, "function-pointer array result is not supported");
            return 0;
        }
        if (!cc_parse_function_pointer_signature(cc, parameter_types, parameter_struct_indices,
                                                 &parameter_count, &has_parameter_types,
                                                 &is_variadic))
            return 0;
        alias_index = cc->typedef_count;
        cc_add_typedef_alias(cc, alias_tok.text, TYPE_FUNC_PTR, struct_index, 0, qualifiers);
        if (cc->error)
            return 0;
        cc->typedef_function_pointer_signature_valid[alias_index] = 1;
        cc->typedef_function_pointer_return_types[alias_index] = declared_type;
        cc->typedef_function_pointer_return_struct_indices[alias_index] =
            declared_type == TYPE_STRUCT_PTR ? struct_index : -1;
        cc->typedef_function_pointer_return_const_qualifiers[alias_index] = return_const_qualifiers;
        cc->typedef_function_pointer_param_counts[alias_index] = parameter_count;
        memcpy(cc->typedef_function_pointer_param_types[alias_index], parameter_types,
               sizeof(parameter_types));
        memcpy(cc->typedef_function_pointer_param_struct_indices[alias_index],
               parameter_struct_indices, sizeof(parameter_struct_indices));
        cc->typedef_function_pointer_has_param_types[alias_index] = has_parameter_types;
        cc->typedef_function_pointer_is_variadic[alias_index] = is_variadic;
        if (require_semicolon)
            cc_expect(cc, CC_TOK_SEMICOLON);
        else if (cc_lex_peek_type(cc) == CC_TOK_SEMICOLON)
            cc_advance(cc);
        return !cc->error;
    }

    while (!cc->error) {
        cc_token_t alias_tok;
        cc_type_t alias_type;
        int alias_array_count;

        while (cc_match(cc, CC_TOK_STAR)) {
            pointer_depth++;
            qualifiers = (qualifiers << 1) | cc_parse_pointer_qualifiers(cc);
        }
        alias_tok = cc_next(cc);
        if (alias_tok.type != CC_TOK_IDENT) {
            semicolon_consumed = alias_tok.type == CC_TOK_SEMICOLON;
            cc_error(cc, "expected typedef alias name");
            break;
        }
        if (pointer_depth > 0 && array_count > 0) {
            cc_error(cc, "pointer to typedef array is not supported");
            break;
        }
        alias_type = cc_apply_pointer_declarator(cc, base_type, pointer_depth);
        if (cc->error)
            break;
        if (!cc_parse_typedef_array_declarator(cc, alias_type, struct_index, array_count,
                                               &alias_array_count))
            break;
        cc_add_typedef_alias(cc, alias_tok.text, alias_type, struct_index, alias_array_count,
                             qualifiers);
        if (cc->error || !cc_match(cc, CC_TOK_COMMA))
            break;
        pointer_depth = 0;
        qualifiers = base_qualifiers;
    }
    if (!cc->error && require_semicolon && !semicolon_consumed)
        cc_expect(cc, CC_TOK_SEMICOLON);
    else if (!cc->error && !require_semicolon && cc_lex_peek_type(cc) == CC_TOK_SEMICOLON)
        cc_advance(cc);
    return !cc->error;
}

typedef enum {
    CC_FP_INITIALIZER_OTHER = 0,
    CC_FP_INITIALIZER_DESIGNATOR,
    CC_FP_INITIALIZER_ZERO,
    CC_FP_INITIALIZER_EXPLICIT_CAST
} cc_function_pointer_initializer_kind_t;

/* Classify the few initializer shapes whose function-pointer meaning the
 * private type model can prove. Grouped designators and zero are retained.
 * A cast through void * deliberately erases the source signature. */
static cc_function_pointer_initializer_kind_t
cc_probe_function_pointer_initializer(cc_state_t *cc, cc_symbol_t **out_target, int list_element) {
    cc_lexer_checkpoint_t checkpoint;
    cc_token_t token;
    cc_symbol_t *target = NULL;
    int grouping_depth = 0;
    int explicit_address = 0;

    *out_target = NULL;

    cc_checkpoint_lexer(cc, &checkpoint);
    while (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
        cc_lex_advance(cc);
        grouping_depth++;
    }

    if (cc_lex_peek_type(cc) == CC_TOK_AMP) {
        cc_lex_advance(cc);
        explicit_address = 1;
        while (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
            cc_lex_advance(cc);
            grouping_depth++;
        }
    }

    token = cc_lex_next(cc);
    if (token.type != CC_TOK_IDENT && token.type != CC_TOK_NUMBER)
        goto done;
    while (grouping_depth > 0) {
        if (cc_lex_advance(cc) != CC_TOK_RPAREN)
            goto done;
        grouping_depth--;
    }
    {
        cc_token_type_t terminator = cc_lex_peek_type(cc);
        if (terminator != CC_TOK_SEMICOLON &&
            !(list_element && (terminator == CC_TOK_COMMA || terminator == CC_TOK_RBRACE)))
            goto done;
    }

    if (!explicit_address && token.type == CC_TOK_NUMBER && token.int_value == 0) {
        cc_restore_lexer(cc, &checkpoint);
        return CC_FP_INITIALIZER_ZERO;
    }
    if (token.type != CC_TOK_IDENT)
        goto done;

    target = cc_sym_find(cc, token.text);
    if (!target ||
        ((target->kind != SYM_FUNC && target->kind != SYM_KERNEL) &&
         !((target->kind == SYM_LOCAL || target->kind == SYM_PARAM || target->kind == SYM_GLOBAL) &&
           target->type == TYPE_FUNC_PTR)))
        goto done;

    cc_restore_lexer(cc, &checkpoint);
    *out_target = target;
    return CC_FP_INITIALIZER_DESIGNATOR;

done:
    cc_restore_lexer(cc, &checkpoint);
    return CC_FP_INITIALIZER_OTHER;
}

static cc_type_t cc_function_pointer_designator_result_type(const cc_symbol_t *target) {
    if (target && target->type == TYPE_FUNC_PTR)
        return target->function_pointer_return_type;
    return target ? target->type : TYPE_VOID;
}

static int cc_function_signature_is_prescan_unknown(const cc_symbol_t *target) {
    return target && target->kind == SYM_FUNC && !target->is_defined && !target->has_param_types &&
           !target->function_signature_is_provisional;
}

int cc_function_pointer_signatures_match(cc_state_t *cc, const cc_symbol_t *left,
                                         const cc_symbol_t *right) {
    cc_type_t left_result;
    cc_type_t right_result;
    int parameter_index;

    if (!left || !right)
        return 0;
    if (cc_function_signature_is_prescan_unknown(left) ||
        cc_function_signature_is_prescan_unknown(right))
        return 1;
    left_result = cc_function_pointer_designator_result_type(left);
    right_result = cc_function_pointer_designator_result_type(right);
    if (left_result != right_result ||
        left->return_const_qualifiers != right->return_const_qualifiers ||
        (left_result == TYPE_STRUCT_PTR && left->struct_index != right->struct_index))
        return 0;
    if (!left->has_param_types || !right->has_param_types)
        return 1;
    if (left->param_count != right->param_count || left->is_variadic != right->is_variadic)
        return 0;
    for (parameter_index = 0; parameter_index < left->param_count; parameter_index++) {
        if (left->param_types[parameter_index] != right->param_types[parameter_index])
            return 0;
        if (left->param_types[parameter_index] == TYPE_STRUCT_PTR &&
            left->param_struct_indices[parameter_index] !=
                right->param_struct_indices[parameter_index])
            return 0;
        if (left->param_types[parameter_index] == TYPE_FUNC_PTR &&
            !cc_function_pointer_signature_handles_match(
                cc, left->param_struct_indices[parameter_index],
                right->param_struct_indices[parameter_index]))
            return 0;
    }
    return 1;
}

static void cc_seed_provisional_function_signature(cc_symbol_t *target,
                                                   const cc_symbol_t *pointer) {
    target->type = pointer->function_pointer_return_type;
    target->struct_index = pointer->struct_index;
    target->return_const_qualifiers = pointer->return_const_qualifiers;
    target->param_count = pointer->param_count;
    memcpy(target->param_types, pointer->param_types, sizeof(target->param_types));
    memcpy(target->param_struct_indices, pointer->param_struct_indices,
           sizeof(target->param_struct_indices));
    target->has_param_types = pointer->has_param_types;
    target->is_variadic = pointer->is_variadic;
    target->function_signature_is_provisional = 1;
}

static int cc_check_function_pointer_value_compatibility(cc_state_t *cc, const cc_symbol_t *pointer,
                                                         const cc_symbol_t *target,
                                                         const char *result_diagnostic,
                                                         const char *parameters_diagnostic) {
    int parameter_index;
    cc_type_t target_result_type;

    if (!pointer || !target)
        return 0;

    /* A prescan-only function has a placeholder result and no parameter
     * metadata. Retain this declaration as a provisional signature, then check
     * it when the real declaration or definition is parsed. */
    if (cc_function_signature_is_prescan_unknown(target))
        return 1;

    target_result_type = cc_function_pointer_designator_result_type(target);
    if (pointer->function_pointer_return_type != target_result_type ||
        pointer->return_const_qualifiers != target->return_const_qualifiers ||
        (target_result_type == TYPE_STRUCT_PTR && pointer->struct_index != target->struct_index)) {
        cc_error(cc, result_diagnostic);
        return 0;
    }

    if (target->kind == SYM_FUNC && target->function_signature_is_provisional &&
        pointer->has_param_types && !target->has_param_types)
        return 1;

    /* An unprototyped destination deliberately erases fixed-parameter metadata.
     * Kernel bindings may also lack a source prototype. Other typed local
     * copies must not silently acquire a signature they did not carry. */
    if (!pointer->has_param_types)
        return 1;
    if (!target->has_param_types) {
        if (target->kind == SYM_KERNEL)
            return 1;
        cc_error(cc, parameters_diagnostic);
        return 0;
    }
    if (pointer->param_count != target->param_count ||
        pointer->is_variadic != target->is_variadic) {
        cc_error(cc, parameters_diagnostic);
        return 0;
    }
    for (parameter_index = 0; parameter_index < pointer->param_count; parameter_index++) {
        if (pointer->param_types[parameter_index] != target->param_types[parameter_index] ||
            (pointer->param_types[parameter_index] == TYPE_STRUCT_PTR &&
             pointer->param_struct_indices[parameter_index] !=
                 target->param_struct_indices[parameter_index]) ||
            (pointer->param_types[parameter_index] == TYPE_FUNC_PTR &&
             !cc_function_pointer_signature_handles_match(
                 cc, pointer->param_struct_indices[parameter_index],
                 target->param_struct_indices[parameter_index]))) {
            cc_error(cc, parameters_diagnostic);
            return 0;
        }
    }
    return 1;
}

static int cc_check_retained_function_pointer_value_compatibility(
    cc_state_t *cc, const cc_symbol_t *destination, int source_signature_handle,
    const char *result_diagnostic, const char *parameters_diagnostic) {
    cc_symbol_t source;

    memset(&source, 0, sizeof(source));
    source.type = TYPE_FUNC_PTR;
    if (!cc_copy_function_pointer_signature_handle(cc, source_signature_handle, &source)) {
        cc_error(cc, "invalid retained function-pointer signature");
        return 0;
    }
    return cc_check_function_pointer_value_compatibility(cc, destination, &source,
                                                         result_diagnostic, parameters_diagnostic);
}

static int cc_check_function_pointer_initializer(cc_state_t *cc, const cc_symbol_t *pointer,
                                                 const cc_symbol_t *target) {
    return cc_check_function_pointer_value_compatibility(
        cc, pointer, target, "function-pointer initializer result does not match declaration",
        "function-pointer initializer parameters do not match declaration");
}

static int cc_apply_function_pointer_initializer(cc_state_t *cc, const cc_symbol_t *pointer,
                                                 cc_symbol_t *target) {
    if (cc_function_signature_is_prescan_unknown(target)) {
        if (!cc_snapshot_program_symbol(cc, target))
            return 0;
        if (!cc_journal_function_signature(cc, target, CC_SIGNATURE_ROLLBACK_PRESCAN_UNKNOWN))
            return 0;
        cc_seed_provisional_function_signature(target, pointer);
        return 1;
    }
    if (target->kind == SYM_FUNC && target->function_signature_is_provisional &&
        pointer->has_param_types && !target->has_param_types) {
        if (!cc_snapshot_program_symbol(cc, target))
            return 0;
        if (!cc_journal_function_signature(cc, target, CC_SIGNATURE_ROLLBACK_UNTYPED_PROVISIONAL))
            return 0;
        target->param_count = pointer->param_count;
        memcpy(target->param_types, pointer->param_types, sizeof(target->param_types));
        memcpy(target->param_struct_indices, pointer->param_struct_indices,
               sizeof(target->param_struct_indices));
        target->has_param_types = 1;
        target->is_variadic = pointer->is_variadic;
    }
    return 1;
}

static int cc_check_function_pointer_initializer_candidates(cc_state_t *cc,
                                                            const cc_symbol_t *pointer,
                                                            cc_symbol_t *const *targets,
                                                            int target_count) {
    int target_index;

    if (target_count <= 0)
        return 0;
    for (target_index = 0; target_index < target_count; target_index++) {
        if (!cc_check_function_pointer_initializer(cc, pointer, targets[target_index]))
            return 0;
    }
    return 1;
}

int cc_apply_function_pointer_initializer_candidates(cc_state_t *cc, const cc_symbol_t *pointer,
                                                     cc_symbol_t *const *targets,
                                                     int target_count) {
    int target_index;
    for (target_index = 0; target_index < target_count; target_index++) {
        if (!cc_apply_function_pointer_initializer(cc, pointer, targets[target_index]))
            return 0;
    }
    return 1;
}

int cc_validate_function_pointer_argument_value(cc_state_t *cc,
                                                int function_pointer_signature_handle) {
    cc_function_pointer_signature_t signature;
    cc_symbol_t expected;
    int target_index;

    if (!cc_get_function_pointer_signature(cc, function_pointer_signature_handle, &signature))
        return 1;
    if (cc->expr.is_null_pointer_constant)
        return 1;
    if (cc->expr.function_signature_erased &&
        (cc_is_object_pointer_type(cc->expr.type) || cc->expr.type == TYPE_FUNC_PTR))
        return 1;
    if (cc->expr.type != TYPE_FUNC_PTR) {
        cc_error(cc,
                 "function-pointer argument requires a function, zero, or explicit pointer cast");
        return 0;
    }

    memset(&expected, 0, sizeof(expected));
    expected.type = TYPE_FUNC_PTR;
    if (!cc_copy_function_pointer_signature_handle(cc, function_pointer_signature_handle,
                                                   &expected))
        return 1;

    if (cc->expr.function_signature_handle >= 0)
        return cc_check_retained_function_pointer_value_compatibility(
            cc, &expected, cc->expr.function_signature_handle,
            "function-pointer argument result does not match parameter type",
            "function-pointer argument parameters do not match parameter type");
    if (cc->expr.function_signature_count <= 0) {
        cc_error(cc,
                 "function-pointer argument requires a function, zero, or explicit pointer cast");
        return 0;
    }

    for (target_index = 0; target_index < cc->expr.function_signature_count; target_index++) {
        if (!cc_check_function_pointer_value_compatibility(
                cc, &expected, cc->expr.function_signature_candidates[target_index],
                "function-pointer argument result does not match parameter type",
                "function-pointer argument parameters do not match parameter type"))
            return 0;
    }
    return cc_apply_function_pointer_initializer_candidates(
        cc, &expected, cc->expr.function_signature_candidates, cc->expr.function_signature_count);
}

static int cc_validate_function_pointer_initializer_value(
    cc_state_t *cc, const cc_symbol_t *pointer,
    cc_function_pointer_initializer_kind_t initializer_kind, cc_symbol_t *const *targets,
    int target_count) {
    if (cc->expr.type == TYPE_FUNC_PTR && cc->expr.function_signature_handle >= 0)
        return cc_check_retained_function_pointer_value_compatibility(
            cc, pointer, cc->expr.function_signature_handle,
            "function-pointer initializer result does not match declaration",
            "function-pointer initializer parameters do not match declaration");
    if (initializer_kind == CC_FP_INITIALIZER_DESIGNATOR)
        return cc_check_function_pointer_initializer_candidates(cc, pointer, targets, target_count);
    if (initializer_kind == CC_FP_INITIALIZER_ZERO)
        return 1;
    if (initializer_kind == CC_FP_INITIALIZER_EXPLICIT_CAST &&
        (cc_is_object_pointer_type(cc->expr.type) || cc->expr.type == TYPE_FUNC_PTR))
        return 1;
    cc_error(cc,
             "function-pointer initializer requires a function, zero, or explicit pointer cast");
    return 0;
}

int cc_validate_function_pointer_assignment_value(cc_state_t *cc, const cc_symbol_t *pointer) {
    int target_index;

    if (cc->expr.is_null_pointer_constant)
        return 1;
    if (cc->expr.function_signature_erased &&
        (cc_is_object_pointer_type(cc->expr.type) || cc->expr.type == TYPE_FUNC_PTR))
        return 1;
    if (cc->expr.type != TYPE_FUNC_PTR) {
        cc_error(cc,
                 "function-pointer assignment requires a function, zero, or explicit pointer cast");
        return 0;
    }
    if (cc->expr.function_signature_handle >= 0) {
        return cc_check_retained_function_pointer_value_compatibility(
            cc, pointer, cc->expr.function_signature_handle,
            "function-pointer assignment result does not match destination",
            "function-pointer assignment parameters do not match destination");
    }
    if (cc->expr.function_signature_count <= 0) {
        cc_error(cc,
                 "function-pointer assignment requires a function, zero, or explicit pointer cast");
        return 0;
    }
    for (target_index = 0; target_index < cc->expr.function_signature_count; target_index++) {
        if (!cc_check_function_pointer_value_compatibility(
                cc, pointer, cc->expr.function_signature_candidates[target_index],
                "function-pointer assignment result does not match destination",
                "function-pointer assignment parameters do not match destination"))
            return 0;
    }
    return 1;
}

int cc_validate_function_pointer_assignment_value_handle(cc_state_t *cc,
                                                         int function_pointer_signature_handle) {
    cc_symbol_t destination;

    memset(&destination, 0, sizeof(destination));
    destination.type = TYPE_FUNC_PTR;
    if (!cc_copy_function_pointer_signature_handle(cc, function_pointer_signature_handle,
                                                   &destination)) {
        cc_error(cc, "invalid function-pointer field signature");
        return 0;
    }
    return cc_validate_function_pointer_assignment_value(cc, &destination);
}

static int cc_parse_global_function_pointer_null_inner(cc_state_t *cc, int depth) {
    cc_token_t token;

    if (depth >= CC_MAX_PARAMS)
        return 0;
    token = cc_lex_peek(cc);
    if (token.type == CC_TOK_NUMBER && token.int_value == 0) {
        cc_advance(cc);
        return 1;
    }
    if (token.type != CC_TOK_LPAREN)
        return 0;

    cc_advance(cc);
    if (cc_lex_peek_type(cc) == CC_TOK_VOID) {
        cc_advance(cc);
        if (!cc_match(cc, CC_TOK_STAR) || !cc_match(cc, CC_TOK_RPAREN))
            return 0;
        return cc_parse_global_function_pointer_null_inner(cc, depth + 1);
    }
    if (!cc_parse_global_function_pointer_null_inner(cc, depth + 1) || !cc_match(cc, CC_TOK_RPAREN))
        return 0;
    return 1;
}

int cc_parse_global_function_pointer_initializer(cc_state_t *cc, cc_symbol_t *pointer,
                                                 uint32_t data_offset, int list_element) {
    cc_symbol_t *target = NULL;
    cc_function_pointer_initializer_kind_t initializer_kind =
        cc_probe_function_pointer_initializer(cc, &target, list_element);

    if (initializer_kind == CC_FP_INITIALIZER_DESIGNATOR && target &&
        (target->kind == SYM_FUNC || target->kind == SYM_KERNEL)) {
        int grouping_depth = 0;

        if (!cc_check_function_pointer_initializer(cc, pointer, target))
            return 0;

        while (cc_match(cc, CC_TOK_LPAREN))
            grouping_depth++;
        if (cc_match(cc, CC_TOK_AMP)) {
            while (cc_match(cc, CC_TOK_LPAREN))
                grouping_depth++;
        }
        if (cc_advance(cc) != CC_TOK_IDENT) {
            cc_error(cc, "expected function name in global initializer");
            return 0;
        }
        while (grouping_depth > 0) {
            cc_expect(cc, CC_TOK_RPAREN);
            grouping_depth--;
        }
        if (cc->error)
            return 0;
        if (!cc_apply_function_pointer_initializer(cc, pointer, target))
            return 0;

        if (target->kind == SYM_KERNEL || target->is_defined) {
            uint32_t target_address = target->kind == SYM_KERNEL
                                          ? target->address
                                          : cc->code_base + (uint32_t)target->offset;
            return cc_patch_data32(cc, data_offset, target_address);
        }

        return cc_record_function_patch(cc, target->name, data_offset, CC_PATCH_DATA_ABSOLUTE);
    }

    if (cc_parse_global_function_pointer_null_inner(cc, 0))
        return 1;
    cc_error(cc, "global function-pointer initializer requires a function or null");
    return 0;
}

/* Raw callback objects with static storage share one data and fixup path.
 * Scalar declarations retain their signature directly on the symbol. Arrays
 * keep an interned handle that survives subscripting and checked calls. */
static int cc_finish_data_backed_declaration(cc_state_t *cc, int require_semicolon) {
    if (require_semicolon)
        cc_expect(cc, CC_TOK_SEMICOLON);
    else if (cc_lex_peek_type(cc) == CC_TOK_SEMICOLON)
        cc_advance(cc);
    return !cc->error;
}

int cc_parse_data_backed_raw_function_pointer_declaration(
    cc_state_t *cc, const cc_named_function_pointer_declarator_t *declarator,
    int require_semicolon) {
    cc_symbol_t *symbol;
    uint32_t data_offset = cc->data_pos;

    if (!declarator || cc->error)
        return 0;

    if (declarator->array_count == 0) {
        symbol = cc_sym_add(cc, declarator->name.text, SYM_GLOBAL, TYPE_FUNC_PTR);
        if (!symbol)
            return 0;
        if (!cc_data_reserve(cc, 4))
            return 0;
        symbol->address = cc->data_base + data_offset;
        cc_apply_named_function_pointer_declarator(symbol, declarator);
        memset(cc->data + data_offset, 0, 4);
        cc->data_pos += 4;
        if (cc_match(cc, CC_TOK_EQ) &&
            !cc_parse_global_function_pointer_initializer(cc, symbol, data_offset, 0))
            return 0;
        return cc_finish_data_backed_declaration(cc, require_semicolon);
    }

    {
        cc_symbol_t pointer_signature;
        int signature_handle = cc_intern_raw_function_pointer_signature(cc, &declarator->signature);
        int declared_count = declarator->array_count;
        int element_count = 0;
        int32_t total_bytes = 0;
        int has_initializer;

        if (signature_handle < 0)
            return 0;
        memset(&pointer_signature, 0, sizeof(pointer_signature));
        memset(pointer_signature.param_struct_indices, -1,
               sizeof(pointer_signature.param_struct_indices));
        cc_apply_named_function_pointer_declarator(&pointer_signature, declarator);

        symbol = cc_sym_add(cc, declarator->name.text, SYM_GLOBAL, TYPE_PTR);
        if (!symbol)
            return 0;
        symbol->address = cc->data_base + data_offset;
        symbol->is_array = 1;
        symbol->const_qualifiers = declarator->const_qualifiers;
        symbol->array_elem_size = 4;
        symbol->array_rank = 1;
        symbol->array_elem_type = TYPE_FUNC_PTR;
        symbol->function_pointer_signature_handle = signature_handle;

        has_initializer = cc_match(cc, CC_TOK_EQ);
        if (!has_initializer && declared_count < 0) {
            cc_error(cc, "unsized raw function-pointer array requires an initializer");
            return 0;
        }

        if (declared_count > 0) {
            if (!cc_checked_array_bytes(cc, declared_count, 4, &total_bytes) ||
                !cc_data_reserve(cc, (uint32_t)total_bytes))
                return 0;
            memset(cc->data + data_offset, 0, (size_t)total_bytes);
            cc->data_pos += (uint32_t)total_bytes;
            symbol->array_object_size = total_bytes;
        }

        if (!has_initializer) {
            return cc_finish_data_backed_declaration(cc, require_semicolon);
        }
        if (!cc_match(cc, CC_TOK_LBRACE)) {
            cc_error(cc, "raw function-pointer array initializer requires braces");
            return 0;
        }
        if (cc_lex_peek_type(cc) == CC_TOK_RBRACE) {
            if (declared_count < 0) {
                cc_error(cc,
                         "unsized raw function-pointer array requires at least one initializer");
                return 0;
            }
            cc_advance(cc);
            return cc_finish_data_backed_declaration(cc, require_semicolon);
        }

        for (;;) {
            uint32_t element_offset;
            if (declared_count > 0 && element_count >= declared_count) {
                cc_error(cc, "too many initializers for raw function-pointer array");
                return 0;
            }
            if (declared_count < 0) {
                if (!cc_data_reserve(cc, 4))
                    return 0;
                memset(cc->data + cc->data_pos, 0, 4);
                cc->data_pos += 4;
            }
            element_offset = data_offset + (uint32_t)element_count * 4u;
            if (!cc_parse_global_function_pointer_initializer(cc, &pointer_signature,
                                                              element_offset, 1))
                return 0;
            element_count++;

            if (cc_match(cc, CC_TOK_COMMA)) {
                if (cc_match(cc, CC_TOK_RBRACE))
                    break;
                continue;
            }
            cc_expect(cc, CC_TOK_RBRACE);
            if (cc->error)
                return 0;
            break;
        }

        if (declared_count < 0) {
            symbol->array_object_size = element_count * 4;
        }
        return cc_finish_data_backed_declaration(cc, require_semicolon);
    }
}

static int cc_parse_function_pointer_local_initializer_value(cc_state_t *cc, cc_symbol_t *pointer,
                                                             int32_t local_slot, int list_element) {
    cc_symbol_t *initializer_targets[CC_MAX_PARAMS];
    int initializer_target_count = 0;

    if (!pointer || cc->error)
        return 0;

    {
        cc_symbol_t *initializer_target;
        cc_function_pointer_initializer_kind_t initializer_kind;
        uint32_t initializer_code_pos = cc->code_pos;
        uint32_t initializer_data_pos = cc->data_pos;
        int initializer_patch_count = cc->patch_count;

        initializer_kind =
            cc_probe_function_pointer_initializer(cc, &initializer_target, list_element);
        cc_parse_expression(cc, 1);
        if (cc->expr.function_signature_erased) {
            initializer_kind = CC_FP_INITIALIZER_EXPLICIT_CAST;
            initializer_target = NULL;
        } else if (cc->expr.is_null_pointer_constant) {
            initializer_kind = CC_FP_INITIALIZER_ZERO;
            initializer_target = NULL;
        } else if (cc->expr.type == TYPE_FUNC_PTR && cc->expr.function_signature_count > 0) {
            initializer_kind = CC_FP_INITIALIZER_DESIGNATOR;
            initializer_target = cc->expr.function_signature_sym;
        }
        if (initializer_kind == CC_FP_INITIALIZER_DESIGNATOR &&
            cc->expr.function_signature_count == 0 && initializer_target)
            cc_set_expr_function_signature(cc, initializer_target);
        if (cc->error || !cc_validate_function_pointer_initializer_value(
                             cc, pointer, initializer_kind, cc->expr.function_signature_candidates,
                             cc->expr.function_signature_count)) {
            cc->code_pos = initializer_code_pos;
            cc->data_pos = initializer_data_pos;
            cc->patch_count = initializer_patch_count;
            return 0;
        }
        if (initializer_kind == CC_FP_INITIALIZER_DESIGNATOR) {
            initializer_target_count = cc->expr.function_signature_count;
            memcpy(initializer_targets, cc->expr.function_signature_candidates,
                   sizeof(*initializer_targets) * (size_t)initializer_target_count);
        }
        cc_emit_store_local(cc, local_slot);
    }

    if (initializer_target_count > 0 &&
        !cc_apply_function_pointer_initializer_candidates(cc, pointer, initializer_targets,
                                                          initializer_target_count))
        return 0;
    return !cc->error;
}

int cc_parse_function_pointer_local_initializer(cc_state_t *cc, cc_symbol_t *pointer,
                                                int32_t local_slot) {
    if (!pointer || cc->error)
        return 0;
    if (!cc_match(cc, CC_TOK_EQ)) {
        cc_emit_mov_eax_imm(cc, 0);
        cc_emit_store_local(cc, local_slot);
        return !cc->error;
    }
    return cc_parse_function_pointer_local_initializer_value(cc, pointer, local_slot, 0);
}

int cc_parse_automatic_raw_function_pointer_array_declaration(
    cc_state_t *cc, const cc_named_function_pointer_declarator_t *declarator) {
    cc_symbol_t pointer_signature;
    cc_symbol_t *symbol;
    int signature_handle;
    int32_t total_bytes;
    int32_t local_slot;
    int element_index;

    if (!declarator || cc->error)
        return 0;
    if (declarator->array_count < 0) {
        cc_error(cc, "automatic raw function-pointer array size is required");
        return 0;
    }
    if (!cc_checked_array_bytes(cc, declarator->array_count, 4, &total_bytes) ||
        !cc_reserve_local_frame(cc, total_bytes, 4, &local_slot))
        return 0;

    signature_handle = cc_intern_raw_function_pointer_signature(cc, &declarator->signature);
    if (signature_handle < 0)
        return 0;

    symbol = cc_sym_add(cc, declarator->name.text, SYM_LOCAL, TYPE_PTR);
    if (!symbol)
        return 0;
    symbol->offset = local_slot;
    symbol->is_array = 1;
    symbol->const_qualifiers = declarator->const_qualifiers;
    symbol->array_elem_size = 4;
    symbol->array_object_size = total_bytes;
    symbol->array_rank = 1;
    symbol->array_elem_type = TYPE_FUNC_PTR;
    symbol->function_pointer_signature_handle = signature_handle;

    memset(&pointer_signature, 0, sizeof(pointer_signature));
    memset(pointer_signature.param_struct_indices, -1,
           sizeof(pointer_signature.param_struct_indices));
    cc_apply_named_function_pointer_declarator(&pointer_signature, declarator);

    for (element_index = 0; element_index < declarator->array_count; element_index++) {
        cc_emit_mov_eax_imm(cc, 0);
        cc_emit_store_local(cc, local_slot + element_index * 4);
    }

    if (!cc_match(cc, CC_TOK_EQ)) {
        cc_expect(cc, CC_TOK_SEMICOLON);
        return !cc->error;
    }
    if (!cc_match(cc, CC_TOK_LBRACE)) {
        cc_error(cc, "automatic raw function-pointer array initializer requires braces");
        return 0;
    }
    if (cc_match(cc, CC_TOK_RBRACE)) {
        cc_expect(cc, CC_TOK_SEMICOLON);
        return !cc->error;
    }

    element_index = 0;
    for (;;) {
        if (element_index >= declarator->array_count) {
            cc_error(cc, "too many initializers for automatic raw function-pointer array");
            return 0;
        }
        if (!cc_parse_function_pointer_local_initializer_value(cc, &pointer_signature,
                                                               local_slot + element_index * 4, 1))
            return 0;
        element_index++;

        if (cc_match(cc, CC_TOK_COMMA)) {
            if (cc_match(cc, CC_TOK_RBRACE))
                break;
            continue;
        }
        cc_expect(cc, CC_TOK_RBRACE);
        if (cc->error)
            return 0;
        break;
    }

    cc_expect(cc, CC_TOK_SEMICOLON);
    return !cc->error;
}
