/**
 * @file cupidc_frontend_definitions.cc
 * @brief Parse CupidC function definitions and enumerations.
 *
 * Records function bodies, file declarations and enumerators
 * with their bindings and source locations.
 */

#include "cupidc_frontend_internal.h"

static ctool_status_t cfront_parse_function_definition(
    cfront_context_t *context, ctool_u32 declarator_root, ctool_u32 binding,
    ctool_u32 declared_type, cfront_storage_t storage, ctool_u32 function_declaration_flags,
    const ctool_c_pp_token_t *name_token, const ctool_c_pp_location_t *location,
    const ctool_c_pp_location_t *physical_location) {
    ctool_c_type_node_t function;
    cfront_declarator_t definition_declarator;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 index;
    ctool_u32 declarator_index = declarator_root;
    ctool_u32 body = CTOOL_C_AST_NONE;
    ctool_u32 first_label = context->labels.count;
    ctool_u32 first_block_binding = context->block_bindings.count;
    ctool_u32 function_binding_mark = context->active_block_binding_indices.count;
    ctool_u32 function_tag_mark = context->tags.count;
    ctool_u32 previous_type = context->active_function_type;
    ctool_u32 previous_binding = context->active_function_binding;
    ctool_u32 previous_first_statement = context->active_function_first_statement;
    ctool_u32 previous_first_label = context->active_function_first_label;
    ctool_u32 previous_function_binding_mark = context->active_function_binding_mark;
    ctool_u32 previous_function_tag_mark = context->active_function_tag_mark;
    ctool_bool previous_in_body = context->in_function_body;
    ctool_bool found_function_declarator = CTOOL_FALSE;
    ctool_status_t status =
        cfront_underlying_type(context, declared_type, &base, &qualifiers, &function);
    (void)base;
    (void)qualifiers;
    if (status != CTOOL_OK || function.kind != CTOOL_C_TYPE_FUNCTION) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_FUNCTION_DEFINITION,
                                   name_token,
                                   "function definition requires a function declarator");
    }
    cfront_zero(&definition_declarator, (ctool_u32)sizeof(definition_declarator));
    for (;;) {
        cfront_declarator_t declarator;
        status = cfront_vector_get(&context->declarators, declarator_index, &declarator);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       name_token, "function definition declarator is unavailable");
        }
        if (declarator.kind == CFRONT_D_FUNCTION) {
            definition_declarator = declarator;
            found_function_declarator = CTOOL_TRUE;
        }
        if (declarator.kind == CFRONT_D_NAME) {
            break;
        }
        if (declarator.child == CFRONT_NONE) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       name_token, "function definition declarator has no name");
        }
        declarator_index = declarator.child;
    }
    if (found_function_declarator == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   name_token,
                                   "function definition declarator has no function suffix");
    }
    if (definition_declarator.detail.function.first_parameter_tag > context->declarators.count ||
        definition_declarator.detail.function.parameter_tag_count >
            context->declarators.count -
                definition_declarator.detail.function.first_parameter_tag) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   name_token,
                                   "function definition parameter tag slice is invalid");
    }
    if (definition_declarator.detail.function.first_parameter_enumerator >
            context->parameter_enumerators.count ||
        definition_declarator.detail.function.parameter_enumerator_count >
            context->parameter_enumerators.count -
                definition_declarator.detail.function.first_parameter_enumerator) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   name_token,
                                   "function definition parameter enumerator slice is invalid");
    }
    for (index = 0u; index < context->function_definitions.count; index++) {
        ctool_c_function_definition_t existing;
        if (cfront_vector_get(&context->function_definitions, index, &existing) != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       name_token, "function definition table is unavailable");
        }
        if (existing.binding == binding) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                       CTOOL_C_PARSE_DIAG_FUNCTION_DEFINITION, name_token,
                                       "function already has a definition");
        }
    }
    for (index = 0u; index < function.parameter_count; index++) {
        ctool_c_parameter_t parameter;
        if (cfront_vector_get(&context->parameters, function.first_parameter + index, &parameter) !=
            CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       name_token, "function definition parameter is unavailable");
        }
        if (parameter.name.size == 0u) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                       CTOOL_C_PARSE_DIAG_FUNCTION_DEFINITION, name_token,
                                       "function definition parameters require identifiers");
        }
    }
    for (index = 0u; index < definition_declarator.detail.function.parameter_tag_count; index++) {
        cfront_declarator_t tag_copy;
        ctool_c_tag_t tag;
        status = cfront_vector_get(
            &context->declarators,
            definition_declarator.detail.function.first_parameter_tag + index, &tag_copy);
        if (status != CTOOL_OK || tag_copy.kind != CFRONT_D_PARAMETER_TAG) {
            (void)cfront_vector_rewind(&context->tags, function_tag_mark);
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       name_token, "function definition parameter tag is invalid");
        }
        cfront_zero(&tag, (ctool_u32)sizeof(tag));
        tag.name = tag_copy.name;
        tag.type = tag_copy.child;
        tag.location = tag_copy.location;
        tag.physical_location = tag_copy.physical_location;
        status = cfront_vector_append(&context->tags, &tag, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            (void)cfront_vector_rewind(&context->tags, function_tag_mark);
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < definition_declarator.detail.function.parameter_enumerator_count;
         index++) {
        ctool_c_binding_t enumerator;
        status = cfront_vector_get(
            &context->parameter_enumerators,
            definition_declarator.detail.function.first_parameter_enumerator + index, &enumerator);
        if (status == CTOOL_OK) {
            status = cfront_publish_parameter_enumerator(context, &enumerator, name_token);
        }
        if (status != CTOOL_OK) {
            (void)cfront_vector_rewind(&context->tags, function_tag_mark);
            (void)cfront_vector_rewind(&context->active_block_binding_indices,
                                       function_binding_mark);
            if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
                status == CTOOL_ERR_NO_MEMORY) {
                return cfront_storage_failure(context, status);
            }
            return status;
        }
    }
    context->active_function_type = declared_type;
    context->active_function_binding = binding;
    context->active_function_first_statement = context->statements.count;
    context->active_function_first_label = first_label;
    context->active_function_binding_mark = function_binding_mark;
    context->active_function_tag_mark = function_tag_mark;
    context->in_function_body = CTOOL_TRUE;
    status = cfront_parse_compound_statement(context, &body);
    for (index = first_label; status == CTOOL_OK && index < context->labels.count; index++) {
        cfront_function_label_t label;
        status = cfront_vector_get(&context->labels, index, &label);
        if (status != CTOOL_OK) {
            status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                         name_token, "function label table is unavailable");
        } else if (label.defined == CTOOL_FALSE) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                         label.first_goto_token,
                                         "goto target label is not defined in this function");
        }
    }
    context->active_function_type = previous_type;
    context->active_function_binding = previous_binding;
    context->active_function_first_statement = previous_first_statement;
    context->active_function_first_label = previous_first_label;
    context->active_function_binding_mark = previous_function_binding_mark;
    context->active_function_tag_mark = previous_function_tag_mark;
    context->in_function_body = previous_in_body;
    {
        ctool_status_t rewind_status = cfront_vector_rewind(&context->tags, function_tag_mark);
        if (status == CTOOL_OK && rewind_status != CTOOL_OK) {
            status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                         name_token, "function definition tag scope rewind failed");
        }
    }
    if (status == CTOOL_OK) {
        ctool_c_function_definition_t definition;
        cfront_zero(&definition, (ctool_u32)sizeof(definition));
        definition.binding = binding;
        definition.declared_type = declared_type;
        definition.storage = cfront_public_storage(storage);
        definition.function_declaration_flags = function_declaration_flags;
        definition.first_block_binding = first_block_binding;
        definition.block_binding_count =
            definition_declarator.detail.function.parameter_enumerator_count;
        definition.first_label = first_label;
        definition.label_count = context->labels.count - first_label;
        definition.body = body;
        definition.location = *location;
        definition.physical_location = *physical_location;
        status = cfront_vector_append(&context->function_definitions, &definition, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    return status;
}

ctool_status_t cfront_parse_external_declaration(cfront_context_t *context) {
    const ctool_c_pp_token_t *declaration_token = cfront_peek(context);
    cfront_specifiers_t specifiers;
    ctool_status_t status;
    if (cfront_peek_is(context, "_Static_assert") == CTOOL_TRUE) {
        return cfront_parse_static_assert(context);
    }
    if (cfront_body_starts_gnu_assembly(context) == CTOOL_TRUE) {
        return cfront_parse_gnu_file_assembly(context);
    }
    if (declaration_token != (const ctool_c_pp_token_t *)0 &&
        declaration_token->kind == CTOOL_C_PP_TOKEN_CUPID_EXE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_UNSUPPORTED,
                                   declaration_token,
                                   "Cupid #exe execution is outside the declaration frontend");
    }
    status = cfront_parse_specifiers(context, &specifiers);
    if (status != CTOOL_OK) {
        return status;
    }
    if (specifiers.storage == CFRONT_STORAGE_AUTO ||
        specifiers.storage == CFRONT_STORAGE_REGISTER) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                   CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, declaration_token,
                                   "file-scope declaration has an invalid storage class");
    }
    if (cfront_peek_is(context, ";") == CTOOL_TRUE) {
        status = cfront_validate_function_specifier_context(
            context, &specifiers, CTOOL_FALSE,
            "inline function specifier requires a function declarator");
        if (status != CTOOL_OK) {
            return status;
        }
        if (cfront_attributes_any(&specifiers.attributes) == CTOOL_TRUE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                cfront_first_attribute_token(&specifiers.attributes),
                "declaration attributes require a declarator or type placement");
        }
        if (specifiers.storage != CFRONT_STORAGE_NONE ||
            specifiers.empty_declaration_valid == CTOOL_FALSE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR, declaration_token,
                "declaration does not declare an identifier, tag, or enumerator");
        }
        (void)cfront_advance(context);
        return CTOOL_OK;
    }
    ctool_bool has_prior_declarator = CTOOL_FALSE;
    for (;;) {
        ctool_u32 root = CFRONT_NONE;
        ctool_u32 type = CFRONT_NONE;
        ctool_string_t name = ctool_string("");
        ctool_c_pp_location_t location;
        ctool_c_pp_location_t physical_location;
        ctool_c_binding_kind_t kind;
        ctool_u32 binding_index = CFRONT_NONE;
        ctool_c_type_node_t type_node;
        ctool_u32 type_base;
        ctool_u32 type_qualifiers;
        cfront_binding_semantics_t binding_semantics;
        cfront_attributes_t declarator_attributes;
        ctool_bool has_initializer;
        ctool_bool complete_object = CTOOL_FALSE;
        const ctool_c_pp_token_t *name_token = cfront_peek(context);
        cfront_zero(&binding_semantics, (ctool_u32)sizeof(binding_semantics));
        declarator_attributes = specifiers.attributes;
        status = cfront_parse_declarator(context, CTOOL_FALSE, &root);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_build_declarator(context, root, specifiers.type, &type, &name, &location,
                                         &physical_location);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_parse_attributes(context, &declarator_attributes);
        if (status != CTOOL_OK) {
            return status;
        }
        if (declarator_attributes.packed == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       declarator_attributes.packed_token,
                                       "packed attribute requires a record or record member");
        }
        if (declarator_attributes.has_alignment == CTOOL_TRUE) {
            if (specifiers.storage == CFRONT_STORAGE_TYPEDEF) {
                status = cfront_aligned_type(context, type, declarator_attributes.alignment,
                                             declarator_attributes.alignment_token, &type);
                if (status != CTOOL_OK) {
                    return cfront_storage_failure(context, status);
                }
            } else {
                binding_semantics.minimum_alignment = declarator_attributes.alignment;
            }
        }
        has_initializer = cfront_peek_is(context, "=");
        status = cfront_underlying_type(context, type, &type_base, &type_qualifiers, &type_node);
        (void)type_base;
        (void)type_qualifiers;
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       name_token, "declared type is unavailable");
        }
        if (specifiers.storage == CFRONT_STORAGE_TYPEDEF) {
            kind = CTOOL_C_BINDING_TYPEDEF;
        } else if (type_node.kind == CTOOL_C_TYPE_FUNCTION) {
            kind = CTOOL_C_BINDING_FUNCTION;
        } else {
            if (type_node.kind == CTOOL_C_TYPE_VOID) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                           name_token,
                                           "object declaration requires an object type");
            }
            kind = CTOOL_C_BINDING_OBJECT;
        }
        if (has_initializer == CTOOL_TRUE && kind != CTOOL_C_BINDING_OBJECT) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                       cfront_peek(context),
                                       "file-scope initializer requires an object declarator");
        }
        if (declarator_attributes.noreturn == CTOOL_TRUE) {
            if (kind != CTOOL_C_BINDING_FUNCTION) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                           declarator_attributes.noreturn_token,
                                           "noreturn attribute requires a function declaration");
            }
            binding_semantics.attributes |= CTOOL_C_DECL_ATTR_NORETURN;
        }
        if (declarator_attributes.returns_twice == CTOOL_TRUE) {
            if (kind != CTOOL_C_BINDING_FUNCTION) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                    declarator_attributes.returns_twice_token,
                    "returns_twice attribute requires a function declaration");
            }
            binding_semantics.attributes |= CTOOL_C_DECL_ATTR_RETURNS_TWICE;
        }
        if (declarator_attributes.weak == CTOOL_TRUE) {
            if (kind != CTOOL_C_BINDING_OBJECT && kind != CTOOL_C_BINDING_FUNCTION) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                    declarator_attributes.weak_token,
                    "weak attribute requires an externally linked object or function");
            }
            binding_semantics.attributes |= CTOOL_C_DECL_ATTR_WEAK;
        }
        if (declarator_attributes.has_section == CTOOL_TRUE) {
            if (kind != CTOOL_C_BINDING_OBJECT && kind != CTOOL_C_BINDING_FUNCTION) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                    declarator_attributes.section_token,
                    "section attribute requires a file-scope object or function");
            }
            binding_semantics.attributes |= CTOOL_C_DECL_ATTR_SECTION;
            binding_semantics.section_name = declarator_attributes.section_name;
            binding_semantics.section_token = declarator_attributes.section_token;
        }
        if (declarator_attributes.unused == CTOOL_TRUE) {
            if (kind != CTOOL_C_BINDING_OBJECT && kind != CTOOL_C_BINDING_FUNCTION) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                    declarator_attributes.unused_token,
                    "unused attribute requires a file-scope object or function");
            }
            binding_semantics.attributes |= CTOOL_C_DECL_ATTR_UNUSED;
        }
        if (declarator_attributes.used == CTOOL_TRUE) {
            if (kind != CTOOL_C_BINDING_OBJECT && kind != CTOOL_C_BINDING_FUNCTION) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                    declarator_attributes.used_token,
                    "used attribute requires a file-scope object or function");
            }
            binding_semantics.attributes |= CTOOL_C_DECL_ATTR_USED;
        }
        if (declarator_attributes.noinline == CTOOL_TRUE) {
            if (kind != CTOOL_C_BINDING_FUNCTION) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                           declarator_attributes.noinline_token,
                                           "noinline attribute requires a file-scope function");
            }
            binding_semantics.attributes |= CTOOL_C_DECL_ATTR_NOINLINE;
        }
        if (declarator_attributes.naked == CTOOL_TRUE) {
            if (kind != CTOOL_C_BINDING_FUNCTION) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                           declarator_attributes.naked_token,
                                           "naked attribute requires a file-scope function");
            }
            binding_semantics.attributes |= CTOOL_C_DECL_ATTR_NAKED;
        }
        if (declarator_attributes.target_general_regs_only == CTOOL_TRUE) {
            if (kind != CTOOL_C_BINDING_FUNCTION) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                           declarator_attributes.target_token,
                                           "target attribute requires a file-scope function");
            }
            binding_semantics.attributes |= CTOOL_C_DECL_ATTR_TARGET_GENERAL_REGS_ONLY;
        }
        status = cfront_validate_function_specifier_context(
            context, &specifiers, kind == CTOOL_C_BINDING_FUNCTION ? CTOOL_TRUE : CTOOL_FALSE,
            "inline function specifier requires a function declaration");
        if (status != CTOOL_OK) {
            return status;
        }
        binding_semantics.function_declaration_flags = specifiers.function_declaration_flags;
        status = cfront_append_binding(context, kind, cfront_public_storage(specifiers.storage),
                                       name, type, binding_semantics, name_token, &location,
                                       &physical_location, 0ull, CTOOL_FALSE, &binding_index);
        if (status != CTOOL_OK) {
            return status;
        }
        if (declarator_attributes.weak == CTOOL_TRUE) {
            ctool_c_binding_t canonical_binding;
            status = cfront_binding_get(context, binding_index, &canonical_binding);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           name_token, "weak declaration binding is unavailable");
            }
            if (canonical_binding.linkage != CTOOL_C_LINKAGE_EXTERNAL) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                    declarator_attributes.weak_token,
                    "weak attribute requires an externally linked object or function");
            }
        }
        if (kind == CTOOL_C_BINDING_OBJECT && has_initializer == CTOOL_FALSE &&
            specifiers.storage == CFRONT_STORAGE_STATIC) {
            ctool_c_binding_t canonical_binding;
            status = cfront_binding_get(context, binding_index, &canonical_binding);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           name_token,
                                           "internal tentative definition binding is unavailable");
            }
            status = cfront_type_is_complete_object_now(context, canonical_binding.type,
                                                        &complete_object);
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            if (complete_object == CTOOL_FALSE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME, name_token,
                    "internal tentative definition requires a complete object type");
            }
        }
        if (cfront_peek_is(context, "{") == CTOOL_TRUE) {
            if (kind != CTOOL_C_BINDING_FUNCTION) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_FUNCTION_DEFINITION,
                    cfront_peek(context), "function body requires a function declaration");
            }
            if (has_prior_declarator == CTOOL_TRUE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_FUNCTION_DEFINITION,
                    cfront_peek(context),
                    "function definition must be the only declaration declarator");
            }
            return cfront_parse_function_definition(
                context, root, binding_index, type, specifiers.storage,
                specifiers.function_declaration_flags, name_token, &location, &physical_location);
        }
        if (kind == CTOOL_C_BINDING_OBJECT) {
            if (has_initializer == CTOOL_TRUE) {
                cfront_object_definition_t existing_definition;
                ctool_u32 initializer = CTOOL_C_AST_NONE;
                ctool_u32 definition_type = type;
                if (cfront_find_object_definition(context, binding_index, &existing_definition,
                                                  (ctool_u32 *)0) == CTOOL_TRUE &&
                    existing_definition.definition.kind == CTOOL_C_OBJECT_DEFINITION_EXPLICIT) {
                    return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                               CTOOL_C_PARSE_DIAG_REDEFINITION, name_token,
                                               "file-scope object already has a definition");
                }
                (void)cfront_advance(context);
                status = cfront_parse_static_initializer(context, &definition_type, &initializer);
                if (status == CTOOL_OK) {
                    status = cfront_update_definition_binding_type(context, binding_index,
                                                                   definition_type, name_token);
                }
                if (status == CTOOL_OK) {
                    status = cfront_record_object_definition(
                        context, binding_index, definition_type, specifiers.storage,
                        CTOOL_C_OBJECT_DEFINITION_EXPLICIT, initializer, name_token, &location,
                        &physical_location);
                }
                if (status != CTOOL_OK) {
                    return status;
                }
            } else if (specifiers.storage != CFRONT_STORAGE_EXTERN) {
                status = cfront_record_object_definition(
                    context, binding_index, type, specifiers.storage,
                    CTOOL_C_OBJECT_DEFINITION_TENTATIVE, CTOOL_C_AST_NONE, name_token, &location,
                    &physical_location);
                if (status != CTOOL_OK) {
                    return status;
                }
            }
        }
        (void)location;
        (void)physical_location;
        if (cfront_peek_is(context, ",") == CTOOL_TRUE) {
            (void)cfront_advance(context);
            has_prior_declarator = CTOOL_TRUE;
            continue;
        }
        return cfront_expected(context, ";");
    }
}

ctool_status_t cfront_enum_type(cfront_context_t *context, ctool_u32 *type_out,
                                       ctool_bool *anonymous_definition_out,
                                       ctool_bool *definition_out,
                                       ctool_bool *tag_previously_visible_out) {
    const ctool_c_pp_token_t *keyword = cfront_advance(context);
    const ctool_c_pp_token_t *name_token = cfront_peek(context);
    ctool_string_t name = ctool_string("");
    ctool_c_tag_t existing_tag;
    ctool_c_type_node_t node;
    ctool_u32 signed_int;
    ctool_u32 unsigned_int;
    ctool_u32 signed_long_long;
    ctool_u32 unsigned_long_long;
    ctool_u32 type = CFRONT_NONE;
    ctool_u32 current_tag_mark = 0u;
    ctool_bool has_existing = CTOOL_FALSE;
    ctool_bool block_enumerators =
        context->in_function_body == CTOOL_TRUE && context->prototype_scope_depth == 0u
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    cfront_binding_semantics_t binding_semantics;
    ctool_status_t status;
    cfront_zero(&binding_semantics, (ctool_u32)sizeof(binding_semantics));
    *anonymous_definition_out = CTOOL_FALSE;
    *definition_out = CTOOL_FALSE;
    *tag_previously_visible_out = CTOOL_FALSE;
    status = cfront_scalar_type(context, CTOOL_C_TYPE_SIGNED_INT, keyword, &signed_int);
    if (status == CTOOL_OK) {
        status = cfront_scalar_type(context, CTOOL_C_TYPE_UNSIGNED_INT, keyword, &unsigned_int);
    }
    if (status == CTOOL_OK) {
        status =
            cfront_scalar_type(context, CTOOL_C_TYPE_SIGNED_LONG_LONG, keyword, &signed_long_long);
    }
    if (status == CTOOL_OK) {
        status = cfront_scalar_type(context, CTOOL_C_TYPE_UNSIGNED_LONG_LONG, keyword,
                                    &unsigned_long_long);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (name_token != (const ctool_c_pp_token_t *)0 &&
        name_token->kind == CTOOL_C_PP_TOKEN_IDENTIFIER) {
        if (cfront_reserved_identifier(context, name_token) == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                       name_token, "enum tag cannot use a reserved word");
        }
        name = name_token->spelling;
        *tag_previously_visible_out = cfront_find_tag(context, name, (ctool_c_tag_t *)0);
        (void)cfront_advance(context);
        status = cfront_current_tag_scope_mark(context, &current_tag_mark);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       name_token, "enum tag scope is unavailable");
        }
        has_existing = cfront_peek_is(context, "{") == CTOOL_TRUE
                           ? cfront_find_tag_from(context, current_tag_mark, name, &existing_tag)
                           : cfront_find_tag(context, name, &existing_tag);
        if (has_existing == CTOOL_TRUE) {
            status = cfront_type_get(context, existing_tag.type, &node);
            if (status != CTOOL_OK || node.kind != CTOOL_C_TYPE_ENUM) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_REDEFINITION, name_token,
                                           "tag is redeclared with a different kind");
            }
            type = existing_tag.type;
        }
    }
    if (cfront_peek_is(context, "{") == CTOOL_FALSE) {
        if (name.size == 0u || has_existing == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                       keyword,
                                       "enum reference requires a previously declared tag");
        }
        *type_out = type;
        return CTOOL_OK;
    }
    if (has_existing == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_REDEFINITION,
                                   name_token, "enum tag already has a definition");
    }
    *definition_out = CTOOL_TRUE;
    cfront_node_init(&node, CTOOL_C_TYPE_ENUM, keyword);
    node.referenced_type = unsigned_int;
    status = cfront_type_append(context, &node, &type);
    if (status == CTOOL_OK && name.size != 0u) {
        status = cfront_append_tag(context, name, type, name_token);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    (void)cfront_advance(context);
    {
        ctool_u32 binding_mark = cfront_vector_mark(&context->bindings);
        ctool_u32 block_binding_mark = cfront_vector_mark(&context->block_bindings);
        ctool_u32 copy_mark = cfront_vector_mark(&context->enum_binding_copies);
        cfront_integer_t previous_value = {0ull, CFRONT_INTEGER_SIGNED_32};
        ctool_bool saw_value = CTOOL_FALSE;
        ctool_bool has_negative = CTOOL_FALSE;
        ctool_u64 maximum_nonnegative = 0ull;
        ctool_u64 maximum_negative_magnitude = 0ull;
        while (cfront_peek_is(context, "}") == CTOOL_FALSE) {
            const ctool_c_pp_token_t *enumerator = cfront_peek(context);
            cfront_integer_t value = {0ull, CFRONT_INTEGER_SIGNED_32};
            ctool_u32 enumerator_type;
            if (enumerator == (const ctool_c_pp_token_t *)0 ||
                enumerator->kind != CTOOL_C_PP_TOKEN_IDENTIFIER) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, enumerator,
                                           "enum definition requires an enumerator identifier");
            }
            if (cfront_reserved_identifier(context, enumerator) == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                           enumerator, "enumerator cannot use a reserved word");
            }
            (void)cfront_advance(context);
            if (cfront_peek_is(context, "=") == CTOOL_TRUE) {
                (void)cfront_advance(context);
                status = cfront_parse_constant_conditional(context, &value);
                if (status != CTOOL_OK) {
                    return status;
                }
            } else if (saw_value == CTOOL_TRUE) {
                ctool_u64 maximum = cfront_integer_unsigned(previous_value.kind) == CTOOL_TRUE
                                        ? cfront_integer_mask(previous_value.kind)
                                        : (cfront_integer_width(previous_value.kind) == 32u
                                               ? 0x7fffffffull
                                               : 0x7fffffffffffffffull);
                if (cfront_integer_negative(&previous_value) == CTOOL_FALSE &&
                    previous_value.bits == maximum) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW, enumerator,
                        "implicit enumerator value overflows its target integer type");
                }
                value = previous_value;
                value.bits = cfront_integer_normalize_bits(value.bits + 1ull, value.kind);
            }
            if (cfront_integer_negative(&value) == CTOOL_TRUE) {
                ctool_u64 magnitude = cfront_integer_magnitude(&value);
                has_negative = CTOOL_TRUE;
                if (magnitude > maximum_negative_magnitude) {
                    maximum_negative_magnitude = magnitude;
                }
            } else if (value.bits > maximum_nonnegative) {
                maximum_nonnegative = value.bits;
            }
            if (context->request->gnu_extensions == CTOOL_FALSE &&
                ((cfront_integer_negative(&value) == CTOOL_TRUE &&
                  cfront_integer_magnitude(&value) > 0x80000000ull) ||
                 (cfront_integer_negative(&value) == CTOOL_FALSE && value.bits > 0x7fffffffull))) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW, enumerator,
                    "C11 enumerator value is not representable as target int");
            }
            if ((cfront_integer_negative(&value) == CTOOL_TRUE &&
                 cfront_integer_magnitude(&value) <= 0x80000000ull) ||
                (cfront_integer_negative(&value) == CTOOL_FALSE && value.bits <= 0x7fffffffull)) {
                enumerator_type = signed_int;
            } else if (value.kind == CFRONT_INTEGER_SIGNED_64) {
                enumerator_type = signed_long_long;
            } else if (value.kind == CFRONT_INTEGER_UNSIGNED_64) {
                enumerator_type = unsigned_long_long;
            } else if (value.kind == CFRONT_INTEGER_UNSIGNED_32) {
                enumerator_type = unsigned_int;
            } else {
                enumerator_type = signed_int;
            }
            status =
                block_enumerators == CTOOL_TRUE
                    ? cfront_append_block_enumerator(context, enumerator, enumerator_type, value)
                    : cfront_append_binding(
                          context, CTOOL_C_BINDING_ENUMERATOR, CTOOL_C_STORAGE_NONE,
                          enumerator->spelling, enumerator_type, binding_semantics, enumerator,
                          &enumerator->location, &enumerator->physical_location, value.bits,
                          cfront_integer_unsigned(value.kind), (ctool_u32 *)0);
            if (status != CTOOL_OK) {
                return status;
            }
            saw_value = CTOOL_TRUE;
            previous_value = value;
            if (cfront_peek_is(context, ",") == CTOOL_TRUE) {
                (void)cfront_advance(context);
                if (cfront_peek_is(context, "}") == CTOOL_TRUE) {
                    break;
                }
            } else if (cfront_peek_is(context, "}") == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN, cfront_peek(context),
                                           "enum definition requires a comma");
            }
        }
        if (saw_value == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                       CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, keyword,
                                       "enum definition requires at least one enumerator");
        }
        (void)cfront_advance(context);
        if (has_negative == CTOOL_TRUE) {
            if (maximum_negative_magnitude <= 0x80000000ull &&
                maximum_nonnegative <= 0x7fffffffull) {
                node.referenced_type = signed_int;
            } else if (maximum_negative_magnitude <= 0x8000000000000000ull &&
                       maximum_nonnegative <= 0x7fffffffffffffffull) {
                node.referenced_type = signed_long_long;
            } else {
                return cfront_emit_failure(
                    context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW, keyword,
                    "no target integer type represents the complete enum range");
            }
        } else {
            node.referenced_type =
                maximum_nonnegative <= 0xffffffffull ? unsigned_int : unsigned_long_long;
        }
        {
            ctool_bool wide_identifiers =
                maximum_negative_magnitude > 0x80000000ull || maximum_nonnegative > 0x7fffffffull
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
            ctool_u32 binding_index;
            ctool_u32 final_identifier_type =
                wide_identifiers == CTOOL_TRUE ? node.referenced_type : signed_int;
            if (block_enumerators == CTOOL_TRUE) {
                for (binding_index = block_binding_mark;
                     binding_index < context->block_bindings.count; binding_index++) {
                    ctool_c_block_binding_t binding;
                    status = cfront_block_binding_get(context, binding_index, &binding);
                    if (status != CTOOL_OK || binding.kind != CTOOL_C_BINDING_ENUMERATOR) {
                        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                                   CTOOL_C_PARSE_DIAG_INTERNAL, keyword,
                                                   "block enumerator binding is unavailable");
                    }
                    binding.type = final_identifier_type;
                    status = cfront_vector_replace(context, &context->block_bindings, binding_index,
                                                   &binding);
                    if (status != CTOOL_OK) {
                        return cfront_storage_failure(context, status);
                    }
                }
            } else {
                for (binding_index = binding_mark; binding_index < context->bindings.count;
                     binding_index++) {
                    ctool_c_binding_t binding;
                    status = cfront_vector_get(&context->bindings, binding_index, &binding);
                    if (status == CTOOL_OK) {
                        status = cfront_vector_append(&context->enum_binding_copies, &binding,
                                                      (ctool_u32 *)0);
                    }
                    if (status != CTOOL_OK) {
                        return cfront_storage_failure(context, status);
                    }
                }
                status = cfront_rewind_bindings(context, binding_mark);
                if (status != CTOOL_OK) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, keyword,
                                               "enumerator binding rewind failed");
                }
                for (binding_index = copy_mark; binding_index < context->enum_binding_copies.count;
                     binding_index++) {
                    ctool_c_binding_t binding;
                    status =
                        cfront_vector_get(&context->enum_binding_copies, binding_index, &binding);
                    if (status == CTOOL_OK) {
                        binding.type = final_identifier_type;
                        status = cfront_store_binding(context, &binding, (ctool_u32 *)0);
                    }
                    if (status != CTOOL_OK) {
                        return cfront_storage_failure(context, status);
                    }
                }
                status = cfront_vector_rewind(&context->enum_binding_copies, copy_mark);
                if (status != CTOOL_OK) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, keyword,
                                               "enumerator binding scratch rewind failed");
                }
            }
        }
        status = cfront_type_update(context, type, &node);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    *type_out = type;
    *anonymous_definition_out = name.size == 0u ? CTOOL_TRUE : CTOOL_FALSE;
    return CTOOL_OK;
}
