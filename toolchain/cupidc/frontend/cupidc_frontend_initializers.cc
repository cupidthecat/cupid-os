/**
 * @file cupidc_frontend_initializers.cc
 * @brief Read aggregate and string initializers in CupidC.
 *
 * Tracks initializer paths and designators, handles compound literals,
 * and applies initializers to automatic and static objects.
 */

#include "cupidc_frontend_internal.h"

static ctool_status_t cfront_publish_block_expression_initializer(
    cfront_context_t *context, ctool_u32 object_type, const ctool_c_pp_token_t *value_token,
    cfront_expression_value_t *value, ctool_u32 *initializer_out) {
    ctool_u32 value_type = CTOOL_C_TYPE_NONE;
    ctool_status_t status =
        cfront_unqualified_type_preserving_alignments(context, object_type, &value_type);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    status = cfront_apply_assignment_conversion(
        context, value_type, value_token,
        "initializer expression is not convertible to block object type", value);
    if (status == CTOOL_OK) {
        ctool_c_initializer_t initializer;
        cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_EXPRESSION, object_type,
                                value_token);
        initializer.expression = value->expression;
        status = cfront_append_initializer(context, &initializer, initializer_out);
    }
    return status;
}

ctool_status_t cfront_parse_block_initializer(cfront_context_t *context,
                                                     ctool_u32 *object_type_io,
                                                     const ctool_c_pp_token_t *initializer_token,
                                                     ctool_u32 *initializer_out) {
    cfront_expression_value_t value;
    cfront_integer_type_t integer;
    ctool_c_type_node_t node;
    ctool_u32 base;
    ctool_u32 qualifiers;
    const ctool_c_pp_token_t *value_token;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_bool is_floating = CTOOL_FALSE;
    ctool_bool is_aggregate = CTOOL_FALSE;
    ctool_status_t status =
        cfront_underlying_type(context, *object_type_io, &base, &qualifiers, &node);
    (void)base;
    (void)qualifiers;
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, *object_type_io, &integer, &is_integer);
    }
    (void)integer;
    if (status == CTOOL_OK) {
        status = cfront_floating_type(context, *object_type_io, &is_floating);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    is_aggregate = node.kind == CTOOL_C_TYPE_ARRAY || node.kind == CTOOL_C_TYPE_RECORD
                       ? CTOOL_TRUE
                       : CTOOL_FALSE;
    if (is_integer == CTOOL_FALSE && is_floating == CTOOL_FALSE &&
        node.kind != CTOOL_C_TYPE_POINTER && is_aggregate == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   initializer_token,
                                   "block object initializer type is outside this body slice");
    }
    if (is_aggregate == CTOOL_TRUE && cfront_peek_is(context, "{") == CTOOL_TRUE) {
        ctool_c_type_node_t element;
        ctool_u32 target_base;
        ctool_u32 element_qualifiers;
        const ctool_c_pp_token_t *nested_value = cfront_token(context, context->position + 1u);
        ctool_bool character_string = CTOOL_FALSE;
        status = cfront_inspect_initializer_target(context, *object_type_io, &target_base, &node,
                                                   &element, &element_qualifiers);
        (void)target_base;
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        character_string = node.kind == CTOOL_C_TYPE_ARRAY &&
                                   cfront_character_type_kind(element.kind) == CTOOL_TRUE &&
                                   (element_qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u &&
                                   nested_value != (const ctool_c_pp_token_t *)0 &&
                                   nested_value->kind == CTOOL_C_PP_TOKEN_STRING
                               ? CTOOL_TRUE
                               : CTOOL_FALSE;
        if (character_string == CTOOL_FALSE) {
            const ctool_c_pp_token_t *open = cfront_advance(context);
            return cfront_parse_aggregate_initializer(
                context, object_type_io, open, CTOOL_TRUE, CTOOL_FALSE,
                (const cfront_expression_value_t *)0, (const ctool_c_pp_token_t *)0,
                initializer_out);
        }
    }
    if (cfront_peek_is(context, "{") == CTOOL_TRUE) {
        const ctool_c_pp_token_t *open = cfront_advance(context);
        ctool_u32 nested = CTOOL_C_AST_NONE;
        status = cfront_enter_syntax(context, open);
        if (status != CTOOL_OK) {
            return status;
        }
        if (cfront_peek_is(context, "}") == CTOOL_TRUE) {
            status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                         cfront_peek(context),
                                         "scalar initializer list requires one expression");
        }
        if (status == CTOOL_OK) {
            status = cfront_parse_block_initializer(context, object_type_io, open, &nested);
        }
        if (status == CTOOL_OK && cfront_peek_is(context, ",") == CTOOL_TRUE) {
            (void)cfront_advance(context);
            if (cfront_peek_is(context, "}") == CTOOL_FALSE) {
                status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                             cfront_peek(context),
                                             "scalar initializer list has excess elements");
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
    if (node.kind == CTOOL_C_TYPE_ARRAY) {
        value_token = cfront_peek(context);
        if (value_token != (const ctool_c_pp_token_t *)0 &&
            value_token->kind == CTOOL_C_PP_TOKEN_STRING) {
            return cfront_parse_string_initializer(context, object_type_io, value_token,
                                                   CTOOL_FALSE, initializer_out);
        }
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, value_token,
            "automatic aggregate initializer requires a brace-enclosed list");
    }
    if (cfront_peek(context) == (const ctool_c_pp_token_t *)0 ||
        cfront_peek_is(context, ";") == CTOOL_TRUE || cfront_peek_is(context, ",") == CTOOL_TRUE ||
        cfront_peek_is(context, "}") == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   cfront_peek(context),
                                   "scalar initializer requires an expression");
    }
    cfront_zero(&value, (ctool_u32)sizeof(value));
    value_token = cfront_peek(context);
    status = cfront_parse_body_assignment(context, &value);
    if (status == CTOOL_OK) {
        status = cfront_publish_block_expression_initializer(context, *object_type_io, value_token,
                                                             &value, initializer_out);
    }
    return status;
}

ctool_status_t cfront_parse_compound_literal(cfront_context_t *context,
                                                    const ctool_c_pp_token_t *literal_token,
                                                    ctool_u32 type,
                                                    cfront_expression_value_t *value_out) {
    ctool_c_type_node_t node;
    ctool_c_expression_t expression;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 initializer = CTOOL_C_AST_NONE;
    ctool_bool complete = CTOOL_FALSE;
    ctool_status_t status;
    if (context->static_initializer_depth != 0u &&
        context->constant_evaluation_suppression_depth == 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                   CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, literal_token,
                                   "evaluated compound literals in static initializers are not "
                                   "supported");
    }
    status = cfront_underlying_type(context, type, &base, &qualifiers, &node);
    (void)base;
    (void)qualifiers;
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   literal_token, "could not resolve compound literal type");
    }
    if (node.kind == CTOOL_C_TYPE_VOID || node.kind == CTOOL_C_TYPE_FUNCTION) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                   literal_token, "compound literal requires an object type");
    }
    status = cfront_type_is_complete_object_now(context, type, &complete);
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   literal_token,
                                   "could not determine whether compound literal type is complete");
    }
    if (complete == CTOOL_FALSE &&
        (node.kind != CTOOL_C_TYPE_ARRAY || node.array_bound_kind != CTOOL_C_ARRAY_UNSPECIFIED)) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                   literal_token,
                                   "compound literal requires a complete object type that is not "
                                   "variable length");
    }
    status = cfront_parse_block_initializer(context, &type, literal_token, &initializer);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_type_is_complete_object_now(context, type, &complete);
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   literal_token,
                                   "could not resolve completed compound literal type");
    }
    if (complete == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                   literal_token,
                                   "compound literal initializer must complete its type");
    }
    cfront_expression_init(&expression, CTOOL_C_EXPRESSION_COMPOUND_LITERAL,
                           &literal_token->location, &literal_token->physical_location);
    expression.type = type;
    expression.reference = initializer;
    status = cfront_append_expression(context, &expression, &value_out->expression);
    if (status != CTOOL_OK) {
        return status;
    }
    value_out->type = type;
    value_out->is_lvalue = CTOOL_TRUE;
    value_out->is_bit_field = CTOOL_FALSE;
    value_out->bit_width = 0u;
    value_out->address_forbidden = CTOOL_FALSE;
    cfront_constant_value_clear(value_out);
    return cfront_parse_body_postfix(context, value_out);
}

ctool_bool cfront_character_type_kind(ctool_c_type_kind_t kind) {
    return kind == CTOOL_C_TYPE_CHAR || kind == CTOOL_C_TYPE_SIGNED_CHAR ||
                   kind == CTOOL_C_TYPE_UNSIGNED_CHAR
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cfront_inspect_initializer_target(cfront_context_t *context, ctool_u32 type,
                                                        ctool_u32 *base_out,
                                                        ctool_c_type_node_t *target_out,
                                                        ctool_c_type_node_t *element_out,
                                                        ctool_u32 *element_qualifiers_out) {
    ctool_u32 qualifiers;
    ctool_status_t status =
        cfront_underlying_type(context, type, base_out, &qualifiers, target_out);
    (void)qualifiers;
    cfront_zero(element_out, (ctool_u32)sizeof(*element_out));
    *element_qualifiers_out = 0u;
    if (status == CTOOL_OK && target_out->kind == CTOOL_C_TYPE_ARRAY) {
        ctool_u32 element_base;
        status = cfront_underlying_type(context, target_out->referenced_type, &element_base,
                                        element_qualifiers_out, element_out);
        (void)element_base;
    }
    return status;
}

ctool_status_t cfront_static_string_pointer_compatible(cfront_context_t *context,
                                                              const ctool_c_type_node_t *pointer,
                                                              ctool_bool *compatible_out) {
    ctool_c_type_node_t referent;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_status_t status;
    *compatible_out = CTOOL_FALSE;
    if (pointer->kind != CTOOL_C_TYPE_POINTER) {
        return CTOOL_OK;
    }
    status =
        cfront_underlying_type(context, pointer->referenced_type, &base, &qualifiers, &referent);
    (void)base;
    if (status == CTOOL_OK && (qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u &&
        (referent.kind == CTOOL_C_TYPE_CHAR || referent.kind == CTOOL_C_TYPE_VOID)) {
        *compatible_out = CTOOL_TRUE;
    }
    return status;
}

ctool_status_t cfront_parse_string_initializer(cfront_context_t *context,
                                                      ctool_u32 *object_type_io,
                                                      const ctool_c_pp_token_t *value_token,
                                                      ctool_bool static_storage,
                                                      ctool_u32 *initializer_out) {
    ctool_bytes_t decoded = ctool_bytes((const void *)0, 0u);
    ctool_c_type_node_t array;
    ctool_c_type_node_t element;
    ctool_u32 array_base;
    ctool_u32 copy_size;
    ctool_u32 element_qualifiers;
    ctool_bool compatible_pointer = CTOOL_FALSE;
    ctool_u32 initializer_diagnostic = static_storage == CTOOL_TRUE
                                           ? (ctool_u32)CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION
                                           : (ctool_u32)CTOOL_C_PARSE_DIAG_STATEMENT;
    ctool_status_t status;
    if (cfront_ordinary_narrow_string_token(value_token) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   value_token,
                                   "only ordinary narrow string literals are supported in bodies");
    }
    status = cfront_inspect_initializer_target(context, *object_type_io, &array_base, &array,
                                               &element, &element_qualifiers);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (array.kind == CTOOL_C_TYPE_BOOL) {
        ctool_arena_t *arena = ctool_job_arena(context->job);
        ctool_arena_mark_t decoded_mark = ctool_arena_mark(arena);
        status = cfront_decode_body_string(context, &decoded);
        if (status != CTOOL_OK) {
            return status;
        }
        status = ctool_arena_rewind(arena, decoded_mark);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        {
            ctool_c_initializer_t initializer;
            cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_INTEGER, *object_type_io,
                                    value_token);
            initializer.integer_bits = 1ull;
            status = cfront_append_initializer(context, &initializer, initializer_out);
        }
        return status;
    }
    if (array.kind == CTOOL_C_TYPE_POINTER) {
        status = cfront_static_string_pointer_compatible(context, &array, &compatible_pointer);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (compatible_pointer == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                       CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION, value_token,
                                       "string initializer is not convertible to pointer target");
        }
        status = cfront_decode_body_string(context, &decoded);
        if (status == CTOOL_OK) {
            ctool_c_initializer_t initializer;
            cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_ADDRESS, *object_type_io,
                                    value_token);
            initializer.string_bytes = decoded;
            initializer.address_kind = CTOOL_C_INITIALIZER_ADDRESS_STRING;
            initializer.address_addend = 0;
            status = cfront_append_initializer(context, &initializer, initializer_out);
        }
        return status;
    }
    if (array.kind == CTOOL_C_TYPE_ARRAY && element.kind == CTOOL_C_TYPE_POINTER) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, initializer_diagnostic, value_token,
            static_storage == CTOOL_TRUE
                ? "static aggregate initializer requires a brace-enclosed list"
                : "automatic aggregate initializer requires a brace-enclosed list");
    }
    if (array.kind != CTOOL_C_TYPE_ARRAY ||
        cfront_character_type_kind(element.kind) == CTOOL_FALSE ||
        (element_qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, initializer_diagnostic, value_token,
            (element_qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u
                ? "string initializer cannot initialize an atomic character array"
                : "string initializer requires a character array");
    }
    status = cfront_decode_body_string(context, &decoded);
    if (status != CTOOL_OK) {
        return status;
    }
    if (array.array_bound_kind == CTOOL_C_ARRAY_UNSPECIFIED) {
        if (array_base != *object_type_io) {
            return cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, initializer_diagnostic, value_token,
                static_storage == CTOOL_TRUE
                    ? "wrapped incomplete character-array initialization is outside "
                      "this constant-data slice"
                    : "wrapped incomplete character-array initialization awaits "
                      "local type completion");
        }
        array.array_bound_kind = CTOOL_C_ARRAY_FIXED;
        array.element_count = decoded.size;
        status = cfront_type_append(context, &array, object_type_io);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    } else if (array.array_bound_kind != CTOOL_C_ARRAY_FIXED) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, initializer_diagnostic,
                                   value_token,
                                   static_storage == CTOOL_TRUE
                                       ? "variable character-array initialization is outside this "
                                         "constant-data slice"
                                       : "variable character-array initialization is outside this "
                                         "automatic-data slice");
    } else if (array.element_count == 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, initializer_diagnostic, value_token,
                                   "character array initializer requires a nonzero bound");
    } else if (decoded.size == 0u || array.element_count < decoded.size - 1u) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, initializer_diagnostic, value_token,
                                   "string initializer is too long for character array");
    }
    copy_size = array.element_count < decoded.size ? array.element_count : decoded.size;
    {
        ctool_c_initializer_t initializer;
        cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_STRING, *object_type_io,
                                value_token);
        initializer.string_bytes = ctool_bytes(decoded.data, copy_size);
        status = cfront_append_initializer(context, &initializer, initializer_out);
    }
    return status;
}

ctool_status_t
cfront_record_initializer_member_at(cfront_context_t *context, const ctool_c_type_node_t *record,
                                    ctool_u32 member_offset, ctool_u32 *member_index_out,
                                    ctool_c_record_member_t *member_out, ctool_bool *eligible_out) {
    ctool_status_t status;
    *eligible_out = CTOOL_FALSE;
    if (record->first_member > context->members.count ||
        record->member_count > context->members.count - record->first_member ||
        member_offset >= record->member_count) {
        return CTOOL_ERR_INTERNAL;
    }
    *member_index_out = record->first_member + member_offset;
    status = cfront_vector_get(&context->members, *member_index_out, member_out);
    if (status != CTOOL_OK) {
        return status;
    }
    if (member_out->is_bit_field == CTOOL_TRUE && member_out->name.size == 0u) {
        return CTOOL_OK;
    }
    if (member_offset + 1u == record->member_count) {
        ctool_c_type_node_t member_type;
        ctool_u32 member_base;
        ctool_u32 member_qualifiers;
        status = cfront_underlying_type(context, member_out->type, &member_base, &member_qualifiers,
                                        &member_type);
        (void)member_base;
        (void)member_qualifiers;
        if (status != CTOOL_OK) {
            return status;
        }
        if (member_type.kind == CTOOL_C_TYPE_ARRAY &&
            member_type.array_bound_kind == CTOOL_C_ARRAY_UNSPECIFIED) {
            return CTOOL_OK;
        }
    }
    *eligible_out = CTOOL_TRUE;
    return CTOOL_OK;
}

static ctool_status_t
cfront_next_record_initializer_member(cfront_context_t *context, const ctool_c_type_node_t *record,
                                      ctool_u32 *member_cursor_io, ctool_u32 *member_index_out,
                                      ctool_c_record_member_t *member_out, ctool_bool *found_out) {
    *found_out = CTOOL_FALSE;
    if (record->first_member > context->members.count ||
        record->member_count > context->members.count - record->first_member ||
        *member_cursor_io > record->member_count) {
        return CTOOL_ERR_INTERNAL;
    }
    while (*member_cursor_io < record->member_count) {
        ctool_u32 member_offset = *member_cursor_io;
        ctool_bool eligible = CTOOL_FALSE;
        ctool_status_t status;
        (*member_cursor_io)++;
        status = cfront_record_initializer_member_at(context, record, member_offset,
                                                     member_index_out, member_out, &eligible);
        if (status != CTOOL_OK) {
            return status;
        }
        if (eligible == CTOOL_FALSE) {
            continue;
        }
        *found_out = CTOOL_TRUE;
        return CTOOL_OK;
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_record_promotes_initializer_member(cfront_context_t *context,
                                                                const ctool_c_type_node_t *record,
                                                                ctool_string_t name,
                                                                ctool_bool *found_out) {
    ctool_u32 stack_mark = cfront_vector_mark(&context->temporary_indices);
    ctool_u32 member_offset;
    ctool_status_t status = CTOOL_OK;
    *found_out = CTOOL_FALSE;
    if (record->first_member > context->members.count ||
        record->member_count > context->members.count - record->first_member) {
        return CTOOL_ERR_INTERNAL;
    }
    for (member_offset = 0u; status == CTOOL_OK && member_offset < record->member_count;
         member_offset++) {
        ctool_u32 member_index = record->first_member + member_offset;
        ctool_c_record_member_t member;
        status = cfront_vector_get(&context->members, member_index, &member);
        if (status == CTOOL_OK && member.name.size == 0u && member.anonymous == CTOOL_TRUE) {
            status =
                cfront_vector_append(&context->temporary_indices, &member_index, (ctool_u32 *)0);
        }
    }
    while (status == CTOOL_OK && context->temporary_indices.count > stack_mark &&
           *found_out == CTOOL_FALSE) {
        ctool_u32 member_index;
        ctool_c_record_member_t member;
        ctool_c_type_node_t nested;
        ctool_u32 nested_base = CTOOL_C_TYPE_NONE;
        ctool_u32 nested_qualifiers = 0u;
        status = cfront_vector_get(&context->temporary_indices,
                                   context->temporary_indices.count - 1u, &member_index);
        if (status == CTOOL_OK) {
            status = cfront_vector_rewind(&context->temporary_indices,
                                          context->temporary_indices.count - 1u);
        }
        if (status == CTOOL_OK) {
            status = cfront_vector_get(&context->members, member_index, &member);
        }
        if (status == CTOOL_OK) {
            status = cfront_underlying_type(context, member.type, &nested_base, &nested_qualifiers,
                                            &nested);
        }
        (void)nested_base;
        (void)nested_qualifiers;
        if (status != CTOOL_OK || nested.kind != CTOOL_C_TYPE_RECORD ||
            nested.record_complete == CTOOL_FALSE || nested.first_member > context->members.count ||
            nested.member_count > context->members.count - nested.first_member) {
            status = CTOOL_ERR_INTERNAL;
            break;
        }
        for (member_offset = 0u; status == CTOOL_OK && member_offset < nested.member_count;
             member_offset++) {
            ctool_u32 nested_index = nested.first_member + member_offset;
            status = cfront_vector_get(&context->members, nested_index, &member);
            if (status == CTOOL_OK && member.name.size != 0u &&
                cfront_string_equal(member.name, name) == CTOOL_TRUE) {
                *found_out = CTOOL_TRUE;
                break;
            }
            if (status == CTOOL_OK && member.name.size == 0u && member.anonymous == CTOOL_TRUE) {
                status = cfront_vector_append(&context->temporary_indices, &nested_index,
                                              (ctool_u32 *)0);
            }
        }
    }
    {
        ctool_status_t rewind_status =
            cfront_vector_rewind(&context->temporary_indices, stack_mark);
        if (status == CTOOL_OK) {
            status = rewind_status;
        }
    }
    return status;
}

static ctool_status_t cfront_automatic_record_expression_compatible(cfront_context_t *context,
                                                                    ctool_u32 target_type,
                                                                    ctool_u32 source_type,
                                                                    ctool_bool *compatible_out) {
    ctool_c_type_node_t target;
    ctool_c_type_node_t source;
    ctool_u32 target_base;
    ctool_u32 source_base;
    ctool_u32 target_qualifiers;
    ctool_u32 source_qualifiers;
    ctool_status_t status;
    *compatible_out = CTOOL_FALSE;
    status =
        cfront_underlying_type(context, target_type, &target_base, &target_qualifiers, &target);
    if (status == CTOOL_OK) {
        status =
            cfront_underlying_type(context, source_type, &source_base, &source_qualifiers, &source);
    }
    (void)target_qualifiers;
    (void)source_qualifiers;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (target.kind != CTOOL_C_TYPE_RECORD || source.kind != CTOOL_C_TYPE_RECORD) {
        return CTOOL_OK;
    }
    status = cfront_types_compatible(context, target_base, source_base, compatible_out);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

ctool_status_t cfront_parse_aggregate_initializer(
    cfront_context_t *context, ctool_u32 *object_type_io, const ctool_c_pp_token_t *origin,
    ctool_bool explicit_braces, ctool_bool static_storage,
    const cfront_expression_value_t *prepared_value, const ctool_c_pp_token_t *prepared_token,
    ctool_u32 *initializer_out) {
    ctool_c_type_node_t aggregate;
    ctool_u32 aggregate_base;
    ctool_u32 aggregate_qualifiers;
    ctool_u32 pending_mark = cfront_vector_mark(&context->pending_initializer_elements);
    ctool_u32 array_cursor = 0u;
    ctool_u32 array_extent = 0u;
    ctool_u32 record_member_cursor = 0u;
    ctool_u32 highest_subobject = 0u;
    ctool_bool aggregate_full = CTOOL_FALSE;
    ctool_bool prepared_available =
        prepared_value != (const cfront_expression_value_t *)0 ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_u32 initializer_diagnostic = static_storage == CTOOL_TRUE
                                           ? (ctool_u32)CTOOL_C_PARSE_DIAG_CONSTANT_EXPRESSION
                                           : (ctool_u32)CTOOL_C_PARSE_DIAG_STATEMENT;
    const char *array_excess_message = static_storage == CTOOL_TRUE
                                           ? "static array initializer list has excess elements"
                                           : "automatic array initializer list has excess elements";
    const char *record_excess_message =
        static_storage == CTOOL_TRUE ? "static structure initializer list has excess elements"
                                     : "automatic structure initializer list has excess elements";
    ctool_status_t status = cfront_underlying_type(context, *object_type_io, &aggregate_base,
                                                   &aggregate_qualifiers, &aggregate);
    (void)aggregate_qualifiers;
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (aggregate.kind == CTOOL_C_TYPE_ARRAY) {
        if (aggregate.array_bound_kind == CTOOL_C_ARRAY_VARIABLE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, initializer_diagnostic, origin,
                static_storage == CTOOL_TRUE
                    ? "variable array initialization is outside this "
                      "constant-data slice"
                    : "variable automatic array initialization is outside this "
                      "semantic slice");
        }
        if (aggregate.array_bound_kind == CTOOL_C_ARRAY_UNSPECIFIED &&
            aggregate_base != *object_type_io) {
            return cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, initializer_diagnostic, origin,
                "wrapped incomplete array initialization awaits local type completion");
        }
    } else if (aggregate.kind == CTOOL_C_TYPE_RECORD) {
        if (aggregate.record_complete == CTOOL_FALSE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, initializer_diagnostic, origin,
                static_storage == CTOOL_TRUE
                    ? "static initializer requires a complete record type"
                    : "automatic initializer requires a complete record type");
        }
        if (aggregate.record_kind != CTOOL_C_RECORD_STRUCT &&
            aggregate.record_kind != CTOOL_C_RECORD_UNION) {
            return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, initializer_diagnostic,
                                       origin,
                                       "class initializer lists await active-member semantics");
        }
        if (aggregate.record_kind == CTOOL_C_RECORD_UNION) {
            record_excess_message = static_storage == CTOOL_TRUE
                                        ? "static union initializer list has excess elements"
                                        : "automatic union initializer list has excess elements";
        }
    } else {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, origin,
                                   "aggregate initializer target is not an aggregate");
    }
    status = cfront_enter_syntax(context, origin);
    if (status != CTOOL_OK) {
        return status;
    }
    if (explicit_braces == CTOOL_TRUE && cfront_peek_is(context, "}") == CTOOL_TRUE) {
        cfront_leave_syntax(context);
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, initializer_diagnostic, cfront_peek(context),
            static_storage == CTOOL_TRUE ? "static initializer list requires one value"
                                         : "automatic initializer list requires one value");
    }
    while (status == CTOOL_OK &&
           (prepared_available == CTOOL_TRUE || cfront_peek_is(context, "}") == CTOOL_FALSE) &&
           (explicit_braces == CTOOL_TRUE || aggregate_full == CTOOL_FALSE) &&
           (aggregate.kind != CTOOL_C_TYPE_RECORD ||
            aggregate.record_kind != CTOOL_C_RECORD_UNION || aggregate_full == CTOOL_FALSE)) {
        ctool_c_initializer_element_t edge;
        ctool_u32 child_type;
        ctool_u32 declared_child_type;
        ctool_u32 child_initializer = CTOOL_C_AST_NONE;
        ctool_u32 first_designator_binding = context->block_bindings.count;
        ctool_u32 designator_binding_end;
        const ctool_c_pp_token_t *clause_start = cfront_peek(context);
        ctool_bool array_designator = CTOOL_FALSE;
        ctool_bool record_designator = CTOOL_FALSE;
        ctool_c_record_member_t designated_member;
        aggregate_full = CTOOL_FALSE;
        cfront_zero(&designated_member, (ctool_u32)sizeof(designated_member));
        if (cfront_peek_is(context, ".") == CTOOL_TRUE) {
            const ctool_c_pp_token_t *designator = cfront_advance(context);
            const ctool_c_pp_token_t *member_token = cfront_peek(context);
            ctool_u32 member_offset;
            ctool_bool found = CTOOL_FALSE;
            if (aggregate.kind != CTOOL_C_TYPE_RECORD ||
                (aggregate.record_kind != CTOOL_C_RECORD_STRUCT &&
                 aggregate.record_kind != CTOOL_C_RECORD_UNION)) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, initializer_diagnostic, designator,
                    "member designator requires a structure or union initializer "
                    "target");
                break;
            }
            if (member_token == (const ctool_c_pp_token_t *)0 ||
                member_token->kind != CTOOL_C_PP_TOKEN_IDENTIFIER) {
                status =
                    cfront_emit_failure(context, CTOOL_ERR_INPUT, initializer_diagnostic,
                                        member_token, "member designator requires an identifier");
                break;
            }
            for (member_offset = 0u; status == CTOOL_OK && member_offset < aggregate.member_count;
                 member_offset++) {
                ctool_c_record_member_t member;
                ctool_u32 member_index = CTOOL_C_AST_NONE;
                ctool_bool eligible = CTOOL_FALSE;
                status = cfront_record_initializer_member_at(context, &aggregate, member_offset,
                                                             &member_index, &member, &eligible);
                if (status == CTOOL_OK && member.name.size != 0u &&
                    cfront_string_equal(member.name, member_token->spelling) == CTOOL_TRUE) {
                    found = CTOOL_TRUE;
                    if (eligible == CTOOL_FALSE) {
                        status = cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                                     initializer_diagnostic, member_token,
                                                     "flexible array member cannot be initialized");
                    } else {
                        designated_member = member;
                        edge.subobject = member_index;
                        record_member_cursor = member_offset + 1u;
                    }
                    break;
                }
            }
            if (status != CTOOL_OK) {
                if (found == CTOOL_FALSE) {
                    if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
                        status == CTOOL_ERR_NO_MEMORY) {
                        status = cfront_storage_failure(context, status);
                    } else {
                        status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                                     CTOOL_C_PARSE_DIAG_INTERNAL, member_token,
                                                     "record initializer member is unavailable");
                    }
                }
                break;
            }
            if (found == CTOOL_FALSE) {
                ctool_bool promoted = CTOOL_FALSE;
                status = cfront_record_promotes_initializer_member(
                    context, &aggregate, member_token->spelling, &promoted);
                if (status != CTOOL_OK) {
                    if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
                        status == CTOOL_ERR_NO_MEMORY) {
                        status = cfront_storage_failure(context, status);
                    } else {
                        status = cfront_emit_failure(
                            context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, member_token,
                            "promoted initializer member traversal is invalid");
                    }
                } else if (promoted == CTOOL_TRUE) {
                    status = cfront_emit_failure(
                        context, CTOOL_ERR_UNSUPPORTED, initializer_diagnostic, member_token,
                        "designators for promoted anonymous members are outside this "
                        "semantic slice");
                } else {
                    status = cfront_emit_failure(context, CTOOL_ERR_INPUT, initializer_diagnostic,
                                                 member_token,
                                                 "structure has no direct member with this name");
                }
                break;
            }
            (void)cfront_advance(context);
            if (cfront_peek_is(context, ".") == CTOOL_TRUE ||
                cfront_peek_is(context, "[") == CTOOL_TRUE) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, initializer_diagnostic, cfront_peek(context),
                    "initializer designator chains are outside this semantic slice");
            } else {
                status = cfront_expected(context, "=");
            }
            if (status != CTOOL_OK) {
                break;
            }
            record_designator = CTOOL_TRUE;
        }
        if (cfront_peek_is(context, "[") == CTOOL_TRUE) {
            const ctool_c_pp_token_t *designator = cfront_advance(context);
            cfront_integer_t selected = {0ull, CFRONT_INTEGER_SIGNED_32};
            if (aggregate.kind != CTOOL_C_TYPE_ARRAY) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, initializer_diagnostic, designator,
                    "array designator requires an array initializer target");
                break;
            }
            status = cfront_parse_constant_conditional(context, &selected);
            if (status == CTOOL_OK) {
                status = cfront_expected(context, "]");
            }
            if (status == CTOOL_OK && (cfront_integer_negative(&selected) == CTOOL_TRUE ||
                                       selected.bits >= CFRONT_U32_MAX)) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW, designator,
                    "array designator is outside the supported 32-bit object range");
            }
            if (status == CTOOL_OK && aggregate.array_bound_kind == CTOOL_C_ARRAY_FIXED &&
                selected.bits >= aggregate.element_count) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, initializer_diagnostic, designator,
                    "array designator exceeds the destination array bound");
            }
            if (status == CTOOL_OK && (cfront_peek_is(context, ".") == CTOOL_TRUE ||
                                       cfront_peek_is(context, "[") == CTOOL_TRUE)) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, initializer_diagnostic, cfront_peek(context),
                    "initializer designator chains are outside this semantic slice");
            } else if (status == CTOOL_OK) {
                status = cfront_expected(context, "=");
            }
            if (status != CTOOL_OK) {
                break;
            }
            edge.subobject = (ctool_u32)selected.bits;
            array_designator = CTOOL_TRUE;
        }
        designator_binding_end = context->block_bindings.count;
        if (aggregate.kind == CTOOL_C_TYPE_ARRAY) {
            if (array_designator == CTOOL_FALSE) {
                if (aggregate.array_bound_kind == CTOOL_C_ARRAY_FIXED &&
                    array_cursor >= aggregate.element_count) {
                    status = cfront_emit_failure(context, CTOOL_ERR_INPUT, initializer_diagnostic,
                                                 cfront_peek(context), array_excess_message);
                    break;
                }
                edge.subobject = array_cursor;
            }
            child_type = aggregate.referenced_type;
        } else if (record_designator == CTOOL_TRUE) {
            child_type = designated_member.type;
        } else {
            ctool_c_record_member_t member;
            ctool_bool found = CTOOL_FALSE;
            status = cfront_next_record_initializer_member(
                context, &aggregate, &record_member_cursor, &edge.subobject, &member, &found);
            if (status != CTOOL_OK) {
                status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                             CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                             "record initializer member is unavailable");
                break;
            }
            if (found == CTOOL_FALSE) {
                aggregate_full = CTOOL_TRUE;
                break;
            }
            child_type = member.type;
        }
        /* A selector above every earlier one cannot override a subobject. */
        if (edge.subobject > highest_subobject) {
            highest_subobject = edge.subobject;
        } else if (status == CTOOL_OK) {
            ctool_u32 pending_index;
            ctool_bool duplicate = CTOOL_FALSE;
            for (pending_index = pending_mark;
                 status == CTOOL_OK && pending_index < context->pending_initializer_elements.count;
                 pending_index++) {
                ctool_c_initializer_element_t previous;
                status = cfront_vector_get(&context->pending_initializer_elements, pending_index,
                                           &previous);
                if (status == CTOOL_OK && previous.subobject == edge.subobject) {
                    duplicate = CTOOL_TRUE;
                    status = cfront_emit_failure(
                        context, CTOOL_ERR_UNSUPPORTED, initializer_diagnostic, clause_start,
                        "overriding initialized subobjects await replacement semantics");
                }
            }
            if (status != CTOOL_OK && duplicate == CTOOL_FALSE) {
                status = cfront_storage_failure(context, status);
            }
        }
        if (status != CTOOL_OK) {
            break;
        }
        declared_child_type = child_type;
        {
            ctool_c_type_node_t child;
            ctool_c_type_node_t element;
            ctool_u32 child_base;
            ctool_u32 element_qualifiers;
            ctool_bool character_string = CTOOL_FALSE;
            const ctool_c_pp_token_t *value_token = cfront_peek(context);
            status = cfront_inspect_initializer_target(context, child_type, &child_base, &child,
                                                       &element, &element_qualifiers);
            (void)child_base;
            if (status == CTOOL_OK) {
                character_string = child.kind == CTOOL_C_TYPE_ARRAY &&
                                           cfront_character_type_kind(element.kind) == CTOOL_TRUE &&
                                           (element_qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u &&
                                           value_token != (const ctool_c_pp_token_t *)0 &&
                                           value_token->kind == CTOOL_C_PP_TOKEN_STRING
                                       ? CTOOL_TRUE
                                       : CTOOL_FALSE;
            }
            {
                cfront_expression_value_t clause_value;
                const ctool_c_pp_token_t *clause_token = value_token;
                ctool_bool clause_prepared = CTOOL_FALSE;
                ctool_bool record_expression = CTOOL_FALSE;
                cfront_zero(&clause_value, (ctool_u32)sizeof(clause_value));
                /* Parse one record-position clause once. If it is not a compatible
                 * record value, carry that same AST down the brace-elision path. */
                if (status == CTOOL_OK && prepared_available == CTOOL_TRUE) {
                    clause_value = *prepared_value;
                    clause_token = prepared_token != (const ctool_c_pp_token_t *)0 ? prepared_token
                                                                                   : value_token;
                    clause_prepared = CTOOL_TRUE;
                    prepared_available = CTOOL_FALSE;
                } else if (status == CTOOL_OK && static_storage == CTOOL_FALSE &&
                           child.kind == CTOOL_C_TYPE_RECORD &&
                           cfront_peek_is(context, "{") == CTOOL_FALSE &&
                           (value_token == (const ctool_c_pp_token_t *)0 ||
                            value_token->kind != CTOOL_C_PP_TOKEN_STRING)) {
                    status = cfront_parse_body_assignment(context, &clause_value);
                    if (status == CTOOL_OK) {
                        clause_prepared = CTOOL_TRUE;
                    }
                }
                if (status == CTOOL_OK && clause_prepared == CTOOL_TRUE &&
                    child.kind == CTOOL_C_TYPE_RECORD) {
                    status = cfront_automatic_record_expression_compatible(
                        context, child_type, clause_value.type, &record_expression);
                }
                if (status == CTOOL_OK && record_expression == CTOOL_TRUE) {
                    status = cfront_publish_block_expression_initializer(
                        context, child_type, clause_token, &clause_value, &child_initializer);
                }
                if (status == CTOOL_OK &&
                    (child.kind == CTOOL_C_TYPE_ARRAY || child.kind == CTOOL_C_TYPE_RECORD) &&
                    character_string == CTOOL_FALSE &&
                    cfront_peek_is(context, "{") == CTOOL_FALSE &&
                    record_expression == CTOOL_FALSE) {
                    status = cfront_parse_aggregate_initializer(
                        context, &child_type,
                        clause_prepared == CTOOL_TRUE ? clause_token : value_token, CTOOL_FALSE,
                        static_storage,
                        clause_prepared == CTOOL_TRUE ? &clause_value
                                                      : (const cfront_expression_value_t *)0,
                        clause_prepared == CTOOL_TRUE ? clause_token
                                                      : (const ctool_c_pp_token_t *)0,
                        &child_initializer);
                } else if (status == CTOOL_OK && clause_prepared == CTOOL_TRUE &&
                           record_expression == CTOOL_FALSE) {
                    status = cfront_publish_block_expression_initializer(
                        context, child_type, clause_token, &clause_value, &child_initializer);
                } else if (status == CTOOL_OK && record_expression == CTOOL_FALSE &&
                           static_storage == CTOOL_TRUE) {
                    status =
                        cfront_parse_static_initializer(context, &child_type, &child_initializer);
                } else if (status == CTOOL_OK && record_expression == CTOOL_FALSE) {
                    status = cfront_parse_block_initializer(context, &child_type, value_token,
                                                            &child_initializer);
                }
            }
        }
        if (status == CTOOL_OK && child_type != declared_child_type) {
            status = cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, initializer_diagnostic, origin,
                "nested incomplete array completion awaits parent type rebuilding");
        }
        if (status == CTOOL_OK) {
            status = cfront_attach_initializer_block_bindings(
                context, child_initializer, first_designator_binding,
                designator_binding_end - first_designator_binding, clause_start);
        }
        if (status == CTOOL_OK) {
            edge.initializer = child_initializer;
            status = cfront_append_pending_initializer_element(context, &edge);
        }
        if (status != CTOOL_OK) {
            break;
        }
        if (aggregate.kind == CTOOL_C_TYPE_ARRAY) {
            array_cursor = edge.subobject + 1u;
            if (array_extent < array_cursor) {
                array_extent = array_cursor;
            }
            if (aggregate.array_bound_kind == CTOOL_C_ARRAY_FIXED &&
                array_cursor >= aggregate.element_count) {
                aggregate_full = CTOOL_TRUE;
            }
        }
        if (aggregate.kind == CTOOL_C_TYPE_RECORD &&
            aggregate.record_kind == CTOOL_C_RECORD_UNION) {
            record_member_cursor = aggregate.member_count;
            aggregate_full = CTOOL_TRUE;
        } else if (aggregate.kind == CTOOL_C_TYPE_RECORD) {
            ctool_u32 probe = record_member_cursor;
            ctool_u32 next_member_index;
            ctool_c_record_member_t next_member;
            ctool_bool found = CTOOL_FALSE;
            status = cfront_next_record_initializer_member(
                context, &aggregate, &probe, &next_member_index, &next_member, &found);
            (void)next_member_index;
            (void)next_member;
            if (status != CTOOL_OK) {
                status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                             CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                             "record initializer member is unavailable");
                break;
            }
            if (found == CTOOL_FALSE) {
                aggregate_full = CTOOL_TRUE;
            }
        }
        if (explicit_braces == CTOOL_FALSE && aggregate_full == CTOOL_TRUE) {
            break;
        }
        if (cfront_peek_is(context, ",") == CTOOL_TRUE) {
            const ctool_c_pp_token_t *after_comma = cfront_token(context, context->position + 1u);
            if (explicit_braces == CTOOL_FALSE &&
                (cfront_token_is(after_comma, ".") == CTOOL_TRUE ||
                 cfront_token_is(after_comma, "[") == CTOOL_TRUE)) {
                break;
            }
            (void)cfront_advance(context);
            if (cfront_peek_is(context, "}") == CTOOL_TRUE) {
                break;
            }
        } else if (cfront_peek_is(context, "}") == CTOOL_FALSE) {
            status = cfront_expected(context, "}");
        }
    }
    if (status == CTOOL_OK && explicit_braces == CTOOL_TRUE) {
        if (aggregate_full == CTOOL_TRUE && status == CTOOL_OK &&
            cfront_peek_is(context, ",") == CTOOL_FALSE &&
            cfront_peek_is(context, "}") == CTOOL_FALSE) {
            status = cfront_emit_failure(
                context, CTOOL_ERR_INPUT, initializer_diagnostic, cfront_peek(context),
                aggregate.kind == CTOOL_C_TYPE_ARRAY ? array_excess_message
                                                     : record_excess_message);
        }
        if (status == CTOOL_OK && cfront_peek_is(context, ",") == CTOOL_TRUE) {
            (void)cfront_advance(context);
            if (cfront_peek_is(context, "}") == CTOOL_FALSE) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, initializer_diagnostic, cfront_peek(context),
                    aggregate.kind == CTOOL_C_TYPE_ARRAY ? array_excess_message
                                                         : record_excess_message);
            }
        }
        if (status == CTOOL_OK) {
            status = cfront_expected(context, "}");
        }
    }
    if (status == CTOOL_OK && aggregate.kind == CTOOL_C_TYPE_ARRAY &&
        aggregate.array_bound_kind == CTOOL_C_ARRAY_UNSPECIFIED) {
        aggregate.array_bound_kind = CTOOL_C_ARRAY_FIXED;
        aggregate.element_count = array_extent;
        status = cfront_type_append(context, &aggregate, object_type_io);
        if (status != CTOOL_OK) {
            status = cfront_storage_failure(context, status);
        }
    }
    if (status == CTOOL_OK) {
        ctool_c_initializer_t initializer;
        cfront_initializer_init(&initializer, CTOOL_C_INITIALIZER_LIST, *object_type_io, origin);
        status = cfront_publish_initializer_elements(
            context, pending_mark, &initializer.first_element, &initializer.element_count);
        if (status == CTOOL_OK) {
            status = cfront_append_initializer(context, &initializer, initializer_out);
        }
    }
    if (status != CTOOL_OK && context->pending_initializer_elements.count >= pending_mark) {
        ctool_status_t rewind_status =
            cfront_vector_rewind(&context->pending_initializer_elements, pending_mark);
        if (rewind_status != CTOOL_OK) {
            return cfront_storage_failure(context, rewind_status);
        }
    }
    cfront_leave_syntax(context);
    return status;
}
