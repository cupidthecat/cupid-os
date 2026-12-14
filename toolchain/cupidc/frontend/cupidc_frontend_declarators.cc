/**
 * @file cupidc_frontend_declarators.cc
 * @brief Read CupidC declarators and type names.
 *
 * Builds pointer, array, and function declarator nodes and adjusts
 * parameter types before attaching declarations to the type graph.
 */

#include "cupidc_frontend_internal.h"

static ctool_status_t cfront_append_declarator(cfront_context_t *context,
                                               const cfront_declarator_t *declarator,
                                               ctool_u32 *root_out) {
    ctool_status_t status = cfront_vector_append(&context->declarators, declarator, root_out);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

static ctool_status_t cfront_adjust_parameter_type(cfront_context_t *context,
                                                   ctool_u32 declared_type,
                                                   const ctool_c_pp_token_t *token,
                                                   ctool_u32 *object_type_out,
                                                   ctool_u32 *function_type_out) {
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 adjusted = declared_type;
    ctool_c_type_node_t node;
    ctool_status_t status =
        cfront_underlying_type(context, declared_type, &base, &qualifiers, &node);
    (void)base;
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "parameter type is unavailable");
    }
    if (node.kind == CTOOL_C_TYPE_ARRAY) {
        ctool_c_type_node_t pointer;
        ctool_u32 referenced = node.referenced_type;
        status = cfront_qualified_type(context, referenced, qualifiers, token, &referenced);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        cfront_node_init(&pointer, CTOOL_C_TYPE_POINTER, token);
        pointer.referenced_type = referenced;
        status = cfront_type_append(context, &pointer, &adjusted);
    } else if (node.kind == CTOOL_C_TYPE_FUNCTION) {
        ctool_c_type_node_t pointer;
        cfront_node_init(&pointer, CTOOL_C_TYPE_POINTER, token);
        pointer.referenced_type = declared_type;
        status = cfront_type_append(context, &pointer, &adjusted);
    }
    if (status == CTOOL_OK) {
        *object_type_out = adjusted;
        status = cfront_unqualified_parameter_type(context, adjusted, function_type_out);
    }
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

static ctool_status_t cfront_append_function_declarator(cfront_context_t *context,
                                                        cfront_declarator_t *function,
                                                        ctool_u32 tag_mark, ctool_u32 binding_mark,
                                                        const ctool_c_pp_token_t *open_token,
                                                        ctool_u32 *root_out) {
    ctool_u32 tag_index;
    ctool_u32 binding_index;
    ctool_status_t status = CTOOL_OK;
    if (context->tags.count < tag_mark || context->bindings.count < binding_mark) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   open_token, "function parameter scope is unavailable");
    }
    function->detail.function.first_parameter_tag = context->declarators.count;
    function->detail.function.parameter_tag_count = context->tags.count - tag_mark;
    function->detail.function.first_parameter_enumerator = context->parameter_enumerators.count;
    function->detail.function.parameter_enumerator_count = context->bindings.count - binding_mark;
    for (tag_index = tag_mark; tag_index < context->tags.count; tag_index++) {
        ctool_c_tag_t tag;
        cfront_declarator_t tag_copy;
        status = cfront_vector_get(&context->tags, tag_index, &tag);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       open_token, "function parameter tag is unavailable");
        }
        cfront_zero(&tag_copy, (ctool_u32)sizeof(tag_copy));
        tag_copy.kind = CFRONT_D_PARAMETER_TAG;
        tag_copy.child = tag.type;
        tag_copy.name = tag.name;
        tag_copy.location = tag.location;
        tag_copy.physical_location = tag.physical_location;
        status = cfront_vector_append(&context->declarators, &tag_copy, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (binding_index = binding_mark; binding_index < context->bindings.count; binding_index++) {
        ctool_c_binding_t enumerator;
        status = cfront_vector_get(&context->bindings, binding_index, &enumerator);
        if (status != CTOOL_OK || enumerator.kind != CTOOL_C_BINDING_ENUMERATOR) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       open_token, "function parameter enumerator is unavailable");
        }
        status = cfront_vector_append(&context->parameter_enumerators, &enumerator, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    return cfront_append_declarator(context, function, root_out);
}

static ctool_status_t cfront_parse_function_suffix_body(cfront_context_t *context, ctool_u32 child,
                                                        const ctool_c_pp_token_t *open_token,
                                                        ctool_u32 prototype_mark,
                                                        ctool_u32 tag_mark, ctool_u32 binding_mark,
                                                        ctool_u32 *root_out) {
    cfront_declarator_t function;
    ctool_u32 head = CFRONT_NONE;
    ctool_u32 count = 0u;
    ctool_status_t status;
    cfront_zero(&function, (ctool_u32)sizeof(function));
    function.kind = CFRONT_D_FUNCTION;
    function.child = child;
    function.location = open_token->location;
    function.physical_location = open_token->physical_location;
    function.parameter_head = CFRONT_NONE;
    if (cfront_peek_is(context, ")") == CTOOL_TRUE) {
        (void)cfront_advance(context);
        function.has_prototype = CTOOL_FALSE;
        return cfront_append_function_declarator(context, &function, tag_mark, binding_mark,
                                                 open_token, root_out);
    }
    if (cfront_peek_is(context, "void") == CTOOL_TRUE &&
        cfront_token_is(cfront_token(context, context->position + 1u), ")") == CTOOL_TRUE) {
        context->position += 2u;
        function.has_prototype = CTOOL_TRUE;
        return cfront_append_function_declarator(context, &function, tag_mark, binding_mark,
                                                 open_token, root_out);
    }
    if (cfront_peek(context) != (const ctool_c_pp_token_t *)0 &&
        cfront_peek(context)->kind == CTOOL_C_PP_TOKEN_IDENTIFIER &&
        cfront_starts_declaration_specifier(context, cfront_peek(context)) == CTOOL_FALSE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_DECLARATOR, cfront_peek(context),
            "old-style function identifier lists are outside this declarator "
            "slice");
    }
    function.has_prototype = CTOOL_TRUE;
    for (;;) {
        cfront_specifiers_t specifiers;
        cfront_attributes_t declarator_attributes;
        ctool_u32 parameter_root = CFRONT_NONE;
        ctool_u32 declared_type = CFRONT_NONE;
        ctool_u32 object_type = CFRONT_NONE;
        ctool_u32 adjusted_type = CFRONT_NONE;
        ctool_string_t name = ctool_string("");
        ctool_c_pp_location_t location;
        ctool_c_pp_location_t physical_location;
        cfront_pending_parameter_t pending;
        const ctool_c_pp_token_t *parameter_token = cfront_peek(context);
        cfront_zero(&location, (ctool_u32)sizeof(location));
        cfront_zero(&physical_location, (ctool_u32)sizeof(physical_location));
        cfront_zero(&declarator_attributes, (ctool_u32)sizeof(declarator_attributes));
        if (cfront_peek_is(context, "...") == CTOOL_TRUE) {
            if (count == 0u) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR, cfront_peek(context),
                    "variadic function requires a named parameter before ellipsis");
            }
            (void)cfront_advance(context);
            function.variadic = CTOOL_TRUE;
            status = cfront_expected(context, ")");
            if (status != CTOOL_OK) {
                return status;
            }
            break;
        }
        status = cfront_parse_specifiers(context, &specifiers);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_validate_function_specifier_context(
            context, &specifiers, CTOOL_FALSE,
            "function specifier cannot apply to a parameter declaration");
        if (status != CTOOL_OK) {
            return status;
        }
        if (cfront_attributes_any(&specifiers.attributes) == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       cfront_first_attribute_token(&specifiers.attributes),
                                       "prototype parameter attributes are not represented");
        }
        if (specifiers.storage != CFRONT_STORAGE_NONE &&
            specifiers.storage != CFRONT_STORAGE_REGISTER) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                       parameter_token,
                                       "prototype parameter has an invalid storage class");
        }
        status = cfront_parse_declarator(context, CTOOL_TRUE, &parameter_root);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_parse_attributes(context, &declarator_attributes);
        if (status != CTOOL_OK) {
            return status;
        }
        if (cfront_attributes_any(&declarator_attributes) == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       cfront_first_attribute_token(&declarator_attributes),
                                       "prototype parameter attributes are not represented");
        }
        status = cfront_build_declarator(context, parameter_root, specifiers.type, &declared_type,
                                         &name, &location, &physical_location);
        if (status != CTOOL_OK) {
            return status;
        }
        {
            ctool_u32 declared_base;
            ctool_u32 declared_qualifiers;
            ctool_c_type_node_t declared_node;
            status = cfront_underlying_type(context, declared_type, &declared_base,
                                            &declared_qualifiers, &declared_node);
            (void)declared_base;
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           parameter_token,
                                           "prototype parameter type is unavailable");
            }
            if (declared_node.kind == CTOOL_C_TYPE_VOID) {
                if (name.size == 0u && count == 0u && declared_qualifiers == 0u &&
                    cfront_peek_is(context, ")") == CTOOL_TRUE) {
                    (void)cfront_advance(context);
                    break;
                }
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                           parameter_token,
                                           "void must be the sole unnamed prototype parameter");
            }
        }
        status = cfront_adjust_parameter_type(context, declared_type, parameter_token, &object_type,
                                              &adjusted_type);
        if (status != CTOOL_OK) {
            return status;
        }
        if (name.size != 0u) {
            ctool_c_binding_t scoped_binding;
            ctool_u32 name_index = context->prototype_names.count;
            if (cfront_find_binding_from(context, context->prototype_binding_mark, name,
                                         &scoped_binding) == CTOOL_TRUE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_REDEFINITION, parameter_token,
                    "prototype parameter conflicts with an ordinary identifier");
            }
            while (name_index > prototype_mark) {
                ctool_string_t prior_name;
                name_index--;
                status = cfront_vector_get(&context->prototype_names, name_index, &prior_name);
                if (status != CTOOL_OK) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, parameter_token,
                                               "prototype name scope is unavailable");
                }
                if (cfront_string_equal(prior_name, name) == CTOOL_TRUE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                               CTOOL_C_PARSE_DIAG_REDEFINITION, parameter_token,
                                               "prototype parameter name is already declared");
                }
            }
            status = cfront_vector_append(&context->prototype_names, &name, (ctool_u32 *)0);
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
        }
        cfront_zero(&pending, (ctool_u32)sizeof(pending));
        pending.parameter.name = name;
        pending.parameter.storage = cfront_public_storage(specifiers.storage);
        pending.parameter.type = object_type;
        pending.parameter.location = location;
        pending.parameter.physical_location = physical_location;
        pending.type = adjusted_type;
        pending.previous = head;
        status = cfront_vector_append(&context->pending_parameters, &pending, &head);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        count++;
        if (cfront_peek_is(context, ",") == CTOOL_TRUE) {
            (void)cfront_advance(context);
            continue;
        }
        status = cfront_expected(context, ")");
        if (status != CTOOL_OK) {
            return status;
        }
        break;
    }
    function.parameter_head = head;
    function.parameter_count = count;
    return cfront_append_function_declarator(context, &function, tag_mark, binding_mark, open_token,
                                             root_out);
}

static ctool_status_t cfront_parse_function_suffix(cfront_context_t *context, ctool_u32 child,
                                                   const ctool_c_pp_token_t *open_token,
                                                   ctool_u32 *root_out) {
    ctool_u32 tag_mark = cfront_vector_mark(&context->tags);
    ctool_u32 binding_mark = cfront_vector_mark(&context->bindings);
    ctool_u32 prototype_mark = cfront_vector_mark(&context->prototype_names);
    ctool_u32 previous_depth = context->prototype_scope_depth;
    ctool_u32 previous_tag_mark = context->prototype_tag_mark;
    ctool_u32 previous_binding_mark = context->prototype_binding_mark;
    ctool_u32 previous_name_mark = context->prototype_name_mark;
    ctool_u32 binding_scope_stack_mark = cfront_vector_mark(&context->prototype_binding_marks);
    ctool_u32 name_scope_stack_mark = cfront_vector_mark(&context->prototype_name_marks);
    ctool_status_t status;
    ctool_status_t rewind_status;
    status = cfront_vector_append(&context->prototype_binding_marks, &binding_mark, (ctool_u32 *)0);
    if (status == CTOOL_OK) {
        status =
            cfront_vector_append(&context->prototype_name_marks, &prototype_mark, (ctool_u32 *)0);
    }
    if (status != CTOOL_OK) {
        (void)cfront_vector_rewind(&context->prototype_binding_marks, binding_scope_stack_mark);
        (void)cfront_vector_rewind(&context->prototype_name_marks, name_scope_stack_mark);
        return cfront_storage_failure(context, status);
    }
    context->prototype_scope_depth++;
    context->prototype_tag_mark = tag_mark;
    context->prototype_binding_mark = binding_mark;
    context->prototype_name_mark = prototype_mark;
    status = cfront_parse_function_suffix_body(context, child, open_token, prototype_mark, tag_mark,
                                               binding_mark, root_out);
    rewind_status = cfront_vector_rewind(&context->prototype_names, prototype_mark);
    if (rewind_status == CTOOL_OK) {
        rewind_status = cfront_vector_rewind(&context->tags, tag_mark);
    }
    if (rewind_status == CTOOL_OK) {
        rewind_status = cfront_rewind_bindings(context, binding_mark);
    }
    if (rewind_status == CTOOL_OK) {
        rewind_status =
            cfront_vector_rewind(&context->prototype_binding_marks, binding_scope_stack_mark);
    }
    if (rewind_status == CTOOL_OK) {
        rewind_status = cfront_vector_rewind(&context->prototype_name_marks, name_scope_stack_mark);
    }
    context->prototype_scope_depth = previous_depth;
    context->prototype_tag_mark = previous_tag_mark;
    context->prototype_binding_mark = previous_binding_mark;
    context->prototype_name_mark = previous_name_mark;
    if (status == CTOOL_OK && rewind_status != CTOOL_OK) {
        status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                     open_token, "prototype scope rewind failed");
    }
    return status;
}

ctool_status_t cfront_parse_declarator(cfront_context_t *context, ctool_bool allow_abstract,
                                              ctool_u32 *root_out) {
    ctool_status_t status = cfront_enter_syntax(context, cfront_peek(context));
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_parse_declarator_body(context, allow_abstract, root_out);
    cfront_leave_syntax(context);
    return status;
}

ctool_status_t cfront_parse_declarator_body(cfront_context_t *context,
                                                   ctool_bool allow_abstract, ctool_u32 *root_out) {
    ctool_u32 pointer_mark = cfront_vector_mark(&context->pointer_specs);
    ctool_u32 root = CFRONT_NONE;
    ctool_status_t status;
    while (cfront_peek_is(context, "*") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *star = cfront_peek(context);
        cfront_pointer_spec_t pointer;
        if (star == (const ctool_c_pp_token_t *)0) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       star, "pointer declarator token is unavailable");
        }
        (void)cfront_advance(context);
        cfront_zero(&pointer, (ctool_u32)sizeof(pointer));
        pointer.location = star->location;
        pointer.physical_location = star->physical_location;
        while (cfront_peek_is(context, "const") == CTOOL_TRUE ||
               cfront_peek_is(context, "volatile") == CTOOL_TRUE ||
               cfront_peek_is(context, "restrict") == CTOOL_TRUE ||
               cfront_peek_is(context, "_Atomic") == CTOOL_TRUE) {
            if (cfront_peek_is(context, "const") == CTOOL_TRUE) {
                pointer.qualifiers |= CTOOL_C_QUAL_CONST;
            } else if (cfront_peek_is(context, "volatile") == CTOOL_TRUE) {
                pointer.qualifiers |= CTOOL_C_QUAL_VOLATILE;
            } else if (cfront_peek_is(context, "restrict") == CTOOL_TRUE) {
                pointer.qualifiers |= CTOOL_C_QUAL_RESTRICT;
            } else {
                pointer.qualifiers |= CTOOL_C_QUAL_ATOMIC;
            }
            (void)cfront_advance(context);
        }
        status = cfront_vector_append(&context->pointer_specs, &pointer, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    if (cfront_peek(context) != (const ctool_c_pp_token_t *)0 &&
        cfront_peek(context)->kind == CTOOL_C_PP_TOKEN_IDENTIFIER) {
        const ctool_c_pp_token_t *identifier = cfront_advance(context);
        cfront_declarator_t name;
        if (cfront_reserved_identifier(context, identifier) == CTOOL_TRUE) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                         identifier, "declarator identifier is a reserved word");
            (void)cfront_vector_rewind(&context->pointer_specs, pointer_mark);
            return status;
        }
        cfront_zero(&name, (ctool_u32)sizeof(name));
        name.kind = CFRONT_D_NAME;
        name.child = CFRONT_NONE;
        name.name = identifier->spelling;
        name.location = identifier->location;
        name.physical_location = identifier->physical_location;
        status = cfront_append_declarator(context, &name, &root);
    } else if (cfront_peek_is(context, "(") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *after_open = cfront_token(context, context->position + 1u);
        if (allow_abstract == CTOOL_TRUE &&
            (cfront_token_is(after_open, ")") == CTOOL_TRUE ||
             cfront_token_is(after_open, "...") == CTOOL_TRUE ||
             cfront_starts_declaration_specifier(context, after_open) == CTOOL_TRUE)) {
            cfront_declarator_t name;
            cfront_zero(&name, (ctool_u32)sizeof(name));
            name.kind = CFRONT_D_NAME;
            name.child = CFRONT_NONE;
            name.location = cfront_peek(context)->location;
            name.physical_location = cfront_peek(context)->physical_location;
            status = cfront_append_declarator(context, &name, &root);
        } else {
            (void)cfront_advance(context);
            status = cfront_parse_declarator(context, CTOOL_TRUE, &root);
            if (status == CTOOL_OK) {
                status = cfront_expected(context, ")");
            }
        }
    } else if (allow_abstract == CTOOL_TRUE) {
        const ctool_c_pp_token_t *token = cfront_peek(context);
        cfront_declarator_t name;
        cfront_zero(&name, (ctool_u32)sizeof(name));
        name.kind = CFRONT_D_NAME;
        name.child = CFRONT_NONE;
        if (token != (const ctool_c_pp_token_t *)0) {
            name.location = token->location;
            name.physical_location = token->physical_location;
        }
        status = cfront_append_declarator(context, &name, &root);
    } else {
        status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                     cfront_peek(context), "declarator requires an identifier");
    }
    if (status != CTOOL_OK) {
        (void)cfront_vector_rewind(&context->pointer_specs, pointer_mark);
        return status;
    }
    while (cfront_peek_is(context, "[") == CTOOL_TRUE ||
           cfront_peek_is(context, "(") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *open = cfront_advance(context);
        if (cfront_token_is(open, "[") == CTOOL_TRUE) {
            cfront_declarator_t array;
            cfront_integer_t count = {0ull, CFRONT_INTEGER_SIGNED_32};
            cfront_zero(&array, (ctool_u32)sizeof(array));
            array.kind = CFRONT_D_ARRAY;
            array.child = root;
            array.location = open->location;
            array.physical_location = open->physical_location;
            if (cfront_peek_is(context, "]") == CTOOL_TRUE) {
                array.detail.type.array_bound_kind = CTOOL_C_ARRAY_UNSPECIFIED;
            } else {
                array.detail.type.array_bound_kind = CTOOL_C_ARRAY_FIXED;
                status = cfront_parse_constant_conditional(context, &count);
                if (status != CTOOL_OK) {
                    break;
                }
                if (cfront_integer_negative(&count) == CTOOL_TRUE || count.bits > CFRONT_U32_MAX) {
                    status = cfront_emit_failure(
                        context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW, open,
                        "array bound is outside the supported 32-bit object range");
                    break;
                }
                array.detail.type.element_count = (ctool_u32)count.bits;
            }
            status = cfront_expected(context, "]");
            if (status == CTOOL_OK) {
                status = cfront_append_declarator(context, &array, &root);
            }
        } else {
            status = cfront_parse_function_suffix(context, root, open, &root);
        }
        if (status != CTOOL_OK) {
            break;
        }
    }
    if (status == CTOOL_OK) {
        ctool_u32 index = context->pointer_specs.count;
        while (index > pointer_mark) {
            cfront_pointer_spec_t pointer;
            cfront_declarator_t declarator;
            index--;
            status = cfront_vector_get(&context->pointer_specs, index, &pointer);
            if (status != CTOOL_OK) {
                status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                             CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                             "pointer declarator chain is invalid");
                break;
            }
            cfront_zero(&declarator, (ctool_u32)sizeof(declarator));
            declarator.kind = CFRONT_D_POINTER;
            declarator.child = root;
            declarator.location = pointer.location;
            declarator.physical_location = pointer.physical_location;
            declarator.detail.type.qualifiers = pointer.qualifiers;
            status = cfront_append_declarator(context, &declarator, &root);
            if (status != CTOOL_OK) {
                break;
            }
        }
    }
    {
        ctool_status_t rewind_status = cfront_vector_rewind(&context->pointer_specs, pointer_mark);
        if (status == CTOOL_OK && rewind_status != CTOOL_OK) {
            status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                         cfront_peek(context),
                                         "pointer declarator scratch rewind failed");
        }
    }
    if (status == CTOOL_OK) {
        *root_out = root;
    }
    return status;
}

static void cfront_node_from_declarator(ctool_c_type_node_t *node, ctool_c_type_kind_t kind,
                                        const cfront_declarator_t *declarator) {
    cfront_zero(node, (ctool_u32)sizeof(*node));
    node->kind = kind;
    node->location = declarator->location;
    node->physical_location = declarator->physical_location;
    node->referenced_type = CTOOL_C_TYPE_NONE;
    node->array_bound_kind = CTOOL_C_ARRAY_FIXED;
    node->record_kind = CTOOL_C_RECORD_STRUCT;
}

static ctool_status_t cfront_flatten_parameters(cfront_context_t *context,
                                                const cfront_declarator_t *function,
                                                ctool_u32 *first_out) {
    ctool_u32 temporary_mark = cfront_vector_mark(&context->temporary_indices);
    ctool_u32 head = function->parameter_head;
    ctool_status_t status = CTOOL_OK;
    *first_out = context->parameter_types.count;
    while (head != CFRONT_NONE) {
        cfront_pending_parameter_t pending;
        ctool_u32 index = head;
        status = cfront_vector_get(&context->pending_parameters, index, &pending);
        if (status == CTOOL_OK) {
            status = cfront_vector_append(&context->temporary_indices, &index, (ctool_u32 *)0);
        }
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context), "function parameter chain is invalid");
        }
        head = pending.previous;
    }
    while (context->temporary_indices.count > temporary_mark) {
        ctool_u32 index;
        cfront_pending_parameter_t pending;
        status = cfront_vector_get(&context->temporary_indices,
                                   context->temporary_indices.count - 1u, &index);
        if (status == CTOOL_OK) {
            status = cfront_vector_rewind(&context->temporary_indices,
                                          context->temporary_indices.count - 1u);
        }
        if (status == CTOOL_OK) {
            status = cfront_vector_get(&context->pending_parameters, index, &pending);
        }
        if (status == CTOOL_OK) {
            status = cfront_vector_append(&context->parameter_types, &pending.type, (ctool_u32 *)0);
        }
        if (status == CTOOL_OK) {
            status = cfront_vector_append(&context->parameters, &pending.parameter, (ctool_u32 *)0);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    return CTOOL_OK;
}

ctool_status_t cfront_build_declarator(cfront_context_t *context, ctool_u32 root,
                                              ctool_u32 base_type, ctool_u32 *type_out,
                                              ctool_string_t *name_out,
                                              ctool_c_pp_location_t *location_out,
                                              ctool_c_pp_location_t *physical_location_out) {
    ctool_u32 current = base_type;
    ctool_u32 node_index = root;
    ctool_status_t status;
    for (;;) {
        cfront_declarator_t declarator;
        ctool_c_type_node_t node;
        status = cfront_vector_get(&context->declarators, node_index, &declarator);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "declarator constructor is unavailable");
        }
        if (declarator.kind == CFRONT_D_NAME) {
            *type_out = current;
            *name_out = declarator.name;
            *location_out = declarator.location;
            *physical_location_out = declarator.physical_location;
            return CTOOL_OK;
        }
        if (declarator.kind == CFRONT_D_POINTER) {
            if ((declarator.detail.type.qualifiers & CTOOL_C_QUAL_RESTRICT) != 0u) {
                ctool_u32 referenced;
                ctool_u32 referenced_qualifiers;
                ctool_c_type_node_t referenced_node;
                status = cfront_underlying_type(context, current, &referenced,
                                                &referenced_qualifiers, &referenced_node);
                (void)referenced;
                (void)referenced_qualifiers;
                if (status != CTOOL_OK) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "pointer referent is unavailable");
                }
                if (referenced_node.kind == CTOOL_C_TYPE_FUNCTION) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                        cfront_peek(context),
                        "restrict qualifier cannot apply to a function pointer");
                }
            }
            cfront_node_from_declarator(&node, CTOOL_C_TYPE_POINTER, &declarator);
            node.referenced_type = current;
            node.qualifiers = declarator.detail.type.qualifiers;
        } else if (declarator.kind == CFRONT_D_ARRAY) {
            ctool_bool element_complete = CTOOL_FALSE;
            status = cfront_type_is_complete_object_now(context, current, &element_complete);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "array element completeness is unavailable");
            }
            if (element_complete == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                           cfront_peek(context),
                                           "array element requires a complete object type");
            }
            if (context->request->gnu_extensions == CTOOL_FALSE) {
                ctool_bool contains_flexible_array = CTOOL_FALSE;
                status =
                    cfront_type_contains_flexible_array(context, current, &contains_flexible_array);
                if (status != CTOOL_OK) {
                    return cfront_storage_failure(context, status);
                }
                if (contains_flexible_array == CTOOL_TRUE) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                        cfront_peek(context),
                        "array element cannot contain a flexible-array member");
                }
            }
            cfront_node_from_declarator(&node, CTOOL_C_TYPE_ARRAY, &declarator);
            node.referenced_type = current;
            node.array_bound_kind = declarator.detail.type.array_bound_kind;
            node.element_count = declarator.detail.type.element_count;
        } else if (declarator.kind == CFRONT_D_FUNCTION) {
            ctool_c_type_node_t result_node;
            ctool_u32 result_base;
            ctool_u32 result_qualifiers;
            ctool_u32 first_parameter;
            status = cfront_underlying_type(context, current, &result_base, &result_qualifiers,
                                            &result_node);
            (void)result_base;
            (void)result_qualifiers;
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "function result type is unavailable");
            }
            if (result_node.kind == CTOOL_C_TYPE_ARRAY ||
                result_node.kind == CTOOL_C_TYPE_FUNCTION) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                           cfront_peek(context),
                                           "function cannot return an array or function type");
            }
            status = cfront_flatten_parameters(context, &declarator, &first_parameter);
            if (status != CTOOL_OK) {
                return status;
            }
            cfront_node_from_declarator(&node, CTOOL_C_TYPE_FUNCTION, &declarator);
            node.referenced_type = current;
            node.first_parameter = first_parameter;
            node.parameter_count = declarator.parameter_count;
            node.has_prototype = declarator.has_prototype;
            node.variadic = declarator.variadic;
        } else {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "declarator constructor kind is invalid");
        }
        status = cfront_type_append(context, &node, &current);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (declarator.child == CFRONT_NONE) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context), "declarator constructor has no child");
        }
        node_index = declarator.child;
    }
}

ctool_status_t cfront_parse_type_name(cfront_context_t *context, ctool_u32 *type_out) {
    const ctool_c_pp_token_t *token = cfront_peek(context);
    cfront_specifiers_t specifiers;
    ctool_u32 root = CFRONT_NONE;
    ctool_u32 type = CFRONT_NONE;
    ctool_string_t name = ctool_string("");
    ctool_c_pp_location_t location;
    ctool_c_pp_location_t physical_location;
    ctool_status_t status = cfront_parse_specifiers(context, &specifiers);
    if (status != CTOOL_OK) {
        return status;
    }
    if (context->in_function_body == CTOOL_TRUE) {
        status = cfront_validate_block_tag_specifier(context, &specifiers);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    status = cfront_validate_function_specifier_context(
        context, &specifiers, CTOOL_FALSE, "function specifier cannot appear in a type name");
    if (status != CTOOL_OK) {
        return status;
    }
    if (specifiers.storage != CFRONT_STORAGE_NONE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME, token,
                                   "type name cannot contain a storage-class specifier");
    }
    if (cfront_attributes_any(&specifiers.attributes) == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   cfront_first_attribute_token(&specifiers.attributes),
                                   "attributes in a type name are outside this declaration slice");
    }
    status = cfront_parse_declarator(context, CTOOL_TRUE, &root);
    if (status == CTOOL_OK) {
        status = cfront_build_declarator(context, root, specifiers.type, &type, &name, &location,
                                         &physical_location);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (name.size != 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME, token,
                                   "type name cannot declare an identifier");
    }
    *type_out = type;
    return CTOOL_OK;
}
