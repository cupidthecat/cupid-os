/**
 * @file cupidc_frontend_declarations.cc
 * @brief Parse CupidC local declarations and static initializers.
 *
 * Creates bindings and object definitions after resolving declared
 * types, initializer expressions, and storage classes.
 */

#include "cupidc_frontend_internal.h"

static ctool_status_t cfront_parse_static_scalar_expression(cfront_context_t *context,
                                                            ctool_u32 target_type,
                                                            const ctool_c_pp_token_t *value_token,
                                                            ctool_u32 *initializer_out) {
    cfront_expression_value_t expression_value;
    cfront_static_scalar_t scalar;
    cfront_integer_type_t target_integer;
    ctool_bool target_is_integer = CTOOL_FALSE;
    ctool_bool matched = CTOOL_FALSE;
    ctool_bool preserve_integer_zero = CTOOL_FALSE;
    ctool_c_type_node_t target;
    ctool_u32 target_base;
    ctool_u32 target_qualifiers;
    ctool_u32 expression_mark = context->expressions.count;
    ctool_u32 child_mark = context->expression_children.count;
    ctool_status_t status;
    cfront_zero(&expression_value, (ctool_u32)sizeof(expression_value));
    cfront_zero(&scalar, (ctool_u32)sizeof(scalar));
    context->static_initializer_depth++;
    status = cfront_parse_body_conditional(context, &expression_value);
    context->static_initializer_depth--;
    if (status == CTOOL_OK) {
        status = cfront_evaluate_static_scalar(context, expression_value.expression, 0u,
                                               value_token != (const ctool_c_pp_token_t *)0
                                                   ? &value_token->location
                                                   : (const ctool_c_pp_location_t *)0,
                                               &scalar, &matched);
    }
    if (status == CTOOL_OK && matched == CTOOL_TRUE) {
        status = cfront_integer_type(context, target_type, &target_integer, &target_is_integer);
        if (status == CTOOL_OK) {
            status = cfront_underlying_type(context, target_type, &target_base, &target_qualifiers,
                                            &target);
            (void)target_base;
        }
        if (status == CTOOL_OK) {
            preserve_integer_zero =
                scalar.kind == CFRONT_STATIC_SCALAR_INTEGER && scalar.integer.bits == 0ull &&
                        target.kind == CTOOL_C_TYPE_LONG_DOUBLE &&
                        ((target_qualifiers | target.qualifiers) & CTOOL_C_QUAL_ATOMIC) == 0u
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
        }
        if (status == CTOOL_OK && preserve_integer_zero == CTOOL_FALSE) {
            status = cfront_convert_static_scalar(context, target_type,
                                                  value_token != (const ctool_c_pp_token_t *)0
                                                      ? &value_token->location
                                                      : (const ctool_c_pp_location_t *)0,
                                                  &scalar, &matched);
        }
    }
    if (status == CTOOL_OK && matched == CTOOL_FALSE) {
        status = cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, value_token,
            "static scalar initializer requires constant arithmetic operands");
    }
    if (status == CTOOL_OK && preserve_integer_zero == CTOOL_TRUE) {
        ctool_c_initializer_t initializer;
        cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_ZERO, target_type, value_token);
        status = cfront_append_initializer(context, &initializer, initializer_out);
    } else if (status == CTOOL_OK && target_is_integer == CTOOL_TRUE &&
               scalar.kind == CFRONT_STATIC_SCALAR_INTEGER) {
        ctool_c_initializer_t initializer;
        cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_INTEGER, target_type,
                                value_token);
        initializer.integer_bits =
            target_integer.width < 64u
                ? scalar.integer.bits & ((1ull << target_integer.width) - 1ull)
                : scalar.integer.bits;
        status = cfront_append_initializer(context, &initializer, initializer_out);
    } else if (status == CTOOL_OK &&
               (target.kind == CTOOL_C_TYPE_FLOAT || target.kind == CTOOL_C_TYPE_DOUBLE ||
                target.kind == CTOOL_C_TYPE_LONG_DOUBLE) &&
               scalar.kind == CFRONT_STATIC_SCALAR_FLOATING &&
               scalar.floating_kind == target.kind) {
        ctool_c_initializer_t initializer;
        cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_FLOATING, target_type,
                                value_token);
        initializer.integer_bits = scalar.floating_bits;
        initializer.floating_high_bits = scalar.floating_high_bits;
        status = cfront_append_initializer(context, &initializer, initializer_out);
    } else if (status == CTOOL_OK) {
        status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                     value_token,
                                     "static scalar evaluation produced an incompatible result");
    }
    {
        ctool_status_t rewind_status =
            cfront_vector_rewind(&context->expression_children, child_mark);
        if (rewind_status == CTOOL_OK) {
            rewind_status = cfront_vector_rewind(&context->expressions, expression_mark);
        }
        if (rewind_status != CTOOL_OK) {
            return cfront_storage_failure(context, rewind_status);
        }
    }
    return status;
}

ctool_status_t cfront_parse_static_initializer(cfront_context_t *context,
                                                      ctool_u32 *object_type_io,
                                                      ctool_u32 *initializer_out) {
    const ctool_c_pp_token_t *value_token = cfront_peek(context);
    cfront_integer_type_t target_integer;
    cfront_integer_t value = {0ull, CFRONT_INTEGER_SIGNED_32};
    ctool_bool contains_atomic_long_double = CTOOL_FALSE;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_status_t status;
    status = cfront_type_contains_property(context, *object_type_io,
                                           CFRONT_TYPE_PROPERTY_ATOMIC_LONG_DOUBLE,
                                           &contains_atomic_long_double);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (contains_atomic_long_double == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                   CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, value_token,
                                   "atomic static long double initialization is outside this "
                                   "constant-data slice");
    }
    if (cfront_peek_is(context, "{") == CTOOL_TRUE) {
        ctool_c_type_node_t target;
        ctool_c_type_node_t element;
        ctool_u32 target_base;
        ctool_u32 element_qualifiers;
        const ctool_c_pp_token_t *nested_value = cfront_token(context, context->position + 1u);
        ctool_bool character_string = CTOOL_FALSE;
        status = cfront_inspect_initializer_target(context, *object_type_io, &target_base, &target,
                                                   &element, &element_qualifiers);
        (void)target_base;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        character_string = target.kind == CTOOL_C_TYPE_ARRAY &&
                                   cfront_character_type_kind(element.kind) == CTOOL_TRUE &&
                                   (element_qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u &&
                                   nested_value != (const ctool_c_pp_token_t *)0 &&
                                   nested_value->kind == CTOOL_C_PP_TOKEN_STRING
                               ? CTOOL_TRUE
                               : CTOOL_FALSE;
        const ctool_c_pp_token_t *open = cfront_advance(context);
        ctool_u32 nested = CTOOL_C_AST_NONE;
        if (character_string == CTOOL_FALSE &&
            (target.kind == CTOOL_C_TYPE_ARRAY || target.kind == CTOOL_C_TYPE_RECORD)) {
            status = cfront_parse_aggregate_initializer(
                context, object_type_io, open, CTOOL_TRUE, CTOOL_TRUE,
                (const cfront_expression_value_t *)0, (const ctool_c_pp_token_t *)0, &nested);
            if (status == CTOOL_OK) {
                *initializer_out = nested;
            }
            return status;
        }
        status = cfront_enter_syntax(context, open);
        if (status != CTOOL_OK) {
            return status;
        }
        if (cfront_peek_is(context, "}") == CTOOL_TRUE) {
            status = cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                cfront_peek(context), "static initializer list requires one value");
        }
        if (status == CTOOL_OK) {
            status = cfront_parse_static_initializer(context, object_type_io, &nested);
        }
        if (status == CTOOL_OK && cfront_peek_is(context, ",") == CTOOL_TRUE) {
            (void)cfront_advance(context);
            if (cfront_peek_is(context, "}") == CTOOL_FALSE) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                    cfront_peek(context), "static initializer list has excess elements");
            }
        }
        if (status == CTOOL_OK) {
            status = cfront_expected(context, "}");
        }
        cfront_leave_syntax(context);
        if (status == CTOOL_OK) {
            *initializer_out = nested;
        }
        return status;
    }
    if (value_token != (const ctool_c_pp_token_t *)0 &&
        value_token->kind == CTOOL_C_PP_TOKEN_STRING) {
        return cfront_parse_string_initializer(context, object_type_io, value_token, CTOOL_TRUE,
                                               initializer_out);
    }
    status = cfront_integer_type(context, *object_type_io, &target_integer, &is_integer);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (is_integer == CTOOL_FALSE) {
        ctool_c_type_node_t target;
        ctool_u32 target_base;
        ctool_u32 target_qualifiers;
        status = cfront_underlying_type(context, *object_type_io, &target_base, &target_qualifiers,
                                        &target);
        (void)target_base;
        (void)target_qualifiers;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (target.kind == CTOOL_C_TYPE_ARRAY || target.kind == CTOOL_C_TYPE_RECORD) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, value_token,
                "static aggregate initializer requires a brace-enclosed list");
        }
        if (target.kind == CTOOL_C_TYPE_POINTER) {
            cfront_expression_value_t pointer_value;
            ctool_u32 expression_mark = context->expressions.count;
            ctool_u32 child_mark = context->expression_children.count;
            ctool_u32 address_reference = CTOOL_C_AST_NONE;
            ctool_c_initializer_address_kind_t address_kind = CTOOL_C_INITIALIZER_ADDRESS_NONE;
            ctool_i32 address_addend = 0;
            ctool_bytes_t address_string = ctool_bytes((const void *)0, 0u);
            ctool_bool has_binding_address = CTOOL_FALSE;
            ctool_bool has_string_address = CTOOL_FALSE;
            ctool_bool source_is_integer = CTOOL_FALSE;
            cfront_integer_type_t source_integer;
            cfront_zero(&pointer_value, (ctool_u32)sizeof(pointer_value));
            context->static_initializer_depth++;
            status = cfront_parse_body_conditional(context, &pointer_value);
            context->static_initializer_depth--;
            if (status == CTOOL_OK &&
                cfront_is_null_pointer_constant(&pointer_value) == CTOOL_TRUE) {
                ctool_c_initializer_t initializer;
                cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_ZERO, *object_type_io,
                                        value_token);
                status = cfront_append_initializer(context, &initializer, initializer_out);
            } else if (status == CTOOL_OK && pointer_value.pointer_cast_zero == CTOOL_TRUE) {
                ctool_c_initializer_t initializer;
                status = cfront_apply_assignment_conversion(
                    context, *object_type_io, value_token,
                    "static pointer initializer has incompatible type", &pointer_value);
                if (status == CTOOL_OK) {
                    cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_ZERO, *object_type_io,
                                            value_token);
                    status = cfront_append_initializer(context, &initializer, initializer_out);
                }
            } else if (status == CTOOL_OK) {
                status = cfront_integer_type(context, pointer_value.type, &source_integer,
                                             &source_is_integer);
                if (status == CTOOL_OK && source_is_integer == CTOOL_TRUE) {
                    status = cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                        value_token, "static pointer initializer requires a null pointer constant");
                }
                if (status == CTOOL_OK) {
                    status = cfront_apply_assignment_conversion(
                        context, *object_type_io, value_token,
                        "static pointer initializer has incompatible type", &pointer_value);
                }
                if (status == CTOOL_OK) {
                    status = cfront_extract_static_string_address(
                        context, &pointer_value, &address_string, &has_string_address);
                }
                if (status == CTOOL_OK && has_string_address == CTOOL_TRUE) {
                    ctool_c_initializer_t initializer;
                    cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_ADDRESS,
                                            *object_type_io, value_token);
                    initializer.string_bytes = address_string;
                    initializer.address_kind = CTOOL_C_INITIALIZER_ADDRESS_STRING;
                    initializer.address_addend = 0;
                    status = cfront_append_initializer(context, &initializer, initializer_out);
                } else if (status == CTOOL_OK) {
                    status = cfront_extract_static_binding_address(
                        context, &pointer_value, &address_kind, &address_reference, &address_addend,
                        &has_binding_address);
                }
                if (status == CTOOL_OK && has_string_address == CTOOL_FALSE &&
                    has_binding_address == CTOOL_TRUE) {
                    ctool_c_initializer_t initializer;
                    cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_ADDRESS,
                                            *object_type_io, value_token);
                    initializer.address_kind = address_kind;
                    initializer.address_reference = address_reference;
                    initializer.address_addend = address_addend;
                    status = cfront_append_initializer(context, &initializer, initializer_out);
                } else if (status == CTOOL_OK && has_string_address == CTOOL_FALSE) {
                    status = cfront_emit_failure(
                        context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                        value_token,
                        "static pointer initialization requires a supported address "
                        "constant");
                }
            }
            {
                ctool_status_t rewind_status =
                    cfront_vector_rewind(&context->expression_children, child_mark);
                if (rewind_status == CTOOL_OK) {
                    rewind_status = cfront_vector_rewind(&context->expressions, expression_mark);
                }
                if (rewind_status != CTOOL_OK) {
                    return cfront_storage_failure(context, rewind_status);
                }
            }
            return status;
        }
        if (target.kind == CTOOL_C_TYPE_FLOAT || target.kind == CTOOL_C_TYPE_DOUBLE ||
            target.kind == CTOOL_C_TYPE_LONG_DOUBLE) {
            if (target.kind == CTOOL_C_TYPE_LONG_DOUBLE) {
                if (cfront_static_initializer_has_floating_syntax(context, CTOOL_FALSE) ==
                    CTOOL_TRUE) {
                    return cfront_parse_static_scalar_expression(context, *object_type_io,
                                                                 value_token, initializer_out);
                }
                context->static_initializer_depth++;
                status = cfront_parse_constant_conditional(context, &value);
                context->static_initializer_depth--;
                if (status == CTOOL_OK) {
                    ctool_c_initializer_t initializer;
                    ctool_c_initializer_kind_t kind = value.bits == 0ull
                                                          ? CTOOL_C_INITIALIZER_ZERO
                                                          : CTOOL_C_INITIALIZER_FLOATING;
                    cfront_initializer_init(&initializer, kind, *object_type_io, value_token);
                    if (kind == CTOOL_C_INITIALIZER_FLOATING) {
                        cfront_static_integer_to_long_double(&value, &initializer.integer_bits,
                                                             &initializer.floating_high_bits);
                    }
                    status = cfront_append_initializer(context, &initializer, initializer_out);
                }
                return status;
            }
            if (((target_qualifiers | target.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u) {
                return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                           CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, value_token,
                                           "atomic static floating initialization is outside this "
                                           "constant-data slice");
            }
            if (value_token == (const ctool_c_pp_token_t *)0 ||
                cfront_peek_is(context, ";") == CTOOL_TRUE ||
                cfront_peek_is(context, ",") == CTOOL_TRUE ||
                cfront_peek_is(context, "}") == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, value_token,
                                           "static initializer requires a constant expression");
            }
            return cfront_parse_static_scalar_expression(context, *object_type_io, value_token,
                                                         initializer_out);
        }
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                   CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, value_token,
                                   "static initializer type is outside this constant-data slice");
    }
    if (value_token == (const ctool_c_pp_token_t *)0 ||
        cfront_peek_is(context, ";") == CTOOL_TRUE || cfront_peek_is(context, ",") == CTOOL_TRUE ||
        cfront_peek_is(context, "}") == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION,
                                   value_token,
                                   "static initializer requires a constant expression");
    }
    if (cfront_static_initializer_has_floating_syntax(context, CTOOL_FALSE) == CTOOL_TRUE) {
        return cfront_parse_static_scalar_expression(context, *object_type_io, value_token,
                                                     initializer_out);
    }
    context->static_initializer_depth++;
    status = cfront_parse_constant_conditional(context, &value);
    context->static_initializer_depth--;
    if (status == CTOOL_OK) {
        ctool_c_initializer_t initializer;
        value = cfront_integer_convert_to_type(value, &target_integer);
        cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_INTEGER, *object_type_io,
                                value_token);
        initializer.integer_bits = target_integer.width < 64u
                                       ? value.bits & ((1ull << target_integer.width) - 1ull)
                                       : value.bits;
        status = cfront_append_initializer(context, &initializer, initializer_out);
    }
    return status;
}

static ctool_status_t cfront_append_zero_initializer(cfront_context_t *context,
                                                     ctool_u32 object_type,
                                                     const ctool_c_pp_token_t *token,
                                                     ctool_u32 *initializer_out) {
    ctool_c_initializer_t initializer;
    ctool_bool contains_atomic_long_double = CTOOL_FALSE;
    ctool_status_t status;
    status =
        cfront_type_contains_property(context, object_type, CFRONT_TYPE_PROPERTY_ATOMIC_LONG_DOUBLE,
                                      &contains_atomic_long_double);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (contains_atomic_long_double == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                   CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, token,
                                   "atomic static long double initialization is outside this "
                                   "constant-data slice");
    }
    cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_ZERO, object_type, token);
    status = cfront_vector_append(&context->initializers, &initializer, initializer_out);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure_at(context, status, token);
}

ctool_bool cfront_find_object_definition(const cfront_context_t *context, ctool_u32 binding,
                                                cfront_object_definition_t *definition_out,
                                                ctool_u32 *index_out) {
    ctool_u32 index;
    for (index = 0u; index < context->object_definitions.count; index++) {
        cfront_object_definition_t definition;
        if (cfront_vector_get(&context->object_definitions, index, &definition) != CTOOL_OK) {
            return CTOOL_FALSE;
        }
        if (definition.definition.binding == binding) {
            if (definition_out != (cfront_object_definition_t *)0) {
                *definition_out = definition;
            }
            if (index_out != (ctool_u32 *)0) {
                *index_out = index;
            }
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

ctool_status_t cfront_record_object_definition(
    cfront_context_t *context, ctool_u32 binding, ctool_u32 declared_type, cfront_storage_t storage,
    ctool_c_object_definition_kind_t kind, ctool_u32 initializer, const ctool_c_pp_token_t *token,
    const ctool_c_pp_location_t *location, const ctool_c_pp_location_t *physical_location) {
    cfront_object_definition_t existing;
    cfront_object_definition_t definition;
    ctool_u32 existing_index = CTOOL_C_AST_NONE;
    ctool_bool found = cfront_find_object_definition(context, binding, &existing, &existing_index);
    if (found == CTOOL_TRUE && existing.definition.kind == CTOOL_C_OBJECT_DEFINITION_EXPLICIT) {
        if (kind == CTOOL_C_OBJECT_DEFINITION_EXPLICIT) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_REDEFINITION,
                                       token, "file-scope object already has a definition");
        }
        return CTOOL_OK;
    }
    cfront_zero(&definition, (ctool_u32)sizeof(definition));
    definition.definition.binding = binding;
    definition.definition.declared_type = declared_type;
    definition.definition.storage = cfront_public_storage(storage);
    definition.definition.kind = kind;
    definition.definition.initializer = initializer;
    definition.definition.location = *location;
    definition.definition.physical_location = *physical_location;
    definition.token = token;
    if (found == CTOOL_TRUE) {
        ctool_status_t status = cfront_vector_replace(context, &context->object_definitions,
                                                      existing_index, &definition);
        return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
    }
    {
        ctool_status_t status =
            cfront_vector_append(&context->object_definitions, &definition, (ctool_u32 *)0);
        return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
    }
}

ctool_status_t cfront_update_definition_binding_type(cfront_context_t *context,
                                                            ctool_u32 binding_index,
                                                            ctool_u32 definition_type,
                                                            const ctool_c_pp_token_t *token) {
    ctool_c_binding_t binding;
    ctool_bool compatible = CTOOL_FALSE;
    ctool_u32 composite = CTOOL_C_TYPE_NONE;
    ctool_status_t status = cfront_binding_get(context, binding_index, &binding);
    if (status == CTOOL_OK) {
        status = cfront_types_compatible(context, binding.type, definition_type, &compatible);
    }
    if (status == CTOOL_OK && compatible == CTOOL_TRUE) {
        status = cfront_composite_type(context, binding.type, definition_type, &composite);
    }
    if (status != CTOOL_OK) {
        if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
            status == CTOOL_ERR_NO_MEMORY) {
            return cfront_storage_failure(context, status);
        }
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "file-scope definition type merge failed");
    }
    if (compatible == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_REDEFINITION, token,
                                   "file-scope object definition conflicts with its declarations");
    }
    if (binding.type != composite) {
        binding.type = composite;
        status = cfront_vector_replace(context, &context->bindings, binding_index, &binding);
    }
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t cfront_finalize_object_definitions(cfront_context_t *context) {
    ctool_u32 index;
    for (index = 0u; index < context->object_definitions.count; index++) {
        cfront_object_definition_t definition;
        ctool_c_binding_t binding;
        ctool_c_type_node_t type;
        ctool_u32 base;
        ctool_u32 qualifiers;
        cfront_zero(&definition, (ctool_u32)sizeof(definition));
        cfront_zero(&binding, (ctool_u32)sizeof(binding));
        ctool_status_t status = cfront_vector_get(&context->object_definitions, index, &definition);
        if (status == CTOOL_OK) {
            status = cfront_binding_get(context, definition.definition.binding, &binding);
        }
        if (status != CTOOL_OK || binding.kind != CTOOL_C_BINDING_OBJECT) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       definition.token,
                                       "file-scope object definition is unavailable");
        }
        if (definition.definition.kind == CTOOL_C_OBJECT_DEFINITION_EXPLICIT) {
            continue;
        }
        definition.definition.declared_type = binding.type;
        status = cfront_underlying_type(context, binding.type, &base, &qualifiers, &type);
        (void)base;
        (void)qualifiers;
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       definition.token,
                                       "tentative definition type is unavailable");
        }
        if (type.kind == CTOOL_C_TYPE_ARRAY && type.array_bound_kind == CTOOL_C_ARRAY_UNSPECIFIED) {
            ctool_u32 completed_type = CTOOL_C_TYPE_NONE;
            if (binding.linkage == CTOOL_C_LINKAGE_INTERNAL) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME, definition.token,
                    "internal tentative definition requires a complete object type");
            }
            type.array_bound_kind = CTOOL_C_ARRAY_FIXED;
            type.element_count = 1u;
            status = cfront_type_append(context, &type, &completed_type);
            if (status == CTOOL_OK) {
                status = cfront_update_definition_binding_type(
                    context, definition.definition.binding, completed_type, definition.token);
            }
            if (status != CTOOL_OK) {
                return status;
            }
            status = cfront_binding_get(context, definition.definition.binding, &binding);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           definition.token,
                                           "completed tentative definition binding is unavailable");
            }
            definition.definition.declared_type = binding.type;
        } else if ((type.kind == CTOOL_C_TYPE_RECORD && type.record_complete == CTOOL_FALSE) ||
                   type.kind == CTOOL_C_TYPE_VOID || type.kind == CTOOL_C_TYPE_FUNCTION) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                       definition.token,
                                       "tentative definition requires a complete object type");
        }
        status =
            cfront_append_zero_initializer(context, definition.definition.declared_type,
                                           definition.token, &definition.definition.initializer);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_vector_replace(context, &context->object_definitions, index, &definition);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    return CTOOL_OK;
}

ctool_status_t cfront_finalize_function_declarations(cfront_context_t *context) {
    ctool_u32 binding_index;
    for (binding_index = 0u; binding_index < context->bindings.count; binding_index++) {
        ctool_c_binding_t binding;
        ctool_bool has_definition = CTOOL_FALSE;
        ctool_u32 definition_index;
        ctool_status_t status = cfront_binding_get(context, binding_index, &binding);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (binding.kind != CTOOL_C_BINDING_FUNCTION ||
            binding.linkage != CTOOL_C_LINKAGE_EXTERNAL ||
            (binding.function_declaration_flags & CTOOL_C_FUNCTION_DECL_INLINE) == 0u) {
            continue;
        }
        for (definition_index = 0u; definition_index < context->function_definitions.count;
             definition_index++) {
            ctool_c_function_definition_t definition;
            status =
                cfront_vector_get(&context->function_definitions, definition_index, &definition);
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            if (definition.binding == binding_index) {
                has_definition = CTOOL_TRUE;
                break;
            }
        }
        if (has_definition == CTOOL_FALSE) {
            return cfront_emit_location_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_FUNCTION_DEFINITION, &binding.location,
                "external-linkage inline function requires a definition in this "
                "translation unit");
        }
    }
    return CTOOL_OK;
}

ctool_status_t cfront_parse_block_declaration(cfront_context_t *context,
                                                     ctool_bool is_for_initializer,
                                                     ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *declaration_token = cfront_peek(context);
    cfront_specifiers_t specifiers;
    ctool_u32 tag_mark = context->tags.count;
    ctool_u32 first_binding = context->block_bindings.count;
    ctool_u32 binding_count = 0u;
    ctool_status_t status = cfront_parse_specifiers(context, &specifiers);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_validate_block_tag_specifier(context, &specifiers);
    if (status != CTOOL_OK) {
        return status;
    }
    if (specifiers.function_declaration_flags != 0u && is_for_initializer == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   specifiers.inline_token,
                                   "for initializer cannot use a function specifier");
    }
    if (cfront_attributes_any(&specifiers.attributes) == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   cfront_first_attribute_token(&specifiers.attributes),
                                   "block declaration attributes are outside this body slice");
    }
    if (is_for_initializer == CTOOL_TRUE && cfront_peek_is(context, ";") == CTOOL_FALSE &&
        context->tags.count != tag_mark) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                   specifiers.block_tag_specifier_token,
                                   "for initializer declaration cannot introduce a tag");
    }
    if (cfront_peek_is(context, ";") == CTOOL_TRUE) {
        ctool_c_statement_t statement;
        ctool_c_type_node_t empty_type;
        ctool_u32 empty_base;
        ctool_u32 empty_qualifiers;
        ctool_bool type_qualified = CTOOL_FALSE;
        if (is_for_initializer == CTOOL_TRUE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR, declaration_token,
                "for initializer declaration must declare an automatic or register object");
        }
        if (specifiers.block_tag_specifier_token != (const ctool_c_pp_token_t *)0 &&
            specifiers.tag_definition == CTOOL_FALSE) {
            status = cfront_underlying_type(context, specifiers.type, &empty_base,
                                            &empty_qualifiers, &empty_type);
            (void)empty_base;
            if (status != CTOOL_OK ||
                (empty_type.kind != CTOOL_C_TYPE_RECORD && empty_type.kind != CTOOL_C_TYPE_ENUM)) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           declaration_token,
                                           "empty block tag declaration type is unavailable");
            }
            type_qualified = empty_qualifiers != 0u ? CTOOL_TRUE : CTOOL_FALSE;
        }
        if ((specifiers.storage != CFRONT_STORAGE_NONE || type_qualified == CTOOL_TRUE) &&
            specifiers.tag_definition == CTOOL_FALSE &&
            (context->tags.count == tag_mark || specifiers.tag_previously_visible == CTOOL_TRUE)) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR, declaration_token,
                specifiers.storage != CFRONT_STORAGE_NONE
                    ? "storage-qualified empty declaration does not introduce a tag"
                    : "type-qualified empty declaration does not introduce a tag");
        }
        if (specifiers.empty_declaration_valid == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                       declaration_token,
                                       "block declaration does not declare an identifier or tag");
        }
        (void)cfront_advance(context);
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_DECLARATION, declaration_token);
        statement.first_block_binding = first_binding;
        statement.block_binding_count = context->block_bindings.count - first_binding;
        return cfront_append_statement(context, &statement, statement_out);
    }
    if ((specifiers.storage == CFRONT_STORAGE_TYPEDEF && is_for_initializer == CTOOL_TRUE) ||
        (specifiers.storage == CFRONT_STORAGE_EXTERN && is_for_initializer == CTOOL_TRUE) ||
        (specifiers.storage == CFRONT_STORAGE_STATIC && is_for_initializer == CTOOL_TRUE)) {
        return cfront_emit_failure(
            context, is_for_initializer == CTOOL_TRUE ? CTOOL_ERR_INPUT : CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_PARSE_DIAG_STATEMENT, declaration_token,
            is_for_initializer == CTOOL_TRUE
                ? "for initializer declaration requires automatic or register storage"
                : "block storage class is outside this body slice");
    }
    for (;;) {
        const ctool_c_pp_token_t *name_token = cfront_peek(context);
        cfront_attributes_t declarator_attributes;
        ctool_c_pp_location_t location;
        ctool_c_pp_location_t physical_location;
        ctool_c_block_binding_t block_binding;
        ctool_c_type_node_t node;
        ctool_string_t name = ctool_string("");
        ctool_u32 root = CFRONT_NONE;
        ctool_u32 type = CFRONT_NONE;
        ctool_u32 base;
        ctool_u32 qualifiers;
        ctool_u32 binding_index;
        ctool_u32 linkage_binding = CTOOL_C_AST_NONE;
        ctool_bool complete = CTOOL_FALSE;
        ctool_bool has_initializer;
        ctool_bool binding_reserved = CTOOL_FALSE;
        ctool_bool compatible_redeclaration = CTOOL_FALSE;
        ctool_c_block_binding_t prior_binding;
        cfront_zero(&prior_binding, (ctool_u32)sizeof(prior_binding));
        cfront_zero(&declarator_attributes, (ctool_u32)sizeof(declarator_attributes));
        status = cfront_parse_declarator(context, CTOOL_FALSE, &root);
        if (status == CTOOL_OK) {
            status = cfront_build_declarator(context, root, specifiers.type, &type, &name,
                                             &location, &physical_location);
        }
        if (status == CTOOL_OK) {
            status = cfront_parse_attributes(context, &declarator_attributes);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (cfront_attributes_any(&declarator_attributes) == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                       cfront_first_attribute_token(&declarator_attributes),
                                       "block declaration attributes are outside this body slice");
        }
        has_initializer = cfront_peek_is(context, "=");
        cfront_block_binding_init(&block_binding, name, type, specifiers.storage, &location,
                                  &physical_location);
        if (specifiers.storage == CFRONT_STORAGE_TYPEDEF) {
            ctool_u32 prior_index;
            status = cfront_validate_function_specifier_context(
                context, &specifiers, CTOOL_FALSE,
                "inline function specifier requires a function declaration");
            if (status != CTOOL_OK) {
                return status;
            }
            if (has_initializer == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                           cfront_peek(context),
                                           "block typedef declaration cannot have an initializer");
            }
            block_binding.kind = CTOOL_C_BINDING_TYPEDEF;
            if (cfront_current_block_name_exists(context, name) == CTOOL_TRUE &&
                cfront_find_active_block_binding(context, name, &prior_binding, &prior_index) ==
                    CTOOL_TRUE &&
                prior_binding.kind == CTOOL_C_BINDING_TYPEDEF) {
                ctool_bool same = CTOOL_FALSE;
                (void)prior_index;
                status = cfront_types_same(context, prior_binding.type, type, &same);
                if (status != CTOOL_OK) {
                    return status;
                }
                if (same == CTOOL_FALSE) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_REDEFINITION, name_token,
                        "block typedef has a different type in the same scope");
                }
                compatible_redeclaration = CTOOL_TRUE;
            }
        }
        if (specifiers.storage != CFRONT_STORAGE_TYPEDEF) {
            status = cfront_underlying_type(context, type, &base, &qualifiers, &node);
            (void)base;
            (void)qualifiers;
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           name_token, "block declaration type is unavailable");
            }
            if (node.kind == CTOOL_C_TYPE_FUNCTION) {
                if (is_for_initializer == CTOOL_TRUE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                               CTOOL_C_PARSE_DIAG_STATEMENT, name_token,
                                               "for initializer cannot declare a function");
                }
                if (specifiers.storage != CFRONT_STORAGE_NONE &&
                    specifiers.storage != CFRONT_STORAGE_EXTERN) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS,
                        declaration_token,
                        "block function declaration has an invalid storage class");
                }
                if (has_initializer == CTOOL_TRUE) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                        cfront_peek(context),
                        "block function declaration cannot have an initializer");
                }
                if (cfront_peek_is(context, "{") == CTOOL_TRUE) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_FUNCTION_DEFINITION,
                        cfront_peek(context),
                        "nested function definitions are outside this body slice");
                }
                block_binding.kind = CTOOL_C_BINDING_FUNCTION;
            } else {
                status = cfront_validate_function_specifier_context(
                    context, &specifiers, CTOOL_FALSE,
                    "inline function specifier requires a function declaration");
                if (status != CTOOL_OK) {
                    return status;
                }
                if (specifiers.storage == CFRONT_STORAGE_EXTERN && has_initializer == CTOOL_TRUE) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                        cfront_peek(context),
                        "block extern object declaration cannot have an initializer");
                }
                status = cfront_type_is_complete_object_now(context, type, &complete);
                if (status != CTOOL_OK) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, name_token,
                                               "block object completeness is unavailable");
                }
                if (complete == CTOOL_FALSE && specifiers.storage != CFRONT_STORAGE_EXTERN) {
                    if (has_initializer == CTOOL_FALSE || node.kind != CTOOL_C_TYPE_ARRAY ||
                        node.array_bound_kind != CTOOL_C_ARRAY_UNSPECIFIED) {
                        return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                                   CTOOL_C_PARSE_DIAG_TYPE_NAME, name_token,
                                                   "block object requires a complete object type");
                    }
                }
            }
        }
        if (block_binding.kind == CTOOL_C_BINDING_FUNCTION ||
            specifiers.storage == CFRONT_STORAGE_EXTERN) {
            cfront_binding_semantics_t binding_semantics;
            ctool_c_binding_t canonical_binding;
            ctool_u32 prior_index;
            ctool_u32 visible_function_type = CTOOL_C_TYPE_NONE;
            ctool_bool has_visible_function_type = CTOOL_FALSE;
            if (block_binding.kind == CTOOL_C_BINDING_FUNCTION) {
                has_visible_function_type =
                    cfront_find_visible_function_type(context, name, &visible_function_type);
            }
            if (cfront_current_block_name_exists(context, name) == CTOOL_TRUE &&
                cfront_find_active_block_binding(context, name, &prior_binding, &prior_index) ==
                    CTOOL_TRUE &&
                prior_binding.kind == block_binding.kind &&
                prior_binding.linkage_binding != CTOOL_C_AST_NONE) {
                (void)prior_index;
                compatible_redeclaration = CTOOL_TRUE;
            }
            cfront_zero(&binding_semantics, (ctool_u32)sizeof(binding_semantics));
            binding_semantics.function_declaration_flags = specifiers.function_declaration_flags;
            status = cfront_append_binding(context, block_binding.kind,
                                           cfront_public_storage(specifiers.storage), name, type,
                                           binding_semantics, name_token, &location,
                                           &physical_location, 0ull, CTOOL_FALSE, &linkage_binding);
            if (status != CTOOL_OK) {
                return status;
            }
            status = cfront_binding_get(context, linkage_binding, &canonical_binding);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           name_token, "block linked binding is unavailable");
            }
            if (compatible_redeclaration == CTOOL_TRUE &&
                prior_binding.linkage_binding != linkage_binding) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           name_token,
                                           "block redeclaration changed linked identity");
            }
            if (block_binding.kind == CTOOL_C_BINDING_FUNCTION) {
                block_binding.type = type;
                if (has_visible_function_type == CTOOL_TRUE) {
                    status = cfront_composite_type(context, visible_function_type, type,
                                                   &block_binding.type);
                    if (status != CTOOL_OK) {
                        return status;
                    }
                }
            } else {
                block_binding.type = canonical_binding.type;
            }
            block_binding.linkage_binding = linkage_binding;
        } else if (has_initializer == CTOOL_TRUE) {
            const ctool_c_pp_token_t *initializer_token;
            status = cfront_validate_new_block_binding_name(context, name, name_token);
            if (status != CTOOL_OK) {
                return status;
            }
            status = cfront_prepare_pending_block_binding(context, &block_binding);
            if (status == CTOOL_OK) {
                binding_reserved = CTOOL_TRUE;
                initializer_token = cfront_advance(context);
                status = specifiers.storage == CFRONT_STORAGE_STATIC
                             ? cfront_parse_static_initializer(context, &type,
                                                               &block_binding.initializer)
                             : cfront_parse_block_initializer(context, &type, initializer_token,
                                                              &block_binding.initializer);
            }
            if (status != CTOOL_OK) {
                cfront_clear_pending_block_binding(context);
                return status;
            }
            block_binding.type = type;
        } else if (specifiers.storage == CFRONT_STORAGE_STATIC) {
            status = cfront_append_zero_initializer(context, type, name_token,
                                                    &block_binding.initializer);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        if (block_binding.kind == CTOOL_C_BINDING_OBJECT) {
            status = cfront_type_is_complete_object_now(context, block_binding.type, &complete);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           name_token,
                                           "completed block object type is unavailable");
            }
            if (complete == CTOOL_FALSE && specifiers.storage != CFRONT_STORAGE_EXTERN) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                           name_token,
                                           "block object requires a complete object type");
            }
        }
        status = binding_reserved == CTOOL_TRUE
                     ? cfront_publish_pending_block_binding(context, &block_binding, &binding_index)
                     : cfront_append_block_binding(context, &block_binding, name_token,
                                                   compatible_redeclaration, &binding_index);
        if (binding_reserved == CTOOL_TRUE) {
            cfront_clear_pending_block_binding(context);
        }
        (void)binding_index;
        if (status != CTOOL_OK) {
            return status;
        }
        binding_count = context->block_bindings.count - first_binding;
        if (cfront_peek_is(context, ",") == CTOOL_TRUE) {
            (void)cfront_advance(context);
            continue;
        }
        status = cfront_expected(context, ";");
        break;
    }
    if (status == CTOOL_OK) {
        ctool_c_statement_t statement;
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_DECLARATION, declaration_token);
        statement.first_block_binding = first_binding;
        statement.block_binding_count = binding_count;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    return status;
}
