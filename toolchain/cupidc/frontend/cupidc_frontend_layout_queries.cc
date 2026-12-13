/**
 * @file cupidc_frontend_layout_queries.cc
 * @brief Query layouts from partially parsed CupidC declarations.
 *
 * Computes layouts for parser checks and verifies retained conversion
 * type references before publication.
 */

#include "cupidc_frontend_internal.h"

ctool_status_t cfront_alloc_array(cfront_context_t *context, ctool_u32 count,
                                         ctool_u32 element_size, void **allocation_out) {
    if (allocation_out == (void **)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    *allocation_out = (void *)0;
    if (count == 0u) {
        return CTOOL_OK;
    }
    if (cfront_multiply_overflows(count, element_size) == CTOOL_TRUE) {
        return CTOOL_ERR_OVERFLOW;
    }
    return ctool_arena_alloc_zero(ctool_job_arena(context->job), count, element_size,
                                  (ctool_u32)sizeof(void *), allocation_out);
}

ctool_status_t
cfront_layout_query_now(cfront_context_t *context, ctool_u32 type,
                        const cfront_vector_t *member_path, const ctool_c_pp_token_t *token,
                        ctool_u32 diagnostic_code, const char *incomplete_message,
                        ctool_c_type_layout_t *layout_out, ctool_u32 *member_offset_out,
                        ctool_u32 *member_alignment_out) {
    ctool_c_type_node_t *types = (ctool_c_type_node_t *)0;
    ctool_c_record_member_t *members = (ctool_c_record_member_t *)0;
    ctool_u32 *parameter_types = (ctool_u32 *)0;
    ctool_c_layout_request_t request;
    ctool_c_layout_result_t result;
    ctool_arena_t *arena = ctool_job_arena(context->job);
    ctool_arena_mark_t mark;
    ctool_u32 diagnostic_count;
    ctool_u32 index;
    ctool_u32 member_offset = 0u;
    ctool_u32 member_alignment = 0u;
    ctool_bool complete = CTOOL_FALSE;
    ctool_status_t rewind_status;
    ctool_status_t status = cfront_type_is_complete_object_now(context, type, &complete);
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "layout-query operand completeness is unavailable");
    }
    if (complete == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, diagnostic_code, token,
                                   incomplete_message);
    }
    mark = ctool_arena_mark(arena);
    diagnostic_count = ctool_job_diagnostic_count(context->job);
    cfront_zero(&request, (ctool_u32)sizeof(request));
    cfront_zero(&result, (ctool_u32)sizeof(result));
    status = cfront_alloc_array(context, context->types.count, (ctool_u32)sizeof(*types),
                                (void **)&types);
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->members.count, (ctool_u32)sizeof(*members),
                                    (void **)&members);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->parameter_types.count,
                                    (ctool_u32)sizeof(*parameter_types), (void **)&parameter_types);
    }
    for (index = 0u; status == CTOOL_OK && index < context->types.count; index++) {
        status = cfront_type_get(context, index, &types[index]);
    }
    for (index = 0u; status == CTOOL_OK && index < context->members.count; index++) {
        status = cfront_vector_get(&context->members, index, &members[index]);
    }
    for (index = 0u; status == CTOOL_OK && index < context->parameter_types.count; index++) {
        status = cfront_vector_get(&context->parameter_types, index, &parameter_types[index]);
    }
    if (status == CTOOL_OK) {
        request.location = token->location;
        request.physical_location = token->physical_location;
        request.types = types;
        request.type_count = context->types.count;
        request.members = members;
        request.member_count = context->members.count;
        request.parameter_types = parameter_types;
        request.parameter_type_count = context->parameter_types.count;
        status = ctool_c_layout_types(context->job, &request, &result);
    }
    if (status == CTOOL_OK &&
        (type >= result.type_count || result.types == (const ctool_c_type_layout_t *)0)) {
        status = CTOOL_ERR_INTERNAL;
    }
    if (status == CTOOL_OK && layout_out != (ctool_c_type_layout_t *)0) {
        *layout_out = result.types[type];
    }
    for (index = 0u; status == CTOOL_OK && member_path != (const cfront_vector_t *)0 &&
                     index < member_path->count;
         index++) {
        ctool_u32 member_index;
        status = cfront_vector_get(member_path, index, &member_index);
        if (status == CTOOL_OK && (result.members == (const ctool_c_member_layout_t *)0 ||
                                   member_index >= result.member_count)) {
            status = CTOOL_ERR_INTERNAL;
        }
        if (status == CTOOL_OK) {
            if (member_offset > CFRONT_U32_MAX - result.members[member_index].byte_offset) {
                status = CTOOL_ERR_OVERFLOW;
            } else {
                member_offset += result.members[member_index].byte_offset;
                member_alignment = result.members[member_index].alignment;
            }
        }
    }
    if (status == CTOOL_OK && member_offset_out != (ctool_u32 *)0) {
        *member_offset_out = member_offset;
    }
    if (status == CTOOL_OK && member_alignment_out != (ctool_u32 *)0) {
        *member_alignment_out = member_alignment;
    }
    rewind_status = ctool_arena_rewind(arena, mark);
    if (rewind_status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                   "layout-query scratch rewind failed");
    }
    if (status != CTOOL_OK && ctool_job_diagnostic_count(context->job) == diagnostic_count) {
        return cfront_storage_failure(context, status);
    }
    return status;
}

ctool_status_t cfront_copy_string_owned(cfront_context_t *context, ctool_string_t source,
                                               ctool_string_t *copy_out) {
    return ctool_arena_copy_string(ctool_job_arena(context->job), source, copy_out);
}

ctool_status_t cfront_copy_location_owned(cfront_context_t *context,
                                                 const ctool_c_pp_location_t *source,
                                                 ctool_c_pp_location_t *copy_out) {
    ctool_status_t status;
    *copy_out = *source;
    status = cfront_copy_string_owned(context, source->path, &copy_out->path);
    return status;
}

ctool_bool cfront_frozen_conversion_reference_is_valid(
    const cfront_context_t *context, ctool_u32 expression_index,
    const ctool_c_expression_t *expression, const ctool_c_expression_t *expressions,
    const ctool_u32 *expression_children, const ctool_c_record_member_t *members) {
    const ctool_c_expression_t *load;
    const ctool_c_expression_t *member_expression;
    const ctool_c_record_member_t *member;
    cfront_integer_type_t source_integer;
    cfront_integer_type_t target_integer;
    ctool_bool source_is_integer = CTOOL_FALSE;
    ctool_bool target_is_integer = CTOOL_FALSE;
    ctool_u32 load_index;
    ctool_u32 member_expression_index;
    ctool_bool narrow_unsigned_bit_field = CTOOL_FALSE;
    ctool_status_t status;
    if (expression->conversion != CTOOL_C_CONVERSION_INTEGER_PROMOTION) {
        return expression->reference == CTOOL_C_AST_NONE ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (expression->child_count != 1u ||
        expression->first_child >= context->expression_children.count) {
        return CTOOL_FALSE;
    }
    load_index = expression_children[expression->first_child];
    if (load_index >= expression_index) {
        return CTOOL_FALSE;
    }
    load = &expressions[load_index];
    if (load->kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION &&
        load->conversion == CTOOL_C_CONVERSION_LVALUE_TO_VALUE &&
        load->reference == CTOOL_C_AST_NONE && load->child_count == 1u &&
        load->first_child < context->expression_children.count) {
        member_expression_index = expression_children[load->first_child];
        if (member_expression_index < load_index) {
            member_expression = &expressions[member_expression_index];
            if (member_expression->kind == CTOOL_C_EXPRESSION_MEMBER &&
                member_expression->reference < context->members.count) {
                member = &members[member_expression->reference];
                status =
                    cfront_integer_type(context, load->type, &source_integer, &source_is_integer);
                if (status == CTOOL_OK && source_is_integer == CTOOL_TRUE &&
                    source_integer.kind == CTOOL_C_TYPE_UNSIGNED_INT &&
                    member->is_bit_field == CTOOL_TRUE && member->bit_width != 0u &&
                    member->bit_width < source_integer.width) {
                    narrow_unsigned_bit_field = CTOOL_TRUE;
                }
            }
        }
    }
    if (narrow_unsigned_bit_field == CTOOL_FALSE) {
        return expression->reference == CTOOL_C_AST_NONE ? CTOOL_TRUE : CTOOL_FALSE;
    }
    status = cfront_integer_type(context, expression->type, &target_integer, &target_is_integer);
    return status == CTOOL_OK && target_is_integer == CTOOL_TRUE &&
                   target_integer.kind == CTOOL_C_TYPE_SIGNED_INT &&
                   expression->reference == member_expression->reference
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}
