/**
 * @file cupidc_frontend_syntax_nodes.cc
 * @brief Build CupidC expression, statement, and initializer nodes.
 *
 * Allocates parser nodes and records their source spans, bindings,
 * and string and initializer data.
 */

#include "cupidc_frontend_internal.h"

void cfront_expression_init(ctool_c_expression_t *expression, ctool_c_expression_kind_t kind,
                                   const ctool_c_pp_location_t *location,
                                   const ctool_c_pp_location_t *physical_location) {
    cfront_zero(expression, (ctool_u32)sizeof(*expression));
    expression->kind = kind;
    expression->reference = CTOOL_C_AST_NONE;
    expression->first_child = CTOOL_C_AST_NONE;
    expression->computation_type = CTOOL_C_TYPE_NONE;
    expression->first_block_binding = CTOOL_C_AST_NONE;
    if (location != (const ctool_c_pp_location_t *)0 &&
        physical_location != (const ctool_c_pp_location_t *)0) {
        expression->location = *location;
        expression->physical_location = *physical_location;
    }
}

void cfront_statement_init(ctool_c_statement_t *statement, ctool_c_statement_kind_t kind,
                                  const ctool_c_pp_token_t *token) {
    cfront_zero(statement, (ctool_u32)sizeof(*statement));
    statement->kind = kind;
    statement->first_child = CTOOL_C_AST_NONE;
    statement->expression = CTOOL_C_AST_NONE;
    statement->first_block_binding = CTOOL_C_AST_NONE;
    statement->label = CTOOL_C_AST_NONE;
    statement->initializer_statement = CTOOL_C_AST_NONE;
    statement->condition = CTOOL_C_AST_NONE;
    statement->iteration = CTOOL_C_AST_NONE;
    statement->body = CTOOL_C_AST_NONE;
    statement->else_body = CTOOL_C_AST_NONE;
    statement->assembly = CTOOL_C_AST_NONE;
    if (token != (const ctool_c_pp_token_t *)0) {
        statement->location = token->location;
        statement->physical_location = token->physical_location;
    }
}

ctool_status_t cfront_append_expression(cfront_context_t *context,
                                               const ctool_c_expression_t *expression,
                                               ctool_u32 *expression_out) {
    ctool_status_t status = cfront_vector_append(&context->expressions, expression, expression_out);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t
cfront_attach_expression_block_bindings(cfront_context_t *context, ctool_u32 expression_index,
                                        ctool_u32 first_binding, ctool_u32 binding_count,
                                        ctool_u32 child_offset, const ctool_c_pp_token_t *token) {
    ctool_c_expression_t expression;
    ctool_u32 binding_index;
    ctool_status_t status;
    if (binding_count == 0u || context->constant_evaluation_suppression_depth != 0u) {
        return CTOOL_OK;
    }
    if (expression_index >= context->expressions.count ||
        first_binding > context->block_bindings.count ||
        binding_count > context->block_bindings.count - first_binding ||
        cfront_vector_get(&context->expressions, expression_index, &expression) != CTOOL_OK ||
        expression.first_block_binding != CTOOL_C_AST_NONE ||
        expression.block_binding_count != 0u || expression.block_binding_child_offset != 0u ||
        child_offset > expression.child_count) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "expression block-binding slice is invalid");
    }
    for (binding_index = first_binding; binding_index < first_binding + binding_count;
         binding_index++) {
        ctool_c_block_binding_t binding;
        status = cfront_block_binding_get(context, binding_index, &binding);
        if (status != CTOOL_OK ||
            (binding.kind != CTOOL_C_BINDING_ENUMERATOR &&
             (binding.kind != CTOOL_C_BINDING_FUNCTION ||
              binding.implicit_function_declaration != CTOOL_TRUE)) ||
            binding.activation_expression != CTOOL_C_AST_NONE ||
            binding.activation_initializer != CTOOL_C_AST_NONE) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       token, "expression block binding is invalid");
        }
        binding.activation_expression = expression_index;
        status = cfront_vector_replace(context, &context->block_bindings, binding_index, &binding);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    expression.first_block_binding = first_binding;
    expression.block_binding_count = binding_count;
    expression.block_binding_child_offset = child_offset;
    status = cfront_vector_replace(context, &context->expressions, expression_index, &expression);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t cfront_append_statement(cfront_context_t *context,
                                              const ctool_c_statement_t *statement,
                                              ctool_u32 *statement_out) {
    ctool_status_t status = cfront_vector_append(&context->statements, statement, statement_out);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_bool cfront_ordinary_narrow_string_token(const ctool_c_pp_token_t *token) {
    return token != (const ctool_c_pp_token_t *)0 && token->kind == CTOOL_C_PP_TOKEN_STRING &&
           token->spelling.size >= 2u && token->spelling.data[0] == '"' &&
           token->spelling.data[token->spelling.size - 1u] == '"';
}

static ctool_status_t cfront_decode_narrow_string_token(cfront_context_t *context,
                                                        const ctool_c_pp_token_t *token,
                                                        ctool_buffer_t *bytes) {
    ctool_u32 index;
    if (cfront_ordinary_narrow_string_token(token) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   token,
                                   "only ordinary narrow string literals are supported in bodies");
    }
    index = 1u;
    while (index + 1u < token->spelling.size) {
        ctool_u32 value = (ctool_u8)token->spelling.data[index++];
        ctool_status_t status;
        if (value == (ctool_u32)'\\') {
            char escaped;
            if (index >= token->spelling.size - 1u) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                           token, "string literal escape is incomplete");
            }
            escaped = token->spelling.data[index++];
            switch (escaped) {
                case '\'':
                case '"':
                case '?':
                case '\\':
                    value = (ctool_u8)escaped;
                    break;
                case 'a':
                    value = 7u;
                    break;
                case 'b':
                    value = 8u;
                    break;
                case 'f':
                    value = 12u;
                    break;
                case 'n':
                    value = 10u;
                    break;
                case 'r':
                    value = 13u;
                    break;
                case 't':
                    value = 9u;
                    break;
                case 'v':
                    value = 11u;
                    break;
                case 'x': {
                    ctool_u32 digit;
                    ctool_bool saw_digit = CTOOL_FALSE;
                    value = 0u;
                    while (index + 1u < token->spelling.size &&
                           ctool_c_digit_value(token->spelling.data[index], &digit) == CTOOL_TRUE) {
                        saw_digit = CTOOL_TRUE;
                        if (value > (255u - digit) / 16u) {
                            return cfront_emit_failure(
                                context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_EXPRESSION, token,
                                "narrow string hexadecimal escape exceeds one target byte");
                        }
                        value = value * 16u + digit;
                        index++;
                    }
                    if (saw_digit == CTOOL_FALSE) {
                        return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                                   CTOOL_C_PARSE_DIAG_EXPRESSION, token,
                                                   "string hexadecimal escape requires a digit");
                    }
                    break;
                }
                default:
                    if (escaped >= '0' && escaped <= '7') {
                        ctool_u32 count = 1u;
                        value = (ctool_u32)(escaped - '0');
                        while (count < 3u && index + 1u < token->spelling.size &&
                               token->spelling.data[index] >= '0' &&
                               token->spelling.data[index] <= '7') {
                            value = value * 8u + (ctool_u32)(token->spelling.data[index] - '0');
                            index++;
                            count++;
                        }
                        if (value > 255u) {
                            return cfront_emit_failure(
                                context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_EXPRESSION, token,
                                "narrow string octal escape exceeds one target byte");
                        }
                    } else {
                        return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                                   CTOOL_C_PARSE_DIAG_EXPRESSION, token,
                                                   "string literal escape is unsupported");
                    }
                    break;
            }
        }
        status = ctool_buffer_put_u8(bytes, (ctool_u8)value);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    return CTOOL_OK;
}

ctool_status_t cfront_decode_body_string(cfront_context_t *context,
                                                ctool_bytes_t *owned_out) {
    const ctool_limits_t *limits = ctool_job_limits(context->job);
    ctool_buffer_t *decoded = (ctool_buffer_t *)0;
    ctool_bytes_t decoded_view;
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(context->job);
    ctool_u32 initial = limits->output_bytes < 64u ? limits->output_bytes : 64u;
    ctool_status_t status =
        ctool_job_open_buffer(context->job, initial, limits->output_bytes, &decoded);
    while (status == CTOOL_OK && cfront_peek(context) != (const ctool_c_pp_token_t *)0 &&
           cfront_peek(context)->kind == CTOOL_C_PP_TOKEN_STRING) {
        status = cfront_decode_narrow_string_token(context, cfront_peek(context), decoded);
        if (status == CTOOL_OK) {
            (void)cfront_advance(context);
        }
    }
    if (status == CTOOL_OK) {
        status = ctool_buffer_put_u8(decoded, 0u);
    }
    decoded_view =
        status == CTOOL_OK ? ctool_buffer_view(decoded) : ctool_bytes((const void *)0, 0u);
    if (status == CTOOL_OK) {
        status = ctool_arena_copy_bytes(ctool_job_arena(context->job), decoded_view, owned_out);
    }
    if (decoded != (ctool_buffer_t *)0) {
        ctool_buffer_close(decoded);
    }
    if (status != CTOOL_OK) {
        if (ctool_job_diagnostic_count(context->job) != diagnostic_count) {
            return status;
        }
        return cfront_storage_failure(context, status);
    }
    return CTOOL_OK;
}

ctool_status_t cfront_parse_body_string(cfront_context_t *context,
                                               cfront_expression_value_t *value_out) {
    const ctool_c_pp_token_t *first = cfront_peek(context);
    ctool_bytes_t owned = {0};
    ctool_c_type_node_t array;
    ctool_c_expression_t expression;
    ctool_u32 character_type;
    ctool_u32 array_type;
    ctool_status_t status = cfront_decode_body_string(context, &owned);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_scalar_type(context, CTOOL_C_TYPE_CHAR, first, &character_type);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    cfront_node_init(&array, CTOOL_C_TYPE_ARRAY, first);
    array.referenced_type = character_type;
    array.array_bound_kind = CTOOL_C_ARRAY_FIXED;
    array.element_count = owned.size;
    status = cfront_type_append(context, &array, &array_type);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    cfront_expression_init(&expression, CTOOL_C_EXPRESSION_STRING, &first->location,
                           &first->physical_location);
    expression.type = array_type;
    expression.string_bytes = owned;
    status = cfront_append_expression(context, &expression, &value_out->expression);
    if (status == CTOOL_OK) {
        value_out->type = array_type;
        value_out->is_lvalue = CTOOL_TRUE;
        value_out->is_bit_field = CTOOL_FALSE;
        value_out->bit_width = 0u;
        value_out->address_forbidden = CTOOL_FALSE;
        cfront_constant_value_clear(value_out);
    }
    return status;
}

ctool_bool cfront_find_active_parameter(const cfront_context_t *context, ctool_string_t name,
                                               ctool_u32 *parameter_out, ctool_u32 *type_out) {
    ctool_c_type_node_t function;
    ctool_u32 index;
    if (context->in_function_body == CTOOL_FALSE ||
        cfront_type_get(context, context->active_function_type, &function) != CTOOL_OK ||
        function.kind != CTOOL_C_TYPE_FUNCTION) {
        return CTOOL_FALSE;
    }
    index = function.parameter_count;
    while (index != 0u) {
        ctool_c_parameter_t parameter;
        ctool_u32 parameter_index = function.first_parameter + (index - 1u);
        if (cfront_vector_get(&context->parameters, parameter_index, &parameter) != CTOOL_OK) {
            return CTOOL_FALSE;
        }
        if (cfront_string_equal(parameter.name, name) == CTOOL_TRUE) {
            *parameter_out = parameter_index;
            *type_out = parameter.type;
            return CTOOL_TRUE;
        }
        index--;
    }
    return CTOOL_FALSE;
}

ctool_status_t cfront_enter_block_scope(cfront_context_t *context) {
    cfront_block_scope_mark_t mark;
    ctool_status_t status;
    mark.binding_mark = context->active_block_binding_indices.count;
    mark.tag_mark = context->tags.count;
    if (context->in_function_body == CTOOL_TRUE && context->block_scope_marks.count == 0u) {
        if (context->active_function_binding_mark != CFRONT_NONE) {
            mark.binding_mark = context->active_function_binding_mark;
        }
        if (context->active_function_tag_mark != CFRONT_NONE) {
            mark.tag_mark = context->active_function_tag_mark;
        }
    }
    status = cfront_vector_append(&context->block_scope_marks, &mark, (ctool_u32 *)0);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t cfront_leave_block_scope(cfront_context_t *context) {
    cfront_block_scope_mark_t mark;
    ctool_status_t status;
    if (context->block_scope_marks.count == 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cfront_vector_get(&context->block_scope_marks, context->block_scope_marks.count - 1u,
                               &mark);
    if (status == CTOOL_OK) {
        status = cfront_vector_rewind(&context->active_block_binding_indices, mark.binding_mark);
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_rewind(&context->tags, mark.tag_mark);
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_rewind(&context->block_scope_marks,
                                      context->block_scope_marks.count - 1u);
    }
    return status;
}

ctool_bool cfront_current_block_name_exists(const cfront_context_t *context,
                                                   ctool_string_t name) {
    cfront_block_scope_mark_t mark;
    if (context->has_pending_block_binding == CTOOL_TRUE &&
        cfront_string_equal(context->pending_block_binding.name, name) == CTOOL_TRUE) {
        return CTOOL_TRUE;
    }
    if (context->block_scope_marks.count == 0u ||
        cfront_vector_get(&context->block_scope_marks, context->block_scope_marks.count - 1u,
                          &mark) != CTOOL_OK) {
        return CTOOL_FALSE;
    }
    return cfront_find_block_binding(context, mark.binding_mark, name,
                                     (ctool_c_block_binding_t *)0, (ctool_u32 *)0);
}

void cfront_block_binding_init(ctool_c_block_binding_t *binding, ctool_string_t name,
                                      ctool_u32 type, cfront_storage_t storage,
                                      const ctool_c_pp_location_t *location,
                                      const ctool_c_pp_location_t *physical_location) {
    cfront_zero(binding, (ctool_u32)sizeof(*binding));
    binding->name = name;
    binding->kind = CTOOL_C_BINDING_OBJECT;
    binding->storage = cfront_public_storage(storage);
    binding->type = type;
    binding->linkage_binding = CTOOL_C_AST_NONE;
    binding->initializer = CTOOL_C_AST_NONE;
    binding->activation_expression = CTOOL_C_AST_NONE;
    binding->activation_initializer = CTOOL_C_AST_NONE;
    binding->location = *location;
    binding->physical_location = *physical_location;
}

void cfront_initializer_init(ctool_c_initializer_t *initializer,
                                    ctool_c_initializer_kind_t kind, ctool_u32 type,
                                    const ctool_c_pp_token_t *token) {
    cfront_zero(initializer, (ctool_u32)sizeof(*initializer));
    initializer->kind = kind;
    initializer->type = type;
    initializer->expression = CTOOL_C_AST_NONE;
    initializer->address_kind = CTOOL_C_INITIALIZER_ADDRESS_NONE;
    initializer->address_reference = CTOOL_C_AST_NONE;
    initializer->first_element = CTOOL_C_AST_NONE;
    initializer->first_block_binding = CTOOL_C_AST_NONE;
    if (token != (const ctool_c_pp_token_t *)0) {
        initializer->location = token->location;
        initializer->physical_location = token->physical_location;
    }
}

ctool_status_t cfront_append_initializer(cfront_context_t *context,
                                                const ctool_c_initializer_t *initializer,
                                                ctool_u32 *initializer_out) {
    ctool_status_t status =
        cfront_vector_append(&context->initializers, initializer, initializer_out);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t cfront_attach_initializer_block_bindings(cfront_context_t *context,
                                                               ctool_u32 initializer_index,
                                                               ctool_u32 first_binding,
                                                               ctool_u32 binding_count,
                                                               const ctool_c_pp_token_t *token) {
    ctool_c_initializer_t initializer;
    ctool_u32 binding_index;
    ctool_status_t status;
    if (binding_count == 0u || context->constant_evaluation_suppression_depth != 0u) {
        return CTOOL_OK;
    }
    if (initializer_index >= context->initializers.count ||
        first_binding > context->block_bindings.count ||
        binding_count > context->block_bindings.count - first_binding ||
        cfront_vector_get(&context->initializers, initializer_index, &initializer) != CTOOL_OK ||
        initializer.first_block_binding != CTOOL_C_AST_NONE ||
        initializer.block_binding_count != 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "initializer block-binding slice is invalid");
    }
    for (binding_index = first_binding; binding_index < first_binding + binding_count;
         binding_index++) {
        ctool_c_block_binding_t binding;
        status = cfront_block_binding_get(context, binding_index, &binding);
        if (status != CTOOL_OK || binding.kind != CTOOL_C_BINDING_ENUMERATOR ||
            binding.activation_expression != CTOOL_C_AST_NONE ||
            binding.activation_initializer != CTOOL_C_AST_NONE) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       token, "initializer enumerator binding is invalid");
        }
        binding.activation_initializer = initializer_index;
        status = cfront_vector_replace(context, &context->block_bindings, binding_index, &binding);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    initializer.first_block_binding = first_binding;
    initializer.block_binding_count = binding_count;
    status =
        cfront_vector_replace(context, &context->initializers, initializer_index, &initializer);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t
cfront_append_pending_initializer_element(cfront_context_t *context,
                                          const ctool_c_initializer_element_t *element) {
    ctool_status_t status =
        cfront_vector_append(&context->pending_initializer_elements, element, (ctool_u32 *)0);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t cfront_publish_initializer_elements(cfront_context_t *context,
                                                          ctool_u32 pending_mark,
                                                          ctool_u32 *first_out,
                                                          ctool_u32 *count_out) {
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;
    if (pending_mark > context->pending_initializer_elements.count) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context),
                                   "initializer element scratch mark is invalid");
    }
    *first_out = context->initializer_elements.count;
    *count_out = context->pending_initializer_elements.count - pending_mark;
    for (index = pending_mark;
         status == CTOOL_OK && index < context->pending_initializer_elements.count; index++) {
        ctool_c_initializer_element_t element;
        status = cfront_vector_get(&context->pending_initializer_elements, index, &element);
        if (status == CTOOL_OK) {
            status = cfront_vector_append(&context->initializer_elements, &element, (ctool_u32 *)0);
        }
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    status = cfront_vector_rewind(&context->pending_initializer_elements, pending_mark);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t cfront_append_block_binding(cfront_context_t *context,
                                                  const ctool_c_block_binding_t *binding,
                                                  const ctool_c_pp_token_t *name_token,
                                                  ctool_bool compatible_redeclaration,
                                                  ctool_u32 *binding_out) {
    ctool_u32 index;
    ctool_status_t status =
        compatible_redeclaration == CTOOL_TRUE
            ? CTOOL_OK
            : cfront_validate_new_block_binding_name(context, binding->name, name_token);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_vector_append(&context->block_bindings, binding, &index);
    if (status == CTOOL_OK) {
        status =
            cfront_vector_append(&context->active_block_binding_indices, &index, (ctool_u32 *)0);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    *binding_out = index;
    return CTOOL_OK;
}

ctool_status_t cfront_append_block_enumerator(cfront_context_t *context,
                                                     const ctool_c_pp_token_t *token,
                                                     ctool_u32 type, cfront_integer_t value) {
    ctool_c_block_binding_t binding;
    ctool_u32 binding_index;
    cfront_block_binding_init(&binding, token->spelling, type, CFRONT_STORAGE_NONE,
                              &token->location, &token->physical_location);
    binding.kind = CTOOL_C_BINDING_ENUMERATOR;
    binding.integer_bits = value.bits;
    binding.integer_unsigned = cfront_integer_unsigned(value.kind);
    return cfront_append_block_binding(context, &binding, token, CTOOL_FALSE, &binding_index);
}

ctool_status_t
cfront_publish_parameter_enumerator(cfront_context_t *context, const ctool_c_binding_t *enumerator,
                                    const ctool_c_pp_token_t *definition_token) {
    ctool_c_block_binding_t binding;
    ctool_u32 binding_index;
    if (enumerator->kind != CTOOL_C_BINDING_ENUMERATOR ||
        enumerator->storage != CTOOL_C_STORAGE_NONE ||
        enumerator->linkage != CTOOL_C_LINKAGE_NONE ||
        enumerator->file_scope_visible != CTOOL_FALSE || enumerator->attributes != 0u ||
        enumerator->function_declaration_flags != 0u || enumerator->minimum_alignment != 0u ||
        enumerator->name.size == 0u ||
        (enumerator->integer_unsigned != CTOOL_FALSE &&
         enumerator->integer_unsigned != CTOOL_TRUE)) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   definition_token, "function parameter enumerator is invalid");
    }
    cfront_block_binding_init(&binding, enumerator->name, enumerator->type, CFRONT_STORAGE_NONE,
                              &enumerator->location, &enumerator->physical_location);
    binding.kind = CTOOL_C_BINDING_ENUMERATOR;
    binding.integer_bits = enumerator->integer_bits;
    binding.integer_unsigned = enumerator->integer_unsigned;
    return cfront_append_block_binding(context, &binding, definition_token, CTOOL_TRUE,
                                       &binding_index);
}

ctool_status_t cfront_prepare_pending_block_binding(cfront_context_t *context,
                                                           const ctool_c_block_binding_t *binding) {
    ctool_u32 binding_index;
    ctool_status_t status = cfront_vector_append(&context->block_bindings, binding, &binding_index);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    context->pending_block_binding = *binding;
    context->pending_block_binding_index = binding_index;
    context->has_pending_block_binding = CTOOL_TRUE;
    return CTOOL_OK;
}

ctool_status_t cfront_publish_pending_block_binding(cfront_context_t *context,
                                                           const ctool_c_block_binding_t *binding,
                                                           ctool_u32 *binding_out) {
    ctool_u32 binding_index = context->pending_block_binding_index;
    ctool_status_t status;
    if (context->has_pending_block_binding == CTOOL_FALSE ||
        binding_index >= context->block_bindings.count ||
        cfront_string_equal(context->pending_block_binding.name, binding->name) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context), "pending block binding is invalid");
    }
    status = cfront_vector_replace(context, &context->block_bindings, binding_index, binding);
    if (status == CTOOL_OK) {
        status = cfront_vector_append(&context->active_block_binding_indices, &binding_index,
                                      (ctool_u32 *)0);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    *binding_out = binding_index;
    return CTOOL_OK;
}

void cfront_clear_pending_block_binding(cfront_context_t *context) {
    context->has_pending_block_binding = CTOOL_FALSE;
    cfront_zero(&context->pending_block_binding, (ctool_u32)sizeof(context->pending_block_binding));
    context->pending_block_binding_index = CTOOL_C_AST_NONE;
}

ctool_status_t cfront_validate_new_block_binding_name(cfront_context_t *context,
                                                             ctool_string_t name,
                                                             const ctool_c_pp_token_t *name_token) {
    ctool_u32 parameter;
    ctool_u32 parameter_type;
    if (cfront_current_block_name_exists(context, name) == CTOOL_TRUE ||
        (context->block_scope_marks.count == 1u &&
         cfront_find_active_parameter(context, name, &parameter, &parameter_type) == CTOOL_TRUE)) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_REDEFINITION,
                                   name_token,
                                   "block-scope identifier is already declared in this scope");
    }
    return CTOOL_OK;
}
