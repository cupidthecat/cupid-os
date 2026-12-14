/**
 * @file cupidc_frontend_postfix.cc
 * @brief Parse primary and postfix expressions in CupidC.
 *
 * Handles names, literals, member access, indexing, calls and builtins,
 * and checks declared argument types.
 */

#include "cupidc_frontend_internal.h"

ctool_status_t cfront_parse_body_primary(cfront_context_t *context,
                                                cfront_expression_value_t *value_out) {
    const ctool_c_pp_token_t *token = cfront_peek(context);
    ctool_c_expression_t expression;
    ctool_c_binding_t binding;
    ctool_c_block_binding_t block_binding;
    ctool_u32 reference;
    ctool_u32 type;
    ctool_u32 implicit_binding = CTOOL_C_AST_NONE;
    ctool_bool enumerator_constant = CTOOL_FALSE;
    cfront_integer_t enumerator_value = {0ull, CFRONT_INTEGER_SIGNED_32};
    ctool_status_t status;
    cfront_constant_value_clear(value_out);
    if (token == (const ctool_c_pp_token_t *)0) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, token,
                                   "function-body expression is incomplete");
    }
    if (token->kind == CTOOL_C_PP_TOKEN_STRING) {
        return cfront_parse_body_string(context, value_out);
    }
    if (token->kind == CTOOL_C_PP_TOKEN_NUMBER) {
        return cfront_parse_body_integer_constant(context, value_out);
    }
    if (token->kind == CTOOL_C_PP_TOKEN_CHARACTER) {
        return cfront_parse_body_character_constant(context, value_out);
    }
    if (cfront_token_is(token, "__builtin_offsetof") == CTOOL_TRUE) {
        ctool_u32 first_binding = context->block_bindings.count;
        ctool_u32 offset = 0u;
        (void)cfront_advance(context);
        status =
            cfront_parse_offsetof_query(context, token, CTOOL_C_PARSE_DIAG_EXPRESSION, &offset);
        if (status == CTOOL_OK) {
            status = cfront_append_folded_u32_constant(context, token, offset, value_out);
        }
        if (status == CTOOL_OK) {
            status = cfront_attach_expression_block_bindings(
                context, value_out->expression, first_binding,
                context->block_bindings.count - first_binding, 0u, token);
        }
        return status;
    }
    if (cfront_token_is(token, "__builtin_va_start") == CTOOL_TRUE ||
        cfront_token_is(token, "__builtin_va_arg") == CTOOL_TRUE ||
        cfront_token_is(token, "__builtin_va_copy") == CTOOL_TRUE ||
        cfront_token_is(token, "__builtin_va_end") == CTOOL_TRUE) {
        return cfront_parse_variadic_builtin(context, value_out);
    }
    if (cfront_token_is(token, "__atomic_load_n") == CTOOL_TRUE ||
        cfront_token_is(token, "__atomic_store_n") == CTOOL_TRUE ||
        cfront_token_is(token, "__atomic_exchange_n") == CTOOL_TRUE ||
        cfront_token_is(token, "__atomic_fetch_add") == CTOOL_TRUE ||
        cfront_token_is(token, "__atomic_fetch_or") == CTOOL_TRUE) {
        return cfront_parse_atomic_builtin(context, value_out);
    }
    if (cfront_token_is(token, "(") == CTOOL_TRUE) {
        ctool_status_t parenthesized = cfront_enter_syntax(context, token);
        if (parenthesized != CTOOL_OK) {
            return parenthesized;
        }
        (void)cfront_advance(context);
        parenthesized = cfront_parse_body_expression(context, value_out);
        if (parenthesized == CTOOL_OK) {
            parenthesized = cfront_expected(context, ")");
        }
        cfront_leave_syntax(context);
        return parenthesized;
    }
    if (token->kind != CTOOL_C_PP_TOKEN_IDENTIFIER) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   token, "expression form is outside this function-body slice");
    }
    (void)cfront_advance(context);
    if (cfront_find_active_block_binding(context, token->spelling, &block_binding, &reference) ==
        CTOOL_TRUE) {
        if (block_binding.kind == CTOOL_C_BINDING_TYPEDEF) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                       token, "typedef name cannot be used as an expression");
        }
        if (block_binding.kind != CTOOL_C_BINDING_OBJECT &&
            block_binding.kind != CTOOL_C_BINDING_FUNCTION &&
            block_binding.kind != CTOOL_C_BINDING_ENUMERATOR) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                       token, "block binding cannot be used as an expression");
        }
        cfront_expression_init(&expression,
                               block_binding.linkage_binding != CTOOL_C_AST_NONE
                                   ? CTOOL_C_EXPRESSION_IDENTIFIER
                                   : CTOOL_C_EXPRESSION_BLOCK_BINDING,
                               &token->location, &token->physical_location);
        expression.type = block_binding.type;
        expression.reference = block_binding.linkage_binding != CTOOL_C_AST_NONE
                                   ? block_binding.linkage_binding
                                   : reference;
        type = block_binding.type;
        value_out->is_lvalue =
            block_binding.kind == CTOOL_C_BINDING_OBJECT ? CTOOL_TRUE : CTOOL_FALSE;
        value_out->is_bit_field = CTOOL_FALSE;
        value_out->bit_width = 0u;
        value_out->address_forbidden =
            block_binding.storage == CTOOL_C_STORAGE_REGISTER ? CTOOL_TRUE : CTOOL_FALSE;
        if (block_binding.kind == CTOOL_C_BINDING_ENUMERATOR) {
            cfront_integer_type_t integer;
            ctool_bool is_integer = CTOOL_FALSE;
            status = cfront_integer_type(context, block_binding.type, &integer, &is_integer);
            if (status != CTOOL_OK || is_integer == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           token,
                                           "block enumerator expression type is unavailable");
            }
            enumerator_value.bits = block_binding.integer_bits;
            enumerator_value = cfront_integer_convert_to_type(enumerator_value, &integer);
            enumerator_constant = CTOOL_TRUE;
        }
    } else if (cfront_find_active_parameter(context, token->spelling, &reference, &type) ==
               CTOOL_TRUE) {
        ctool_c_parameter_t parameter;
        cfront_expression_init(&expression, CTOOL_C_EXPRESSION_PARAMETER, &token->location,
                               &token->physical_location);
        expression.type = type;
        expression.reference = reference;
        value_out->is_lvalue = CTOOL_TRUE;
        value_out->is_bit_field = CTOOL_FALSE;
        value_out->bit_width = 0u;
        if (cfront_vector_get(&context->parameters, reference, &parameter) != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       token, "parameter expression metadata is unavailable");
        }
        value_out->address_forbidden =
            parameter.storage == CTOOL_C_STORAGE_REGISTER ? CTOOL_TRUE : CTOOL_FALSE;
    } else if (cfront_find_file_binding_index(context, token->spelling, &binding, &reference) ==
                   CTOOL_TRUE &&
               binding.kind != CTOOL_C_BINDING_TYPEDEF) {
        cfront_expression_init(&expression, CTOOL_C_EXPRESSION_IDENTIFIER, &token->location,
                               &token->physical_location);
        expression.type = binding.type;
        expression.reference = reference;
        type = binding.type;
        value_out->is_lvalue = binding.kind == CTOOL_C_BINDING_OBJECT ? CTOOL_TRUE : CTOOL_FALSE;
        value_out->is_bit_field = CTOOL_FALSE;
        value_out->bit_width = 0u;
        value_out->address_forbidden = CTOOL_FALSE;
        if (binding.kind == CTOOL_C_BINDING_ENUMERATOR) {
            cfront_integer_type_t integer;
            ctool_bool is_integer = CTOOL_FALSE;
            status = cfront_integer_type(context, binding.type, &integer, &is_integer);
            if (status != CTOOL_OK || is_integer == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           token, "enumerator expression type is unavailable");
            }
            enumerator_value.bits = binding.integer_bits;
            enumerator_value = cfront_integer_convert_to_type(enumerator_value, &integer);
            enumerator_constant = CTOOL_TRUE;
        }
    } else if (context->request->implicit_function_declarations == CTOOL_TRUE &&
               cfront_peek_is(context, "(") == CTOOL_TRUE) {
        ctool_c_type_node_t function;
        cfront_binding_semantics_t semantics;
        ctool_u32 result_type;
        if (context->constant_evaluation_suppression_depth != 0u) {
            return cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, token,
                "implicit function declaration in an unevaluated expression is "
                "outside the compatibility slice");
        }
        status = cfront_scalar_type(context, CTOOL_C_TYPE_SIGNED_INT, token, &result_type);
        if (status != CTOOL_OK) {
            return status;
        }
        cfront_node_init(&function, CTOOL_C_TYPE_FUNCTION, token);
        function.referenced_type = result_type;
        function.has_prototype = CTOOL_FALSE;
        status = cfront_type_append(context, &function, &type);
        if (status != CTOOL_OK) {
            return status;
        }
        cfront_zero(&semantics, (ctool_u32)sizeof(semantics));
        status = cfront_append_binding(context, CTOOL_C_BINDING_FUNCTION, CTOOL_C_STORAGE_NONE,
                                       token->spelling, type, semantics, token, &token->location,
                                       &token->physical_location, 0ull, CTOOL_FALSE, &reference);
        if (status != CTOOL_OK) {
            return status;
        }
        cfront_block_binding_init(&block_binding, token->spelling, type, CFRONT_STORAGE_NONE,
                                  &token->location, &token->physical_location);
        block_binding.kind = CTOOL_C_BINDING_FUNCTION;
        block_binding.linkage_binding = reference;
        block_binding.implicit_function_declaration = CTOOL_TRUE;
        status = cfront_append_block_binding(context, &block_binding, token, CTOOL_FALSE,
                                             &implicit_binding);
        if (status != CTOOL_OK) {
            return status;
        }
        cfront_expression_init(&expression, CTOOL_C_EXPRESSION_IDENTIFIER, &token->location,
                               &token->physical_location);
        expression.type = type;
        expression.reference = reference;
        value_out->is_lvalue = CTOOL_FALSE;
        value_out->is_bit_field = CTOOL_FALSE;
        value_out->bit_width = 0u;
        value_out->address_forbidden = CTOOL_FALSE;
    } else {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, token,
                                   "expression identifier is not declared");
    }
    status = cfront_append_expression(context, &expression, &value_out->expression);
    if (status == CTOOL_OK) {
        value_out->type = type;
        if (enumerator_constant == CTOOL_TRUE) {
            cfront_constant_integer_set(value_out, enumerator_value);
        }
    }
    if (status == CTOOL_OK && implicit_binding != CTOOL_C_AST_NONE) {
        status = cfront_attach_expression_block_bindings(context, value_out->expression,
                                                         implicit_binding, 1u, 0u, token);
    }
    return status;
}

ctool_status_t cfront_append_conversion_with_reference(cfront_context_t *context,
                                                              ctool_c_conversion_kind_t conversion,
                                                              ctool_u32 target_type,
                                                              ctool_u32 reference,
                                                              cfront_expression_value_t *value) {
    ctool_c_expression_t child;
    ctool_c_expression_t expression;
    ctool_bool preserve_static_address =
        conversion == CTOOL_C_CONVERSION_ARRAY_TO_POINTER ||
                conversion == CTOOL_C_CONVERSION_FUNCTION_TO_POINTER ||
                conversion == CTOOL_C_CONVERSION_QUALIFICATION ||
                conversion == CTOOL_C_CONVERSION_POINTER
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    ctool_bool static_address_known = value->static_address_known;
    ctool_c_initializer_address_kind_t static_address_kind = value->static_address_kind;
    ctool_u32 static_address_binding = value->static_address_binding;
    ctool_i32 static_address_addend = value->static_address_addend;
    ctool_u32 first_child;
    ctool_status_t status = cfront_vector_get(&context->expressions, value->expression, &child);
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context),
                                   "expression conversion child is unavailable");
    }
    if (conversion == CTOOL_C_CONVERSION_NULL_POINTER &&
        cfront_is_null_pointer_constant(value) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context),
                                   "null pointer conversion lacks constant provenance");
    }
    status = cfront_vector_append(&context->expression_children, &value->expression, &first_child);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    cfront_expression_init(&expression, CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION, &child.location,
                           &child.physical_location);
    expression.type = target_type;
    expression.first_child = first_child;
    expression.child_count = 1u;
    expression.conversion = conversion;
    expression.reference = reference;
    if (conversion == CTOOL_C_CONVERSION_NULL_POINTER &&
        cfront_is_null_pointer_constant(value) == CTOOL_TRUE) {
        expression.semantic_flags = CTOOL_C_EXPRESSION_SEMANTIC_NULL_POINTER_CONSTANT;
    }
    status = cfront_append_expression(context, &expression, &value->expression);
    if (status == CTOOL_OK) {
        value->type = target_type;
        value->is_lvalue = CTOOL_FALSE;
        value->is_bit_field = CTOOL_FALSE;
        value->bit_width = 0u;
        value->address_forbidden = CTOOL_FALSE;
        cfront_static_address_clear(value);
        if (conversion == CTOOL_C_CONVERSION_INTEGER_PROMOTION ||
            conversion == CTOOL_C_CONVERSION_USUAL_ARITHMETIC ||
            conversion == CTOOL_C_CONVERSION_ASSIGNMENT) {
            status = cfront_constant_integer_convert(context, target_type, value);
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
        } else {
            cfront_constant_value_clear(value);
        }
        if (status == CTOOL_OK && preserve_static_address == CTOOL_TRUE &&
            static_address_known == CTOOL_TRUE) {
            value->static_address_known = CTOOL_TRUE;
            value->static_address_kind = static_address_kind;
            value->static_address_binding = static_address_binding;
            value->static_address_addend = static_address_addend;
        }
    }
    return status;
}

ctool_status_t cfront_append_conversion(cfront_context_t *context,
                                               ctool_c_conversion_kind_t conversion,
                                               ctool_u32 target_type,
                                               cfront_expression_value_t *value) {
    return cfront_append_conversion_with_reference(context, conversion, target_type,
                                                   CTOOL_C_AST_NONE, value);
}

ctool_status_t cfront_append_one_child_expression(
    cfront_context_t *context, ctool_c_expression_kind_t kind,
    ctool_c_expression_operator_t operation, const ctool_c_pp_token_t *operator_token,
    ctool_u32 result_type, ctool_u32 reference, ctool_bool is_lvalue, ctool_bool is_bit_field,
    ctool_u32 bit_width, ctool_bool address_forbidden, cfront_expression_value_t *operand) {
    ctool_c_expression_t expression;
    ctool_bool preserve_static_address =
        kind == CTOOL_C_EXPRESSION_UNARY && (operation == CTOOL_C_EXPRESSION_OPERATOR_ADDRESS ||
                                             operation == CTOOL_C_EXPRESSION_OPERATOR_DEREFERENCE)
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    ctool_bool static_address_known = operand->static_address_known;
    ctool_c_initializer_address_kind_t static_address_kind = operand->static_address_kind;
    ctool_u32 static_address_binding = operand->static_address_binding;
    ctool_i32 static_address_addend = operand->static_address_addend;
    ctool_u32 child = operand->expression;
    ctool_u32 first_child;
    ctool_status_t status =
        cfront_vector_append(&context->expression_children, &child, &first_child);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    cfront_expression_init(&expression, kind, &operator_token->location,
                           &operator_token->physical_location);
    expression.type = result_type;
    expression.first_child = first_child;
    expression.child_count = 1u;
    expression.operation = operation;
    expression.reference = reference;
    status = cfront_append_expression(context, &expression, &operand->expression);
    if (status == CTOOL_OK) {
        operand->type = result_type;
        operand->is_lvalue = is_lvalue;
        operand->is_bit_field = is_bit_field;
        operand->bit_width = bit_width;
        operand->address_forbidden = address_forbidden;
        cfront_constant_value_clear(operand);
        if (preserve_static_address == CTOOL_TRUE && static_address_known == CTOOL_TRUE) {
            operand->static_address_known = CTOOL_TRUE;
            operand->static_address_kind = static_address_kind;
            operand->static_address_binding = static_address_binding;
            operand->static_address_addend = static_address_addend;
        }
    }
    return status;
}

ctool_status_t cfront_set_expression_conversion(cfront_context_t *context,
                                                       ctool_u32 expression_index,
                                                       ctool_c_conversion_kind_t conversion,
                                                       const ctool_c_pp_token_t *token) {
    ctool_c_expression_t expression;
    ctool_status_t status;
    if (expression_index >= context->expressions.count ||
        cfront_vector_get(&context->expressions, expression_index, &expression) != CTOOL_OK ||
        expression.conversion != CTOOL_C_CONVERSION_NONE) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "expression conversion cannot be published");
    }
    expression.conversion = conversion;
    status = cfront_vector_replace(context, &context->expressions, expression_index, &expression);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t cfront_pointer_type_at(cfront_context_t *context, ctool_u32 referenced,
                                             const ctool_c_pp_token_t *token, ctool_u32 *type_out) {
    ctool_c_type_node_t pointer;
    cfront_node_init(&pointer, CTOOL_C_TYPE_POINTER, token);
    pointer.referenced_type = referenced;
    return cfront_type_append(context, &pointer, type_out);
}

ctool_status_t cfront_builtin_va_list_type(cfront_context_t *context,
                                                  const ctool_c_pp_token_t *token,
                                                  ctool_u32 *type_out) {
    ctool_u32 character_type;
    ctool_status_t status;
    if (context->builtin_va_list_type != CFRONT_NONE) {
        *type_out = context->builtin_va_list_type;
        return CTOOL_OK;
    }
    status = cfront_scalar_type(context, CTOOL_C_TYPE_CHAR, token, &character_type);
    if (status == CTOOL_OK) {
        status =
            cfront_pointer_type_at(context, character_type, token, &context->builtin_va_list_type);
    }
    if (status == CTOOL_OK) {
        *type_out = context->builtin_va_list_type;
    }
    return status;
}

static ctool_status_t cfront_pointer_conversion_type(cfront_context_t *context,
                                                     ctool_u32 referenced,
                                                     const ctool_c_expression_t *source,
                                                     ctool_u32 *type_out) {
    ctool_c_type_node_t pointer;
    cfront_zero(&pointer, (ctool_u32)sizeof(pointer));
    pointer.kind = CTOOL_C_TYPE_POINTER;
    pointer.location = source->location;
    pointer.physical_location = source->physical_location;
    pointer.referenced_type = referenced;
    pointer.array_bound_kind = CTOOL_C_ARRAY_FIXED;
    pointer.record_kind = CTOOL_C_RECORD_STRUCT;
    return cfront_type_append(context, &pointer, type_out);
}

ctool_status_t cfront_unqualified_type_preserving_alignments(cfront_context_t *context,
                                                                    ctool_u32 source_type,
                                                                    ctool_u32 *type_out) {
    cfront_vector_t alignments;
    cfront_type_ref_t reference;
    cfront_type_view_t view;
    ctool_u32 result = source_type;
    ctool_bool has_qualifiers = CTOOL_FALSE;
    ctool_status_t status;
    cfront_zero(&alignments, (ctool_u32)sizeof(alignments));
    status = cfront_vector_open(context, &alignments, (ctool_u32)sizeof(ctool_c_type_node_t));
    reference.type = source_type;
    reference.qualifiers = 0u;
    while (status == CTOOL_OK) {
        status = cfront_type_view(context, reference, CTOOL_FALSE, &view);
        if (status != CTOOL_OK) {
            break;
        }
        if (view.qualifiers != 0u) {
            has_qualifiers = CTOOL_TRUE;
        }
        if (view.node.kind != CTOOL_C_TYPE_ALIGNED) {
            break;
        }
        status = cfront_vector_append(&alignments, &view.node, (ctool_u32 *)0);
        reference.type = view.node.referenced_type;
        reference.qualifiers = 0u;
    }
    if (status == CTOOL_OK && has_qualifiers == CTOOL_TRUE) {
        status =
            cfront_materialize_view_without_qualifiers(context, &view, CTOOL_C_QUAL_ALL, &result);
    }
    while (status == CTOOL_OK && has_qualifiers == CTOOL_TRUE && alignments.count != 0u) {
        ctool_c_type_node_t alignment;
        status = cfront_vector_get(&alignments, alignments.count - 1u, &alignment);
        if (status == CTOOL_OK) {
            status = cfront_vector_rewind(&alignments, alignments.count - 1u);
        }
        if (status == CTOOL_OK) {
            alignment.referenced_type = result;
            alignment.qualifiers = 0u;
            status = cfront_type_append(context, &alignment, &result);
        }
    }
    cfront_vector_close(&alignments);
    if (status == CTOOL_OK) {
        *type_out = result;
    }
    return status;
}

ctool_status_t cfront_apply_default_conversion(cfront_context_t *context,
                                                      cfront_expression_value_t *value) {
    ctool_c_expression_t source;
    ctool_c_type_node_t node;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 target_type;
    ctool_status_t status = cfront_vector_get(&context->expressions, value->expression, &source);
    if (status == CTOOL_OK) {
        status = cfront_underlying_type(context, value->type, &base, &qualifiers, &node);
    }
    (void)base;
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context),
                                   "expression conversion type is unavailable");
    }
    if (node.kind == CTOOL_C_TYPE_ARRAY) {
        ctool_c_pp_token_t source_token;
        ctool_u32 referenced = node.referenced_type;
        cfront_zero(&source_token, (ctool_u32)sizeof(source_token));
        source_token.location = source.location;
        source_token.physical_location = source.physical_location;
        status = cfront_qualified_type(context, referenced, qualifiers, &source_token, &referenced);
        if (status == CTOOL_OK) {
            status = cfront_pointer_conversion_type(context, referenced, &source, &target_type);
        }
        return status == CTOOL_OK
                   ? cfront_append_conversion(context, CTOOL_C_CONVERSION_ARRAY_TO_POINTER,
                                              target_type, value)
                   : cfront_storage_failure(context, status);
    }
    if (node.kind == CTOOL_C_TYPE_FUNCTION) {
        status = cfront_pointer_conversion_type(context, value->type, &source, &target_type);
        return status == CTOOL_OK
                   ? cfront_append_conversion(context, CTOOL_C_CONVERSION_FUNCTION_TO_POINTER,
                                              target_type, value)
                   : cfront_storage_failure(context, status);
    }
    if (value->is_lvalue == CTOOL_TRUE) {
        status = cfront_unqualified_type_preserving_alignments(context, value->type, &target_type);
        if (status != CTOOL_OK) {
            if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
                status == CTOOL_ERR_NO_MEMORY) {
                return cfront_storage_failure(context, status);
            }
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "lvalue conversion type is unavailable");
        }
        return cfront_append_conversion(context, CTOOL_C_CONVERSION_LVALUE_TO_VALUE, target_type,
                                        value);
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_variadic_cursor_type_matches(cfront_context_t *context, ctool_u32 type,
                                                          ctool_bool *matches_out,
                                                          ctool_bool *atomic_out) {
    ctool_c_type_node_t pointer;
    ctool_c_type_node_t character;
    ctool_u32 pointer_base;
    ctool_u32 pointer_qualifiers;
    ctool_u32 character_base;
    ctool_u32 character_qualifiers;
    ctool_status_t status;
    *matches_out = CTOOL_FALSE;
    *atomic_out = CTOOL_FALSE;
    status = cfront_underlying_type(context, type, &pointer_base, &pointer_qualifiers, &pointer);
    (void)pointer_base;
    if (status != CTOOL_OK || pointer.kind != CTOOL_C_TYPE_POINTER) {
        return status;
    }
    if (((pointer_qualifiers | pointer.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u) {
        *atomic_out = CTOOL_TRUE;
    }
    status = cfront_underlying_type(context, pointer.referenced_type, &character_base,
                                    &character_qualifiers, &character);
    (void)character_base;
    if (status == CTOOL_OK && character.kind == CTOOL_C_TYPE_CHAR &&
        (character_qualifiers | character.qualifiers) == 0u) {
        *matches_out = CTOOL_TRUE;
    }
    return status;
}

static ctool_status_t cfront_validate_variadic_cursor(cfront_context_t *context,
                                                      const ctool_c_pp_token_t *builtin_token,
                                                      const cfront_expression_value_t *cursor,
                                                      ctool_bool require_modifiable) {
    ctool_bool matches = CTOOL_FALSE;
    ctool_bool atomic = CTOOL_FALSE;
    ctool_bool modifiable = CTOOL_FALSE;
    ctool_status_t status =
        cfront_variadic_cursor_type_matches(context, cursor->type, &matches, &atomic);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (matches == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   builtin_token,
                                   "variadic builtin requires a __builtin_va_list cursor");
    }
    if (atomic == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   builtin_token,
                                   "atomic variadic cursors are outside this ABI slice");
    }
    if (cursor->is_lvalue == CTOOL_FALSE || cursor->is_bit_field == CTOOL_TRUE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, builtin_token,
            require_modifiable == CTOOL_TRUE ? "variadic cursor requires a modifiable lvalue"
                                             : "variadic cursor requires an lvalue");
    }
    if (require_modifiable == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    status = cfront_type_is_modifiable_object(context, cursor->type, &modifiable);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    return modifiable == CTOOL_TRUE
               ? CTOOL_OK
               : cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                     builtin_token, "variadic cursor requires a modifiable lvalue");
}

static ctool_status_t
cfront_validate_variadic_argument_type(cfront_context_t *context,
                                       const ctool_c_pp_token_t *builtin_token, ctool_u32 type) {
    cfront_integer_type_t integer = {0};
    ctool_c_type_node_t node;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_status_t status = cfront_underlying_type(context, type, &base, &qualifiers, &node);
    (void)base;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (((qualifiers | node.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   builtin_token,
                                   "atomic variadic argument reads are outside this ABI slice");
    }
    if (node.kind == CTOOL_C_TYPE_RECORD &&
        (node.record_kind == CTOOL_C_RECORD_STRUCT || node.record_kind == CTOOL_C_RECORD_UNION)) {
        return node.record_complete == CTOOL_TRUE
                   ? CTOOL_OK
                   : cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                         builtin_token, "va_arg requires a complete record type");
    }
    if (node.kind == CTOOL_C_TYPE_DOUBLE || node.kind == CTOOL_C_TYPE_LONG_DOUBLE) {
        return CTOOL_OK;
    }
    if (node.kind == CTOOL_C_TYPE_FLOAT) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION, builtin_token,
            "va_arg of float is invalid because float arguments are promoted "
            "to double");
    }
    if (node.kind == CTOOL_C_TYPE_POINTER || node.kind == CTOOL_C_TYPE_SIGNED_INT ||
        node.kind == CTOOL_C_TYPE_UNSIGNED_INT || node.kind == CTOOL_C_TYPE_SIGNED_LONG ||
        node.kind == CTOOL_C_TYPE_UNSIGNED_LONG || node.kind == CTOOL_C_TYPE_SIGNED_LONG_LONG ||
        node.kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG) {
        return CTOOL_OK;
    }
    if (node.kind == CTOOL_C_TYPE_ENUM) {
        status = cfront_integer_type(context, type, &integer, &is_integer);
        if (status != CTOOL_OK || is_integer == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       builtin_token, "variadic enum argument type is unavailable");
        }
        if (integer.width == 32u || integer.width == 64u) {
            return CTOOL_OK;
        }
    }
    return cfront_emit_failure(
        context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, builtin_token,
        "variadic argument reads support complete structures and unions, double, long double, "
        "4-byte pointers, and 4-byte or 8-byte integers");
}

ctool_status_t cfront_parse_variadic_builtin(cfront_context_t *context,
                                                    cfront_expression_value_t *value_out) {
    const ctool_c_pp_token_t *builtin_token = cfront_peek(context);
    ctool_c_expression_kind_t kind;
    cfront_expression_value_t cursor;
    cfront_expression_value_t second;
    ctool_c_expression_t expression;
    ctool_u32 argument_type = CTOOL_C_TYPE_NONE;
    ctool_u32 result_type = CTOOL_C_TYPE_NONE;
    ctool_u32 first_child = CTOOL_C_AST_NONE;
    ctool_u32 child_count = 1u;
    ctool_u32 first_binding = CTOOL_C_AST_NONE;
    ctool_u32 binding_count = 0u;
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    ctool_status_t status;

    if (context->request->gnu_extensions == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   builtin_token, "variadic builtins require GNU extensions");
    }
    if (cfront_token_is(builtin_token, "__builtin_va_start") == CTOOL_TRUE) {
        kind = CTOOL_C_EXPRESSION_VARIADIC_START;
    } else if (cfront_token_is(builtin_token, "__builtin_va_arg") == CTOOL_TRUE) {
        kind = CTOOL_C_EXPRESSION_VARIADIC_ARGUMENT;
    } else if (cfront_token_is(builtin_token, "__builtin_va_copy") == CTOOL_TRUE) {
        kind = CTOOL_C_EXPRESSION_VARIADIC_COPY;
    } else {
        kind = CTOOL_C_EXPRESSION_VARIADIC_END;
    }
    cfront_zero(&cursor, (ctool_u32)sizeof(cursor));
    cfront_zero(&second, (ctool_u32)sizeof(second));
    status = cfront_enter_syntax(context, builtin_token);
    if (status != CTOOL_OK) {
        return status;
    }
    (void)cfront_advance(context);
    status = cfront_expected(context, "(");
    if (status == CTOOL_OK) {
        status = cfront_parse_body_assignment(context, &cursor);
    }
    if (status == CTOOL_OK && kind != CTOOL_C_EXPRESSION_VARIADIC_END) {
        status = cfront_expected(context, ",");
    }
    if (status == CTOOL_OK && kind == CTOOL_C_EXPRESSION_VARIADIC_ARGUMENT) {
        first_binding = context->block_bindings.count;
        status = cfront_parse_type_name(context, &argument_type);
        binding_count = context->block_bindings.count - first_binding;
    } else if (status == CTOOL_OK && kind != CTOOL_C_EXPRESSION_VARIADIC_END) {
        status = cfront_parse_body_assignment(context, &second);
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ")");
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_variadic_cursor(context, builtin_token, &cursor, CTOOL_TRUE);
    }
    if (status == CTOOL_OK && kind == CTOOL_C_EXPRESSION_VARIADIC_START) {
        ctool_c_type_node_t function;
        ctool_c_expression_t last;
        ctool_u32 function_base;
        ctool_u32 function_qualifiers;
        status = cfront_underlying_type(context, context->active_function_type, &function_base,
                                        &function_qualifiers, &function);
        (void)function_base;
        (void)function_qualifiers;
        if (status != CTOOL_OK || function.kind != CTOOL_C_TYPE_FUNCTION) {
            status =
                cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                    builtin_token, "active variadic function type is unavailable");
        } else if (function.variadic == CTOOL_FALSE) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                         builtin_token,
                                         "__builtin_va_start requires a variadic function");
        } else if (function.parameter_count == 0u ||
                   cfront_vector_get(&context->expressions, second.expression, &last) != CTOOL_OK ||
                   last.kind != CTOOL_C_EXPRESSION_PARAMETER ||
                   last.reference != function.first_parameter + function.parameter_count - 1u) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                         builtin_token,
                                         "__builtin_va_start requires the final named parameter");
        }
    }
    if (status == CTOOL_OK && kind == CTOOL_C_EXPRESSION_VARIADIC_COPY) {
        status = cfront_validate_variadic_cursor(context, builtin_token, &second, CTOOL_FALSE);
        if (status == CTOOL_OK) {
            status = cfront_apply_default_conversion(context, &second);
        }
    }
    if (status == CTOOL_OK && kind == CTOOL_C_EXPRESSION_VARIADIC_ARGUMENT) {
        status = cfront_validate_variadic_argument_type(context, builtin_token, argument_type);
    }
    if (status == CTOOL_OK && kind == CTOOL_C_EXPRESSION_VARIADIC_ARGUMENT) {
        result_type = argument_type;
    } else if (status == CTOOL_OK) {
        status = cfront_scalar_type(context, CTOOL_C_TYPE_VOID, builtin_token, &result_type);
    }
    if (status == CTOOL_OK) {
        status =
            cfront_vector_append(&context->expression_children, &cursor.expression, &first_child);
    }
    if (status == CTOOL_OK &&
        (kind == CTOOL_C_EXPRESSION_VARIADIC_START || kind == CTOOL_C_EXPRESSION_VARIADIC_COPY)) {
        status =
            cfront_vector_append(&context->expression_children, &second.expression, (ctool_u32 *)0);
        child_count = 2u;
    }
    if (status == CTOOL_OK) {
        cfront_expression_init(&expression, kind, &builtin_token->location,
                               &builtin_token->physical_location);
        expression.type = result_type;
        expression.first_child = first_child;
        expression.child_count = child_count;
        status = cfront_append_expression(context, &expression, &value_out->expression);
    }
    if (status == CTOOL_OK && kind == CTOOL_C_EXPRESSION_VARIADIC_ARGUMENT) {
        status = cfront_attach_expression_block_bindings(
            context, value_out->expression, first_binding, binding_count, 1u, builtin_token);
    }
    if (status == CTOOL_OK) {
        value_out->type = result_type;
        value_out->is_lvalue = CTOOL_FALSE;
        value_out->is_bit_field = CTOOL_FALSE;
        value_out->bit_width = 0u;
        value_out->address_forbidden = CTOOL_FALSE;
        cfront_constant_value_clear(value_out);
    }
    cfront_leave_syntax(context);
    if (status != CTOOL_OK && (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
                               status == CTOOL_ERR_NO_MEMORY)) {
        return ctool_job_diagnostic_count(context->job) == diagnostic_count
                   ? cfront_storage_failure(context, status)
                   : status;
    }
    return status;
}

ctool_bool cfront_atomic_order_valid(ctool_c_expression_kind_t kind, ctool_u32 order) {
    if (order > 5u) {
        return CTOOL_FALSE;
    }
    if (kind == CTOOL_C_EXPRESSION_ATOMIC_LOAD) {
        return order == 0u || order == 1u || order == 2u || order == 5u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (kind == CTOOL_C_EXPRESSION_ATOMIC_STORE) {
        return order == 0u || order == 3u || order == 5u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

static ctool_status_t cfront_atomic_object_type(cfront_context_t *context,
                                                const ctool_c_pp_token_t *builtin_token,
                                                ctool_c_expression_kind_t kind,
                                                cfront_expression_value_t *pointer,
                                                ctool_u32 *object_type_out) {
    ctool_c_type_node_t pointer_node;
    ctool_c_type_node_t object_node;
    ctool_c_type_layout_t layout;
    cfront_integer_type_t integer;
    ctool_u32 pointer_base;
    ctool_u32 pointer_qualifiers;
    ctool_u32 object_base;
    ctool_u32 object_qualifiers;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_status_t status = cfront_apply_default_conversion(context, pointer);
    if (status == CTOOL_OK) {
        status = cfront_underlying_type(context, pointer->type, &pointer_base, &pointer_qualifiers,
                                        &pointer_node);
    }
    (void)pointer_base;
    (void)pointer_qualifiers;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (pointer_node.kind != CTOOL_C_TYPE_POINTER) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   builtin_token,
                                   "GNU atomic builtin requires a pointer to an integer object");
    }
    status = cfront_underlying_type(context, pointer_node.referenced_type, &object_base,
                                    &object_qualifiers, &object_node);
    if (status == CTOOL_OK) {
        object_qualifiers |= object_node.qualifiers;
        status = cfront_integer_type(context, object_base, &integer, &is_integer);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (is_integer == CTOOL_FALSE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION, builtin_token,
            "GNU atomic builtin object type is outside the represented integer "
            "slice");
    }
    if (kind != CTOOL_C_EXPRESSION_ATOMIC_LOAD && (object_qualifiers & CTOOL_C_QUAL_CONST) != 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   builtin_token, "GNU atomic write requires a non-const object");
    }
    if (kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_ADD && object_node.kind == CTOOL_C_TYPE_BOOL) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   builtin_token,
                                   "__atomic_fetch_add does not accept a Boolean object");
    }
    if (kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_OR && object_node.kind == CTOOL_C_TYPE_BOOL) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   builtin_token,
                                   "__atomic_fetch_or does not accept a Boolean object");
    }
    status = cfront_layout_query_now(context, object_base, (const cfront_vector_t *)0,
                                     builtin_token, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                     "GNU atomic builtin requires a complete object", &layout,
                                     (ctool_u32 *)0, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    if (layout.is_integer == CTOOL_FALSE ||
        (layout.size != 1u && layout.size != 2u && layout.size != 4u)) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   builtin_token,
                                   "GNU atomic builtin requires a represented 1-, 2-, or 4-byte "
                                   "integer object");
    }
    *object_type_out = object_base;
    return CTOOL_OK;
}

ctool_status_t cfront_parse_atomic_builtin(cfront_context_t *context,
                                                  cfront_expression_value_t *value_out) {
    const ctool_c_pp_token_t *builtin_token = cfront_peek(context);
    ctool_c_expression_kind_t kind;
    cfront_expression_value_t pointer;
    cfront_expression_value_t value;
    cfront_integer_t order = {0ull, CFRONT_INTEGER_SIGNED_32};
    ctool_c_expression_t expression;
    ctool_u32 object_type = CTOOL_C_TYPE_NONE;
    ctool_u32 result_type = CTOOL_C_TYPE_NONE;
    ctool_u32 first_child = CTOOL_C_AST_NONE;
    ctool_u32 child_count;
    ctool_u32 order_value = 0u;
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    ctool_status_t status;

    if (context->request->gnu_extensions == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   builtin_token, "atomic builtins require GNU extensions");
    }
    if (cfront_token_is(builtin_token, "__atomic_load_n") == CTOOL_TRUE) {
        kind = CTOOL_C_EXPRESSION_ATOMIC_LOAD;
    } else if (cfront_token_is(builtin_token, "__atomic_store_n") == CTOOL_TRUE) {
        kind = CTOOL_C_EXPRESSION_ATOMIC_STORE;
    } else if (cfront_token_is(builtin_token, "__atomic_exchange_n") == CTOOL_TRUE) {
        kind = CTOOL_C_EXPRESSION_ATOMIC_EXCHANGE;
    } else if (cfront_token_is(builtin_token, "__atomic_fetch_add") == CTOOL_TRUE) {
        kind = CTOOL_C_EXPRESSION_ATOMIC_FETCH_ADD;
    } else {
        kind = CTOOL_C_EXPRESSION_ATOMIC_FETCH_OR;
    }
    child_count = kind == CTOOL_C_EXPRESSION_ATOMIC_LOAD ? 1u : 2u;
    cfront_zero(&pointer, (ctool_u32)sizeof(pointer));
    cfront_zero(&value, (ctool_u32)sizeof(value));
    status = cfront_enter_syntax(context, builtin_token);
    if (status != CTOOL_OK) {
        return status;
    }
    (void)cfront_advance(context);
    status = cfront_expected(context, "(");
    if (status == CTOOL_OK) {
        status = cfront_parse_body_assignment(context, &pointer);
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ",");
    }
    if (status == CTOOL_OK && kind != CTOOL_C_EXPRESSION_ATOMIC_LOAD) {
        status = cfront_parse_body_assignment(context, &value);
    }
    if (status == CTOOL_OK && kind != CTOOL_C_EXPRESSION_ATOMIC_LOAD) {
        status = cfront_expected(context, ",");
    }
    if (status == CTOOL_OK) {
        status = cfront_parse_constant_conditional(context, &order);
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ")");
    }
    if (status == CTOOL_OK) {
        status = cfront_atomic_object_type(context, builtin_token, kind, &pointer, &object_type);
    }
    if (status == CTOOL_OK && kind != CTOOL_C_EXPRESSION_ATOMIC_LOAD) {
        status = cfront_apply_assignment_conversion(
            context, object_type, builtin_token,
            "GNU atomic value is not assignment-compatible with its object", &value);
    }
    if (status == CTOOL_OK) {
        order_value = (ctool_u32)order.bits;
        if (order.bits > 5ull || cfront_atomic_order_valid(kind, order_value) == CTOOL_FALSE) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                         builtin_token,
                                         "GNU atomic memory order is invalid for this operation");
        }
    }
    if (status == CTOOL_OK && kind == CTOOL_C_EXPRESSION_ATOMIC_STORE) {
        status = cfront_scalar_type(context, CTOOL_C_TYPE_VOID, builtin_token, &result_type);
    } else if (status == CTOOL_OK) {
        result_type = object_type;
    }
    if (status == CTOOL_OK) {
        status =
            cfront_vector_append(&context->expression_children, &pointer.expression, &first_child);
    }
    if (status == CTOOL_OK && kind != CTOOL_C_EXPRESSION_ATOMIC_LOAD) {
        status =
            cfront_vector_append(&context->expression_children, &value.expression, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        cfront_expression_init(&expression, kind, &builtin_token->location,
                               &builtin_token->physical_location);
        expression.type = result_type;
        expression.first_child = first_child;
        expression.child_count = child_count;
        expression.integer_bits = order_value;
        status = cfront_append_expression(context, &expression, &value_out->expression);
    }
    if (status == CTOOL_OK) {
        value_out->type = result_type;
        value_out->is_lvalue = CTOOL_FALSE;
        value_out->is_bit_field = CTOOL_FALSE;
        value_out->bit_width = 0u;
        value_out->address_forbidden = CTOOL_FALSE;
        cfront_constant_value_clear(value_out);
    }
    cfront_leave_syntax(context);
    if (status != CTOOL_OK && (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
                               status == CTOOL_ERR_NO_MEMORY)) {
        return ctool_job_diagnostic_count(context->job) == diagnostic_count
                   ? cfront_storage_failure(context, status)
                   : status;
    }
    return status;
}
