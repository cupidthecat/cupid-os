/**
 * @file cupidc_frontend_types.cc
 * @brief Construct and compare CupidC types.
 *
 * Builds scalar, vector, qualified, pointer and record types and checks
 * the relationships between type views.
 */

#include "cupidc_frontend_internal.h"

void cfront_node_init(ctool_c_type_node_t *node, ctool_c_type_kind_t kind,
                             const ctool_c_pp_token_t *token) {
    cfront_zero(node, (ctool_u32)sizeof(*node));
    node->kind = kind;
    if (token != (const ctool_c_pp_token_t *)0) {
        node->location = token->location;
        node->physical_location = token->physical_location;
    }
    node->referenced_type = CTOOL_C_TYPE_NONE;
    node->array_bound_kind = CTOOL_C_ARRAY_FIXED;
    node->record_kind = CTOOL_C_RECORD_STRUCT;
}

ctool_status_t cfront_scalar_type(cfront_context_t *context, ctool_c_type_kind_t kind,
                                         const ctool_c_pp_token_t *token, ctool_u32 *type_out) {
    ctool_c_type_node_t node;
    ctool_status_t status;
    if (kind < CTOOL_C_TYPE_VOID || kind > CTOOL_C_TYPE_LONG_DOUBLE) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if (context->scalar_types[(ctool_u32)kind] != CFRONT_NONE) {
        *type_out = context->scalar_types[(ctool_u32)kind];
        return CTOOL_OK;
    }
    cfront_node_init(&node, kind, token);
    status = cfront_type_append(context, &node, type_out);
    if (status == CTOOL_OK) {
        context->scalar_types[(ctool_u32)kind] = *type_out;
    }
    return status;
}

static ctool_status_t cfront_vector_type(cfront_context_t *context,
                                         ctool_c_type_kind_t element_kind, ctool_u32 element_count,
                                         const ctool_c_pp_token_t *token, ctool_u32 *cached_type,
                                         ctool_u32 *type_out) {
    ctool_c_type_node_t node;
    ctool_u32 element_type;
    ctool_status_t status;
    if (*cached_type != CFRONT_NONE) {
        *type_out = *cached_type;
        return CTOOL_OK;
    }
    status = cfront_scalar_type(context, element_kind, token, &element_type);
    if (status != CTOOL_OK) {
        return status;
    }
    cfront_node_init(&node, CTOOL_C_TYPE_VECTOR, token);
    node.referenced_type = element_type;
    node.element_count = element_count;
    status = cfront_type_append(context, &node, type_out);
    if (status == CTOOL_OK) {
        *cached_type = *type_out;
    }
    return status;
}

ctool_status_t cfront_cupid_type(cfront_context_t *context, cfront_cupid_type_t cupid_type,
                                        const ctool_c_pp_token_t *token, ctool_u32 *type_out) {
    ctool_c_type_kind_t kind;
    switch (cupid_type) {
        case CFRONT_CUPID_TYPE_U0:
            kind = CTOOL_C_TYPE_VOID;
            break;
        case CFRONT_CUPID_TYPE_U8:
            kind = CTOOL_C_TYPE_UNSIGNED_CHAR;
            break;
        case CFRONT_CUPID_TYPE_U16:
            kind = CTOOL_C_TYPE_UNSIGNED_SHORT;
            break;
        case CFRONT_CUPID_TYPE_U32:
            kind = CTOOL_C_TYPE_UNSIGNED_INT;
            break;
        case CFRONT_CUPID_TYPE_U64:
            kind = CTOOL_C_TYPE_UNSIGNED_LONG_LONG;
            break;
        case CFRONT_CUPID_TYPE_I8:
            kind = CTOOL_C_TYPE_SIGNED_CHAR;
            break;
        case CFRONT_CUPID_TYPE_I16:
            kind = CTOOL_C_TYPE_SIGNED_SHORT;
            break;
        case CFRONT_CUPID_TYPE_I32:
        case CFRONT_CUPID_TYPE_BOOL:
            kind = CTOOL_C_TYPE_SIGNED_INT;
            break;
        case CFRONT_CUPID_TYPE_I64:
            kind = CTOOL_C_TYPE_SIGNED_LONG_LONG;
            break;
        case CFRONT_CUPID_TYPE_FLOAT4:
            return cfront_vector_type(context, CTOOL_C_TYPE_FLOAT, 4u, token, &context->float4_type,
                                      type_out);
        case CFRONT_CUPID_TYPE_DOUBLE2:
            return cfront_vector_type(context, CTOOL_C_TYPE_DOUBLE, 2u, token,
                                      &context->double2_type, type_out);
        default:
            return CTOOL_ERR_INVALID_ARGUMENT;
    }
    return cfront_scalar_type(context, kind, token, type_out);
}

ctool_status_t cfront_qualified_type(cfront_context_t *context, ctool_u32 base,
                                            ctool_u32 qualifiers, const ctool_c_pp_token_t *token,
                                            ctool_u32 *type_out) {
    ctool_c_type_node_t node;
    if (qualifiers == 0u) {
        *type_out = base;
        return CTOOL_OK;
    }
    cfront_node_init(&node, CTOOL_C_TYPE_QUALIFIED, token);
    node.referenced_type = base;
    node.qualifiers = qualifiers;
    return cfront_type_append(context, &node, type_out);
}

ctool_status_t cfront_aligned_type(cfront_context_t *context, ctool_u32 base,
                                          ctool_u32 alignment, const ctool_c_pp_token_t *token,
                                          ctool_u32 *type_out) {
    ctool_c_type_node_t node;
    cfront_node_init(&node, CTOOL_C_TYPE_ALIGNED, token);
    node.referenced_type = base;
    node.explicit_alignment = alignment;
    return cfront_type_append(context, &node, type_out);
}

ctool_status_t cfront_underlying_type(const cfront_context_t *context, ctool_u32 type,
                                             ctool_u32 *base_out, ctool_u32 *qualifiers_out,
                                             ctool_c_type_node_t *node_out) {
    ctool_u32 qualifiers = 0u;
    ctool_u32 traversed = 0u;
    ctool_c_type_node_t node = {0};
    ctool_status_t status;
    for (;;) {
        status = cfront_type_get(context, type, &node);
        if (status != CTOOL_OK) {
            return status;
        }
        if (node.kind != CTOOL_C_TYPE_QUALIFIED && node.kind != CTOOL_C_TYPE_ALIGNED) {
            *base_out = type;
            *qualifiers_out = qualifiers;
            *node_out = node;
            return CTOOL_OK;
        }
        qualifiers |= node.qualifiers;
        type = node.referenced_type;
        traversed++;
        if (traversed > context->types.count) {
            return CTOOL_ERR_INTERNAL;
        }
    }
}

ctool_status_t cfront_unqualified_parameter_type(cfront_context_t *context, ctool_u32 type,
                                                        ctool_u32 *type_out) {
    ctool_c_type_node_t node;
    ctool_u32 preserved_qualifiers = 0u;
    ctool_u32 traversed = 0u;
    ctool_status_t status;
    for (;;) {
        status = cfront_type_get(context, type, &node);
        if (status != CTOOL_OK) {
            return status;
        }
        if (node.kind != CTOOL_C_TYPE_QUALIFIED) {
            break;
        }
        preserved_qualifiers |= node.qualifiers & CTOOL_C_QUAL_ATOMIC;
        type = node.referenced_type;
        traversed++;
        if (traversed > context->types.count) {
            return CTOOL_ERR_INTERNAL;
        }
    }
    preserved_qualifiers |= node.qualifiers & CTOOL_C_QUAL_ATOMIC;
    if (node.qualifiers == preserved_qualifiers) {
        *type_out = type;
        return CTOOL_OK;
    }
    node.qualifiers = preserved_qualifiers;
    return cfront_type_append(context, &node, type_out);
}

ctool_status_t cfront_type_is_complete_object_now(const cfront_context_t *context,
                                                         ctool_u32 type, ctool_bool *complete_out) {
    ctool_u32 traversed = 0u;
    for (;;) {
        ctool_u32 base;
        ctool_u32 qualifiers;
        ctool_c_type_node_t node;
        ctool_status_t status = cfront_underlying_type(context, type, &base, &qualifiers, &node);
        (void)base;
        (void)qualifiers;
        if (status != CTOOL_OK) {
            return status;
        }
        if (node.kind == CTOOL_C_TYPE_VOID || node.kind == CTOOL_C_TYPE_FUNCTION) {
            *complete_out = CTOOL_FALSE;
            return CTOOL_OK;
        }
        if (node.kind == CTOOL_C_TYPE_RECORD) {
            *complete_out = node.record_complete;
            return CTOOL_OK;
        }
        if (node.kind == CTOOL_C_TYPE_ARRAY) {
            if (node.array_bound_kind != CTOOL_C_ARRAY_FIXED) {
                *complete_out = CTOOL_FALSE;
                return CTOOL_OK;
            }
            type = node.referenced_type;
            traversed++;
            if (traversed > context->types.count) {
                return CTOOL_ERR_INTERNAL;
            }
            continue;
        }
        *complete_out = CTOOL_TRUE;
        return CTOOL_OK;
    }
}

ctool_status_t cfront_type_contains_property(cfront_context_t *context, ctool_u32 type,
                                                    cfront_type_property_t property,
                                                    ctool_bool *contains_out) {
    ctool_u32 stack_mark = cfront_vector_mark(&context->temporary_indices);
    ctool_u32 seen_mark = cfront_vector_mark(&context->type_walk_seen);
    ctool_u32 work_budget;
    ctool_u32 index;
    ctool_u8 unseen = 0u;
    ctool_status_t status = CTOOL_OK;
    *contains_out = CTOOL_FALSE;
    if (context->types.count > CFRONT_U32_MAX - context->members.count ||
        context->types.count + context->members.count == CFRONT_U32_MAX) {
        return CTOOL_ERR_OVERFLOW;
    }
    work_budget = context->types.count + context->members.count + 1u;
    for (index = 0u; status == CTOOL_OK && index < context->types.count; index++) {
        status = cfront_vector_append(&context->type_walk_seen, &unseen, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_append(&context->temporary_indices, &type, (ctool_u32 *)0);
    }
    while (status == CTOOL_OK && context->temporary_indices.count > stack_mark) {
        ctool_u32 current;
        ctool_u32 base;
        ctool_u32 qualifiers;
        ctool_c_type_node_t node;
        ctool_u8 seen;
        if (work_budget == 0u) {
            status = CTOOL_ERR_INTERNAL;
            break;
        }
        work_budget--;
        status = cfront_vector_get(&context->temporary_indices,
                                   context->temporary_indices.count - 1u, &current);
        if (status == CTOOL_OK) {
            status = cfront_vector_rewind(&context->temporary_indices,
                                          context->temporary_indices.count - 1u);
        }
        if (status == CTOOL_OK) {
            status = cfront_underlying_type(context, current, &base, &qualifiers, &node);
        }
        if (status != CTOOL_OK) {
            break;
        }
        qualifiers |= node.qualifiers;
        if (property == CFRONT_TYPE_PROPERTY_ATOMIC_LONG_DOUBLE &&
            node.kind == CTOOL_C_TYPE_LONG_DOUBLE && (qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u) {
            *contains_out = CTOOL_TRUE;
            break;
        }
        if (property == CFRONT_TYPE_PROPERTY_NONMODIFIABLE &&
            (qualifiers & CTOOL_C_QUAL_CONST) != 0u) {
            *contains_out = CTOOL_TRUE;
            break;
        }
        status = cfront_vector_get(&context->type_walk_seen, base, &seen);
        if (status != CTOOL_OK) {
            break;
        }
        if (seen != 0u) {
            continue;
        }
        status = ctool_buffer_patch_u8(context->type_walk_seen.storage, base, 1u);
        if (status != CTOOL_OK) {
            break;
        }
        if (node.kind == CTOOL_C_TYPE_POINTER || node.kind == CTOOL_C_TYPE_FUNCTION) {
            continue;
        }
        if (node.kind == CTOOL_C_TYPE_ARRAY) {
            if (property == CFRONT_TYPE_PROPERTY_FLEXIBLE_ARRAY &&
                node.array_bound_kind == CTOOL_C_ARRAY_UNSPECIFIED) {
                *contains_out = CTOOL_TRUE;
                break;
            }
            status = cfront_vector_append(&context->temporary_indices, &node.referenced_type,
                                          (ctool_u32 *)0);
        } else if (node.kind == CTOOL_C_TYPE_RECORD) {
            ctool_u32 member_offset;
            if (node.record_complete == CTOOL_FALSE) {
                if (property == CFRONT_TYPE_PROPERTY_NONMODIFIABLE) {
                    *contains_out = CTOOL_TRUE;
                    break;
                }
                continue;
            }
            for (member_offset = 0u; status == CTOOL_OK && member_offset < node.member_count;
                 member_offset++) {
                ctool_c_record_member_t member;
                status = cfront_vector_get(&context->members, node.first_member + member_offset,
                                           &member);
                if (status == CTOOL_OK) {
                    status = cfront_vector_append(&context->temporary_indices, &member.type,
                                                  (ctool_u32 *)0);
                }
            }
        }
    }
    {
        ctool_status_t rewind_status =
            cfront_vector_rewind(&context->temporary_indices, stack_mark);
        if (status == CTOOL_OK && rewind_status != CTOOL_OK) {
            status = rewind_status;
        }
    }
    {
        ctool_status_t rewind_status = cfront_vector_rewind(&context->type_walk_seen, seen_mark);
        if (status == CTOOL_OK && rewind_status != CTOOL_OK) {
            status = rewind_status;
        }
    }
    return status;
}

ctool_status_t cfront_type_contains_flexible_array(cfront_context_t *context, ctool_u32 type,
                                                          ctool_bool *contains_out) {
    return cfront_type_contains_property(context, type, CFRONT_TYPE_PROPERTY_FLEXIBLE_ARRAY,
                                         contains_out);
}

ctool_status_t cfront_type_is_modifiable_object(cfront_context_t *context, ctool_u32 type,
                                                       ctool_bool *modifiable_out) {
    ctool_bool nonmodifiable = CTOOL_FALSE;
    ctool_status_t status = cfront_type_contains_property(
        context, type, CFRONT_TYPE_PROPERTY_NONMODIFIABLE, &nonmodifiable);
    if (status == CTOOL_OK) {
        *modifiable_out = nonmodifiable == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
    }
    return status;
}

ctool_status_t cfront_type_view(const cfront_context_t *context, cfront_type_ref_t reference,
                                       ctool_bool parameter, cfront_type_view_t *view_out) {
    ctool_u32 traversed = 0u;
    ctool_status_t status;
    for (;;) {
        status = cfront_type_get(context, reference.type, &view_out->node);
        if (status != CTOOL_OK) {
            return status;
        }
        if (view_out->node.kind != CTOOL_C_TYPE_QUALIFIED) {
            break;
        }
        reference.qualifiers |= view_out->node.qualifiers;
        reference.type = view_out->node.referenced_type;
        traversed++;
        if (traversed > context->types.count) {
            return CTOOL_ERR_INTERNAL;
        }
    }
    view_out->type = reference.type;
    view_out->qualifiers = reference.qualifiers | view_out->node.qualifiers;
    if (parameter == CTOOL_TRUE) {
        view_out->qualifiers &= CTOOL_C_QUAL_ATOMIC;
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_alignment_transparent_qualifiers(const cfront_context_t *context,
                                                              const cfront_type_view_t *view,
                                                              ctool_bool parameter,
                                                              ctool_u32 *qualifiers_out) {
    cfront_type_view_t current = *view;
    ctool_u32 qualifiers = current.qualifiers;
    ctool_u32 traversed = 0u;
    ctool_status_t status = CTOOL_OK;
    while (current.node.kind == CTOOL_C_TYPE_ALIGNED) {
        cfront_type_ref_t reference;
        reference.type = current.node.referenced_type;
        reference.qualifiers = 0u;
        status = cfront_type_view(context, reference, parameter, &current);
        if (status != CTOOL_OK) {
            return status;
        }
        qualifiers |= current.qualifiers;
        traversed++;
        if (traversed > context->types.count) {
            return CTOOL_ERR_INTERNAL;
        }
    }
    *qualifiers_out = qualifiers;
    return CTOOL_OK;
}

static ctool_bool cfront_type_pair_equal(const cfront_type_pair_t *left,
                                         const cfront_type_pair_t *right) {
    return left->left.type == right->left.type && left->left.qualifiers == right->left.qualifiers &&
                   left->right.type == right->right.type &&
                   left->right.qualifiers == right->right.qualifiers &&
                   left->parameter == right->parameter
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cfront_type_pair_seen(const cfront_vector_t *seen,
                                        const cfront_type_pair_t *pair) {
    ctool_u32 index;
    for (index = 0u; index < seen->count; index++) {
        cfront_type_pair_t candidate;
        if (cfront_vector_get(seen, index, &candidate) != CTOOL_OK) {
            return CTOOL_FALSE;
        }
        if (cfront_type_pair_equal(&candidate, pair) == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

ctool_bool cfront_integer_type_kind(ctool_c_type_kind_t kind) {
    return kind == CTOOL_C_TYPE_BOOL || kind == CTOOL_C_TYPE_CHAR ||
                   kind == CTOOL_C_TYPE_SIGNED_CHAR || kind == CTOOL_C_TYPE_UNSIGNED_CHAR ||
                   kind == CTOOL_C_TYPE_SIGNED_SHORT || kind == CTOOL_C_TYPE_UNSIGNED_SHORT ||
                   kind == CTOOL_C_TYPE_SIGNED_INT || kind == CTOOL_C_TYPE_UNSIGNED_INT ||
                   kind == CTOOL_C_TYPE_SIGNED_LONG || kind == CTOOL_C_TYPE_UNSIGNED_LONG ||
                   kind == CTOOL_C_TYPE_SIGNED_LONG_LONG || kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cfront_parameter_survives_default_promotion(const cfront_context_t *context,
                                                                  ctool_u32 type,
                                                                  ctool_bool *survives_out) {
    cfront_type_ref_t reference;
    cfront_type_view_t view;
    ctool_u32 traversed = 0u;
    ctool_status_t status;
    reference.type = type;
    reference.qualifiers = 0u;
    for (;;) {
        status = cfront_type_view(context, reference, CTOOL_TRUE, &view);
        if (status != CTOOL_OK || view.node.kind != CTOOL_C_TYPE_ALIGNED) {
            break;
        }
        reference.type = view.node.referenced_type;
        reference.qualifiers = view.qualifiers;
        traversed++;
        if (traversed > context->types.count) {
            return CTOOL_ERR_INTERNAL;
        }
    }
    if (status != CTOOL_OK) {
        return status;
    }
    switch (view.node.kind) {
        case CTOOL_C_TYPE_BOOL:
        case CTOOL_C_TYPE_CHAR:
        case CTOOL_C_TYPE_SIGNED_CHAR:
        case CTOOL_C_TYPE_UNSIGNED_CHAR:
        case CTOOL_C_TYPE_SIGNED_SHORT:
        case CTOOL_C_TYPE_UNSIGNED_SHORT:
        case CTOOL_C_TYPE_FLOAT:
            *survives_out = CTOOL_FALSE;
            break;
        default:
            *survives_out = CTOOL_TRUE;
            break;
    }
    return CTOOL_OK;
}

ctool_status_t cfront_compare_type_refs(cfront_context_t *context, cfront_type_ref_t left,
                                               cfront_type_ref_t right, ctool_bool parameter,
                                               cfront_type_relation_t relation,
                                               ctool_bool *matches_out) {
    cfront_vector_t work;
    cfront_vector_t seen;
    cfront_type_pair_t initial;
    ctool_status_t status;
    ctool_bool matches = CTOOL_TRUE;
    cfront_zero(&work, (ctool_u32)sizeof(work));
    cfront_zero(&seen, (ctool_u32)sizeof(seen));
    initial.left = left;
    initial.right = right;
    initial.parameter = parameter;
    status = cfront_vector_open(context, &work, (ctool_u32)sizeof(cfront_type_pair_t));
    if (status == CTOOL_OK) {
        status = cfront_vector_open(context, &seen, (ctool_u32)sizeof(cfront_type_pair_t));
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_append(&work, &initial, (ctool_u32 *)0);
    }
    while (status == CTOOL_OK && matches == CTOOL_TRUE && work.count != 0u) {
        cfront_type_pair_t pair;
        cfront_type_view_t left_view;
        cfront_type_view_t right_view;
        ctool_u32 left_qualifiers;
        ctool_u32 right_qualifiers;
        status = cfront_vector_get(&work, work.count - 1u, &pair);
        if (status == CTOOL_OK) {
            status = cfront_vector_rewind(&work, work.count - 1u);
        }
        if (status != CTOOL_OK || cfront_type_pair_seen(&seen, &pair) == CTOOL_TRUE) {
            continue;
        }
        status = cfront_vector_append(&seen, &pair, (ctool_u32 *)0);
        if (status == CTOOL_OK) {
            status = cfront_type_view(context, pair.left, pair.parameter, &left_view);
        }
        if (status == CTOOL_OK) {
            status = cfront_type_view(context, pair.right, pair.parameter, &right_view);
        }
        if (status != CTOOL_OK) {
            break;
        }
        left_qualifiers = left_view.qualifiers;
        right_qualifiers = right_view.qualifiers;
        if (left_view.node.kind == CTOOL_C_TYPE_ALIGNED ||
            right_view.node.kind == CTOOL_C_TYPE_ALIGNED) {
            status = cfront_alignment_transparent_qualifiers(context, &left_view, pair.parameter,
                                                             &left_qualifiers);
            if (status == CTOOL_OK) {
                status = cfront_alignment_transparent_qualifiers(context, &right_view,
                                                                 pair.parameter, &right_qualifiers);
            }
            if (status != CTOOL_OK) {
                break;
            }
        }
        if (left_view.node.kind != CTOOL_C_TYPE_ARRAY && left_qualifiers != right_qualifiers) {
            matches = CTOOL_FALSE;
            break;
        }
        if (left_view.node.kind != right_view.node.kind) {
            cfront_type_pair_t child;
            if (left_view.node.kind == CTOOL_C_TYPE_ALIGNED ||
                right_view.node.kind == CTOOL_C_TYPE_ALIGNED) {
                ctool_u32 left_alignment = left_view.node.kind == CTOOL_C_TYPE_ALIGNED
                                               ? left_view.node.explicit_alignment
                                               : 0u;
                ctool_u32 right_alignment = right_view.node.kind == CTOOL_C_TYPE_ALIGNED
                                                ? right_view.node.explicit_alignment
                                                : 0u;
                if (relation == CFRONT_TYPE_CAN_REPRESENT_COMPOSITE &&
                    left_alignment < right_alignment) {
                    matches = CTOOL_FALSE;
                    break;
                }
                child.left.type = left_view.node.kind == CTOOL_C_TYPE_ALIGNED
                                      ? left_view.node.referenced_type
                                      : left_view.type;
                child.right.type = right_view.node.kind == CTOOL_C_TYPE_ALIGNED
                                       ? right_view.node.referenced_type
                                       : right_view.type;
                child.left.qualifiers = left_view.qualifiers;
                child.right.qualifiers = right_view.qualifiers;
                child.parameter = pair.parameter;
                status = cfront_vector_append(&work, &child, (ctool_u32 *)0);
                continue;
            }
            ctool_bool left_enum =
                left_view.node.kind == CTOOL_C_TYPE_ENUM ? CTOOL_TRUE : CTOOL_FALSE;
            ctool_bool right_enum =
                right_view.node.kind == CTOOL_C_TYPE_ENUM ? CTOOL_TRUE : CTOOL_FALSE;
            ctool_bool enum_integer =
                left_enum == CTOOL_TRUE &&
                        cfront_integer_type_kind(right_view.node.kind) == CTOOL_TRUE
                    ? CTOOL_TRUE
                    : (right_enum == CTOOL_TRUE &&
                               cfront_integer_type_kind(left_view.node.kind) == CTOOL_TRUE
                           ? CTOOL_TRUE
                           : CTOOL_FALSE);
            if (relation == CFRONT_TYPE_SAME || enum_integer == CTOOL_FALSE) {
                matches = CTOOL_FALSE;
                break;
            }
            child.left.type =
                left_enum == CTOOL_TRUE ? left_view.node.referenced_type : left_view.type;
            child.right.type =
                right_enum == CTOOL_TRUE ? right_view.node.referenced_type : right_view.type;
            child.left.qualifiers = 0u;
            child.right.qualifiers = 0u;
            child.parameter = CTOOL_FALSE;
            status = cfront_vector_append(&work, &child, (ctool_u32 *)0);
            continue;
        }
        if (left_view.type == right_view.type &&
            (left_view.node.kind != CTOOL_C_TYPE_ARRAY || left_qualifiers == right_qualifiers)) {
            continue;
        }
        switch (left_view.node.kind) {
            case CTOOL_C_TYPE_VOID:
            case CTOOL_C_TYPE_BOOL:
            case CTOOL_C_TYPE_CHAR:
            case CTOOL_C_TYPE_SIGNED_CHAR:
            case CTOOL_C_TYPE_UNSIGNED_CHAR:
            case CTOOL_C_TYPE_SIGNED_SHORT:
            case CTOOL_C_TYPE_UNSIGNED_SHORT:
            case CTOOL_C_TYPE_SIGNED_INT:
            case CTOOL_C_TYPE_UNSIGNED_INT:
            case CTOOL_C_TYPE_SIGNED_LONG:
            case CTOOL_C_TYPE_UNSIGNED_LONG:
            case CTOOL_C_TYPE_SIGNED_LONG_LONG:
            case CTOOL_C_TYPE_UNSIGNED_LONG_LONG:
            case CTOOL_C_TYPE_FLOAT:
            case CTOOL_C_TYPE_DOUBLE:
            case CTOOL_C_TYPE_LONG_DOUBLE:
                break;
            case CTOOL_C_TYPE_POINTER: {
                cfront_type_pair_t child;
                child.left.type = left_view.node.referenced_type;
                child.right.type = right_view.node.referenced_type;
                child.left.qualifiers = 0u;
                child.right.qualifiers = 0u;
                child.parameter = CTOOL_FALSE;
                status = cfront_vector_append(&work, &child, (ctool_u32 *)0);
                break;
            }
            case CTOOL_C_TYPE_ALIGNED: {
                cfront_type_pair_t child;
                if (relation == CFRONT_TYPE_CAN_REPRESENT_COMPOSITE &&
                    (left_view.node.explicit_alignment < right_view.node.explicit_alignment ||
                     left_view.qualifiers != right_view.qualifiers)) {
                    matches = CTOOL_FALSE;
                    break;
                }
                child.left.type = left_view.node.referenced_type;
                child.right.type = right_view.node.referenced_type;
                child.left.qualifiers = left_view.qualifiers;
                child.right.qualifiers = right_view.qualifiers;
                child.parameter = pair.parameter;
                status = cfront_vector_append(&work, &child, (ctool_u32 *)0);
                break;
            }
            case CTOOL_C_TYPE_VECTOR: {
                cfront_type_pair_t child;
                if (left_view.node.element_count != right_view.node.element_count) {
                    matches = CTOOL_FALSE;
                    break;
                }
                child.left.type = left_view.node.referenced_type;
                child.right.type = right_view.node.referenced_type;
                child.left.qualifiers = 0u;
                child.right.qualifiers = 0u;
                child.parameter = CTOOL_FALSE;
                status = cfront_vector_append(&work, &child, (ctool_u32 *)0);
                break;
            }
            case CTOOL_C_TYPE_ARRAY: {
                cfront_type_pair_t child;
                if (left_view.node.array_bound_kind == CTOOL_C_ARRAY_VARIABLE ||
                    right_view.node.array_bound_kind == CTOOL_C_ARRAY_VARIABLE) {
                    matches = CTOOL_FALSE;
                    break;
                }
                if (relation == CFRONT_TYPE_SAME &&
                    (left_view.node.array_bound_kind != right_view.node.array_bound_kind ||
                     (left_view.node.array_bound_kind == CTOOL_C_ARRAY_FIXED &&
                      left_view.node.element_count != right_view.node.element_count))) {
                    matches = CTOOL_FALSE;
                    break;
                }
                if (relation == CFRONT_TYPE_COMPATIBLE &&
                    left_view.node.array_bound_kind == CTOOL_C_ARRAY_FIXED &&
                    right_view.node.array_bound_kind == CTOOL_C_ARRAY_FIXED &&
                    left_view.node.element_count != right_view.node.element_count) {
                    matches = CTOOL_FALSE;
                    break;
                }
                if (relation == CFRONT_TYPE_CAN_REPRESENT_COMPOSITE &&
                    right_view.node.array_bound_kind == CTOOL_C_ARRAY_FIXED &&
                    (left_view.node.array_bound_kind != CTOOL_C_ARRAY_FIXED ||
                     left_view.node.element_count != right_view.node.element_count)) {
                    matches = CTOOL_FALSE;
                    break;
                }
                child.left.type = left_view.node.referenced_type;
                child.right.type = right_view.node.referenced_type;
                child.left.qualifiers = left_qualifiers;
                child.right.qualifiers = right_qualifiers;
                child.parameter = CTOOL_FALSE;
                status = cfront_vector_append(&work, &child, (ctool_u32 *)0);
                break;
            }
            case CTOOL_C_TYPE_FUNCTION: {
                cfront_type_pair_t child;
                ctool_bool both_prototypes = left_view.node.has_prototype == CTOOL_TRUE &&
                                                     right_view.node.has_prototype == CTOOL_TRUE
                                                 ? CTOOL_TRUE
                                                 : CTOOL_FALSE;
                ctool_bool different_prototypes =
                    left_view.node.has_prototype != right_view.node.has_prototype ? CTOOL_TRUE
                                                                                  : CTOOL_FALSE;
                ctool_u32 index;
                if (relation == CFRONT_TYPE_SAME &&
                    (different_prototypes == CTOOL_TRUE ||
                     left_view.node.variadic != right_view.node.variadic ||
                     left_view.node.parameter_count != right_view.node.parameter_count)) {
                    matches = CTOOL_FALSE;
                    break;
                }
                if (different_prototypes == CTOOL_TRUE && relation != CFRONT_TYPE_SAME) {
                    const ctool_c_type_node_t *prototype =
                        left_view.node.has_prototype == CTOOL_TRUE ? &left_view.node
                                                                   : &right_view.node;
                    if ((relation == CFRONT_TYPE_CAN_REPRESENT_COMPOSITE &&
                         left_view.node.has_prototype == CTOOL_FALSE) ||
                        prototype->variadic == CTOOL_TRUE) {
                        matches = CTOOL_FALSE;
                        break;
                    }
                    for (index = 0u; index < prototype->parameter_count; index++) {
                        ctool_u32 parameter_type;
                        ctool_bool survives = CTOOL_FALSE;
                        status =
                            cfront_vector_get(&context->parameter_types,
                                              prototype->first_parameter + index, &parameter_type);
                        if (status == CTOOL_OK) {
                            status = cfront_parameter_survives_default_promotion(
                                context, parameter_type, &survives);
                        }
                        if (status != CTOOL_OK || survives == CTOOL_FALSE) {
                            if (status == CTOOL_OK) {
                                matches = CTOOL_FALSE;
                            }
                            break;
                        }
                    }
                    if (status != CTOOL_OK || matches == CTOOL_FALSE) {
                        break;
                    }
                } else if (both_prototypes == CTOOL_TRUE) {
                    if (left_view.node.variadic != right_view.node.variadic ||
                        left_view.node.parameter_count != right_view.node.parameter_count) {
                        matches = CTOOL_FALSE;
                        break;
                    }
                    for (index = 0u; index < left_view.node.parameter_count; index++) {
                        ctool_u32 left_parameter;
                        ctool_u32 right_parameter;
                        status = cfront_vector_get(&context->parameter_types,
                                                   left_view.node.first_parameter + index,
                                                   &left_parameter);
                        if (status == CTOOL_OK) {
                            status = cfront_vector_get(&context->parameter_types,
                                                       right_view.node.first_parameter + index,
                                                       &right_parameter);
                        }
                        if (status != CTOOL_OK) {
                            break;
                        }
                        child.left.type = left_parameter;
                        child.right.type = right_parameter;
                        child.left.qualifiers = 0u;
                        child.right.qualifiers = 0u;
                        child.parameter = CTOOL_TRUE;
                        status = cfront_vector_append(&work, &child, (ctool_u32 *)0);
                        if (status != CTOOL_OK) {
                            break;
                        }
                    }
                    if (status != CTOOL_OK) {
                        break;
                    }
                }
                child.left.type = left_view.node.referenced_type;
                child.right.type = right_view.node.referenced_type;
                child.left.qualifiers = 0u;
                child.right.qualifiers = 0u;
                child.parameter = CTOOL_FALSE;
                status = cfront_vector_append(&work, &child, (ctool_u32 *)0);
                break;
            }
            case CTOOL_C_TYPE_ENUM:
            case CTOOL_C_TYPE_RECORD:
                matches = CTOOL_FALSE;
                break;
            case CTOOL_C_TYPE_QUALIFIED:
            default:
                status = CTOOL_ERR_INTERNAL;
                break;
        }
    }
    cfront_vector_close(&seen);
    cfront_vector_close(&work);
    if (status == CTOOL_OK) {
        *matches_out = matches;
    }
    return status;
}

static ctool_status_t cfront_compare_types(cfront_context_t *context, ctool_u32 left,
                                           ctool_u32 right, cfront_type_relation_t relation,
                                           ctool_bool *matches_out) {
    cfront_type_ref_t left_ref;
    cfront_type_ref_t right_ref;
    left_ref.type = left;
    left_ref.qualifiers = 0u;
    right_ref.type = right;
    right_ref.qualifiers = 0u;
    return cfront_compare_type_refs(context, left_ref, right_ref, CTOOL_FALSE, relation,
                                    matches_out);
}

ctool_status_t cfront_types_compatible(cfront_context_t *context, ctool_u32 left,
                                              ctool_u32 right, ctool_bool *compatible_out) {
    return cfront_compare_types(context, left, right, CFRONT_TYPE_COMPATIBLE, compatible_out);
}

ctool_status_t cfront_types_same(cfront_context_t *context, ctool_u32 left, ctool_u32 right,
                                        ctool_bool *same_out) {
    return cfront_compare_types(context, left, right, CFRONT_TYPE_SAME, same_out);
}

ctool_status_t cfront_classify_pointer_pair(cfront_context_t *context,
                                                   ctool_u32 left_referent_type,
                                                   ctool_u32 right_referent_type,
                                                   cfront_pointer_pair_t *pair_out) {
    ctool_u32 left_base = CTOOL_C_TYPE_NONE;
    ctool_u32 right_base = CTOOL_C_TYPE_NONE;
    ctool_status_t status;
    cfront_zero(pair_out, (ctool_u32)sizeof(*pair_out));
    status = cfront_underlying_type(context, left_referent_type, &left_base,
                                    &pair_out->left_qualifiers, &pair_out->left);
    if (status == CTOOL_OK) {
        status = cfront_underlying_type(context, right_referent_type, &right_base,
                                        &pair_out->right_qualifiers, &pair_out->right);
    }
    if (status == CTOOL_OK) {
        pair_out->left_qualifiers |= pair_out->left.qualifiers;
        pair_out->right_qualifiers |= pair_out->right.qualifiers;
        status =
            cfront_unqualified_type_preserving_alignments(context, left_referent_type, &left_base);
    }
    if (status == CTOOL_OK) {
        status = cfront_unqualified_type_preserving_alignments(context, right_referent_type,
                                                               &right_base);
    }
    if (status == CTOOL_OK) {
        status = cfront_types_compatible(context, left_base, right_base, &pair_out->compatible);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    pair_out->atomic_match =
        ((pair_out->left_qualifiers ^ pair_out->right_qualifiers) & CTOOL_C_QUAL_ATOMIC) == 0u
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    pair_out->left_object = pair_out->left.kind != CTOOL_C_TYPE_FUNCTION ? CTOOL_TRUE : CTOOL_FALSE;
    pair_out->right_object =
        pair_out->right.kind != CTOOL_C_TYPE_FUNCTION ? CTOOL_TRUE : CTOOL_FALSE;
    return CTOOL_OK;
}

ctool_bool cfront_pointer_assignment_qualifiers_allowed(const cfront_pointer_pair_t *pair) {
    return (pair->right_qualifiers & ~pair->left_qualifiers) == 0u ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_status_t cfront_compatibility_pointer_conversion_is_valid(cfront_context_t *context,
                                                                       ctool_u32 left_type,
                                                                       ctool_u32 right_type,
                                                                       ctool_bool *valid_out) {
    ctool_c_type_node_t left_pointer;
    ctool_c_type_node_t right_pointer;
    cfront_pointer_pair_t pair;
    ctool_u32 left_base;
    ctool_u32 right_base;
    ctool_u32 left_qualifiers;
    ctool_u32 right_qualifiers;
    ctool_bool left_function;
    ctool_bool right_function;
    ctool_status_t status;
    *valid_out = CTOOL_FALSE;
    status =
        cfront_underlying_type(context, left_type, &left_base, &left_qualifiers, &left_pointer);
    if (status == CTOOL_OK) {
        status = cfront_underlying_type(context, right_type, &right_base, &right_qualifiers,
                                        &right_pointer);
    }
    (void)left_base;
    (void)right_base;
    if (status != CTOOL_OK) {
        return status;
    }
    if (left_pointer.kind != CTOOL_C_TYPE_POINTER || right_pointer.kind != CTOOL_C_TYPE_POINTER) {
        return CTOOL_OK;
    }
    status = cfront_classify_pointer_pair(context, left_pointer.referenced_type,
                                          right_pointer.referenced_type, &pair);
    if (status != CTOOL_OK) {
        return status;
    }
    left_function = pair.left.kind == CTOOL_C_TYPE_FUNCTION ? CTOOL_TRUE : CTOOL_FALSE;
    right_function = pair.right.kind == CTOOL_C_TYPE_FUNCTION ? CTOOL_TRUE : CTOOL_FALSE;
    if ((left_qualifiers | left_pointer.qualifiers | right_qualifiers | right_pointer.qualifiers |
         pair.left_qualifiers | pair.right_qualifiers) == 0u &&
        left_function != right_function &&
        ((left_function == CTOOL_TRUE && pair.right_object == CTOOL_TRUE) ||
         (right_function == CTOOL_TRUE && pair.left_object == CTOOL_TRUE))) {
        *valid_out = CTOOL_TRUE;
    }
    return CTOOL_OK;
}

ctool_bool cfront_find_composite_result(const cfront_vector_t *results,
                                               const cfront_type_pair_t *pair,
                                               ctool_u32 *type_out) {
    ctool_u32 index;
    for (index = 0u; index < results->count; index++) {
        cfront_composite_result_t result;
        if (cfront_vector_get(results, index, &result) != CTOOL_OK) {
            return CTOOL_FALSE;
        }
        if (cfront_type_pair_equal(&result.pair, pair) == CTOOL_TRUE) {
            *type_out = result.type;
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

ctool_status_t cfront_materialize_type_ref(cfront_context_t *context,
                                                  cfront_type_ref_t reference, ctool_bool parameter,
                                                  ctool_u32 *type_out) {
    cfront_type_view_t view;
    ctool_c_type_node_t node;
    ctool_status_t status;
    if (parameter == CTOOL_TRUE) {
        status = cfront_type_view(context, reference, CTOOL_TRUE, &view);
        if (status != CTOOL_OK) {
            return status;
        }
        if (view.node.qualifiers == view.qualifiers) {
            *type_out = view.type;
            return CTOOL_OK;
        }
        node = view.node;
        node.qualifiers = view.qualifiers;
        return cfront_type_append(context, &node, type_out);
    }
    if (reference.qualifiers == 0u) {
        *type_out = reference.type;
        return CTOOL_OK;
    }
    status = cfront_type_get(context, reference.type, &node);
    if (status != CTOOL_OK) {
        return status;
    }
    {
        ctool_c_type_node_t qualified;
        cfront_node_init(&qualified, CTOOL_C_TYPE_QUALIFIED, (const ctool_c_pp_token_t *)0);
        qualified.location = node.location;
        qualified.physical_location = node.physical_location;
        qualified.referenced_type = reference.type;
        qualified.qualifiers = reference.qualifiers;
        return cfront_type_append(context, &qualified, type_out);
    }
}

static ctool_bool cfront_pending_member_name_exists(const cfront_context_t *context, ctool_u32 head,
                                                    ctool_string_t name) {
    while (head != CFRONT_NONE) {
        cfront_pending_member_t pending;
        if (cfront_vector_get(&context->pending_members, head, &pending) != CTOOL_OK) {
            return CTOOL_FALSE;
        }
        if (name.size != 0u && cfront_string_equal(pending.member.name, name) == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
        head = pending.previous;
    }
    return CTOOL_FALSE;
}

static ctool_status_t cfront_append_visible_name(cfront_context_t *context, ctool_u32 mark,
                                                 const ctool_c_record_member_t *member,
                                                 const ctool_c_pp_token_t *diagnostic_token) {
    ctool_u32 index = mark;
    cfront_visible_name_t visible;
    ctool_status_t status;
    while (index < context->visible_names.count) {
        cfront_visible_name_t prior;
        status = cfront_vector_get(&context->visible_names, index, &prior);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       diagnostic_token, "record visible-name set is unavailable");
        }
        if (cfront_string_equal(prior.name, member->name) == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_REDEFINITION,
                                       diagnostic_token,
                                       "record member name conflicts through anonymous promotion");
        }
        index++;
    }
    visible.name = member->name;
    visible.location = member->location;
    visible.physical_location = member->physical_location;
    status = cfront_vector_append(&context->visible_names, &visible, (ctool_u32 *)0);
    return status == CTOOL_OK ? CTOOL_OK : cfront_storage_failure(context, status);
}

static ctool_status_t cfront_collect_visible_names(cfront_context_t *context,
                                                   ctool_u32 first_member, ctool_u32 member_count,
                                                   ctool_u32 visible_mark,
                                                   const ctool_c_pp_token_t *diagnostic_token) {
    ctool_u32 stack_mark = cfront_vector_mark(&context->temporary_indices);
    ctool_u32 index = member_count;
    ctool_status_t status = CTOOL_OK;
    while (index != 0u) {
        ctool_u32 member_index = first_member + (index - 1u);
        status = cfront_vector_append(&context->temporary_indices, &member_index, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        index--;
    }
    while (context->temporary_indices.count > stack_mark) {
        ctool_u32 member_index;
        ctool_c_record_member_t member;
        status = cfront_vector_get(&context->temporary_indices,
                                   context->temporary_indices.count - 1u, &member_index);
        if (status == CTOOL_OK) {
            status = cfront_vector_rewind(&context->temporary_indices,
                                          context->temporary_indices.count - 1u);
        }
        if (status == CTOOL_OK) {
            status = cfront_vector_get(&context->members, member_index, &member);
        }
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       diagnostic_token,
                                       "record visible-member traversal is invalid");
        }
        if (member.name.size != 0u) {
            status = cfront_append_visible_name(context, visible_mark, &member, diagnostic_token);
            if (status != CTOOL_OK) {
                return status;
            }
        } else if (member.anonymous == CTOOL_TRUE) {
            ctool_u32 base;
            ctool_u32 qualifiers;
            ctool_c_type_node_t record;
            status = cfront_underlying_type(context, member.type, &base, &qualifiers, &record);
            (void)base;
            (void)qualifiers;
            if (status != CTOOL_OK || record.kind != CTOOL_C_TYPE_RECORD ||
                record.record_complete == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           diagnostic_token,
                                           "anonymous member does not reference a complete record");
            }
            index = record.member_count;
            while (index != 0u) {
                ctool_u32 nested_index = record.first_member + (index - 1u);
                status = cfront_vector_append(&context->temporary_indices, &nested_index,
                                              (ctool_u32 *)0);
                if (status != CTOOL_OK) {
                    return cfront_storage_failure(context, status);
                }
                index--;
            }
        }
    }
    return CTOOL_OK;
}

ctool_status_t cfront_validate_completed_record(cfront_context_t *context,
                                                       ctool_c_record_kind_t record_kind,
                                                       ctool_u32 first_member,
                                                       ctool_u32 member_count,
                                                       const ctool_c_pp_token_t *diagnostic_token) {
    ctool_u32 visible_mark = cfront_vector_mark(&context->visible_names);
    ctool_u32 index;
    ctool_status_t status;
    if (member_count == 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                   diagnostic_token,
                                   "record definition requires at least one member");
    }
    status = cfront_collect_visible_names(context, first_member, member_count, visible_mark,
                                          diagnostic_token);
    if (status == CTOOL_OK) {
        for (index = 0u; index < member_count; index++) {
            ctool_c_record_member_t member;
            ctool_u32 base;
            ctool_u32 qualifiers;
            ctool_c_type_node_t member_node;
            status = cfront_vector_get(&context->members, first_member + index, &member);
            if (status == CTOOL_OK) {
                status =
                    cfront_underlying_type(context, member.type, &base, &qualifiers, &member_node);
            }
            (void)base;
            (void)qualifiers;
            if (status != CTOOL_OK) {
                status =
                    cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                        diagnostic_token, "record member type is unavailable");
                break;
            }
            if (member_node.kind == CTOOL_C_TYPE_ARRAY &&
                member_node.array_bound_kind == CTOOL_C_ARRAY_UNSPECIFIED) {
                if (record_kind != CTOOL_C_RECORD_STRUCT || index + 1u != member_count) {
                    status = cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME, diagnostic_token,
                        "flexible array must be the final structure member");
                    break;
                }
                if (context->visible_names.count - visible_mark <= 1u) {
                    status = cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR, diagnostic_token,
                        "flexible-array structure needs more than one named member");
                    break;
                }
            } else if (record_kind == CTOOL_C_RECORD_STRUCT &&
                       context->request->gnu_extensions == CTOOL_FALSE) {
                ctool_bool contains_flexible_array = CTOOL_FALSE;
                status = cfront_type_contains_flexible_array(context, member.type,
                                                             &contains_flexible_array);
                if (status != CTOOL_OK) {
                    status = cfront_storage_failure(context, status);
                    break;
                }
                if (contains_flexible_array == CTOOL_TRUE) {
                    status = cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME, diagnostic_token,
                        "structure member cannot embed a flexible-array record");
                    break;
                }
            }
        }
    }
    {
        ctool_status_t rewind_status = cfront_vector_rewind(&context->visible_names, visible_mark);
        if (status == CTOOL_OK && rewind_status != CTOOL_OK) {
            status = cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                         diagnostic_token, "record visible-name rewind failed");
        }
    }
    return status;
}

ctool_status_t cfront_resolve_member_path(cfront_context_t *context, ctool_u32 record_type,
                                                 ctool_string_t name,
                                                 const ctool_c_pp_token_t *member_token,
                                                 cfront_vector_t *path) {
    cfront_vector_t work;
    cfront_vector_t visited;
    cfront_vector_t chain;
    ctool_c_type_node_t record;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 index;
    ctool_bool found = CTOOL_FALSE;
    ctool_status_t status;
    cfront_zero(&work, (ctool_u32)sizeof(work));
    cfront_zero(&visited, (ctool_u32)sizeof(visited));
    cfront_zero(&chain, (ctool_u32)sizeof(chain));
    status = cfront_underlying_type(context, record_type, &base, &qualifiers, &record);
    (void)base;
    (void)qualifiers;
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   member_token, "member access type is unavailable");
    }
    if (record.kind != CTOOL_C_TYPE_RECORD || record.record_complete == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   member_token,
                                   "member access requires a complete record or union");
    }
    status = cfront_vector_open(context, &work, (ctool_u32)sizeof(ctool_u32));
    if (status == CTOOL_OK) {
        status =
            cfront_vector_open(context, &visited, (ctool_u32)sizeof(cfront_member_search_item_t));
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_open(context, &chain, (ctool_u32)sizeof(ctool_u32));
    }
    index = record.member_count;
    while (status == CTOOL_OK && index != 0u) {
        cfront_member_search_item_t item;
        ctool_u32 item_index;
        item.member = record.first_member + (index - 1u);
        item.parent = CFRONT_NONE;
        status = cfront_vector_append(&visited, &item, &item_index);
        if (status == CTOOL_OK) {
            status = cfront_vector_append(&work, &item_index, (ctool_u32 *)0);
        }
        index--;
    }
    while (status == CTOOL_OK && work.count != 0u && found == CTOOL_FALSE) {
        cfront_member_search_item_t item;
        ctool_c_record_member_t member;
        ctool_u32 item_index;
        status = cfront_vector_get(&work, work.count - 1u, &item_index);
        if (status == CTOOL_OK) {
            status = cfront_vector_rewind(&work, work.count - 1u);
        }
        if (status == CTOOL_OK) {
            status = cfront_vector_get(&visited, item_index, &item);
        }
        if (status == CTOOL_OK) {
            status = cfront_vector_get(&context->members, item.member, &member);
        }
        if (status != CTOOL_OK) {
            break;
        }
        if (member.name.size != 0u && cfront_string_equal(member.name, name) == CTOOL_TRUE) {
            ctool_u32 cursor = item_index;
            while (status == CTOOL_OK && cursor != CFRONT_NONE) {
                status = cfront_vector_get(&visited, cursor, &item);
                if (status == CTOOL_OK) {
                    status = cfront_vector_append(&chain, &item.member, (ctool_u32 *)0);
                    cursor = item.parent;
                }
            }
            index = chain.count;
            while (status == CTOOL_OK && index != 0u) {
                ctool_u32 member_index;
                status = cfront_vector_get(&chain, index - 1u, &member_index);
                if (status == CTOOL_OK) {
                    status = cfront_vector_append(path, &member_index, (ctool_u32 *)0);
                }
                index--;
            }
            if (status == CTOOL_OK) {
                found = CTOOL_TRUE;
            }
        } else if (member.name.size == 0u && member.anonymous == CTOOL_TRUE) {
            ctool_c_type_node_t nested;
            status = cfront_underlying_type(context, member.type, &base, &qualifiers, &nested);
            (void)base;
            (void)qualifiers;
            if (status != CTOOL_OK || nested.kind != CTOOL_C_TYPE_RECORD ||
                nested.record_complete == CTOOL_FALSE) {
                status = CTOOL_ERR_INTERNAL;
                break;
            }
            index = nested.member_count;
            while (status == CTOOL_OK && index != 0u) {
                cfront_member_search_item_t child;
                ctool_u32 child_index;
                child.member = nested.first_member + (index - 1u);
                child.parent = item_index;
                status = cfront_vector_append(&visited, &child, &child_index);
                if (status == CTOOL_OK) {
                    status = cfront_vector_append(&work, &child_index, (ctool_u32 *)0);
                }
                index--;
            }
        }
    }
    cfront_vector_close(&chain);
    cfront_vector_close(&visited);
    cfront_vector_close(&work);
    if (status != CTOOL_OK) {
        if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
            status == CTOOL_ERR_NO_MEMORY) {
            return cfront_storage_failure(context, status);
        }
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   member_token, "record member traversal is invalid");
    }
    if (found == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_EXPRESSION,
                                   member_token, "record or union has no member with this name");
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_append_pending_member(cfront_context_t *context, ctool_u32 *head,
                                                   ctool_u32 *count,
                                                   const ctool_c_record_member_t *member,
                                                   const ctool_c_pp_token_t *diagnostic_token) {
    cfront_pending_member_t pending;
    ctool_status_t status;
    if (cfront_pending_member_name_exists(context, *head, member->name) == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_REDEFINITION,
                                   diagnostic_token, "record member name is already declared");
    }
    pending.member = *member;
    pending.previous = *head;
    status = cfront_vector_append(&context->pending_members, &pending, head);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (*count == CFRONT_U32_MAX) {
        return cfront_storage_failure(context, CTOOL_ERR_OVERFLOW);
    }
    (*count)++;
    return CTOOL_OK;
}

ctool_status_t cfront_parse_member_declaration(cfront_context_t *context,
                                                      ctool_u32 *member_head,
                                                      ctool_u32 *member_count) {
    const ctool_c_pp_token_t *declaration_token = cfront_peek(context);
    cfront_specifiers_t specifiers;
    ctool_status_t status;
    if (cfront_peek_is(context, "_Static_assert") == CTOOL_TRUE) {
        return cfront_parse_static_assert(context);
    }
    status = cfront_parse_specifiers(context, &specifiers);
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
        context, &specifiers, CTOOL_FALSE, "function specifier cannot apply to a record member");
    if (status != CTOOL_OK) {
        return status;
    }
    if (specifiers.storage != CFRONT_STORAGE_NONE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                   declaration_token, "record member cannot have a storage class");
    }
    if (cfront_peek_is(context, ";") == CTOOL_TRUE) {
        if (cfront_attributes_any(&specifiers.attributes) == CTOOL_TRUE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                cfront_first_attribute_token(&specifiers.attributes),
                "declaration attributes require a declarator or type placement");
        }
        if (specifiers.anonymous_record_definition == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                       declaration_token,
                                       "member declaration without a declarator is not anonymous");
        }
        {
            ctool_c_record_member_t member;
            cfront_zero(&member, (ctool_u32)sizeof(member));
            member.type = specifiers.type;
            member.location = specifiers.location;
            member.physical_location = specifiers.physical_location;
            member.pack_alignment = specifiers.pack_alignment;
            member.anonymous = CTOOL_TRUE;
            status = cfront_append_pending_member(context, member_head, member_count, &member,
                                                  declaration_token);
        }
        (void)cfront_advance(context);
        return status;
    }
    for (;;) {
        ctool_u32 root = CFRONT_NONE;
        ctool_u32 type = CFRONT_NONE;
        ctool_string_t name = ctool_string("");
        ctool_c_pp_location_t location;
        ctool_c_pp_location_t physical_location;
        ctool_c_record_member_t member;
        cfront_attributes_t declarator_attributes;
        const ctool_c_pp_token_t *declarator_token = cfront_peek(context);
        declarator_attributes = specifiers.attributes;
        status = cfront_parse_declarator(context, CTOOL_TRUE, &root);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_parse_attributes(context, &declarator_attributes);
        if (status != CTOOL_OK) {
            return status;
        }
        if (declarator_attributes.noreturn == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       declarator_attributes.noreturn_token,
                                       "noreturn attribute cannot apply to a record member");
        }
        if (declarator_attributes.returns_twice == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       declarator_attributes.returns_twice_token,
                                       "returns_twice attribute cannot apply to a record member");
        }
        if (declarator_attributes.weak == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       declarator_attributes.weak_token,
                                       "weak attribute cannot apply to a record member");
        }
        if (declarator_attributes.has_section == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       declarator_attributes.section_token,
                                       "section attribute cannot apply to a record member");
        }
        if (declarator_attributes.unused == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       declarator_attributes.unused_token,
                                       "unused attribute cannot apply to a record member");
        }
        if (declarator_attributes.used == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       declarator_attributes.used_token,
                                       "used attribute cannot apply to a record member");
        }
        if (declarator_attributes.noinline == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       declarator_attributes.noinline_token,
                                       "noinline attribute cannot apply to a record member");
        }
        if (declarator_attributes.naked == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       declarator_attributes.naked_token,
                                       "naked attribute cannot apply to a record member");
        }
        if (declarator_attributes.target_general_regs_only == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       declarator_attributes.target_token,
                                       "target attribute cannot apply to a record member");
        }
        status = cfront_build_declarator(context, root, specifiers.type, &type, &name, &location,
                                         &physical_location);
        if (status != CTOOL_OK) {
            return status;
        }
        {
            ctool_u32 base;
            ctool_u32 qualifiers;
            ctool_c_type_node_t member_node;
            ctool_bool complete = CTOOL_FALSE;
            status = cfront_underlying_type(context, type, &base, &qualifiers, &member_node);
            (void)base;
            (void)qualifiers;
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           declarator_token, "record member type is unavailable");
            }
            if (member_node.kind == CTOOL_C_TYPE_ARRAY &&
                member_node.array_bound_kind == CTOOL_C_ARRAY_UNSPECIFIED) {
                status = cfront_type_is_complete_object_now(context, member_node.referenced_type,
                                                            &complete);
            } else {
                status = cfront_type_is_complete_object_now(context, type, &complete);
            }
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           declarator_token,
                                           "record member completeness is unavailable");
            }
            if (complete == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                           declarator_token,
                                           "record member requires a complete object element type");
            }
        }
        cfront_zero(&member, (ctool_u32)sizeof(member));
        member.name = name;
        member.type = type;
        member.location = location;
        member.physical_location = physical_location;
        member.pack_alignment = specifiers.pack_alignment;
        member.member_packed = declarator_attributes.packed;
        member.explicit_alignment = declarator_attributes.alignment;
        if (cfront_peek_is(context, ":") == CTOOL_TRUE) {
            cfront_integer_t width = {0ull, CFRONT_INTEGER_SIGNED_32};
            (void)cfront_advance(context);
            status = cfront_parse_constant_conditional(context, &width);
            if (status != CTOOL_OK) {
                return status;
            }
            if (cfront_integer_negative(&width) == CTOOL_TRUE || width.bits > CFRONT_U32_MAX) {
                return cfront_emit_failure(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW,
                                           declarator_token,
                                           "bit-field width is outside the 32-bit semantic range");
            }
            member.is_bit_field = CTOOL_TRUE;
            member.bit_width = (ctool_u32)width.bits;
        } else if (name.size == 0u) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR,
                                       declarator_token,
                                       "ordinary record member requires an identifier");
        }
        status = cfront_append_pending_member(context, member_head, member_count, &member,
                                              declarator_token);
        if (status != CTOOL_OK) {
            return status;
        }
        if (cfront_peek_is(context, ",") == CTOOL_TRUE) {
            (void)cfront_advance(context);
            continue;
        }
        status = cfront_expected(context, ";");
        return status;
    }
}
