/**
 * @file cupidc_ir_types.cc
 * @brief Check type compatibility and conversions for CupidC IR.
 *
 * Queries type nodes and layouts and applies the operand, parameter, and
 * pointer compatibility rules shared by the lowering routines.
 */

#include "cupidc_ir_internal.h"

const ctool_c_type_node_t *cir_type_node(const cir_context_t *context, ctool_u32 type) {
    return type < context->unit->graph.type_count ? &context->unit->graph.types[type]
                                                  : (const ctool_c_type_node_t *)0;
}

const ctool_c_type_node_t *cir_unwrapped_type(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cir_type_node(context, type);
    ctool_u32 traversed = 0u;
    while (node != (const ctool_c_type_node_t *)0 &&
           (node->kind == CTOOL_C_TYPE_ALIGNED || node->kind == CTOOL_C_TYPE_QUALIFIED)) {
        if (traversed++ >= context->unit->graph.type_count) {
            return (const ctool_c_type_node_t *)0;
        }
        node = cir_type_node(context, node->referenced_type);
    }
    return node;
}

ctool_bool cir_underlying_type(const cir_context_t *context, ctool_u32 type,
                                      ctool_u32 *base_out, ctool_u32 *qualifiers_out,
                                      const ctool_c_type_node_t **node_out) {
    ctool_u32 qualifiers = 0u;
    ctool_u32 traversed = 0u;
    const ctool_c_type_node_t *node;
    for (;;) {
        node = cir_type_node(context, type);
        if (node == (const ctool_c_type_node_t *)0) {
            return CTOOL_FALSE;
        }
        if (node->kind != CTOOL_C_TYPE_ALIGNED && node->kind != CTOOL_C_TYPE_QUALIFIED) {
            *base_out = type;
            *qualifiers_out = qualifiers;
            *node_out = node;
            return CTOOL_TRUE;
        }
        qualifiers |= node->qualifiers;
        type = node->referenced_type;
        if (traversed++ >= context->unit->graph.type_count) {
            return CTOOL_FALSE;
        }
    }
}

ctool_bool cir_type_has_atomic_qualification(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cir_type_node(context, type);
    ctool_u32 traversed = 0u;
    while (node != (const ctool_c_type_node_t *)0) {
        if ((node->qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u) {
            return CTOOL_TRUE;
        }
        if (node->kind != CTOOL_C_TYPE_ALIGNED && node->kind != CTOOL_C_TYPE_QUALIFIED) {
            break;
        }
        if (traversed++ >= context->unit->graph.type_count) {
            break;
        }
        node = cir_type_node(context, node->referenced_type);
    }
    return CTOOL_FALSE;
}

ctool_bool cir_type_has_volatile_qualification(const cir_context_t *context,
                                                      ctool_u32 type) {
    const ctool_c_type_node_t *node = cir_type_node(context, type);
    ctool_u32 traversed = 0u;
    while (node != (const ctool_c_type_node_t *)0) {
        if ((node->qualifiers & CTOOL_C_QUAL_VOLATILE) != 0u) {
            return CTOOL_TRUE;
        }
        if (node->kind != CTOOL_C_TYPE_ALIGNED && node->kind != CTOOL_C_TYPE_QUALIFIED) {
            break;
        }
        if (traversed++ >= context->unit->graph.type_count) {
            break;
        }
        node = cir_type_node(context, node->referenced_type);
    }
    return CTOOL_FALSE;
}

ctool_bool cir_type_is_void(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cir_unwrapped_type(context, type);
    return node != (const ctool_c_type_node_t *)0 && node->kind == CTOOL_C_TYPE_VOID ? CTOOL_TRUE
                                                                                     : CTOOL_FALSE;
}

ctool_bool cir_kernel_entry_context_is_valid(const cir_context_t *context,
                                                    ctool_u32 statement_index,
                                                    ctool_u32 statement_depth) {
    const ctool_c_binding_t *binding;
    const ctool_c_type_node_t *function;
    const ctool_c_statement_t *body;
    if (context == (const cir_context_t *)0 ||
        context->unit == (const ctool_c_translation_unit_t *)0 ||
        context->function_binding >= context->unit->binding_count ||
        context->function_body_statement >= context->unit->statement_count) {
        return CTOOL_FALSE;
    }
    binding = &context->unit->bindings[context->function_binding];
    function = cir_unwrapped_type(context, context->function_declared_type);
    body = &context->unit->statements[context->function_body_statement];
    return binding->kind == CTOOL_C_BINDING_FUNCTION &&
                   binding->linkage == CTOOL_C_LINKAGE_EXTERNAL &&
                   binding->file_scope_visible == CTOOL_TRUE &&
                   cir_string_equal(binding->name, ctool_string("_start")) == CTOOL_TRUE &&
                   (binding->attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u &&
                   cir_string_equal(binding->section_name, ctool_string(".text.start")) ==
                       CTOOL_TRUE &&
                   function != (const ctool_c_type_node_t *)0 &&
                   function->kind == CTOOL_C_TYPE_FUNCTION &&
                   function->has_prototype == CTOOL_TRUE &&
                   context->function_parameter_count == 0u &&
                   context->function_variadic == CTOOL_FALSE &&
                   cir_type_is_void(context, context->function_result_type) == CTOOL_TRUE &&
                   statement_depth == 0u && body->kind == CTOOL_C_STATEMENT_COMPOUND &&
                   body->child_count != 0u &&
                   body->first_child < context->unit->statement_child_count &&
                   context->unit->statement_children[body->first_child] == statement_index &&
                   context->instruction_count == context->function_first_instruction &&
                   context->stack_depth == 0u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_i32_integer(const cir_context_t *context, ctool_u32 type) {
    if (type >= context->unit->layout.type_count) {
        return CTOOL_FALSE;
    }
    return context->unit->layout.types[type].is_integer == CTOOL_TRUE &&
                   context->unit->layout.types[type].size == 4u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_represented_integer(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_layout_t *layout;
    if (type >= context->unit->layout.type_count) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[type];
    return layout->is_integer == CTOOL_TRUE && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE &&
                   (layout->size == 1u || layout->size == 2u || layout->size == 4u)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_wide_integer(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_layout_t *layout;
    if (type >= context->unit->layout.type_count) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[type];
    return layout->is_integer == CTOOL_TRUE && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size == 8u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_value_integer(const cir_context_t *context, ctool_u32 type) {
    return cir_type_is_represented_integer(context, type) == CTOOL_TRUE ||
                   cir_type_is_wide_integer(context, type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_i32_pointer(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cir_unwrapped_type(context, type);
    return type < context->unit->layout.type_count && node != (const ctool_c_type_node_t *)0 &&
                   node->kind == CTOOL_C_TYPE_POINTER &&
                   node->referenced_type < context->unit->layout.type_count &&
                   (context->unit->layout.types[node->referenced_type].is_object == CTOOL_TRUE ||
                    cir_type_is_void(context, node->referenced_type) == CTOOL_TRUE) &&
                   context->unit->layout.types[type].is_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].is_complete_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].size == 4u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_i32_function_pointer(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cir_unwrapped_type(context, type);
    const ctool_c_type_node_t *referent =
        node != (const ctool_c_type_node_t *)0 && node->kind == CTOOL_C_TYPE_POINTER
            ? cir_unwrapped_type(context, node->referenced_type)
            : (const ctool_c_type_node_t *)0;
    return type < context->unit->layout.type_count && node != (const ctool_c_type_node_t *)0 &&
                   node->kind == CTOOL_C_TYPE_POINTER &&
                   referent != (const ctool_c_type_node_t *)0 &&
                   referent->kind == CTOOL_C_TYPE_FUNCTION &&
                   context->unit->layout.types[type].is_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].is_complete_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].size == 4u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_function_pointer_cast_is_valid(const cir_context_t *context,
                                                     ctool_u32 source_type, ctool_u32 target_type) {
    ctool_bool source_is_function_pointer = cir_type_is_i32_function_pointer(context, source_type);
    ctool_bool target_is_function_pointer = cir_type_is_i32_function_pointer(context, target_type);
    return (source_is_function_pointer == CTOOL_TRUE &&
            (target_is_function_pointer == CTOOL_TRUE ||
             cir_type_is_i32_integer(context, target_type) == CTOOL_TRUE)) ||
                   (target_is_function_pointer == CTOOL_TRUE &&
                    cir_type_is_i32_integer(context, source_type) == CTOOL_TRUE)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_i32_pointer_value(const cir_context_t *context, ctool_u32 type) {
    return cir_type_is_i32_pointer(context, type) == CTOOL_TRUE ||
                   cir_type_is_i32_function_pointer(context, type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_null_pointer_conversion_source_is_valid(const cir_context_t *context,
                                                              ctool_u32 expression,
                                                              ctool_u32 type) {
    const ctool_c_type_node_t *pointer;
    const ctool_c_type_node_t *referent;
    ctool_u32 pointer_base;
    ctool_u32 pointer_qualifiers;
    ctool_u32 referent_base;
    ctool_u32 referent_qualifiers;
    if (cir_type_is_i32_integer(context, type) == CTOOL_TRUE) {
        return CTOOL_TRUE;
    }
    if (cir_type_is_i32_pointer(context, type) == CTOOL_FALSE ||
        cir_underlying_type(context, type, &pointer_base, &pointer_qualifiers, &pointer) ==
            CTOOL_FALSE ||
        pointer->kind != CTOOL_C_TYPE_POINTER ||
        ((pointer_qualifiers | pointer->qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u ||
        cir_underlying_type(context, pointer->referenced_type, &referent_base, &referent_qualifiers,
                            &referent) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)pointer_base;
    (void)referent_base;
    return referent->kind == CTOOL_C_TYPE_VOID &&
                   (referent_qualifiers | referent->qualifiers) == 0u &&
                   expression < context->unit->expression_count &&
                   context->unit->expressions[expression].kind == CTOOL_C_EXPRESSION_CAST &&
                   context->unit->expressions[expression].type == type
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_i32_scalar(const cir_context_t *context, ctool_u32 type) {
    return cir_type_is_i32_integer(context, type) == CTOOL_TRUE ||
                   cir_type_is_i32_pointer_value(context, type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_floating_value(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cir_unwrapped_type(context, type);
    const ctool_c_type_layout_t *layout;
    if (node == (const ctool_c_type_node_t *)0 || type >= context->unit->layout.type_count ||
        (node->kind != CTOOL_C_TYPE_FLOAT && node->kind != CTOOL_C_TYPE_DOUBLE &&
         node->kind != CTOOL_C_TYPE_LONG_DOUBLE)) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[type];
    return layout->is_object == CTOOL_TRUE && layout->is_complete_object == CTOOL_TRUE &&
                   ((node->kind == CTOOL_C_TYPE_FLOAT && layout->size == 4u) ||
                    (node->kind == CTOOL_C_TYPE_DOUBLE && layout->size == 8u) ||
                    (node->kind == CTOOL_C_TYPE_LONG_DOUBLE && layout->size == 12u))
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_type_is_represented_scalar(const cir_context_t *context, ctool_u32 type) {
    return cir_type_is_represented_integer(context, type) == CTOOL_TRUE ||
                   cir_type_is_i32_pointer_value(context, type) == CTOOL_TRUE ||
                   (cir_type_is_floating_value(context, type) == CTOOL_TRUE &&
                    context->unit->layout.types[type].size == 4u)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_value_scalar(const cir_context_t *context, ctool_u32 type) {
    return cir_type_is_represented_scalar(context, type) == CTOOL_TRUE ||
                   cir_type_is_wide_integer(context, type) == CTOOL_TRUE ||
                   cir_type_is_floating_value(context, type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_truth_scalar(const cir_context_t *context, ctool_u32 type) {
    return cir_type_is_value_integer(context, type) == CTOOL_TRUE ||
                   cir_type_is_i32_pointer_value(context, type) == CTOOL_TRUE ||
                   (cir_type_is_floating_value(context, type) == CTOOL_TRUE &&
                    cir_type_has_atomic_qualification(context, type) == CTOOL_FALSE)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_addressable_unspecified_array(const cir_context_t *context,
                                                            ctool_u32 type) {
    const ctool_c_type_node_t *array = cir_unwrapped_type(context, type);
    const ctool_c_type_layout_t *array_layout;
    const ctool_c_type_layout_t *element_layout;
    if (type >= context->unit->layout.type_count || array == (const ctool_c_type_node_t *)0 ||
        array->kind != CTOOL_C_TYPE_ARRAY || array->array_bound_kind != CTOOL_C_ARRAY_UNSPECIFIED ||
        array->referenced_type >= context->unit->layout.type_count ||
        cir_type_has_atomic_qualification(context, type) == CTOOL_TRUE ||
        cir_type_has_atomic_qualification(context, array->referenced_type) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    array_layout = &context->unit->layout.types[type];
    element_layout = &context->unit->layout.types[array->referenced_type];
    return array_layout->is_object == CTOOL_TRUE &&
                   array_layout->is_complete_object == CTOOL_FALSE && array_layout->size == 0u &&
                   element_layout->is_object == CTOOL_TRUE &&
                   element_layout->is_complete_object == CTOOL_TRUE && element_layout->size != 0u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_compatible_scalar_kind(ctool_c_type_kind_t kind) {
    return kind == CTOOL_C_TYPE_VOID || kind == CTOOL_C_TYPE_BOOL || kind == CTOOL_C_TYPE_CHAR ||
                   kind == CTOOL_C_TYPE_SIGNED_CHAR || kind == CTOOL_C_TYPE_UNSIGNED_CHAR ||
                   kind == CTOOL_C_TYPE_SIGNED_SHORT || kind == CTOOL_C_TYPE_UNSIGNED_SHORT ||
                   kind == CTOOL_C_TYPE_SIGNED_INT || kind == CTOOL_C_TYPE_UNSIGNED_INT ||
                   kind == CTOOL_C_TYPE_SIGNED_LONG || kind == CTOOL_C_TYPE_UNSIGNED_LONG ||
                   kind == CTOOL_C_TYPE_SIGNED_LONG_LONG ||
                   kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG || kind == CTOOL_C_TYPE_FLOAT ||
                   kind == CTOOL_C_TYPE_DOUBLE || kind == CTOOL_C_TYPE_LONG_DOUBLE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_type_pair_equal(const cir_type_pair_t *left, const cir_type_pair_t *right) {
    return left->left == right->left && left->right == right->right &&
                   left->left_carried_qualifiers == right->left_carried_qualifiers &&
                   left->right_carried_qualifiers == right->right_carried_qualifiers &&
                   left->parameter_context == right->parameter_context &&
                   left->ignore_qualifiers == right->ignore_qualifiers
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_type_pair_seen(const cir_type_pair_vector_t *seen,
                                     const cir_type_pair_t *pair) {
    ctool_u32 index;
    for (index = 0u; index < seen->count; index++) {
        if (cir_type_pair_equal(&seen->items[index], pair) == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

static ctool_status_t cir_type_pair_append(cir_context_t *context, cir_type_pair_vector_t *vector,
                                           const cir_type_pair_t *pair) {
    if (vector->count == vector->capacity) {
        cir_type_pair_t *replacement;
        ctool_u32 capacity = vector->capacity == 0u ? 16u : vector->capacity;
        ctool_u32 index;
        ctool_status_t status;
        if (vector->capacity != 0u) {
            if (vector->capacity > 0x7fffffffu) {
                return CTOOL_ERR_OVERFLOW;
            }
            capacity = vector->capacity * 2u;
        }
        status = cir_alloc_array(context, capacity, (ctool_u32)sizeof(*replacement),
                                 (void **)&replacement);
        if (status != CTOOL_OK) {
            return status;
        }
        if (replacement == (cir_type_pair_t *)0) {
            return CTOOL_ERR_INTERNAL;
        }
        for (index = 0u; index < vector->count; index++) {
            replacement[index] = vector->items[index];
        }
        vector->items = replacement;
        vector->capacity = capacity;
    }
    vector->items[vector->count++] = *pair;
    return CTOOL_OK;
}

static ctool_status_t cir_compare_types(cir_context_t *context, ctool_u32 left, ctool_u32 right,
                                        ctool_bool ignore_initial_qualifiers,
                                        ctool_bool *compatible_out) {
    cir_type_pair_vector_t work;
    cir_type_pair_vector_t seen;
    cir_type_pair_t initial;
    ctool_arena_mark_t mark = ctool_arena_mark(context->arena);
    ctool_status_t status;
    ctool_status_t rewind_status;
    ctool_bool compatible = CTOOL_TRUE;
    cir_zero(&work, (ctool_u32)sizeof(work));
    cir_zero(&seen, (ctool_u32)sizeof(seen));
    initial.left = left;
    initial.right = right;
    initial.left_carried_qualifiers = 0u;
    initial.right_carried_qualifiers = 0u;
    initial.parameter_context = CTOOL_FALSE;
    initial.ignore_qualifiers = ignore_initial_qualifiers;
    status = cir_type_pair_append(context, &work, &initial);
    while (status == CTOOL_OK && compatible == CTOOL_TRUE && work.count != 0u) {
        cir_type_pair_t pair = work.items[--work.count];
        ctool_u32 traversed = 0u;
        if (cir_type_pair_seen(&seen, &pair) == CTOOL_TRUE) {
            continue;
        }
        status = cir_type_pair_append(context, &seen, &pair);
        while (status == CTOOL_OK && compatible == CTOOL_TRUE) {
            const ctool_c_type_node_t *left_node;
            const ctool_c_type_node_t *right_node;
            ctool_u32 left_base;
            ctool_u32 right_base;
            ctool_u32 left_qualifiers;
            ctool_u32 right_qualifiers;
            if (traversed++ > context->unit->graph.type_count ||
                cir_underlying_type(context, pair.left, &left_base, &left_qualifiers, &left_node) ==
                    CTOOL_FALSE ||
                cir_underlying_type(context, pair.right, &right_base, &right_qualifiers,
                                    &right_node) == CTOOL_FALSE) {
                compatible = CTOOL_FALSE;
                break;
            }
            left_qualifiers |= pair.left_carried_qualifiers | left_node->qualifiers;
            right_qualifiers |= pair.right_carried_qualifiers | right_node->qualifiers;
            pair.left_carried_qualifiers = 0u;
            pair.right_carried_qualifiers = 0u;
            if (pair.ignore_qualifiers == CTOOL_TRUE) {
                left_qualifiers = 0u;
                right_qualifiers = 0u;
                pair.ignore_qualifiers = CTOOL_FALSE;
            } else if (pair.parameter_context == CTOOL_TRUE) {
                left_qualifiers &= CTOOL_C_QUAL_ATOMIC;
                right_qualifiers &= CTOOL_C_QUAL_ATOMIC;
                pair.parameter_context = CTOOL_FALSE;
            }
            if (left_node->kind == CTOOL_C_TYPE_ARRAY && right_node->kind == CTOOL_C_TYPE_ARRAY) {
                if (left_base == right_base && left_qualifiers == right_qualifiers) {
                    break;
                }
                if (left_node->array_bound_kind == CTOOL_C_ARRAY_VARIABLE ||
                    right_node->array_bound_kind == CTOOL_C_ARRAY_VARIABLE ||
                    (left_node->array_bound_kind == CTOOL_C_ARRAY_FIXED &&
                     right_node->array_bound_kind == CTOOL_C_ARRAY_FIXED &&
                     left_node->element_count != right_node->element_count)) {
                    compatible = CTOOL_FALSE;
                    break;
                }
                pair.left = left_node->referenced_type;
                pair.right = right_node->referenced_type;
                pair.left_carried_qualifiers = left_qualifiers;
                pair.right_carried_qualifiers = right_qualifiers;
                continue;
            }
            if (left_qualifiers != right_qualifiers) {
                compatible = CTOOL_FALSE;
                break;
            }
            if (left_base == right_base) {
                break;
            }
            if (left_node->kind != right_node->kind) {
                if (left_node->kind == CTOOL_C_TYPE_ENUM) {
                    pair.left = left_node->referenced_type;
                    pair.right = right_base;
                    continue;
                }
                if (right_node->kind == CTOOL_C_TYPE_ENUM) {
                    pair.left = left_base;
                    pair.right = right_node->referenced_type;
                    continue;
                }
                compatible = CTOOL_FALSE;
                break;
            }
            if (cir_compatible_scalar_kind(left_node->kind) == CTOOL_TRUE) {
                break;
            }
            if (left_node->kind == CTOOL_C_TYPE_POINTER) {
                pair.left = left_node->referenced_type;
                pair.right = right_node->referenced_type;
                continue;
            }
            if (left_node->kind == CTOOL_C_TYPE_VECTOR) {
                if (left_node->element_count != right_node->element_count) {
                    compatible = CTOOL_FALSE;
                    break;
                }
                pair.left = left_node->referenced_type;
                pair.right = right_node->referenced_type;
                continue;
            }
            if (left_node->kind == CTOOL_C_TYPE_FUNCTION) {
                ctool_bool both_prototypes = left_node->has_prototype == CTOOL_TRUE &&
                                                     right_node->has_prototype == CTOOL_TRUE
                                                 ? CTOOL_TRUE
                                                 : CTOOL_FALSE;
                ctool_bool different_prototypes =
                    left_node->has_prototype != right_node->has_prototype ? CTOOL_TRUE
                                                                          : CTOOL_FALSE;
                ctool_u32 index;
                if ((context->unit->graph.parameter_type_count != 0u &&
                     context->unit->graph.parameter_types == (const ctool_u32 *)0) ||
                    left_node->first_parameter > context->unit->graph.parameter_type_count ||
                    left_node->parameter_count >
                        context->unit->graph.parameter_type_count - left_node->first_parameter ||
                    right_node->first_parameter > context->unit->graph.parameter_type_count ||
                    right_node->parameter_count >
                        context->unit->graph.parameter_type_count - right_node->first_parameter) {
                    compatible = CTOOL_FALSE;
                    break;
                }
                if (different_prototypes == CTOOL_TRUE) {
                    const ctool_c_type_node_t *prototype =
                        left_node->has_prototype == CTOOL_TRUE ? left_node : right_node;
                    if (prototype->variadic == CTOOL_TRUE) {
                        compatible = CTOOL_FALSE;
                        break;
                    }
                    for (index = 0u; index < prototype->parameter_count; index++) {
                        const ctool_c_type_node_t *parameter = cir_unwrapped_type(
                            context, context->unit->graph
                                         .parameter_types[prototype->first_parameter + index]);
                        if (parameter == (const ctool_c_type_node_t *)0 ||
                            parameter->kind == CTOOL_C_TYPE_BOOL ||
                            parameter->kind == CTOOL_C_TYPE_CHAR ||
                            parameter->kind == CTOOL_C_TYPE_SIGNED_CHAR ||
                            parameter->kind == CTOOL_C_TYPE_UNSIGNED_CHAR ||
                            parameter->kind == CTOOL_C_TYPE_SIGNED_SHORT ||
                            parameter->kind == CTOOL_C_TYPE_UNSIGNED_SHORT ||
                            parameter->kind == CTOOL_C_TYPE_FLOAT) {
                            compatible = CTOOL_FALSE;
                            break;
                        }
                    }
                } else if (both_prototypes == CTOOL_TRUE) {
                    if (left_node->variadic != right_node->variadic ||
                        left_node->parameter_count != right_node->parameter_count) {
                        compatible = CTOOL_FALSE;
                        break;
                    }
                    for (index = 0u; index < left_node->parameter_count; index++) {
                        cir_type_pair_t child;
                        child.left = context->unit->graph
                                         .parameter_types[left_node->first_parameter + index];
                        child.right = context->unit->graph
                                          .parameter_types[right_node->first_parameter + index];
                        child.left_carried_qualifiers = 0u;
                        child.right_carried_qualifiers = 0u;
                        child.parameter_context = CTOOL_TRUE;
                        child.ignore_qualifiers = CTOOL_FALSE;
                        status = cir_type_pair_append(context, &work, &child);
                        if (status != CTOOL_OK) {
                            break;
                        }
                    }
                }
                if (status == CTOOL_OK && compatible == CTOOL_TRUE) {
                    cir_type_pair_t result;
                    result.left = left_node->referenced_type;
                    result.right = right_node->referenced_type;
                    result.left_carried_qualifiers = 0u;
                    result.right_carried_qualifiers = 0u;
                    result.parameter_context = CTOOL_FALSE;
                    result.ignore_qualifiers = CTOOL_FALSE;
                    status = cir_type_pair_append(context, &work, &result);
                }
                break;
            }
            compatible = CTOOL_FALSE;
            break;
        }
    }
    rewind_status = ctool_arena_rewind(context->arena, mark);
    if (status == CTOOL_OK && rewind_status == CTOOL_OK) {
        *compatible_out = compatible;
    }
    return status != CTOOL_OK ? status : rewind_status;
}

ctool_bool cir_types_compatible(cir_context_t *context, ctool_u32 left, ctool_u32 right) {
    ctool_bool compatible = CTOOL_FALSE;
    if (context->relation_status == CTOOL_OK) {
        context->relation_status =
            cir_compare_types(context, left, right, CTOOL_FALSE, &compatible);
    }
    return context->relation_status == CTOOL_OK ? compatible : CTOOL_FALSE;
}

static ctool_bool cir_types_compatible_ignoring_initial_qualifiers(cir_context_t *context,
                                                                   ctool_u32 left,
                                                                   ctool_u32 right) {
    ctool_bool compatible = CTOOL_FALSE;
    if (context->relation_status == CTOOL_OK) {
        context->relation_status = cir_compare_types(context, left, right, CTOOL_TRUE, &compatible);
    }
    return context->relation_status == CTOOL_OK ? compatible : CTOOL_FALSE;
}

static ctool_bool cir_pointer_values_compatible(cir_context_t *context, ctool_u32 left,
                                                ctool_u32 right) {
    const ctool_c_type_node_t *left_pointer;
    const ctool_c_type_node_t *right_pointer;
    ctool_u32 left_base;
    ctool_u32 right_base;
    ctool_u32 left_qualifiers;
    ctool_u32 right_qualifiers;
    if (cir_underlying_type(context, left, &left_base, &left_qualifiers, &left_pointer) ==
            CTOOL_FALSE ||
        cir_underlying_type(context, right, &right_base, &right_qualifiers, &right_pointer) ==
            CTOOL_FALSE ||
        left_pointer->kind != CTOOL_C_TYPE_POINTER || right_pointer->kind != CTOOL_C_TYPE_POINTER) {
        return CTOOL_FALSE;
    }
    (void)left_base;
    (void)right_base;
    (void)left_qualifiers;
    (void)right_qualifiers;
    return cir_types_compatible(context, left_pointer->referenced_type,
                                right_pointer->referenced_type);
}

ctool_bool cir_array_decay_types_match(cir_context_t *context, ctool_u32 array_type,
                                              ctool_u32 pointer_type) {
    const ctool_c_type_node_t *array;
    const ctool_c_type_node_t *pointer = cir_unwrapped_type(context, pointer_type);
    const ctool_c_type_node_t *element;
    const ctool_c_type_node_t *target;
    ctool_u32 array_base;
    ctool_u32 array_qualifiers;
    ctool_u32 element_base;
    ctool_u32 element_qualifiers;
    ctool_u32 target_base;
    ctool_u32 target_qualifiers;
    if (cir_underlying_type(context, array_type, &array_base, &array_qualifiers, &array) ==
            CTOOL_FALSE ||
        array->kind != CTOOL_C_TYPE_ARRAY || array_type >= context->unit->layout.type_count ||
        (context->unit->layout.types[array_type].is_complete_object == CTOOL_FALSE &&
         cir_type_is_addressable_unspecified_array(context, array_type) == CTOOL_FALSE) ||
        pointer == (const ctool_c_type_node_t *)0 || pointer->kind != CTOOL_C_TYPE_POINTER ||
        cir_type_is_i32_pointer(context, pointer_type) == CTOOL_FALSE ||
        cir_underlying_type(context, array->referenced_type, &element_base, &element_qualifiers,
                            &element) == CTOOL_FALSE ||
        cir_underlying_type(context, pointer->referenced_type, &target_base, &target_qualifiers,
                            &target) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)array_base;
    array_qualifiers |= array->qualifiers;
    element_qualifiers |= element->qualifiers;
    target_qualifiers |= target->qualifiers;
    return target_qualifiers == (element_qualifiers | array_qualifiers) &&
                   cir_types_compatible(context, element_base, target_base) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_type_query_unit_is_valid(const ctool_c_translation_unit_t *unit) {
    return unit != (const ctool_c_translation_unit_t *)0 &&
                   unit->graph.types != (const ctool_c_type_node_t *)0 &&
                   unit->layout.type_count == unit->graph.type_count &&
                   unit->layout.types != (const ctool_c_type_layout_t *)0 &&
                   (unit->graph.parameter_type_count == 0u ||
                    unit->graph.parameter_types != (const ctool_u32 *)0)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t ctool_c_ir_function_types_compatible(ctool_job_t *job,
                                                    const ctool_c_translation_unit_t *unit,
                                                    ctool_u32 left, ctool_u32 right,
                                                    ctool_bool *compatible_out) {
    cir_context_t context;
    const ctool_c_type_node_t *left_function;
    const ctool_c_type_node_t *right_function;
    if (job == (ctool_job_t *)0 || compatible_out == (ctool_bool *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    *compatible_out = CTOOL_FALSE;
    if (cir_type_query_unit_is_valid(unit) == CTOOL_FALSE || left >= unit->graph.type_count ||
        right >= unit->graph.type_count) {
        return CTOOL_OK;
    }
    cir_zero(&context, (ctool_u32)sizeof(context));
    context.job = job;
    context.unit = unit;
    context.arena = ctool_job_arena(job);
    left_function = cir_unwrapped_type(&context, left);
    right_function = cir_unwrapped_type(&context, right);
    if (left_function == (const ctool_c_type_node_t *)0 ||
        right_function == (const ctool_c_type_node_t *)0 ||
        left_function->kind != CTOOL_C_TYPE_FUNCTION ||
        right_function->kind != CTOOL_C_TYPE_FUNCTION) {
        return CTOOL_OK;
    }
    *compatible_out = cir_types_compatible(&context, left, right);
    return context.relation_status;
}

ctool_status_t ctool_c_ir_pointer_value_types_compatible(ctool_job_t *job,
                                                         const ctool_c_translation_unit_t *unit,
                                                         ctool_u32 left, ctool_u32 right,
                                                         ctool_bool *compatible_out) {
    cir_context_t context;
    if (job == (ctool_job_t *)0 || compatible_out == (ctool_bool *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    *compatible_out = CTOOL_FALSE;
    if (cir_type_query_unit_is_valid(unit) == CTOOL_FALSE || left >= unit->graph.type_count ||
        right >= unit->graph.type_count) {
        return CTOOL_OK;
    }
    cir_zero(&context, (ctool_u32)sizeof(context));
    context.job = job;
    context.unit = unit;
    context.arena = ctool_job_arena(job);
    if (cir_type_is_i32_pointer_value(&context, left) == CTOOL_FALSE ||
        cir_type_is_i32_pointer_value(&context, right) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    *compatible_out = cir_pointer_values_compatible(&context, left, right);
    return context.relation_status;
}

ctool_bool cir_pointer_value_types_match(cir_context_t *context, ctool_u32 object_type,
                                                ctool_u32 value_type) {
    return cir_type_is_i32_pointer_value(context, object_type) == CTOOL_TRUE &&
                   cir_type_is_i32_pointer_value(context, value_type) == CTOOL_TRUE &&
                   cir_pointer_values_compatible(context, object_type, value_type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_pointer_comparison_types_match(cir_context_t *context, ctool_u32 left_type,
                                                     ctool_u32 right_type,
                                                     ctool_bool require_object_referents) {
    const ctool_c_type_node_t *left_pointer = cir_unwrapped_type(context, left_type);
    const ctool_c_type_node_t *right_pointer = cir_unwrapped_type(context, right_type);
    const ctool_c_type_node_t *left_referent;
    const ctool_c_type_node_t *right_referent;
    ctool_u32 left_base;
    ctool_u32 right_base;
    ctool_u32 left_qualifiers;
    ctool_u32 right_qualifiers;
    if (cir_type_is_i32_pointer_value(context, left_type) == CTOOL_FALSE ||
        cir_type_is_i32_pointer_value(context, right_type) == CTOOL_FALSE ||
        left_pointer == (const ctool_c_type_node_t *)0 ||
        right_pointer == (const ctool_c_type_node_t *)0 ||
        cir_underlying_type(context, left_pointer->referenced_type, &left_base, &left_qualifiers,
                            &left_referent) == CTOOL_FALSE ||
        cir_underlying_type(context, right_pointer->referenced_type, &right_base, &right_qualifiers,
                            &right_referent) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)left_qualifiers;
    (void)right_qualifiers;
    (void)left_referent;
    (void)right_referent;
    if (require_object_referents == CTOOL_TRUE &&
        (cir_type_is_i32_pointer(context, left_type) == CTOOL_FALSE ||
         cir_type_is_i32_pointer(context, right_type) == CTOOL_FALSE ||
         left_base >= context->unit->layout.type_count ||
         right_base >= context->unit->layout.type_count ||
         context->unit->layout.types[left_base].is_object == CTOOL_FALSE ||
         context->unit->layout.types[right_base].is_object == CTOOL_FALSE)) {
        return CTOOL_FALSE;
    }
    return cir_types_compatible(context, left_base, right_base);
}

ctool_status_t ctool_c_ir_pointer_comparison_types_compatible(
    ctool_job_t *job, const ctool_c_translation_unit_t *unit, ctool_u32 left, ctool_u32 right,
    ctool_bool require_object_referents, ctool_bool *compatible_out) {
    cir_context_t context;
    if (job == (ctool_job_t *)0 || compatible_out == (ctool_bool *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    *compatible_out = CTOOL_FALSE;
    if (cir_type_query_unit_is_valid(unit) == CTOOL_FALSE || left >= unit->graph.type_count ||
        right >= unit->graph.type_count) {
        return CTOOL_OK;
    }
    cir_zero(&context, (ctool_u32)sizeof(context));
    context.job = job;
    context.unit = unit;
    context.arena = ctool_job_arena(job);
    *compatible_out =
        cir_pointer_comparison_types_match(&context, left, right, require_object_referents);
    return context.relation_status;
}

ctool_status_t ctool_c_ir_pointer_arithmetic_types_compatible(
    ctool_job_t *job, const ctool_c_translation_unit_t *unit, ctool_u32 left, ctool_u32 right,
    ctool_bool *compatible_out) {
    cir_context_t context;
    const ctool_c_type_node_t *left_pointer;
    const ctool_c_type_node_t *right_pointer;
    if (job == (ctool_job_t *)0 || compatible_out == (ctool_bool *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    *compatible_out = CTOOL_FALSE;
    if (cir_type_query_unit_is_valid(unit) == CTOOL_FALSE || left >= unit->graph.type_count ||
        right >= unit->graph.type_count) {
        return CTOOL_OK;
    }
    cir_zero(&context, (ctool_u32)sizeof(context));
    context.job = job;
    context.unit = unit;
    context.arena = ctool_job_arena(job);
    left_pointer = cir_unwrapped_type(&context, left);
    right_pointer = cir_unwrapped_type(&context, right);
    if (left_pointer == (const ctool_c_type_node_t *)0 ||
        right_pointer == (const ctool_c_type_node_t *)0 ||
        left_pointer->kind != CTOOL_C_TYPE_POINTER || right_pointer->kind != CTOOL_C_TYPE_POINTER ||
        left_pointer->referenced_type >= unit->layout.type_count ||
        right_pointer->referenced_type >= unit->layout.type_count ||
        unit->layout.types[left_pointer->referenced_type].is_complete_object == CTOOL_FALSE ||
        unit->layout.types[right_pointer->referenced_type].is_complete_object == CTOOL_FALSE ||
        unit->layout.types[left_pointer->referenced_type].size == 0u ||
        unit->layout.types[right_pointer->referenced_type].size == 0u) {
        return CTOOL_OK;
    }
    *compatible_out = cir_pointer_comparison_types_match(&context, left, right, CTOOL_TRUE);
    return context.relation_status;
}

ctool_status_t ctool_c_ir_array_decay_types_compatible(ctool_job_t *job,
                                                       const ctool_c_translation_unit_t *unit,
                                                       ctool_u32 array_type, ctool_u32 pointer_type,
                                                       ctool_bool *compatible_out) {
    cir_context_t context;
    if (job == (ctool_job_t *)0 || compatible_out == (ctool_bool *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    *compatible_out = CTOOL_FALSE;
    if (cir_type_query_unit_is_valid(unit) == CTOOL_FALSE || array_type >= unit->graph.type_count ||
        pointer_type >= unit->graph.type_count) {
        return CTOOL_OK;
    }
    cir_zero(&context, (ctool_u32)sizeof(context));
    context.job = job;
    context.unit = unit;
    context.arena = ctool_job_arena(job);
    *compatible_out = cir_array_decay_types_match(&context, array_type, pointer_type);
    return context.relation_status;
}

ctool_bool cir_pointer_conversion_is_valid(cir_context_t *context, ctool_u32 source_type,
                                                  ctool_u32 target_type,
                                                  ctool_c_conversion_kind_t conversion) {
    const ctool_c_type_node_t *source_pointer = cir_unwrapped_type(context, source_type);
    const ctool_c_type_node_t *target_pointer = cir_unwrapped_type(context, target_type);
    const ctool_c_type_node_t *source_referent;
    const ctool_c_type_node_t *target_referent;
    ctool_u32 source_base;
    ctool_u32 target_base;
    ctool_u32 source_qualifiers;
    ctool_u32 target_qualifiers;
    if (conversion == CTOOL_C_CONVERSION_COMPATIBILITY_POINTER) {
        const ctool_c_type_node_t *source_outer;
        const ctool_c_type_node_t *target_outer;
        ctool_u32 source_outer_base;
        ctool_u32 target_outer_base;
        ctool_u32 source_outer_qualifiers;
        ctool_u32 target_outer_qualifiers;
        ctool_bool source_function;
        ctool_bool target_function;
        ctool_bool source_data;
        ctool_bool target_data;
        if (source_type >= context->unit->layout.type_count ||
            target_type >= context->unit->layout.type_count ||
            cir_underlying_type(context, source_type, &source_outer_base, &source_outer_qualifiers,
                                &source_outer) == CTOOL_FALSE ||
            cir_underlying_type(context, target_type, &target_outer_base, &target_outer_qualifiers,
                                &target_outer) == CTOOL_FALSE ||
            source_outer->kind != CTOOL_C_TYPE_POINTER ||
            target_outer->kind != CTOOL_C_TYPE_POINTER ||
            cir_underlying_type(context, source_outer->referenced_type, &source_base,
                                &source_qualifiers, &source_referent) == CTOOL_FALSE ||
            cir_underlying_type(context, target_outer->referenced_type, &target_base,
                                &target_qualifiers, &target_referent) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
        (void)source_outer_base;
        (void)target_outer_base;
        if ((source_outer_qualifiers | source_outer->qualifiers | target_outer_qualifiers |
             target_outer->qualifiers | source_qualifiers | source_referent->qualifiers |
             target_qualifiers | target_referent->qualifiers) != 0u ||
            context->unit->layout.types[source_type].is_object == CTOOL_FALSE ||
            context->unit->layout.types[source_type].is_complete_object == CTOOL_FALSE ||
            context->unit->layout.types[source_type].size != 4u ||
            context->unit->layout.types[target_type].is_object == CTOOL_FALSE ||
            context->unit->layout.types[target_type].is_complete_object == CTOOL_FALSE ||
            context->unit->layout.types[target_type].size != 4u) {
            return CTOOL_FALSE;
        }
        source_function = source_referent->kind == CTOOL_C_TYPE_FUNCTION ? CTOOL_TRUE : CTOOL_FALSE;
        target_function = target_referent->kind == CTOOL_C_TYPE_FUNCTION ? CTOOL_TRUE : CTOOL_FALSE;
        source_data = source_referent->kind == CTOOL_C_TYPE_VOID ||
                              (source_base < context->unit->layout.type_count &&
                               context->unit->layout.types[source_base].is_object == CTOOL_TRUE)
                          ? CTOOL_TRUE
                          : CTOOL_FALSE;
        target_data = target_referent->kind == CTOOL_C_TYPE_VOID ||
                              (target_base < context->unit->layout.type_count &&
                               context->unit->layout.types[target_base].is_object == CTOOL_TRUE)
                          ? CTOOL_TRUE
                          : CTOOL_FALSE;
        return (source_function == CTOOL_TRUE && target_data == CTOOL_TRUE) ||
                       (source_data == CTOOL_TRUE && target_function == CTOOL_TRUE)
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (source_pointer == (const ctool_c_type_node_t *)0 ||
        target_pointer == (const ctool_c_type_node_t *)0 ||
        source_pointer->kind != CTOOL_C_TYPE_POINTER ||
        target_pointer->kind != CTOOL_C_TYPE_POINTER ||
        cir_underlying_type(context, source_pointer->referenced_type, &source_base,
                            &source_qualifiers, &source_referent) == CTOOL_FALSE ||
        cir_underlying_type(context, target_pointer->referenced_type, &target_base,
                            &target_qualifiers, &target_referent) == CTOOL_FALSE ||
        ((source_qualifiers | source_referent->qualifiers) &
         ~(target_qualifiers | target_referent->qualifiers)) != 0u ||
        (((source_qualifiers | source_referent->qualifiers) ^
          (target_qualifiers | target_referent->qualifiers)) &
         CTOOL_C_QUAL_ATOMIC) != 0u) {
        return CTOOL_FALSE;
    }
    if (conversion == CTOOL_C_CONVERSION_QUALIFICATION) {
        return cir_types_compatible_ignoring_initial_qualifiers(context, source_base, target_base);
    }
    if (conversion != CTOOL_C_CONVERSION_POINTER) {
        return CTOOL_FALSE;
    }
    if (target_referent->kind == CTOOL_C_TYPE_VOID &&
        source_base < context->unit->layout.type_count &&
        context->unit->layout.types[source_base].is_object == CTOOL_TRUE) {
        return CTOOL_TRUE;
    }
    return source_referent->kind == CTOOL_C_TYPE_VOID &&
                   target_base < context->unit->layout.type_count &&
                   context->unit->layout.types[target_base].is_object == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t ctool_c_ir_pointer_conversion_is_valid(ctool_job_t *job,
                                                      const ctool_c_translation_unit_t *unit,
                                                      ctool_u32 source_type, ctool_u32 target_type,
                                                      ctool_c_conversion_kind_t conversion,
                                                      ctool_bool *valid_out) {
    cir_context_t context;
    if (job == (ctool_job_t *)0 || valid_out == (ctool_bool *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    *valid_out = CTOOL_FALSE;
    if (cir_type_query_unit_is_valid(unit) == CTOOL_FALSE ||
        source_type >= unit->graph.type_count || target_type >= unit->graph.type_count) {
        return CTOOL_OK;
    }
    cir_zero(&context, (ctool_u32)sizeof(context));
    context.job = job;
    context.unit = unit;
    context.arena = ctool_job_arena(job);
    *valid_out = cir_pointer_conversion_is_valid(&context, source_type, target_type, conversion);
    return context.relation_status;
}

ctool_bool cir_i32_bits_are_canonical(ctool_u64 bits, ctool_bool is_signed) {
    ctool_u64 low = bits & 0xffffffffu;
    ctool_u64 expected_upper =
        is_signed == CTOOL_TRUE && (low & 0x80000000u) != 0u ? 0xffffffffu : 0u;
    return bits >> 32u == expected_upper ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool cir_type_is_plain_signed_int(const cir_context_t *context, ctool_u32 type) {
    return type < context->unit->graph.type_count &&
                   context->unit->graph.types[type].kind == CTOOL_C_TYPE_SIGNED_INT &&
                   context->unit->graph.types[type].qualifiers == 0u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_u32 cir_plain_signed_int_type(const cir_context_t *context) {
    ctool_u32 type;
    for (type = 0u; type < context->unit->graph.type_count; type++) {
        if (cir_type_is_plain_signed_int(context, type) == CTOOL_TRUE) {
            return type;
        }
    }
    return CTOOL_C_TYPE_NONE;
}

ctool_bool cir_type_is_complete_aggregate_object(const cir_context_t *context,
                                                        ctool_u32 type) {
    const ctool_c_type_node_t *node = cir_unwrapped_type(context, type);
    return type < context->unit->layout.type_count && node != (const ctool_c_type_node_t *)0 &&
                   ((node->kind == CTOOL_C_TYPE_ARRAY &&
                     node->array_bound_kind == CTOOL_C_ARRAY_FIXED) ||
                    (node->kind == CTOOL_C_TYPE_RECORD && node->record_complete == CTOOL_TRUE)) &&
                   context->unit->layout.types[type].is_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].is_complete_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].size != 0u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_complete_record_object(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cir_unwrapped_type(context, type);
    return node != (const ctool_c_type_node_t *)0 && node->kind == CTOOL_C_TYPE_RECORD &&
                   cir_type_is_complete_aggregate_object(context, type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_character_array(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *array = cir_unwrapped_type(context, type);
    const ctool_c_type_node_t *element =
        array != (const ctool_c_type_node_t *)0 && array->kind == CTOOL_C_TYPE_ARRAY
            ? cir_unwrapped_type(context, array->referenced_type)
            : (const ctool_c_type_node_t *)0;
    const ctool_c_type_layout_t *array_layout = type < context->unit->layout.type_count
                                                    ? &context->unit->layout.types[type]
                                                    : (const ctool_c_type_layout_t *)0;
    const ctool_c_type_layout_t *element_layout =
        array != (const ctool_c_type_node_t *)0 &&
                array->referenced_type < context->unit->layout.type_count
            ? &context->unit->layout.types[array->referenced_type]
            : (const ctool_c_type_layout_t *)0;
    return array != (const ctool_c_type_node_t *)0 && element != (const ctool_c_type_node_t *)0 &&
                   array_layout != (const ctool_c_type_layout_t *)0 &&
                   element_layout != (const ctool_c_type_layout_t *)0 &&
                   array->kind == CTOOL_C_TYPE_ARRAY &&
                   array->array_bound_kind == CTOOL_C_ARRAY_FIXED && array->element_count != 0u &&
                   (element->kind == CTOOL_C_TYPE_CHAR ||
                    element->kind == CTOOL_C_TYPE_SIGNED_CHAR ||
                    element->kind == CTOOL_C_TYPE_UNSIGNED_CHAR) &&
                   element_layout->is_object == CTOOL_TRUE &&
                   element_layout->is_complete_object == CTOOL_TRUE && element_layout->size == 1u &&
                   array_layout->is_object == CTOOL_TRUE &&
                   array_layout->is_complete_object == CTOOL_TRUE &&
                   array_layout->size == array->element_count
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_record_value(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node;
    const ctool_c_type_layout_t *layout;
    ctool_u32 base;
    ctool_u32 qualifiers;
    if (cir_underlying_type(context, type, &base, &qualifiers, &node) == CTOOL_FALSE ||
        type >= context->unit->layout.type_count || base >= context->unit->layout.type_count ||
        node->kind != CTOOL_C_TYPE_RECORD ||
        (node->record_kind != CTOOL_C_RECORD_STRUCT && node->record_kind != CTOOL_C_RECORD_UNION) ||
        node->record_complete == CTOOL_FALSE ||
        (qualifiers & (CTOOL_C_QUAL_VOLATILE | CTOOL_C_QUAL_ATOMIC)) != 0u ||
        (node->qualifiers & (CTOOL_C_QUAL_VOLATILE | CTOOL_C_QUAL_ATOMIC)) != 0u) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[type];
    return layout->is_object == CTOOL_TRUE && layout->is_complete_object == CTOOL_TRUE &&
                   layout->size != 0u && layout->alignment != 0u && layout->alignment <= 4u &&
                   (layout->alignment & (layout->alignment - 1u)) == 0u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_type_is_record_candidate(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cir_unwrapped_type(context, type);
    return node != (const ctool_c_type_node_t *)0 && node->kind == CTOOL_C_TYPE_RECORD &&
                   (node->record_kind == CTOOL_C_RECORD_STRUCT ||
                    node->record_kind == CTOOL_C_RECORD_UNION)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_record_value_types_match(const cir_context_t *context, ctool_u32 left,
                                                  ctool_u32 right) {
    const ctool_c_type_node_t *left_node;
    const ctool_c_type_node_t *right_node;
    ctool_u32 left_base;
    ctool_u32 left_qualifiers;
    ctool_u32 right_base;
    ctool_u32 right_qualifiers;
    if (cir_type_is_record_value(context, left) == CTOOL_FALSE ||
        cir_type_is_record_value(context, right) == CTOOL_FALSE ||
        cir_underlying_type(context, left, &left_base, &left_qualifiers, &left_node) ==
            CTOOL_FALSE ||
        cir_underlying_type(context, right, &right_base, &right_qualifiers, &right_node) ==
            CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)left_qualifiers;
    (void)right_qualifiers;
    return left_base == right_base && left_node == right_node &&
                   context->unit->layout.types[left].size == context->unit->layout.types[right].size
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_integer_value_types_match(const cir_context_t *context, ctool_u32 object_type,
                                                ctool_u32 value_type) {
    const ctool_c_type_node_t *object_node;
    const ctool_c_type_node_t *value_node;
    if (object_type == value_type) {
        return CTOOL_TRUE;
    }
    object_node = cir_unwrapped_type(context, object_type);
    value_node = cir_unwrapped_type(context, value_type);
    if (object_node == (const ctool_c_type_node_t *)0 ||
        value_node == (const ctool_c_type_node_t *)0 || object_node->kind != value_node->kind) {
        return CTOOL_FALSE;
    }
    if (object_node->kind == CTOOL_C_TYPE_ENUM && object_node != value_node) {
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

ctool_bool cir_scalar_value_types_match(cir_context_t *context, ctool_u32 object_type,
                                               ctool_u32 value_type) {
    if (cir_type_is_value_integer(context, object_type) == CTOOL_TRUE &&
        cir_type_is_value_integer(context, value_type) == CTOOL_TRUE) {
        return cir_integer_value_types_match(context, object_type, value_type);
    }
    if (cir_type_is_floating_value(context, object_type) == CTOOL_TRUE &&
        cir_type_is_floating_value(context, value_type) == CTOOL_TRUE) {
        const ctool_c_type_node_t *object_node = cir_unwrapped_type(context, object_type);
        const ctool_c_type_node_t *value_node = cir_unwrapped_type(context, value_type);
        return object_node != (const ctool_c_type_node_t *)0 &&
                       value_node != (const ctool_c_type_node_t *)0 &&
                       object_node->kind == value_node->kind
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    return cir_pointer_value_types_match(context, object_type, value_type);
}

ctool_bool cir_narrow_integer_kind(ctool_c_type_kind_t kind) {
    return kind == CTOOL_C_TYPE_BOOL || kind == CTOOL_C_TYPE_CHAR ||
                   kind == CTOOL_C_TYPE_SIGNED_CHAR || kind == CTOOL_C_TYPE_UNSIGNED_CHAR ||
                   kind == CTOOL_C_TYPE_SIGNED_SHORT || kind == CTOOL_C_TYPE_UNSIGNED_SHORT
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_promoted_i32_integer_kind(ctool_c_type_kind_t kind) {
    return kind == CTOOL_C_TYPE_SIGNED_INT || kind == CTOOL_C_TYPE_UNSIGNED_INT ||
                   kind == CTOOL_C_TYPE_SIGNED_LONG || kind == CTOOL_C_TYPE_UNSIGNED_LONG
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_wide_standard_integer_kind(ctool_c_type_kind_t kind) {
    return kind == CTOOL_C_TYPE_SIGNED_LONG_LONG || kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_integer_promotion_is_valid(const cir_context_t *context,
                                                 ctool_u32 source_type, ctool_u32 target_type) {
    const ctool_c_type_node_t *source = cir_unwrapped_type(context, source_type);
    const ctool_c_type_node_t *target = cir_unwrapped_type(context, target_type);
    ctool_c_type_kind_t expected;
    if (source == (const ctool_c_type_node_t *)0 || target == (const ctool_c_type_node_t *)0) {
        return CTOOL_FALSE;
    }
    if (source->kind == CTOOL_C_TYPE_ENUM) {
        const ctool_c_type_node_t *compatible =
            cir_unwrapped_type(context, source->referenced_type);
        if (compatible == (const ctool_c_type_node_t *)0) {
            return CTOOL_FALSE;
        }
        expected = cir_narrow_integer_kind(compatible->kind) == CTOOL_TRUE ? CTOOL_C_TYPE_SIGNED_INT
                                                                           : compatible->kind;
    } else if (cir_narrow_integer_kind(source->kind) == CTOOL_TRUE) {
        expected = CTOOL_C_TYPE_SIGNED_INT;
    } else {
        return CTOOL_FALSE;
    }
    if (target->kind != expected) {
        return CTOOL_FALSE;
    }
    if (cir_type_is_i32_integer(context, target_type) == CTOOL_TRUE) {
        return cir_promoted_i32_integer_kind(expected);
    }
    return cir_type_is_wide_integer(context, target_type) == CTOOL_TRUE
               ? cir_wide_standard_integer_kind(expected)
               : CTOOL_FALSE;
}

static ctool_bool cir_usual_integer_conversion_is_valid(const cir_context_t *context,
                                                        ctool_u32 source_type,
                                                        ctool_u32 target_type) {
    const ctool_c_type_node_t *source = cir_unwrapped_type(context, source_type);
    const ctool_c_type_node_t *target = cir_unwrapped_type(context, target_type);
    if (source == (const ctool_c_type_node_t *)0 || target == (const ctool_c_type_node_t *)0 ||
        cir_type_is_i32_integer(context, source_type) == CTOOL_FALSE ||
        cir_type_is_i32_integer(context, target_type) == CTOOL_FALSE ||
        cir_promoted_i32_integer_kind(source->kind) == CTOOL_FALSE ||
        cir_promoted_i32_integer_kind(target->kind) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (source->kind == CTOOL_C_TYPE_SIGNED_INT) {
        return target->kind == CTOOL_C_TYPE_UNSIGNED_INT ||
                       target->kind == CTOOL_C_TYPE_SIGNED_LONG ||
                       target->kind == CTOOL_C_TYPE_UNSIGNED_LONG
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (source->kind == CTOOL_C_TYPE_UNSIGNED_INT || source->kind == CTOOL_C_TYPE_SIGNED_LONG) {
        return target->kind == CTOOL_C_TYPE_UNSIGNED_LONG ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return CTOOL_FALSE;
}

static ctool_bool cir_wide_usual_integer_conversion_is_valid(const cir_context_t *context,
                                                             ctool_u32 source_type,
                                                             ctool_u32 target_type) {
    const ctool_c_type_node_t *source = cir_unwrapped_type(context, source_type);
    const ctool_c_type_node_t *target = cir_unwrapped_type(context, target_type);
    if (source == (const ctool_c_type_node_t *)0 || target == (const ctool_c_type_node_t *)0 ||
        cir_type_is_wide_integer(context, target_type) == CTOOL_FALSE ||
        cir_wide_standard_integer_kind(target->kind) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (cir_type_is_wide_integer(context, source_type) == CTOOL_TRUE) {
        return source->kind == CTOOL_C_TYPE_SIGNED_LONG_LONG &&
                       target->kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    return cir_type_is_i32_integer(context, source_type) == CTOOL_TRUE
               ? cir_promoted_i32_integer_kind(source->kind)
               : CTOOL_FALSE;
}

ctool_bool cir_integer_conversion_is_valid(const cir_context_t *context,
                                                  ctool_u32 source_type, ctool_u32 target_type,
                                                  ctool_c_conversion_kind_t conversion) {
    ctool_bool source_wide = cir_type_is_wide_integer(context, source_type);
    ctool_bool target_wide = cir_type_is_wide_integer(context, target_type);
    if (source_wide == CTOOL_TRUE || target_wide == CTOOL_TRUE) {
        if (cir_type_is_value_integer(context, source_type) == CTOOL_FALSE ||
            cir_type_is_value_integer(context, target_type) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
        if (conversion == CTOOL_C_CONVERSION_NONE || conversion == CTOOL_C_CONVERSION_ASSIGNMENT) {
            return CTOOL_TRUE;
        }
        if (conversion == CTOOL_C_CONVERSION_QUALIFICATION) {
            return source_wide == CTOOL_TRUE && target_wide == CTOOL_TRUE
                       ? cir_integer_value_types_match(context, source_type, target_type)
                       : CTOOL_FALSE;
        }
        if (conversion == CTOOL_C_CONVERSION_INTEGER_PROMOTION) {
            return source_wide == CTOOL_TRUE && target_wide == CTOOL_TRUE
                       ? cir_integer_promotion_is_valid(context, source_type, target_type)
                       : CTOOL_FALSE;
        }
        return conversion == CTOOL_C_CONVERSION_USUAL_ARITHMETIC
                   ? cir_wide_usual_integer_conversion_is_valid(context, source_type, target_type)
                   : CTOOL_FALSE;
    }
    if (cir_type_is_represented_integer(context, source_type) == CTOOL_FALSE ||
        cir_type_is_represented_integer(context, target_type) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (conversion == CTOOL_C_CONVERSION_NONE || conversion == CTOOL_C_CONVERSION_ASSIGNMENT) {
        return CTOOL_TRUE;
    }
    if (conversion == CTOOL_C_CONVERSION_QUALIFICATION) {
        return cir_integer_value_types_match(context, source_type, target_type);
    }
    if (conversion == CTOOL_C_CONVERSION_USUAL_ARITHMETIC) {
        return cir_usual_integer_conversion_is_valid(context, source_type, target_type);
    }
    return conversion == CTOOL_C_CONVERSION_INTEGER_PROMOTION
               ? cir_integer_promotion_is_valid(context, source_type, target_type)
               : CTOOL_FALSE;
}

ctool_bool cir_float_promotion_is_valid(const cir_context_t *context, ctool_u32 source_type,
                                               ctool_u32 target_type) {
    const ctool_c_type_node_t *source = cir_unwrapped_type(context, source_type);
    const ctool_c_type_node_t *target = cir_unwrapped_type(context, target_type);
    return source != (const ctool_c_type_node_t *)0 && target != (const ctool_c_type_node_t *)0 &&
                   source->kind == CTOOL_C_TYPE_FLOAT && target->kind == CTOOL_C_TYPE_DOUBLE &&
                   cir_type_is_floating_value(context, source_type) == CTOOL_TRUE &&
                   cir_type_is_floating_value(context, target_type) == CTOOL_TRUE &&
                   cir_type_has_atomic_qualification(context, source_type) == CTOOL_FALSE &&
                   cir_type_has_atomic_qualification(context, target_type) == CTOOL_FALSE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_floating_conversion_is_valid(const cir_context_t *context,
                                                   ctool_u32 source_type, ctool_u32 target_type,
                                                   ctool_c_conversion_kind_t conversion) {
    const ctool_c_type_node_t *source = cir_unwrapped_type(context, source_type);
    const ctool_c_type_node_t *target = cir_unwrapped_type(context, target_type);
    ctool_bool source_floating;
    ctool_bool target_floating;
    if (source == (const ctool_c_type_node_t *)0 || target == (const ctool_c_type_node_t *)0 ||
        cir_type_has_atomic_qualification(context, source_type) == CTOOL_TRUE ||
        cir_type_has_atomic_qualification(context, target_type) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    source_floating =
        cir_type_is_floating_value(context, source_type) == CTOOL_TRUE &&
                (source->kind == CTOOL_C_TYPE_FLOAT || source->kind == CTOOL_C_TYPE_DOUBLE ||
                 source->kind == CTOOL_C_TYPE_LONG_DOUBLE)
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    target_floating =
        cir_type_is_floating_value(context, target_type) == CTOOL_TRUE &&
                (target->kind == CTOOL_C_TYPE_FLOAT || target->kind == CTOOL_C_TYPE_DOUBLE ||
                 target->kind == CTOOL_C_TYPE_LONG_DOUBLE)
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    if (source_floating == CTOOL_TRUE && target_floating == CTOOL_FALSE) {
        const ctool_c_type_layout_t *layout = target_type < context->unit->layout.type_count
                                                  ? &context->unit->layout.types[target_type]
                                                  : (const ctool_c_type_layout_t *)0;
        ctool_bool long_double_conversion =
            source->kind == CTOOL_C_TYPE_LONG_DOUBLE &&
                    cir_type_is_value_integer(context, target_type) == CTOOL_TRUE &&
                    (conversion == CTOOL_C_CONVERSION_NONE ||
                     conversion == CTOOL_C_CONVERSION_ASSIGNMENT)
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool represented_conversion =
            layout != (const ctool_c_type_layout_t *)0 &&
                    source->kind != CTOOL_C_TYPE_LONG_DOUBLE &&
                    cir_type_is_represented_integer(context, target_type) == CTOOL_TRUE &&
                    (target->kind == CTOOL_C_TYPE_BOOL || layout->is_signed == CTOOL_TRUE ||
                     layout->size <= 4u) &&
                    (conversion == CTOOL_C_CONVERSION_NONE ||
                     conversion == CTOOL_C_CONVERSION_ASSIGNMENT)
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool unsigned_wide_conversion =
            layout != (const ctool_c_type_layout_t *)0 && source->kind == CTOOL_C_TYPE_DOUBLE &&
                    target->kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG &&
                    cir_type_is_wide_integer(context, target_type) == CTOOL_TRUE &&
                    layout->is_signed == CTOOL_FALSE && conversion == CTOOL_C_CONVERSION_NONE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool assignment_conversion =
            cir_type_is_value_integer(context, target_type) == CTOOL_TRUE &&
                    conversion == CTOOL_C_CONVERSION_ASSIGNMENT
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        return long_double_conversion == CTOOL_TRUE || represented_conversion == CTOOL_TRUE ||
                       unsigned_wide_conversion == CTOOL_TRUE || assignment_conversion == CTOOL_TRUE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (source_floating == CTOOL_FALSE && target_floating == CTOOL_TRUE) {
        return cir_type_is_value_integer(context, source_type) == CTOOL_TRUE &&
                       (conversion == CTOOL_C_CONVERSION_NONE ||
                        conversion == CTOOL_C_CONVERSION_ASSIGNMENT ||
                        conversion == CTOOL_C_CONVERSION_USUAL_ARITHMETIC)
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (source_floating == CTOOL_FALSE || target_floating == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (conversion == CTOOL_C_CONVERSION_FLOAT_PROMOTION) {
        return source->kind == CTOOL_C_TYPE_FLOAT && target->kind == CTOOL_C_TYPE_DOUBLE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (conversion == CTOOL_C_CONVERSION_USUAL_ARITHMETIC) {
        return source->kind == target->kind ||
                       (source->kind == CTOOL_C_TYPE_FLOAT &&
                        (target->kind == CTOOL_C_TYPE_DOUBLE ||
                         target->kind == CTOOL_C_TYPE_LONG_DOUBLE)) ||
                       (source->kind == CTOOL_C_TYPE_DOUBLE &&
                        target->kind == CTOOL_C_TYPE_LONG_DOUBLE)
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    return conversion == CTOOL_C_CONVERSION_NONE || conversion == CTOOL_C_CONVERSION_ASSIGNMENT
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}
