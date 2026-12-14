/**
 * @file cupidc_frontend.cc
 * @brief Parse preprocessed tokens into a typed CupidC translation unit.
 *
 * Validates the token tape, manages parser storage and diagnostics,
 * and publishes the completed graph and layouts.
 */

#include "cupidc_frontend_internal.h"

ctool_c_storage_class_t cfront_public_storage(cfront_storage_t storage) {
    switch (storage) {
        case CFRONT_STORAGE_TYPEDEF:
            return CTOOL_C_STORAGE_TYPEDEF;
        case CFRONT_STORAGE_EXTERN:
            return CTOOL_C_STORAGE_EXTERN;
        case CFRONT_STORAGE_STATIC:
            return CTOOL_C_STORAGE_STATIC;
        case CFRONT_STORAGE_AUTO:
            return CTOOL_C_STORAGE_AUTO;
        case CFRONT_STORAGE_REGISTER:
            return CTOOL_C_STORAGE_REGISTER;
        case CFRONT_STORAGE_NONE:
        default:
            return CTOOL_C_STORAGE_NONE;
    }
}

void cfront_zero(void *destination, ctool_u32 size) {
    ctool_u8 *bytes = (ctool_u8 *)destination;
    ctool_u32 index;
    for (index = 0u; index < size; index++) {
        bytes[index] = 0u;
    }
}

void cfront_copy(void *destination, const void *source, ctool_u32 size) {
    ctool_u8 *out = (ctool_u8 *)destination;
    const ctool_u8 *in = (const ctool_u8 *)source;
    ctool_u32 index;
    for (index = 0u; index < size; index++) {
        out[index] = in[index];
    }
}

ctool_bool cfront_multiply_overflows(ctool_u32 left, ctool_u32 right) {
    return left != 0u && right > CFRONT_U32_MAX / left ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool cfront_bool_valid(ctool_bool value) {
    return value == CTOOL_FALSE || value == CTOOL_TRUE ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool cfront_string_equal(ctool_string_t left, ctool_string_t right) {
    ctool_u32 index;
    if (left.size != right.size || (left.data == (const char *)0 && left.size != 0u) ||
        (right.data == (const char *)0 && right.size != 0u)) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < left.size; index++) {
        if (left.data[index] != right.data[index]) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

ctool_bool cfront_string_literal(ctool_string_t value, const char *literal) {
    return cfront_string_equal(value, ctool_string(literal));
}

ctool_bool cfront_x87_fraction_template_equal(ctool_string_t value,
                                                     const char *corrected_literal) {
    ctool_string_t corrected = ctool_string(corrected_literal);
    ctool_u32 corrected_index;
    ctool_bool accepted_legacy_space = CTOOL_FALSE;
    if (cfront_string_equal(value, corrected) == CTOOL_TRUE) {
        return CTOOL_TRUE;
    }
    if (value.size != corrected.size || (value.data == (const char *)0 && value.size != 0u) ||
        corrected.data == (const char *)0) {
        return CTOOL_FALSE;
    }
    for (corrected_index = 0u; corrected_index < corrected.size; corrected_index++) {
        if (accepted_legacy_space == CTOOL_FALSE && corrected_index >= 4u &&
            corrected.data[corrected_index] == 'r' && corrected.data[corrected_index - 4u] == 'f' &&
            corrected.data[corrected_index - 3u] == 's' &&
            corrected.data[corrected_index - 2u] == 'u' &&
            corrected.data[corrected_index - 1u] == 'b' && corrected_index + 1u < corrected.size &&
            corrected.data[corrected_index + 1u] == ' ' && value.data[corrected_index] == ' ') {
            accepted_legacy_space = CTOOL_TRUE;
            continue;
        }
        if (value.data[corrected_index] != corrected.data[corrected_index]) {
            return CTOOL_FALSE;
        }
    }
    return accepted_legacy_space;
}

static ctool_u32 cfront_read_le32(const ctool_u8 *bytes) {
    return (ctool_u32)bytes[0] | ((ctool_u32)bytes[1] << 8u) | ((ctool_u32)bytes[2] << 16u) |
           ((ctool_u32)bytes[3] << 24u);
}

ctool_status_t cfront_vector_open(cfront_context_t *context, cfront_vector_t *vector,
                                         ctool_u32 element_size) {
    const ctool_limits_t *limits = ctool_job_limits(context->job);
    ctool_u32 initial = limits->output_bytes < 256u ? limits->output_bytes : 256u;
    ctool_status_t status;
    cfront_zero(vector, (ctool_u32)sizeof(*vector));
    vector->element_size = element_size;
    if (initial == 0u) {
        return CTOOL_ERR_LIMIT;
    }
    status = ctool_job_open_buffer(context->job, initial, limits->output_bytes, &vector->storage);
    return status;
}

void cfront_vector_close(cfront_vector_t *vector) {
    if (vector->storage != (ctool_buffer_t *)0) {
        ctool_buffer_close(vector->storage);
    }
    cfront_zero(vector, (ctool_u32)sizeof(*vector));
}

ctool_status_t cfront_vector_append(cfront_vector_t *vector, const void *value,
                                           ctool_u32 *index_out) {
    ctool_status_t status;
    if (vector == (cfront_vector_t *)0 || value == (const void *)0 ||
        vector->storage == (ctool_buffer_t *)0 || vector->count == CFRONT_U32_MAX) {
        return vector != (cfront_vector_t *)0 && vector->count == CFRONT_U32_MAX
                   ? CTOOL_ERR_OVERFLOW
                   : CTOOL_ERR_INVALID_ARGUMENT;
    }
    status = ctool_buffer_append(vector->storage, ctool_bytes(value, vector->element_size));
    if (status != CTOOL_OK) {
        return status;
    }
    if (index_out != (ctool_u32 *)0) {
        *index_out = vector->count;
    }
    vector->count++;
    return CTOOL_OK;
}

ctool_status_t cfront_vector_get(const cfront_vector_t *vector, ctool_u32 index,
                                        void *value_out) {
    ctool_bytes_t bytes;
    ctool_u32 offset;
    if (vector == (const cfront_vector_t *)0 || value_out == (void *)0 || index >= vector->count ||
        cfront_multiply_overflows(index, vector->element_size) == CTOOL_TRUE) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    offset = index * vector->element_size;
    bytes = ctool_buffer_view(vector->storage);
    if (offset > bytes.size || vector->element_size > bytes.size - offset) {
        return CTOOL_ERR_INTERNAL;
    }
    cfront_copy(value_out, bytes.data + offset, vector->element_size);
    return CTOOL_OK;
}

ctool_status_t cfront_vector_replace(cfront_context_t *context, cfront_vector_t *vector,
                                            ctool_u32 index, const void *value) {
    const ctool_u8 *replacement = (const ctool_u8 *)value;
    ctool_bytes_t bytes;
    ctool_u32 offset;
    ctool_u32 i;
    if (context == (cfront_context_t *)0 || vector == (cfront_vector_t *)0 ||
        value == (const void *)0 || vector->storage == (ctool_buffer_t *)0 ||
        index >= vector->count ||
        cfront_multiply_overflows(index, vector->element_size) == CTOOL_TRUE) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    bytes = ctool_buffer_view(vector->storage);
    offset = index * vector->element_size;
    if (offset > bytes.size || vector->element_size > bytes.size - offset) {
        return CTOOL_ERR_INTERNAL;
    }
    /* The complete slot is in bounds. Fixed-width patches cannot grow the
     * buffer or invalidate its view. Most updates change just a few fields. */
    for (i = 0u; i < vector->element_size; i++) {
        if (bytes.data[offset + i] != replacement[i]) {
            ctool_status_t status = ctool_buffer_patch_u8(vector->storage, offset + i, replacement[i]);
            if (status != CTOOL_OK) {
                return status;
            }
        }
    }
    return CTOOL_OK;
}

ctool_u32 cfront_vector_mark(const cfront_vector_t *vector) {
    return vector->count;
}

ctool_status_t cfront_vector_rewind(cfront_vector_t *vector, ctool_u32 count) {
    ctool_u32 bytes;
    ctool_status_t status;
    if (count > vector->count ||
        cfront_multiply_overflows(count, vector->element_size) == CTOOL_TRUE) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    bytes = count * vector->element_size;
    status = ctool_buffer_rewind(vector->storage, bytes);
    if (status == CTOOL_OK) {
        vector->count = count;
    }
    return status;
}

static ctool_status_t cfront_type_store_open(cfront_context_t *context) {
    const ctool_limits_t *limits = ctool_job_limits(context->job);
    ctool_u32 initial = limits->output_bytes < 256u ? limits->output_bytes : 256u;
    ctool_status_t status = cfront_vector_open(context, &context->types.versions,
                                               (ctool_u32)sizeof(ctool_c_type_node_t));
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(context->job, initial, limits->output_bytes,
                                       &context->types.logical_map);
    }
    return status;
}

static void cfront_type_store_close(cfront_type_store_t *types) {
    cfront_vector_close(&types->versions);
    if (types->logical_map != (ctool_buffer_t *)0) {
        ctool_buffer_close(types->logical_map);
    }
    cfront_zero(types, (ctool_u32)sizeof(*types));
}

ctool_status_t cfront_type_append(cfront_context_t *context, const ctool_c_type_node_t *node,
                                         ctool_u32 *type_out) {
    ctool_u32 version;
    ctool_status_t status;
    status = cfront_vector_append(&context->types.versions, node, &version);
    if (status == CTOOL_OK) {
        status = ctool_buffer_put_le32(context->types.logical_map, version);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (type_out != (ctool_u32 *)0) {
        *type_out = context->types.count;
    }
    context->types.count++;
    return CTOOL_OK;
}

ctool_status_t cfront_type_get(const cfront_context_t *context, ctool_u32 type,
                                      ctool_c_type_node_t *node_out) {
    ctool_bytes_t map;
    ctool_u32 offset;
    ctool_u32 version;
    if (type >= context->types.count || cfront_multiply_overflows(type, 4u) == CTOOL_TRUE) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    offset = type * 4u;
    map = ctool_buffer_view(context->types.logical_map);
    if (offset > map.size || 4u > map.size - offset) {
        return CTOOL_ERR_INTERNAL;
    }
    version = cfront_read_le32(map.data + offset);
    return cfront_vector_get(&context->types.versions, version, node_out);
}

ctool_status_t cfront_type_update(cfront_context_t *context, ctool_u32 type,
                                         const ctool_c_type_node_t *node) {
    ctool_u32 version;
    ctool_u32 offset;
    ctool_status_t status;
    if (type >= context->types.count || cfront_multiply_overflows(type, 4u) == CTOOL_TRUE) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    status = cfront_vector_append(&context->types.versions, node, &version);
    if (status != CTOOL_OK) {
        return status;
    }
    offset = type * 4u;
    return ctool_buffer_patch_le32(context->types.logical_map, offset, version);
}

static void cfront_close_scratch(cfront_context_t *context) {
    cfront_vector_close(&context->expression_children);
    cfront_vector_close(&context->expressions);
    cfront_vector_close(&context->switch_case_values);
    cfront_vector_close(&context->switch_contexts);
    cfront_vector_close(&context->statement_children);
    cfront_vector_close(&context->statements);
    cfront_vector_close(&context->assembly_operands);
    cfront_vector_close(&context->file_assemblies);
    cfront_vector_close(&context->assemblies);
    cfront_vector_close(&context->block_scope_marks);
    cfront_vector_close(&context->active_block_binding_indices);
    cfront_vector_close(&context->pending_initializer_elements);
    cfront_vector_close(&context->initializer_elements);
    cfront_vector_close(&context->initializers);
    cfront_vector_close(&context->labels);
    cfront_vector_close(&context->block_bindings);
    cfront_vector_close(&context->function_definitions);
    cfront_vector_close(&context->object_definitions);
    cfront_vector_close(&context->type_walk_seen);
    cfront_vector_close(&context->parameter_enumerators);
    cfront_vector_close(&context->enum_binding_copies);
    cfront_vector_close(&context->prototype_name_marks);
    cfront_vector_close(&context->prototype_binding_marks);
    cfront_vector_close(&context->prototype_names);
    cfront_vector_close(&context->visible_names);
    cfront_vector_close(&context->temporary_indices);
    cfront_vector_close(&context->pending_members);
    cfront_vector_close(&context->pending_parameters);
    cfront_vector_close(&context->pointer_specs);
    cfront_vector_close(&context->declarators);
    cfront_vector_close(&context->tags);
    cfront_vector_close(&context->binding_links);
    cfront_vector_close(&context->bindings);
    cfront_vector_close(&context->parameters);
    cfront_vector_close(&context->parameter_types);
    cfront_vector_close(&context->members);
    cfront_type_store_close(&context->types);
}

static ctool_status_t cfront_open_scratch(cfront_context_t *context) {
    ctool_status_t status = cfront_type_store_open(context);
#define CFRONT_OPEN_VECTOR(FIELD, TYPE)                                                            \
    if (status == CTOOL_OK) {                                                                      \
        status = cfront_vector_open(context, &context->FIELD, (ctool_u32)sizeof(TYPE));            \
    }
    CFRONT_OPEN_VECTOR(members, ctool_c_record_member_t)
    CFRONT_OPEN_VECTOR(parameter_types, ctool_u32)
    CFRONT_OPEN_VECTOR(parameters, ctool_c_parameter_t)
    CFRONT_OPEN_VECTOR(bindings, ctool_c_binding_t)
    CFRONT_OPEN_VECTOR(binding_links, cfront_binding_link_t)
    CFRONT_OPEN_VECTOR(tags, ctool_c_tag_t)
    CFRONT_OPEN_VECTOR(declarators, cfront_declarator_t)
    CFRONT_OPEN_VECTOR(pointer_specs, cfront_pointer_spec_t)
    CFRONT_OPEN_VECTOR(pending_parameters, cfront_pending_parameter_t)
    CFRONT_OPEN_VECTOR(pending_members, cfront_pending_member_t)
    CFRONT_OPEN_VECTOR(temporary_indices, ctool_u32)
    CFRONT_OPEN_VECTOR(visible_names, cfront_visible_name_t)
    CFRONT_OPEN_VECTOR(prototype_names, ctool_string_t)
    CFRONT_OPEN_VECTOR(prototype_binding_marks, ctool_u32)
    CFRONT_OPEN_VECTOR(prototype_name_marks, ctool_u32)
    CFRONT_OPEN_VECTOR(enum_binding_copies, ctool_c_binding_t)
    CFRONT_OPEN_VECTOR(parameter_enumerators, ctool_c_binding_t)
    CFRONT_OPEN_VECTOR(type_walk_seen, ctool_u8)
    CFRONT_OPEN_VECTOR(object_definitions, cfront_object_definition_t)
    CFRONT_OPEN_VECTOR(function_definitions, ctool_c_function_definition_t)
    CFRONT_OPEN_VECTOR(block_bindings, ctool_c_block_binding_t)
    CFRONT_OPEN_VECTOR(labels, cfront_function_label_t)
    CFRONT_OPEN_VECTOR(initializers, ctool_c_initializer_t)
    CFRONT_OPEN_VECTOR(initializer_elements, ctool_c_initializer_element_t)
    CFRONT_OPEN_VECTOR(pending_initializer_elements, ctool_c_initializer_element_t)
    CFRONT_OPEN_VECTOR(active_block_binding_indices, ctool_u32)
    CFRONT_OPEN_VECTOR(block_scope_marks, cfront_block_scope_mark_t)
    CFRONT_OPEN_VECTOR(statements, ctool_c_statement_t)
    CFRONT_OPEN_VECTOR(statement_children, ctool_u32)
    CFRONT_OPEN_VECTOR(assemblies, ctool_c_assembly_t)
    CFRONT_OPEN_VECTOR(file_assemblies, ctool_c_assembly_t)
    CFRONT_OPEN_VECTOR(assembly_operands, ctool_c_assembly_operand_t)
    CFRONT_OPEN_VECTOR(switch_contexts, cfront_switch_context_t)
    CFRONT_OPEN_VECTOR(switch_case_values, ctool_u64)
    CFRONT_OPEN_VECTOR(expressions, ctool_c_expression_t)
    CFRONT_OPEN_VECTOR(expression_children, ctool_u32)
#undef CFRONT_OPEN_VECTOR
    return status;
}

const ctool_c_pp_token_t *cfront_token(const cfront_context_t *context, ctool_u32 position) {
    return context->tape->tokens != (const ctool_c_pp_token_t *)0 &&
                   position < context->tape->token_count
               ? &context->tape->tokens[position]
               : (const ctool_c_pp_token_t *)0;
}

const ctool_c_pp_token_t *cfront_peek(const cfront_context_t *context) {
    return cfront_token(context, context->position);
}

ctool_bool cfront_token_is(const ctool_c_pp_token_t *token, const char *spelling) {
    if (token == (const ctool_c_pp_token_t *)0) {
        return CTOOL_FALSE;
    }
    if (cfront_string_literal(token->spelling, spelling) == CTOOL_TRUE) {
        return CTOOL_TRUE;
    }
    if ((spelling[0] == '[' && spelling[1] == '\0' &&
         cfront_string_literal(token->spelling, "<:") == CTOOL_TRUE) ||
        (spelling[0] == ']' && spelling[1] == '\0' &&
         cfront_string_literal(token->spelling, ":>") == CTOOL_TRUE)) {
        return CTOOL_TRUE;
    }
    return CTOOL_FALSE;
}

ctool_bool cfront_peek_is(const cfront_context_t *context, const char *spelling) {
    return cfront_token_is(cfront_peek(context), spelling);
}

cfront_cupid_type_t cfront_cupid_type_specifier(const cfront_context_t *context,
                                                       const ctool_c_pp_token_t *token) {
    if (context->request->mode != CTOOL_C_PP_MODE_CUPID) {
        return CFRONT_CUPID_TYPE_NONE;
    }
    if (cfront_token_is(token, "U0") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_U0;
    }
    if (cfront_token_is(token, "U8") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_U8;
    }
    if (cfront_token_is(token, "U16") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_U16;
    }
    if (cfront_token_is(token, "U32") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_U32;
    }
    if (cfront_token_is(token, "U64") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_U64;
    }
    if (cfront_token_is(token, "I8") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_I8;
    }
    if (cfront_token_is(token, "I16") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_I16;
    }
    if (cfront_token_is(token, "I32") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_I32;
    }
    if (cfront_token_is(token, "I64") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_I64;
    }
    if (cfront_token_is(token, "Bool") == CTOOL_TRUE ||
        cfront_token_is(token, "bool") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_BOOL;
    }
    if (cfront_token_is(token, "float4") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_FLOAT4;
    }
    if (cfront_token_is(token, "double2") == CTOOL_TRUE) {
        return CFRONT_CUPID_TYPE_DOUBLE2;
    }
    return CFRONT_CUPID_TYPE_NONE;
}

ctool_bool cfront_reserved_identifier(const cfront_context_t *context,
                                             const ctool_c_pp_token_t *token) {
    static const char *const c11_keywords[] = {
        "auto",         "break",     "case",     "char",
        "const",        "continue",  "default",  "do",
        "double",       "else",      "enum",     "extern",
        "float",        "for",       "goto",     "if",
        "inline",       "int",       "long",     "register",
        "restrict",     "return",    "short",    "signed",
        "sizeof",       "static",    "struct",   "switch",
        "typedef",      "union",     "unsigned", "void",
        "volatile",     "while",     "_Alignas", "_Alignof",
        "_Atomic",      "_Bool",     "_Complex", "_Generic",
        "_Imaginary",   "_Noreturn", "_Pragma",  "_Static_assert",
        "_Thread_local"};
    static const char *const cupid_keywords[] = {
        "asm", "class", "new", "del", "reg", "noreg",  "U0",      "U8",   "U16", "U32",
        "U64", "I8",    "I16", "I32", "I64", "float4", "double2", "Bool", "bool"};
    ctool_u32 index;
    if (token == (const ctool_c_pp_token_t *)0 || token->kind != CTOOL_C_PP_TOKEN_IDENTIFIER) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(c11_keywords) / sizeof(c11_keywords[0])); index++) {
        if (cfront_string_literal(token->spelling, c11_keywords[index]) == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
    }
    if (context->request->mode == CTOOL_C_PP_MODE_CUPID) {
        for (index = 0u; index < (ctool_u32)(sizeof(cupid_keywords) / sizeof(cupid_keywords[0]));
             index++) {
            if (cfront_string_literal(token->spelling, cupid_keywords[index]) == CTOOL_TRUE) {
                return CTOOL_TRUE;
            }
        }
    }
    return CTOOL_FALSE;
}

const ctool_c_pp_token_t *cfront_advance(cfront_context_t *context) {
    const ctool_c_pp_token_t *token = cfront_peek(context);
    if (token != (const ctool_c_pp_token_t *)0) {
        context->position++;
    }
    return token;
}

static const ctool_c_pp_location_t *cfront_failure_location(const cfront_context_t *context,
                                                            const ctool_c_pp_token_t *token) {
    const ctool_limits_t *limits = ctool_job_limits(context->job);
    if (token != (const ctool_c_pp_token_t *)0 &&
        (token->location.path.data != (const char *)0 || token->location.path.size == 0u) &&
        token->location.path.size <= limits->path_bytes) {
        return &token->location;
    }
    if (context->tape->tokens != (const ctool_c_pp_token_t *)0 &&
        context->tape->token_count != 0u) {
        const ctool_c_pp_location_t *location =
            &context->tape->tokens[context->tape->token_count - 1u].location;
        if ((location->path.data != (const char *)0 || location->path.size == 0u) &&
            location->path.size <= limits->path_bytes) {
            return location;
        }
    }
    return (const ctool_c_pp_location_t *)0;
}

ctool_status_t cfront_emit_failure_string(cfront_context_t *context, ctool_status_t status,
                                                 ctool_u32 code, const ctool_c_pp_token_t *token,
                                                 ctool_string_t message) {
    const ctool_c_pp_location_t *location;
    ctool_diagnostic_t diagnostic;
    ctool_status_t emitted;
    if (status == CTOOL_ERR_INPUT && token != (const ctool_c_pp_token_t *)0 &&
        token->kind == CTOOL_C_PP_TOKEN_CUPID_EXE) {
        status = CTOOL_ERR_UNSUPPORTED;
        code = CTOOL_C_PARSE_DIAG_UNSUPPORTED;
        message = ctool_string("Cupid #exe execution is outside the declaration frontend");
    }
    location = cfront_failure_location(context, token);
    diagnostic.severity = CTOOL_DIAG_ERROR;
    diagnostic.code = code;
    diagnostic.path =
        location != (const ctool_c_pp_location_t *)0 ? location->path : ctool_string("");
    diagnostic.line = location != (const ctool_c_pp_location_t *)0 ? location->line : 0u;
    diagnostic.column = location != (const ctool_c_pp_location_t *)0 ? location->column : 0u;
    diagnostic.message = message;
    emitted = ctool_job_emit(context->job, &diagnostic);
    return emitted == CTOOL_OK ? status : emitted;
}

ctool_status_t cfront_emit_location_failure(cfront_context_t *context, ctool_status_t status,
                                                   ctool_u32 code,
                                                   const ctool_c_pp_location_t *location,
                                                   const char *message) {
    ctool_c_pp_token_t token = {0};
    if (location != (const ctool_c_pp_location_t *)0) {
        token.location = *location;
    }
    return cfront_emit_failure_string(
        context, status, code,
        location != (const ctool_c_pp_location_t *)0 ? &token : (const ctool_c_pp_token_t *)0,
        ctool_string(message));
}

ctool_status_t cfront_emit_failure(cfront_context_t *context, ctool_status_t status,
                                          ctool_u32 code, const ctool_c_pp_token_t *token,
                                          const char *message) {
    return cfront_emit_failure_string(context, status, code, token, ctool_string(message));
}

ctool_status_t cfront_validate_function_specifier_context(
    cfront_context_t *context, const cfront_specifiers_t *specifiers,
    ctool_bool function_declaration_allowed, const char *message) {
    if (specifiers->function_declaration_flags == 0u ||
        function_declaration_allowed == CTOOL_TRUE) {
        return CTOOL_OK;
    }
    return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS,
                               specifiers->inline_token, message);
}

ctool_status_t cfront_enter_syntax(cfront_context_t *context,
                                          const ctool_c_pp_token_t *token) {
    if (context->syntax_depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
        return cfront_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_PARSE_DIAG_LIMIT, token,
                                   "source syntax exceeds the public nesting limit");
    }
    context->syntax_depth++;
    return CTOOL_OK;
}

void cfront_leave_syntax(cfront_context_t *context) {
    if (context->syntax_depth != 0u) {
        context->syntax_depth--;
    }
}

ctool_status_t cfront_expected(cfront_context_t *context, const char *spelling) {
    if (cfront_peek_is(context, spelling) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN,
                                   cfront_peek(context), "expected source token is missing");
    }
    (void)cfront_advance(context);
    return CTOOL_OK;
}

ctool_status_t cfront_storage_failure_at(cfront_context_t *context, ctool_status_t status,
                                                const ctool_c_pp_token_t *token) {
    return cfront_emit_failure(
        context, status,
        status == CTOOL_ERR_OVERFLOW ? CTOOL_C_PARSE_DIAG_OVERFLOW : CTOOL_C_PARSE_DIAG_LIMIT,
        token,
        status == CTOOL_ERR_OVERFLOW ? "declaration frontend storage exceeds 32-bit size"
                                     : "declaration frontend storage limit exceeded");
}

ctool_status_t cfront_storage_failure(cfront_context_t *context, ctool_status_t status) {
    return cfront_storage_failure_at(context, status, cfront_peek(context));
}

static ctool_bool cfront_pack_valid(ctool_u32 value) {
    return value == 0u || value == 1u || value == 2u || value == 4u || value == 8u || value == 16u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cfront_validate_input(cfront_context_t *context) {
    ctool_u32 index;
    if (context->request->mode != CTOOL_C_PP_MODE_C11 &&
        context->request->mode != CTOOL_C_PP_MODE_CUPID) {
        return cfront_emit_failure(context, CTOOL_ERR_INVALID_ARGUMENT,
                                   CTOOL_C_PARSE_DIAG_INVALID_REQUEST, cfront_peek(context),
                                   "declaration frontend language mode is invalid");
    }
    if (cfront_bool_valid(context->request->gnu_extensions) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INVALID_ARGUMENT,
                                   CTOOL_C_PARSE_DIAG_INVALID_REQUEST, cfront_peek(context),
                                   "declaration frontend GNU-extension flag is invalid");
    }
    if (cfront_bool_valid(context->request->implicit_function_declarations) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INVALID_ARGUMENT,
                                   CTOOL_C_PARSE_DIAG_INVALID_REQUEST, cfront_peek(context),
                                   "declaration frontend implicit-function flag is invalid");
    }
    if (cfront_bool_valid(context->request->compatibility_pointer_conversions) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INVALID_ARGUMENT,
                                   CTOOL_C_PARSE_DIAG_INVALID_REQUEST, cfront_peek(context),
                                   "declaration frontend compatibility-pointer flag is invalid");
    }
    if (context->tape->tokens == (const ctool_c_pp_token_t *)0 &&
        context->tape->token_count != 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INVALID_ARGUMENT,
                                   CTOOL_C_PARSE_DIAG_INVALID_REQUEST, cfront_peek(context),
                                   "declaration frontend token array is missing");
    }
    for (index = 0u; index < context->tape->token_count; index++) {
        const ctool_c_pp_token_t *token = &context->tape->tokens[index];
        if (token->kind < CTOOL_C_PP_TOKEN_IDENTIFIER || token->kind > CTOOL_C_PP_TOKEN_CUPID_EXE ||
            token->spelling.data == (const char *)0 || token->spelling.size == 0u ||
            (token->location.path.data == (const char *)0 && token->location.path.size != 0u) ||
            (token->physical_location.path.data == (const char *)0 &&
             token->physical_location.path.size != 0u) ||
            token->location.line == 0u || token->location.column == 0u ||
            token->physical_location.line == 0u || token->physical_location.column == 0u ||
            cfront_pack_valid(token->pack_alignment) == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INVALID_ARGUMENT,
                                       CTOOL_C_PARSE_DIAG_INVALID_REQUEST, token,
                                       "declaration frontend token metadata is invalid");
        }
    }
    return CTOOL_OK;
}

ctool_status_t ctool_c_parse(ctool_job_t *job, const ctool_c_pp_result_t *tape,
                             const ctool_c_parse_request_t *request,
                             ctool_c_translation_unit_t *unit_out) {
    ctool_c_pp_result_t empty_tape;
    cfront_context_t context;
    ctool_arena_t *arena;
    ctool_arena_mark_t mark;
    ctool_u32 diagnostic_start;
    const char *stage = "request validation";
    ctool_status_t status;
    if (unit_out != (ctool_c_translation_unit_t *)0) {
        cfront_zero(unit_out, (ctool_u32)sizeof(*unit_out));
    }
    if (job == (ctool_job_t *)0 || unit_out == (ctool_c_translation_unit_t *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    cfront_zero(&empty_tape, (ctool_u32)sizeof(empty_tape));
    cfront_zero(&context, (ctool_u32)sizeof(context));
    context.job = job;
    context.tape = tape != (const ctool_c_pp_result_t *)0 ? tape : &empty_tape;
    context.request = request;
    arena = ctool_job_arena(job);
    mark = ctool_arena_mark(arena);
    diagnostic_start = ctool_job_diagnostic_count(job);
    if (tape == (const ctool_c_pp_result_t *)0 || request == (const ctool_c_parse_request_t *)0) {
        status = cfront_emit_failure(
            &context, CTOOL_ERR_INVALID_ARGUMENT, CTOOL_C_PARSE_DIAG_INVALID_REQUEST,
            (const ctool_c_pp_token_t *)0,
            tape == (const ctool_c_pp_result_t *)0 ? "declaration frontend tape is missing"
                                                   : "declaration frontend request is missing");
    } else {
        ctool_u32 index;
        for (index = 0u; index <= CTOOL_C_TYPE_LONG_DOUBLE; index++) {
            context.scalar_types[index] = CFRONT_NONE;
        }
        context.builtin_va_list_type = CFRONT_NONE;
        context.float4_type = CFRONT_NONE;
        context.double2_type = CFRONT_NONE;
        context.active_function_binding = CFRONT_NONE;
        context.active_function_first_statement = CFRONT_NONE;
        context.active_function_binding_mark = CFRONT_NONE;
        context.active_function_tag_mark = CFRONT_NONE;
        status = cfront_validate_input(&context);
        if (status == CTOOL_OK) {
            stage = "scratch initialization";
            status = cfront_open_scratch(&context);
        }
        if (status != CTOOL_OK && context.types.versions.storage == (ctool_buffer_t *)0) {
            if (status != CTOOL_ERR_INPUT && status != CTOOL_ERR_INVALID_ARGUMENT) {
                status = cfront_storage_failure(&context, status);
            }
        } else {
            stage = "declaration parsing";
            while (status == CTOOL_OK && context.position < tape->token_count) {
                status = cfront_parse_external_declaration(&context);
            }
            if (status == CTOOL_OK) {
                stage = "file-object finalization";
                status = cfront_finalize_object_definitions(&context);
            }
            if (status == CTOOL_OK) {
                stage = "function-declaration finalization";
                status = cfront_finalize_function_declarations(&context);
            }
            if (status == CTOOL_OK) {
                stage = "semantic graph freeze";
                status = cfront_freeze(&context, unit_out);
            }
            cfront_close_scratch(&context);
            if (status == CTOOL_OK) {
                stage = "i386 type layout";
                status = ctool_c_layout_types(job, &unit_out->graph, &unit_out->layout);
            }
        }
    }
    if (status != CTOOL_OK) {
        ctool_status_t rewind_status;
        if (ctool_job_diagnostic_count(job) == diagnostic_start) {
            status = cfront_emit_failure(&context, status, CTOOL_C_PARSE_DIAG_INTERNAL,
                                         cfront_peek(&context), stage);
        }
        cfront_close_scratch(&context);
        rewind_status = ctool_arena_rewind(arena, mark);
        cfront_zero(unit_out, (ctool_u32)sizeof(*unit_out));
        return rewind_status == CTOOL_OK ? status : rewind_status;
    }
    return CTOOL_OK;
}
