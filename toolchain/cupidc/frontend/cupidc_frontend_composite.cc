/**
 * @file cupidc_frontend_composite.cc
 * @brief Construct composite types in CupidC declarations.
 *
 * Resolves compatible declarations to one type and retains the
 * qualifiers, array shape, and function parameter types.
 */

#include "cupidc_frontend_internal.h"

static ctool_status_t cfront_type_ref_can_represent_composite(cfront_context_t *context,
                                                              const cfront_type_pair_t *pair,
                                                              ctool_bool reverse,
                                                              ctool_bool *can_represent_out) {
    cfront_type_ref_t left = reverse == CTOOL_TRUE ? pair->right : pair->left;
    cfront_type_ref_t right = reverse == CTOOL_TRUE ? pair->left : pair->right;
    return cfront_compare_type_refs(context, left, right, pair->parameter,
                                    CFRONT_TYPE_CAN_REPRESENT_COMPOSITE, can_represent_out);
}

static cfront_type_pair_t cfront_child_pair(ctool_u32 left, ctool_u32 right,
                                            ctool_u32 left_qualifiers, ctool_u32 right_qualifiers,
                                            ctool_bool parameter) {
    cfront_type_pair_t pair;
    pair.left.type = left;
    pair.left.qualifiers = left_qualifiers;
    pair.right.type = right;
    pair.right.qualifiers = right_qualifiers;
    pair.parameter = parameter;
    return pair;
}

ctool_status_t cfront_materialize_view_without_qualifiers(cfront_context_t *context,
                                                                 const cfront_type_view_t *view,
                                                                 ctool_u32 removed_qualifiers,
                                                                 ctool_u32 *type_out) {
    ctool_c_type_node_t node = view->node;
    ctool_u32 qualifiers = view->qualifiers & ~removed_qualifiers;
    ctool_u32 node_qualifiers = node.qualifiers & qualifiers;
    ctool_u32 type = view->type;
    ctool_status_t status = CTOOL_OK;
    if (node_qualifiers != node.qualifiers) {
        if (node.kind == CTOOL_C_TYPE_RECORD || node.kind == CTOOL_C_TYPE_ENUM) {
            return CTOOL_ERR_INTERNAL;
        }
        node.qualifiers = node_qualifiers;
        status = cfront_type_append(context, &node, &type);
    }
    if (status == CTOOL_OK && qualifiers != node_qualifiers) {
        ctool_c_type_node_t qualified;
        cfront_node_init(&qualified, CTOOL_C_TYPE_QUALIFIED, (const ctool_c_pp_token_t *)0);
        qualified.location = view->node.location;
        qualified.physical_location = view->node.physical_location;
        qualified.referenced_type = type;
        qualified.qualifiers = qualifiers & ~node_qualifiers;
        status = cfront_type_append(context, &qualified, &type);
    }
    if (status == CTOOL_OK) {
        *type_out = type;
    }
    return status;
}

static ctool_status_t cfront_prepare_aligned_composite(cfront_context_t *context,
                                                       const cfront_type_pair_t *pair,
                                                       const cfront_type_view_t *left_view,
                                                       const cfront_type_view_t *right_view,
                                                       cfront_type_pair_t *child_out,
                                                       ctool_u32 *qualifiers_out) {
    cfront_type_ref_t reference;
    cfront_type_view_t left_child_view;
    cfront_type_view_t right_child_view;
    ctool_u32 left_child_type;
    ctool_u32 right_child_type;
    ctool_u32 qualifiers;
    ctool_status_t status;
    ctool_bool left_aligned =
        left_view->node.kind == CTOOL_C_TYPE_ALIGNED ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_bool right_aligned =
        right_view->node.kind == CTOOL_C_TYPE_ALIGNED ? CTOOL_TRUE : CTOOL_FALSE;
    if (left_aligned == CTOOL_FALSE && right_aligned == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    qualifiers =
        left_aligned == CTOOL_TRUE && right_aligned == CTOOL_TRUE
            ? left_view->qualifiers | right_view->qualifiers
            : (left_aligned == CTOOL_TRUE ? left_view->qualifiers : right_view->qualifiers);
    if (left_aligned == CTOOL_TRUE) {
        reference.type = left_view->node.referenced_type;
        reference.qualifiers = 0u;
        status = cfront_type_view(context, reference, pair->parameter, &left_child_view);
    } else {
        left_child_view = *left_view;
        status = CTOOL_OK;
    }
    if (status == CTOOL_OK && right_aligned == CTOOL_TRUE) {
        reference.type = right_view->node.referenced_type;
        reference.qualifiers = 0u;
        status = cfront_type_view(context, reference, pair->parameter, &right_child_view);
    } else if (status == CTOOL_OK) {
        right_child_view = *right_view;
    }
    if (status == CTOOL_OK) {
        status = cfront_materialize_view_without_qualifiers(context, &left_child_view, qualifiers,
                                                            &left_child_type);
    }
    if (status == CTOOL_OK) {
        status = cfront_materialize_view_without_qualifiers(context, &right_child_view, qualifiers,
                                                            &right_child_type);
    }
    if (status == CTOOL_OK) {
        *child_out = cfront_child_pair(left_child_type, right_child_type, 0u, 0u, pair->parameter);
        *qualifiers_out = qualifiers;
    }
    return status;
}

static ctool_status_t cfront_append_composite_result(cfront_vector_t *results,
                                                     const cfront_type_pair_t *pair,
                                                     ctool_u32 type) {
    cfront_composite_result_t result;
    result.pair = *pair;
    result.type = type;
    return cfront_vector_append(results, &result, (ctool_u32 *)0);
}

static ctool_status_t cfront_push_composite_children(cfront_context_t *context,
                                                     cfront_vector_t *frames,
                                                     const cfront_composite_frame_t *frame,
                                                     const cfront_type_view_t *left_view,
                                                     const cfront_type_view_t *right_view) {
    cfront_composite_frame_t child;
    ctool_status_t status = CTOOL_OK;
    cfront_zero(&child, (ctool_u32)sizeof(child));
    if (frame->aligned_composite == CTOOL_TRUE) {
        child.pair = frame->aligned_child;
        return cfront_vector_append(frames, &child, (ctool_u32 *)0);
    }
    switch (left_view->node.kind) {
        case CTOOL_C_TYPE_POINTER:
        case CTOOL_C_TYPE_ALIGNED:
        case CTOOL_C_TYPE_VECTOR:
            child.pair = cfront_child_pair(left_view->node.referenced_type,
                                           right_view->node.referenced_type, 0u, 0u, CTOOL_FALSE);
            return cfront_vector_append(frames, &child, (ctool_u32 *)0);
        case CTOOL_C_TYPE_ARRAY:
            child.pair =
                cfront_child_pair(left_view->node.referenced_type, right_view->node.referenced_type,
                                  left_view->qualifiers, right_view->qualifiers, CTOOL_FALSE);
            return cfront_vector_append(frames, &child, (ctool_u32 *)0);
        case CTOOL_C_TYPE_FUNCTION: {
            ctool_u32 index;
            if (left_view->node.has_prototype == CTOOL_TRUE &&
                right_view->node.has_prototype == CTOOL_TRUE) {
                for (index = 0u; index < left_view->node.parameter_count; index++) {
                    ctool_u32 left_parameter = 0u;
                    ctool_u32 right_parameter = 0u;
                    status =
                        cfront_vector_get(&context->parameter_types,
                                          left_view->node.first_parameter + index, &left_parameter);
                    if (status == CTOOL_OK) {
                        status = cfront_vector_get(&context->parameter_types,
                                                   right_view->node.first_parameter + index,
                                                   &right_parameter);
                    }
                    if (status != CTOOL_OK) {
                        return status;
                    }
                    child.pair =
                        cfront_child_pair(left_parameter, right_parameter, 0u, 0u, CTOOL_TRUE);
                    status = cfront_vector_append(frames, &child, (ctool_u32 *)0);
                    if (status != CTOOL_OK) {
                        return status;
                    }
                }
            }
            child.pair = cfront_child_pair(left_view->node.referenced_type,
                                           right_view->node.referenced_type, 0u, 0u, CTOOL_FALSE);
            return cfront_vector_append(frames, &child, (ctool_u32 *)0);
        }
        default:
            (void)frame;
            return CTOOL_ERR_INTERNAL;
    }
}

static ctool_status_t cfront_build_composite_node(cfront_context_t *context,
                                                  const cfront_composite_frame_t *frame,
                                                  const cfront_type_view_t *left_view,
                                                  const cfront_type_view_t *right_view,
                                                  const cfront_vector_t *results,
                                                  ctool_u32 *type_out) {
    ctool_c_type_node_t node = left_view->node;
    cfront_type_pair_t child;
    ctool_u32 child_type;
    ctool_status_t status;
    const cfront_type_view_t *aligned_view;
    if (frame->aligned_composite == CTOOL_TRUE) {
        if (left_view->node.kind == CTOOL_C_TYPE_ALIGNED &&
            right_view->node.kind == CTOOL_C_TYPE_ALIGNED) {
            aligned_view = left_view->node.explicit_alignment >= right_view->node.explicit_alignment
                               ? left_view
                               : right_view;
        } else if (left_view->node.kind == CTOOL_C_TYPE_ALIGNED) {
            aligned_view = left_view;
        } else if (right_view->node.kind == CTOOL_C_TYPE_ALIGNED) {
            aligned_view = right_view;
        } else {
            return CTOOL_ERR_INTERNAL;
        }
        child = frame->aligned_child;
        if (cfront_find_composite_result(results, &child, &child_type) == CTOOL_FALSE) {
            return CTOOL_ERR_INTERNAL;
        }
        node = aligned_view->node;
        node.referenced_type = child_type;
        node.qualifiers = frame->aligned_qualifiers;
        return cfront_type_append(context, &node, type_out);
    }
    node.location = left_view->node.location;
    node.physical_location = left_view->node.physical_location;
    switch (left_view->node.kind) {
        case CTOOL_C_TYPE_POINTER:
        case CTOOL_C_TYPE_VECTOR:
            child = cfront_child_pair(left_view->node.referenced_type,
                                      right_view->node.referenced_type, 0u, 0u, CTOOL_FALSE);
            if (cfront_find_composite_result(results, &child, &child_type) == CTOOL_FALSE) {
                return CTOOL_ERR_INTERNAL;
            }
            node.referenced_type = child_type;
            node.qualifiers = left_view->qualifiers;
            return cfront_type_append(context, &node, type_out);
        case CTOOL_C_TYPE_ALIGNED:
            child = cfront_child_pair(left_view->node.referenced_type,
                                      right_view->node.referenced_type, 0u, 0u, CTOOL_FALSE);
            if (cfront_find_composite_result(results, &child, &child_type) == CTOOL_FALSE) {
                return CTOOL_ERR_INTERNAL;
            }
            aligned_view = left_view->node.explicit_alignment >= right_view->node.explicit_alignment
                               ? left_view
                               : right_view;
            node = aligned_view->node;
            node.referenced_type = child_type;
            node.qualifiers = aligned_view->qualifiers;
            return cfront_type_append(context, &node, type_out);
        case CTOOL_C_TYPE_ARRAY:
            child =
                cfront_child_pair(left_view->node.referenced_type, right_view->node.referenced_type,
                                  left_view->qualifiers, right_view->qualifiers, CTOOL_FALSE);
            if (cfront_find_composite_result(results, &child, &child_type) == CTOOL_FALSE) {
                return CTOOL_ERR_INTERNAL;
            }
            node.referenced_type = child_type;
            node.qualifiers = 0u;
            if (right_view->node.array_bound_kind == CTOOL_C_ARRAY_FIXED) {
                node.array_bound_kind = CTOOL_C_ARRAY_FIXED;
                node.element_count = right_view->node.element_count;
            }
            return cfront_type_append(context, &node, type_out);
        case CTOOL_C_TYPE_FUNCTION: {
            const cfront_type_view_t *prototype_view = left_view;
            ctool_u32 index;
            child = cfront_child_pair(left_view->node.referenced_type,
                                      right_view->node.referenced_type, 0u, 0u, CTOOL_FALSE);
            if (cfront_find_composite_result(results, &child, &child_type) == CTOOL_FALSE) {
                return CTOOL_ERR_INTERNAL;
            }
            if (left_view->node.has_prototype == CTOOL_FALSE &&
                right_view->node.has_prototype == CTOOL_TRUE) {
                prototype_view = right_view;
            }
            node = prototype_view->node;
            node.location = left_view->node.location;
            node.physical_location = left_view->node.physical_location;
            node.referenced_type = child_type;
            node.qualifiers = 0u;
            if (left_view->node.has_prototype == CTOOL_TRUE &&
                right_view->node.has_prototype == CTOOL_TRUE) {
                node.first_parameter = context->parameter_types.count;
                for (index = 0u; index < left_view->node.parameter_count; index++) {
                    ctool_u32 left_parameter = 0u;
                    ctool_u32 right_parameter = 0u;
                    ctool_c_parameter_t parameter;
                    status =
                        cfront_vector_get(&context->parameter_types,
                                          left_view->node.first_parameter + index, &left_parameter);
                    if (status == CTOOL_OK) {
                        status = cfront_vector_get(&context->parameter_types,
                                                   right_view->node.first_parameter + index,
                                                   &right_parameter);
                    }
                    child = cfront_child_pair(left_parameter, right_parameter, 0u, 0u, CTOOL_TRUE);
                    if (status == CTOOL_OK &&
                        cfront_find_composite_result(results, &child, &child_type) == CTOOL_FALSE) {
                        status = CTOOL_ERR_INTERNAL;
                    }
                    if (status == CTOOL_OK) {
                        status =
                            cfront_vector_get(&context->parameters,
                                              left_view->node.first_parameter + index, &parameter);
                    }
                    if (status == CTOOL_OK) {
                        status = cfront_vector_append(&context->parameter_types, &child_type,
                                                      (ctool_u32 *)0);
                    }
                    if (status == CTOOL_OK) {
                        status =
                            cfront_vector_append(&context->parameters, &parameter, (ctool_u32 *)0);
                    }
                    if (status != CTOOL_OK) {
                        return status;
                    }
                }
            }
            return cfront_type_append(context, &node, type_out);
        }
        default:
            (void)frame;
            return CTOOL_ERR_INTERNAL;
    }
}

ctool_status_t cfront_composite_type(cfront_context_t *context, ctool_u32 left,
                                            ctool_u32 right, ctool_u32 *composite_out) {
    cfront_vector_t frames;
    cfront_vector_t results;
    cfront_composite_frame_t initial;
    ctool_status_t status;
    cfront_zero(&frames, (ctool_u32)sizeof(frames));
    cfront_zero(&results, (ctool_u32)sizeof(results));
    cfront_zero(&initial, (ctool_u32)sizeof(initial));
    initial.pair = cfront_child_pair(left, right, 0u, 0u, CTOOL_FALSE);
    status = cfront_vector_open(context, &frames, (ctool_u32)sizeof(cfront_composite_frame_t));
    if (status == CTOOL_OK) {
        status =
            cfront_vector_open(context, &results, (ctool_u32)sizeof(cfront_composite_result_t));
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_append(&frames, &initial, (ctool_u32 *)0);
    }
    while (status == CTOOL_OK && frames.count != 0u) {
        cfront_composite_frame_t frame;
        cfront_type_view_t left_view;
        cfront_type_view_t right_view;
        ctool_u32 result_type;
        ctool_bool can_represent = CTOOL_FALSE;
        status = cfront_vector_get(&frames, frames.count - 1u, &frame);
        if (status == CTOOL_OK) {
            status = cfront_vector_rewind(&frames, frames.count - 1u);
        }
        if (status != CTOOL_OK ||
            cfront_find_composite_result(&results, &frame.pair, &result_type) == CTOOL_TRUE) {
            continue;
        }
        if (frame.expanded == CTOOL_FALSE) {
            status = cfront_type_ref_can_represent_composite(context, &frame.pair, CTOOL_FALSE,
                                                             &can_represent);
            if (status == CTOOL_OK && can_represent == CTOOL_TRUE) {
                status = cfront_materialize_type_ref(context, frame.pair.left, frame.pair.parameter,
                                                     &result_type);
            } else if (status == CTOOL_OK) {
                status = cfront_type_ref_can_represent_composite(context, &frame.pair, CTOOL_TRUE,
                                                                 &can_represent);
                if (status == CTOOL_OK && can_represent == CTOOL_TRUE) {
                    status = cfront_materialize_type_ref(context, frame.pair.right,
                                                         frame.pair.parameter, &result_type);
                }
            }
            if (status != CTOOL_OK) {
                break;
            }
            if (can_represent == CTOOL_TRUE) {
                status = cfront_append_composite_result(&results, &frame.pair, result_type);
                continue;
            }
            status = cfront_type_view(context, frame.pair.left, frame.pair.parameter, &left_view);
            if (status == CTOOL_OK) {
                status =
                    cfront_type_view(context, frame.pair.right, frame.pair.parameter, &right_view);
            }
            if (status != CTOOL_OK || (left_view.node.kind != right_view.node.kind &&
                                       left_view.node.kind != CTOOL_C_TYPE_ALIGNED &&
                                       right_view.node.kind != CTOOL_C_TYPE_ALIGNED)) {
                status = status == CTOOL_OK ? CTOOL_ERR_INTERNAL : status;
                break;
            }
            if (left_view.node.kind == CTOOL_C_TYPE_ALIGNED ||
                right_view.node.kind == CTOOL_C_TYPE_ALIGNED) {
                status = cfront_prepare_aligned_composite(context, &frame.pair, &left_view,
                                                          &right_view, &frame.aligned_child,
                                                          &frame.aligned_qualifiers);
                if (status != CTOOL_OK) {
                    break;
                }
                frame.aligned_composite = CTOOL_TRUE;
            }
            frame.expanded = CTOOL_TRUE;
            status = cfront_vector_append(&frames, &frame, (ctool_u32 *)0);
            if (status == CTOOL_OK) {
                status = cfront_push_composite_children(context, &frames, &frame, &left_view,
                                                        &right_view);
            }
            continue;
        }
        status = cfront_type_view(context, frame.pair.left, frame.pair.parameter, &left_view);
        if (status == CTOOL_OK) {
            status = cfront_type_view(context, frame.pair.right, frame.pair.parameter, &right_view);
        }
        if (status == CTOOL_OK) {
            status = cfront_build_composite_node(context, &frame, &left_view, &right_view, &results,
                                                 &result_type);
        }
        if (status == CTOOL_OK) {
            status = cfront_append_composite_result(&results, &frame.pair, result_type);
        }
    }
    if (status == CTOOL_OK &&
        cfront_find_composite_result(&results, &initial.pair, composite_out) == CTOOL_FALSE) {
        status = CTOOL_ERR_INTERNAL;
    }
    cfront_vector_close(&results);
    cfront_vector_close(&frames);
    return status;
}

ctool_status_t cfront_type_attribute_alignment(const cfront_context_t *context,
                                                      ctool_u32 type, ctool_u32 *alignment_out) {
    ctool_u32 traversed = 0u;
    for (;;) {
        ctool_c_type_node_t node;
        ctool_status_t status = cfront_type_get(context, type, &node);
        if (status != CTOOL_OK) {
            return status;
        }
        if (node.kind == CTOOL_C_TYPE_ALIGNED) {
            *alignment_out = node.explicit_alignment;
            return CTOOL_OK;
        }
        if (node.kind == CTOOL_C_TYPE_QUALIFIED) {
            type = node.referenced_type;
        } else {
            *alignment_out = 0u;
            return CTOOL_OK;
        }
        traversed++;
        if (traversed > context->types.count) {
            return CTOOL_ERR_INTERNAL;
        }
    }
}
