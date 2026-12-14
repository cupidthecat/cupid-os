/**
 * @file cupidc_ir_initializers.cc
 * @brief Lower CupidC declarations and initializers to IR.
 *
 * Validates aggregate layout and lowers initializers for objects, aggregate
 * leaves, and compound literals.
 */

#define CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL
#include "cupidc_ir_internal.h"
#undef CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL

static ctool_u32 cir_inline_child_slot_count(const ctool_c_type_node_t *node) {
    if (node->kind == CTOOL_C_TYPE_ALIGNED || node->kind == CTOOL_C_TYPE_QUALIFIED ||
        node->kind == CTOOL_C_TYPE_ARRAY || node->kind == CTOOL_C_TYPE_VECTOR ||
        node->kind == CTOOL_C_TYPE_ENUM) {
        return 1u;
    }
    return node->kind == CTOOL_C_TYPE_RECORD ? node->member_count : 0u;
}

static ctool_bool cir_inline_child(const cir_context_t *context, const ctool_c_type_node_t *node,
                                   ctool_u32 slot, ctool_u32 *child_out) {
    if (node->kind != CTOOL_C_TYPE_RECORD && cir_inline_child_slot_count(node) == 1u) {
        if (slot != 0u) {
            return CTOOL_FALSE;
        }
        *child_out = node->referenced_type;
        return CTOOL_TRUE;
    }
    if (node->kind == CTOOL_C_TYPE_RECORD && slot < node->member_count) {
        ctool_u32 member_index = node->first_member + slot;
        const ctool_c_record_member_t *member = &context->unit->graph.members[member_index];
        const ctool_c_type_node_t *member_node = cir_unwrapped_type(context, member->type);
        if ((member->is_bit_field == CTOOL_TRUE && member->bit_width == 0u) ||
            (slot + 1u == node->member_count && member_node != (const ctool_c_type_node_t *)0 &&
             member_node->kind == CTOOL_C_TYPE_ARRAY &&
             member_node->array_bound_kind == CTOOL_C_ARRAY_UNSPECIFIED)) {
            return CTOOL_FALSE;
        }
        *child_out = member->type;
        return CTOOL_TRUE;
    }
    return CTOOL_FALSE;
}

static ctool_bool cir_inline_types_are_acyclic(const cir_context_t *context, const ctool_bool *seen,
                                               ctool_u32 *indegree, ctool_u32 *work) {
    ctool_u32 reachable_count = 0u;
    ctool_u32 processed_count = 0u;
    ctool_u32 work_count = 0u;
    ctool_u32 type;
    for (type = 0u; type < context->unit->graph.type_count; type++) {
        const ctool_c_type_node_t *node;
        ctool_u32 slot;
        if (seen[type] == CTOOL_FALSE) {
            continue;
        }
        reachable_count++;
        node = &context->unit->graph.types[type];
        for (slot = 0u; slot < cir_inline_child_slot_count(node); slot++) {
            ctool_u32 child;
            if (cir_inline_child(context, node, slot, &child) == CTOOL_FALSE) {
                continue;
            }
            if (child >= context->unit->graph.type_count || seen[child] == CTOOL_FALSE ||
                indegree[child] == 0xffffffffu) {
                return CTOOL_FALSE;
            }
            indegree[child]++;
        }
    }
    for (type = 0u; type < context->unit->graph.type_count; type++) {
        if (seen[type] == CTOOL_TRUE && indegree[type] == 0u) {
            work[work_count++] = type;
        }
    }
    while (work_count != 0u) {
        const ctool_c_type_node_t *node;
        ctool_u32 slot;
        type = work[--work_count];
        processed_count++;
        node = &context->unit->graph.types[type];
        for (slot = 0u; slot < cir_inline_child_slot_count(node); slot++) {
            ctool_u32 child;
            if (cir_inline_child(context, node, slot, &child) == CTOOL_FALSE) {
                continue;
            }
            if (child >= context->unit->graph.type_count || indegree[child] == 0u) {
                return CTOOL_FALSE;
            }
            indegree[child]--;
            if (indegree[child] == 0u) {
                work[work_count++] = child;
            }
        }
    }
    return processed_count == reachable_count ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_status_t cir_require_initializable_aggregate(cir_context_t *context,
                                                          ctool_u32 root_type,
                                                          const ctool_c_pp_location_t *location) {
    ctool_arena_mark_t mark = ctool_arena_mark(context->arena);
    ctool_u32 *work = (ctool_u32 *)0;
    ctool_u32 *indegree = (ctool_u32 *)0;
    ctool_bool *seen = (ctool_bool *)0;
    ctool_u32 work_count = 0u;
    ctool_bool invalid = CTOOL_FALSE;
    ctool_bool unsupported = CTOOL_FALSE;
    ctool_status_t status;
    ctool_status_t rewind_status;
    if (root_type >= context->unit->graph.type_count ||
        root_type >= context->unit->layout.type_count) {
        return cir_invalid_unit(context, location);
    }
    status = cir_alloc_array(context, context->unit->graph.type_count, (ctool_u32)sizeof(*work),
                             (void **)&work);
    if (status == CTOOL_OK) {
        status = cir_alloc_array(context, context->unit->graph.type_count, (ctool_u32)sizeof(*seen),
                                 (void **)&seen);
    }
    if (status == CTOOL_OK) {
        status = cir_alloc_array(context, context->unit->graph.type_count,
                                 (ctool_u32)sizeof(*indegree), (void **)&indegree);
    }
    if (status == CTOOL_OK) {
        work[work_count++] = root_type;
        seen[root_type] = CTOOL_TRUE;
    }
    while (status == CTOOL_OK && invalid == CTOOL_FALSE && work_count != 0u) {
        ctool_u32 type = work[--work_count];
        const ctool_c_type_node_t *node = cir_type_node(context, type);
        const ctool_c_type_layout_t *layout;
        if (node == (const ctool_c_type_node_t *)0 || type >= context->unit->layout.type_count) {
            invalid = CTOOL_TRUE;
            break;
        }
        layout = &context->unit->layout.types[type];
        if (node->kind < CTOOL_C_TYPE_VOID || node->kind > CTOOL_C_TYPE_QUALIFIED ||
            layout->alignment == 0u || (layout->alignment & (layout->alignment - 1u)) != 0u) {
            invalid = CTOOL_TRUE;
            continue;
        }
        if ((node->qualifiers & (CTOOL_C_QUAL_VOLATILE | CTOOL_C_QUAL_ATOMIC)) != 0u) {
            unsupported = CTOOL_TRUE;
        }
        if (node->kind == CTOOL_C_TYPE_ALIGNED || node->kind == CTOOL_C_TYPE_QUALIFIED) {
            const ctool_c_type_layout_t *referenced_layout;
            if (node->referenced_type >= context->unit->graph.type_count ||
                node->referenced_type >= context->unit->layout.type_count ||
                cir_unwrapped_type(context, type) == (const ctool_c_type_node_t *)0) {
                invalid = CTOOL_TRUE;
                continue;
            }
            referenced_layout = &context->unit->layout.types[node->referenced_type];
            if (layout->is_object == CTOOL_FALSE || layout->is_complete_object == CTOOL_FALSE ||
                layout->size == 0u || layout->size != referenced_layout->size ||
                layout->is_object != referenced_layout->is_object ||
                layout->is_complete_object != referenced_layout->is_complete_object) {
                invalid = CTOOL_TRUE;
            } else if (seen[node->referenced_type] == CTOOL_FALSE) {
                seen[node->referenced_type] = CTOOL_TRUE;
                work[work_count++] = node->referenced_type;
            }
            continue;
        }
        if (node->kind == CTOOL_C_TYPE_POINTER) {
            if (node->referenced_type >= context->unit->graph.type_count ||
                layout->is_object == CTOOL_FALSE || layout->is_complete_object == CTOOL_FALSE ||
                layout->size != 4u) {
                invalid = CTOOL_TRUE;
            }
            continue;
        }
        if (node->kind == CTOOL_C_TYPE_ARRAY) {
            const ctool_c_type_layout_t *element_layout;
            if (node->array_bound_kind != CTOOL_C_ARRAY_FIXED || node->element_count == 0u ||
                node->referenced_type >= context->unit->graph.type_count ||
                node->referenced_type >= context->unit->layout.type_count ||
                layout->is_object == CTOOL_FALSE || layout->is_complete_object == CTOOL_FALSE ||
                layout->size == 0u) {
                invalid = CTOOL_TRUE;
                continue;
            }
            element_layout = &context->unit->layout.types[node->referenced_type];
            if (element_layout->is_object == CTOOL_FALSE ||
                element_layout->is_complete_object == CTOOL_FALSE || element_layout->size == 0u ||
                layout->alignment != element_layout->alignment ||
                cir_multiply_overflows(node->element_count, element_layout->size) == CTOOL_TRUE ||
                node->element_count * element_layout->size != layout->size) {
                invalid = CTOOL_TRUE;
            } else if (seen[node->referenced_type] == CTOOL_FALSE) {
                seen[node->referenced_type] = CTOOL_TRUE;
                work[work_count++] = node->referenced_type;
            }
            continue;
        }
        if (node->kind == CTOOL_C_TYPE_VECTOR) {
            const ctool_c_type_layout_t *element_layout;
            if (node->element_count == 0u ||
                node->referenced_type >= context->unit->graph.type_count ||
                node->referenced_type >= context->unit->layout.type_count ||
                layout->is_object == CTOOL_FALSE || layout->is_complete_object == CTOOL_FALSE ||
                layout->size == 0u) {
                invalid = CTOOL_TRUE;
                continue;
            }
            element_layout = &context->unit->layout.types[node->referenced_type];
            if (element_layout->is_object == CTOOL_FALSE ||
                element_layout->is_complete_object == CTOOL_FALSE || element_layout->size == 0u ||
                cir_multiply_overflows(node->element_count, element_layout->size) == CTOOL_TRUE ||
                node->element_count * element_layout->size != layout->size) {
                invalid = CTOOL_TRUE;
            } else if (seen[node->referenced_type] == CTOOL_FALSE) {
                seen[node->referenced_type] = CTOOL_TRUE;
                work[work_count++] = node->referenced_type;
            }
            continue;
        }
        if (node->kind == CTOOL_C_TYPE_RECORD) {
            ctool_u32 member_offset;
            if (node->record_kind < CTOOL_C_RECORD_STRUCT ||
                node->record_kind > CTOOL_C_RECORD_CLASS) {
                invalid = CTOOL_TRUE;
                continue;
            }
            if (node->record_complete == CTOOL_FALSE ||
                node->first_member > context->unit->graph.member_count ||
                node->member_count > context->unit->graph.member_count - node->first_member ||
                layout->is_object == CTOOL_FALSE || layout->is_complete_object == CTOOL_FALSE ||
                layout->size == 0u) {
                invalid = CTOOL_TRUE;
                continue;
            }
            for (member_offset = 0u; member_offset < node->member_count; member_offset++) {
                ctool_u32 member_index = node->first_member + member_offset;
                const ctool_c_record_member_t *member = &context->unit->graph.members[member_index];
                const ctool_c_member_layout_t *member_layout =
                    &context->unit->layout.members[member_index];
                const ctool_c_type_node_t *member_node;
                const ctool_c_type_layout_t *member_type_layout;
                ctool_u32 member_type = member->type;
                if (member_type >= context->unit->graph.type_count ||
                    member_type >= context->unit->layout.type_count) {
                    invalid = CTOOL_TRUE;
                    break;
                }
                member_node = cir_unwrapped_type(context, member_type);
                member_type_layout = &context->unit->layout.types[member_type];
                if (member_node == (const ctool_c_type_node_t *)0 ||
                    member_layout->alignment == 0u ||
                    (member_layout->alignment & (member_layout->alignment - 1u)) != 0u ||
                    member_layout->byte_offset > layout->size ||
                    member_layout->size > layout->size - member_layout->byte_offset) {
                    invalid = CTOOL_TRUE;
                    break;
                }
                if (member_offset + 1u == node->member_count &&
                    member_node->kind == CTOOL_C_TYPE_ARRAY &&
                    member_node->array_bound_kind == CTOOL_C_ARRAY_UNSPECIFIED) {
                    if (node->record_kind != CTOOL_C_RECORD_STRUCT || member_layout->size != 0u ||
                        member_layout->byte_offset != layout->size) {
                        invalid = CTOOL_TRUE;
                    }
                    continue;
                }
                if (member->is_bit_field == CTOOL_TRUE) {
                    if (member->bit_width == 0u) {
                        if (member_layout->bit_offset != 0u || member_layout->bit_width != 0u ||
                            member_layout->size != member_type_layout->size) {
                            invalid = CTOOL_TRUE;
                            break;
                        }
                        continue;
                    }
                    if (member_layout->size == 0u || member_layout->size > 8u ||
                        member_layout->bit_width != member->bit_width ||
                        member_layout->bit_offset > member_layout->size * 8u ||
                        member_layout->bit_width >
                            member_layout->size * 8u - member_layout->bit_offset) {
                        invalid = CTOOL_TRUE;
                        break;
                    }
                    if (seen[member_type] == CTOOL_FALSE) {
                        seen[member_type] = CTOOL_TRUE;
                        work[work_count++] = member_type;
                    }
                    continue;
                }
                if (member->bit_width != 0u || member_layout->bit_offset != 0u ||
                    member_layout->bit_width != 0u ||
                    member_type_layout->is_object == CTOOL_FALSE ||
                    member_type_layout->is_complete_object == CTOOL_FALSE ||
                    member_type_layout->size == 0u ||
                    member_layout->size != member_type_layout->size) {
                    invalid = CTOOL_TRUE;
                    break;
                }
                if (seen[member_type] == CTOOL_FALSE) {
                    if (work_count >= context->unit->graph.type_count) {
                        invalid = CTOOL_TRUE;
                        break;
                    }
                    seen[member_type] = CTOOL_TRUE;
                    work[work_count++] = member_type;
                }
            }
            continue;
        }
        if (node->kind == CTOOL_C_TYPE_ENUM) {
            if (node->referenced_type >= context->unit->graph.type_count ||
                node->referenced_type >= context->unit->layout.type_count) {
                invalid = CTOOL_TRUE;
            } else if (seen[node->referenced_type] == CTOOL_FALSE) {
                seen[node->referenced_type] = CTOOL_TRUE;
                work[work_count++] = node->referenced_type;
            }
        }
        if (layout->is_object == CTOOL_FALSE || layout->is_complete_object == CTOOL_FALSE ||
            layout->size == 0u) {
            invalid = CTOOL_TRUE;
        }
    }
    if (status == CTOOL_OK && invalid == CTOOL_FALSE &&
        cir_inline_types_are_acyclic(context, seen, indegree, work) == CTOOL_FALSE) {
        invalid = CTOOL_TRUE;
    }
    rewind_status = ctool_arena_rewind(context->arena, mark);
    if (status != CTOOL_OK) {
        return rewind_status == CTOOL_OK ? status : rewind_status;
    }
    if (rewind_status != CTOOL_OK) {
        return rewind_status;
    }
    if (invalid == CTOOL_TRUE) {
        return cir_invalid_unit(context, location);
    }
    return unsupported == CTOOL_TRUE ? cir_unsupported_type(context, location) : CTOOL_OK;
}

ctool_status_t cir_require_record_value(cir_context_t *context, ctool_u32 type,
                                                  const ctool_c_pp_location_t *location) {
    ctool_status_t status = cir_require_initializable_aggregate(context, type, location);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_type_is_record_value(context, type) == CTOOL_TRUE
               ? CTOOL_OK
               : cir_unsupported_type(context, location);
}

static ctool_status_t cir_append_initializer_object_address(
    cir_context_t *context, const cir_initializer_object_t *object,
    const ctool_c_pp_location_t *location, const ctool_c_pp_location_t *physical_location) {
    ctool_status_t status;
    if (object == (const cir_initializer_object_t *)0 ||
        (object->address_kind != CTOOL_C_IR_INSTRUCTION_LOCAL_ADDRESS &&
         object->address_kind != CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_ADDRESS &&
         object->address_kind != CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_STAGING_ADDRESS)) {
        return cir_invalid_unit(context, location);
    }
    status =
        cir_append_instruction(context, object->address_kind, object->type, CTOOL_C_TYPE_NONE,
                               CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                               object->reference, 0u, location, physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_ADDRESS, object->type);
}

static ctool_status_t cir_append_initializer_path(cir_context_t *context,
                                                  const cir_initializer_object_t *object,
                                                  ctool_u32 path_count,
                                                  const ctool_c_pp_location_t *location,
                                                  const ctool_c_pp_location_t *physical_location) {
    ctool_u32 index;
    ctool_status_t status =
        cir_append_initializer_object_address(context, object, location, physical_location);
    for (index = 0u; status == CTOOL_OK && index < path_count; index++) {
        const cir_initializer_path_t *path = &context->initializer_path[index];
        cir_stack_entry_t parent;
        status = cir_pop(context, &parent);
        if (status != CTOOL_OK) {
            return status;
        }
        if (parent.kind != CIR_STACK_ADDRESS || parent.type != path->parent_type) {
            return cir_invalid_unit(context, location);
        }
        status = cir_append_instruction(
            context,
            path->kind == CIR_INITIALIZER_ARRAY_ELEMENT ? CTOOL_C_IR_INSTRUCTION_ELEMENT_ADDRESS
                                                        : CTOOL_C_IR_INSTRUCTION_MEMBER_ADDRESS,
            path->child_type, path->parent_type, CTOOL_C_EXPRESSION_OPERATOR_NONE,
            CTOOL_C_CONVERSION_NONE, path->subobject, 0u, location, physical_location,
            (ctool_u32 *)0);
        if (status == CTOOL_OK) {
            status = cir_push(context, CIR_STACK_ADDRESS, path->child_type);
        }
    }
    return status;
}

static ctool_status_t cir_lower_string_initializer_leaf(cir_context_t *context,
                                                        const cir_initializer_object_t *object,
                                                        ctool_u32 initializer_index,
                                                        ctool_u32 path_count) {
    const ctool_c_initializer_t *initializer;
    cir_stack_entry_t address;
    ctool_status_t status;
    if (initializer_index >= context->unit->initializer_count) {
        return cir_invalid_unit(context, object != (const cir_initializer_object_t *)0
                                             ? object->location
                                             : (const ctool_c_pp_location_t *)0);
    }
    initializer = &context->unit->initializers[initializer_index];
    if (object == (const cir_initializer_object_t *)0 ||
        initializer->kind != CTOOL_C_INITIALIZER_STRING ||
        initializer->expression != CTOOL_C_AST_NONE || initializer->integer_bits != 0u ||
        initializer->string_bytes.data == (const ctool_u8 *)0 ||
        initializer->string_bytes.size == 0u ||
        initializer->address_kind != CTOOL_C_INITIALIZER_ADDRESS_NONE ||
        initializer->address_reference != CTOOL_C_AST_NONE || initializer->address_addend != 0 ||
        initializer->first_element != CTOOL_C_AST_NONE || initializer->element_count != 0u ||
        cir_type_is_character_array(context, initializer->type) == CTOOL_FALSE ||
        initializer->type >= context->unit->layout.type_count ||
        initializer->string_bytes.size > context->unit->layout.types[initializer->type].size) {
        return cir_invalid_unit(context, &initializer->location);
    }
    status = cir_append_initializer_path(context, object, path_count, &initializer->location,
                                         &initializer->physical_location);
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (address.kind != CIR_STACK_ADDRESS || address.type != initializer->type) {
        return cir_invalid_unit(context, &initializer->location);
    }
    return cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_COPY_STRING, initializer->type, initializer->type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, initializer_index, 0u,
        &initializer->location, &initializer->physical_location, (ctool_u32 *)0);
}

static ctool_status_t cir_lower_aggregate_initializer_leaf(cir_context_t *context,
                                                           const cir_initializer_object_t *object,
                                                           const ctool_c_initializer_t *initializer,
                                                           ctool_u32 path_count,
                                                           ctool_u32 field,
                                                           ctool_u32 expression_depth) {
    cir_stack_entry_t address;
    cir_stack_entry_t value;
    ctool_u32 destination = initializer->type;
    ctool_u32 base_depth;
    ctool_status_t status;
    if (initializer->kind != CTOOL_C_INITIALIZER_EXPRESSION ||
        initializer->expression >= context->unit->expression_count ||
        initializer->integer_bits != 0u || initializer->string_bytes.data != (const ctool_u8 *)0 ||
        initializer->string_bytes.size != 0u ||
        initializer->address_kind != CTOOL_C_INITIALIZER_ADDRESS_NONE ||
        initializer->address_reference != CTOOL_C_AST_NONE || initializer->address_addend != 0 ||
        initializer->first_element != CTOOL_C_AST_NONE || initializer->element_count != 0u) {
        return cir_invalid_unit(context, &initializer->location);
    }
    if (cir_type_is_value_scalar(context, initializer->type) == CTOOL_FALSE) {
        const ctool_c_type_node_t *type = cir_unwrapped_type(context, initializer->type);
        if (type == (const ctool_c_type_node_t *)0 || type->kind != CTOOL_C_TYPE_RECORD) {
            return cir_unsupported_initializer_leaf(
                context, &initializer->location,
                "CupidC IR lowering does not yet support this value type in "
                "automatic aggregate initializer lists");
        }
        status = cir_require_record_value(context, initializer->type, &initializer->location);
        if (status == CTOOL_OK) {
            status = cir_require_record_value(
                context, context->unit->expressions[initializer->expression].type,
                &initializer->location);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (cir_record_value_types_match(
                context, initializer->type,
                context->unit->expressions[initializer->expression].type) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &initializer->location);
        }
    } else if (cir_type_has_atomic_qualification(context, initializer->type) == CTOOL_TRUE) {
        return cir_unsupported_initializer_leaf(
            context, &initializer->location,
            "CupidC IR lowering does not yet support this value type in "
            "automatic aggregate initializer lists");
    }
    /* A bit-field has no address. Stop at its containing record. */
    if (field != CTOOL_C_AST_NONE) {
        destination = context->initializer_path[--path_count].parent_type;
    }
    status = cir_append_initializer_path(context, object, path_count, &initializer->location,
                                         &initializer->physical_location);
    base_depth = context->stack_depth;
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, initializer->expression, expression_depth);
    }
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 1u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 1u)) {
        return cir_invalid_unit(context, &initializer->location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &value);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (value.kind != CIR_STACK_VALUE || address.kind != CIR_STACK_ADDRESS ||
        address.type != destination ||
        (cir_type_is_value_scalar(context, initializer->type) == CTOOL_TRUE
             ? cir_scalar_value_types_match(context, initializer->type, value.type) == CTOOL_FALSE
             : cir_record_value_types_match(context, initializer->type, value.type) ==
                   CTOOL_FALSE)) {
        return cir_invalid_unit(context, &initializer->location);
    }
    if (field != CTOOL_C_AST_NONE) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_BIT_FIELD_STORE_VALUE, value.type, destination,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, field, 0u,
            &initializer->location, &initializer->physical_location, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_DISCARD, CTOOL_C_TYPE_NONE, value.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &initializer->location, &initializer->physical_location, (ctool_u32 *)0);
    }
    return cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_STORE, initializer->type, value.type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &initializer->location, &initializer->physical_location, (ctool_u32 *)0);
}

static ctool_status_t cir_lower_aggregate_initializer_list(cir_context_t *context,
                                                           const cir_initializer_object_t *object,
                                                           ctool_u32 initializer_index,
                                                           ctool_u32 depth,
                                                           ctool_u32 expression_depth) {
    const ctool_c_initializer_t *initializer;
    const ctool_c_type_node_t *parent;
    ctool_u32 edge_offset;
    ctool_u32 highest_subobject = 0u;
    if (initializer_index >= context->unit->initializer_count ||
        depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
        return cir_invalid_unit(context, object != (const cir_initializer_object_t *)0
                                             ? object->location
                                             : (const ctool_c_pp_location_t *)0);
    }
    initializer = &context->unit->initializers[initializer_index];
    parent = cir_unwrapped_type(context, initializer->type);
    if (initializer->kind != CTOOL_C_INITIALIZER_LIST || parent == (const ctool_c_type_node_t *)0 ||
        initializer->expression != CTOOL_C_AST_NONE || initializer->integer_bits != 0u ||
        initializer->string_bytes.data != (const ctool_u8 *)0 ||
        initializer->string_bytes.size != 0u ||
        initializer->address_kind != CTOOL_C_INITIALIZER_ADDRESS_NONE ||
        initializer->address_reference != CTOOL_C_AST_NONE || initializer->address_addend != 0 ||
        initializer->element_count == 0u || initializer->first_element == CTOOL_C_AST_NONE ||
        initializer->first_element > context->unit->initializer_element_count ||
        initializer->element_count >
            context->unit->initializer_element_count - initializer->first_element) {
        return cir_invalid_unit(context, &initializer->location);
    }
    if ((parent->kind == CTOOL_C_TYPE_ARRAY &&
         (parent->array_bound_kind != CTOOL_C_ARRAY_FIXED ||
          parent->referenced_type >= context->unit->graph.type_count)) ||
        (parent->kind == CTOOL_C_TYPE_RECORD &&
         ((parent->record_kind != CTOOL_C_RECORD_STRUCT &&
           parent->record_kind != CTOOL_C_RECORD_UNION) ||
          parent->record_complete == CTOOL_FALSE ||
          parent->first_member > context->unit->graph.member_count ||
          parent->member_count > context->unit->graph.member_count - parent->first_member ||
          (parent->record_kind == CTOOL_C_RECORD_UNION && initializer->element_count != 1u))) ||
        (parent->kind != CTOOL_C_TYPE_ARRAY && parent->kind != CTOOL_C_TYPE_RECORD)) {
        return cir_invalid_unit(context, &initializer->location);
    }
    /* A compound literal in a leaf starts its own path at depth zero. */
    cir_initializer_path_t previous_path = context->initializer_path[depth];
    for (edge_offset = 0u; edge_offset < initializer->element_count; edge_offset++) {
        const ctool_c_initializer_element_t *edge =
            &context->unit->initializer_elements[initializer->first_element + edge_offset];
        const ctool_c_initializer_t *child;
        ctool_u32 field = CTOOL_C_AST_NONE;
        cir_initializer_path_t *path = &context->initializer_path[depth];
        if (edge->initializer >= initializer_index) {
            return cir_invalid_unit(context, &initializer->location);
        }
        child = &context->unit->initializers[edge->initializer];
        if (edge->subobject > highest_subobject) {
            highest_subobject = edge->subobject;
        } else {
            for (ctool_u32 previous = 0u; previous < edge_offset; previous++) {
                if (context->unit->initializer_elements[initializer->first_element + previous]
                        .subobject == edge->subobject) {
                    return cir_invalid_unit(context, &initializer->location);
                }
            }
        }
        path->parent_type = initializer->type;
        path->subobject = edge->subobject;
        if (parent->kind == CTOOL_C_TYPE_ARRAY) {
            if (edge->subobject >= parent->element_count) {
                return cir_invalid_unit(context, &initializer->location);
            }
            path->kind = CIR_INITIALIZER_ARRAY_ELEMENT;
            path->child_type = parent->referenced_type;
        } else {
            const ctool_c_record_member_t *member;
            if (edge->subobject < parent->first_member ||
                edge->subobject - parent->first_member >= parent->member_count ||
                edge->subobject >= context->unit->layout.member_count) {
                return cir_invalid_unit(context, &initializer->location);
            }
            member = &context->unit->graph.members[edge->subobject];
            if (member->type >= context->unit->graph.type_count) {
                return cir_invalid_unit(context, &initializer->location);
            }
            if (member->is_bit_field == CTOOL_TRUE) {
                if (member->name.size == 0u || member->bit_width == 0u ||
                    child->kind != CTOOL_C_INITIALIZER_EXPRESSION) {
                    return cir_invalid_unit(context, &child->location);
                }
                if (cir_type_is_i32_integer(context, member->type) == CTOOL_FALSE ||
                    context->unit->layout.members[edge->subobject].size != 4u) {
                    return cir_unsupported_initializer_leaf(
                        context, &child->location,
                        "CupidC automatic bit-field initializers require a four-byte integer unit");
                }
                field = edge->subobject;
            }
            path->kind = CIR_INITIALIZER_RECORD_MEMBER;
            path->child_type = member->type;
        }
        if (child->type != path->child_type) {
            return cir_invalid_unit(context, &child->location);
        }
        if (child->kind == CTOOL_C_INITIALIZER_LIST) {
            ctool_status_t status = cir_lower_aggregate_initializer_list(
                context, object, edge->initializer, depth + 1u, expression_depth);
            if (status != CTOOL_OK) {
                return status;
            }
        } else if (child->kind == CTOOL_C_INITIALIZER_EXPRESSION) {
            ctool_status_t status = cir_lower_aggregate_initializer_leaf(
                context, object, child, depth + 1u, field, expression_depth);
            if (status != CTOOL_OK) {
                return status;
            }
        } else if (child->kind == CTOOL_C_INITIALIZER_STRING) {
            ctool_status_t status =
                cir_lower_string_initializer_leaf(context, object, edge->initializer, depth + 1u);
            if (status != CTOOL_OK) {
                return status;
            }
        } else {
            return cir_invalid_unit(context, &child->location);
        }
    }
    context->initializer_path[depth] = previous_path;
    return CTOOL_OK;
}

static ctool_status_t cir_lower_aggregate_initializer(cir_context_t *context,
                                                      const cir_initializer_object_t *object,
                                                      ctool_u32 initializer_index,
                                                      ctool_u32 expression_depth) {
    const ctool_c_initializer_t *initializer;
    cir_stack_entry_t address;
    ctool_status_t status;
    if (object == (const cir_initializer_object_t *)0 ||
        initializer_index >= context->unit->initializer_count) {
        return cir_invalid_unit(context, object != (const cir_initializer_object_t *)0
                                             ? object->location
                                             : (const ctool_c_pp_location_t *)0);
    }
    initializer = &context->unit->initializers[initializer_index];
    if (initializer->type != object->type) {
        return cir_invalid_unit(context, &initializer->location);
    }
    if (initializer->kind != CTOOL_C_INITIALIZER_LIST) {
        return cir_unsupported_type(context, &initializer->location);
    }
    status = cir_require_initializable_aggregate(context, object->type, &initializer->location);
    if (status == CTOOL_OK) {
        status = cir_append_initializer_object_address(context, object, &initializer->location,
                                                       &initializer->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (address.kind != CIR_STACK_ADDRESS || address.type != object->type) {
        return cir_invalid_unit(context, &initializer->location);
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_ZERO_OBJECT, object->type, object->type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &initializer->location, &initializer->physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_lower_aggregate_initializer_list(context, object, initializer_index, 0u,
                                                expression_depth);
}

static ctool_status_t cir_lower_string_initializer(cir_context_t *context,
                                                   const cir_initializer_object_t *object,
                                                   ctool_u32 initializer_index) {
    const ctool_c_initializer_t *initializer;
    cir_stack_entry_t address;
    ctool_status_t status;
    if (object == (const cir_initializer_object_t *)0 ||
        initializer_index >= context->unit->initializer_count) {
        return cir_invalid_unit(context, object != (const cir_initializer_object_t *)0
                                             ? object->location
                                             : (const ctool_c_pp_location_t *)0);
    }
    initializer = &context->unit->initializers[initializer_index];
    if (initializer->type != object->type || initializer->kind != CTOOL_C_INITIALIZER_STRING ||
        cir_type_is_character_array(context, object->type) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &initializer->location);
    }
    status = cir_require_initializable_aggregate(context, object->type, &initializer->location);
    if (status == CTOOL_OK) {
        status = cir_append_initializer_object_address(context, object, &initializer->location,
                                                       &initializer->physical_location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (address.kind != CIR_STACK_ADDRESS || address.type != object->type) {
        return cir_invalid_unit(context, &initializer->location);
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_ZERO_OBJECT, object->type, object->type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &initializer->location, &initializer->physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_lower_string_initializer_leaf(context, object, initializer_index, 0u);
}

static ctool_status_t cir_lower_expression_initializer(cir_context_t *context,
                                                       const cir_initializer_object_t *object,
                                                       const ctool_c_initializer_t *initializer,
                                                       ctool_u32 expression_limit,
                                                       ctool_u32 expression_depth) {
    cir_stack_entry_t address;
    cir_stack_entry_t value;
    ctool_u32 base_depth;
    ctool_status_t status;
    if (object == (const cir_initializer_object_t *)0 ||
        initializer == (const ctool_c_initializer_t *)0 ||
        initializer->kind != CTOOL_C_INITIALIZER_EXPRESSION || initializer->type != object->type ||
        initializer->expression >= context->unit->expression_count ||
        (expression_limit != CTOOL_C_AST_NONE && initializer->expression >= expression_limit) ||
        initializer->integer_bits != 0u || initializer->string_bytes.data != (const ctool_u8 *)0 ||
        initializer->string_bytes.size != 0u ||
        initializer->address_kind != CTOOL_C_INITIALIZER_ADDRESS_NONE ||
        initializer->address_reference != CTOOL_C_AST_NONE || initializer->address_addend != 0 ||
        initializer->first_element != CTOOL_C_AST_NONE || initializer->element_count != 0u) {
        return cir_invalid_unit(context, initializer != (const ctool_c_initializer_t *)0
                                             ? &initializer->location
                                         : object != (const cir_initializer_object_t *)0
                                             ? object->location
                                             : (const ctool_c_pp_location_t *)0);
    }
    if (cir_type_is_value_scalar(context, object->type) == CTOOL_TRUE) {
        if (cir_type_is_value_scalar(
                context, context->unit->expressions[initializer->expression].type) == CTOOL_FALSE ||
            cir_scalar_value_types_match(
                context, initializer->type,
                context->unit->expressions[initializer->expression].type) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &initializer->location);
        }
    } else {
        status = cir_require_record_value(context, object->type, &initializer->location);
        if (status == CTOOL_OK) {
            status = cir_require_record_value(
                context, context->unit->expressions[initializer->expression].type,
                &initializer->location);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (cir_record_value_types_match(
                context, object->type, context->unit->expressions[initializer->expression].type) ==
            CTOOL_FALSE) {
            return cir_invalid_unit(context, &initializer->location);
        }
    }
    status = cir_append_initializer_object_address(context, object, object->location,
                                                   object->physical_location);
    base_depth = context->stack_depth;
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, initializer->expression, expression_depth);
    }
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 1u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 1u)) {
        return cir_invalid_unit(context, &initializer->location);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &value);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (value.kind != CIR_STACK_VALUE || address.kind != CIR_STACK_ADDRESS ||
        address.type != object->type ||
        (cir_type_is_value_scalar(context, object->type) == CTOOL_TRUE
             ? cir_scalar_value_types_match(context, object->type, value.type) == CTOOL_FALSE
             : cir_record_value_types_match(context, object->type, value.type) == CTOOL_FALSE)) {
        return cir_invalid_unit(context, &initializer->location);
    }
    return cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_STORE, object->type, value.type,
                                  CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                                  CTOOL_C_AST_NONE, 0u, &initializer->location,
                                  &initializer->physical_location, (ctool_u32 *)0);
}

ctool_status_t cir_lower_compound_literal_expression(cir_context_t *context,
                                                            ctool_u32 expression_index,
                                                            const ctool_c_expression_t *expression,
                                                            ctool_u32 depth) {
    const ctool_c_type_layout_t *layout;
    const ctool_c_initializer_t *initializer;
    cir_initializer_object_t object;
    cir_initializer_object_t staging;
    cir_stack_entry_t destination;
    cir_stack_entry_t source;
    ctool_status_t status;
    if (expression->child_count != 0u || expression->first_child != CTOOL_C_AST_NONE ||
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        expression->conversion != CTOOL_C_CONVERSION_NONE ||
        expression->computation_type != CTOOL_C_TYPE_NONE || expression->integer_bits != 0u ||
        expression->string_bytes.data != (const ctool_u8 *)0 ||
        expression->string_bytes.size != 0u ||
        expression->reference >= context->unit->initializer_count ||
        expression->type >= context->unit->layout.type_count) {
        return cir_invalid_unit(context, &expression->location);
    }
    layout = &context->unit->layout.types[expression->type];
    initializer = &context->unit->initializers[expression->reference];
    if (initializer->type != expression->type || layout->is_object == CTOOL_FALSE ||
        layout->is_complete_object == CTOOL_FALSE || layout->size == 0u ||
        layout->alignment == 0u || (layout->alignment & (layout->alignment - 1u)) != 0u) {
        return cir_invalid_unit(context, &expression->location);
    }
    if ((cir_type_is_value_scalar(context, expression->type) == CTOOL_FALSE &&
         cir_type_is_complete_aggregate_object(context, expression->type) == CTOOL_FALSE) ||
        layout->alignment > 4u) {
        return cir_unsupported_type(context, &expression->location);
    }
    object.address_kind = CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_ADDRESS;
    object.reference = expression_index;
    object.type = expression->type;
    object.location = &expression->location;
    object.physical_location = &expression->physical_location;
    if (initializer->kind == CTOOL_C_INITIALIZER_LIST) {
        if (cir_type_is_complete_aggregate_object(context, expression->type) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &initializer->location);
        }
        staging = object;
        staging.address_kind = CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_STAGING_ADDRESS;
        status =
            cir_lower_aggregate_initializer(context, &staging, expression->reference, depth + 1u);
        if (status == CTOOL_OK) {
            status = cir_append_initializer_object_address(context, &object, &expression->location,
                                                           &expression->physical_location);
        }
        if (status == CTOOL_OK) {
            status = cir_append_initializer_object_address(context, &staging, &expression->location,
                                                           &expression->physical_location);
        }
        if (status == CTOOL_OK) {
            status = cir_pop(context, &source);
        }
        if (status == CTOOL_OK) {
            status = cir_pop(context, &destination);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (source.kind != CIR_STACK_ADDRESS || destination.kind != CIR_STACK_ADDRESS ||
            source.type != expression->type || destination.type != expression->type) {
            return cir_invalid_unit(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_COPY_OBJECT, expression->type, expression->type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    } else if (initializer->kind == CTOOL_C_INITIALIZER_EXPRESSION) {
        status = cir_lower_expression_initializer(context, &object, initializer, expression_index,
                                                  depth + 1u);
    } else if (initializer->kind == CTOOL_C_INITIALIZER_STRING) {
        status = cir_lower_string_initializer(context, &object, expression->reference);
    } else {
        return cir_invalid_unit(context, &initializer->location);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_append_initializer_object_address(context, &object, &expression->location,
                                                 &expression->physical_location);
}

ctool_status_t cir_validate_block_enumerator(cir_context_t *context, ctool_u32 binding_index,
                                                    ctool_u32 activation_expression,
                                                    ctool_u32 activation_initializer,
                                                    const ctool_c_pp_location_t *owner_location) {
    const ctool_c_block_binding_t *binding;
    const ctool_c_type_layout_t *enum_layout;
    if (binding_index >= context->unit->block_binding_count) {
        return cir_invalid_unit(context, owner_location);
    }
    binding = &context->unit->block_bindings[binding_index];
    if (binding->kind != CTOOL_C_BINDING_ENUMERATOR ||
        binding->implicit_function_declaration != CTOOL_FALSE ||
        binding->storage != CTOOL_C_STORAGE_NONE ||
        binding->type >= context->unit->layout.type_count ||
        binding->linkage_binding != CTOOL_C_AST_NONE || binding->initializer != CTOOL_C_AST_NONE ||
        binding->activation_expression != activation_expression ||
        binding->activation_initializer != activation_initializer ||
        (binding->integer_unsigned != CTOOL_FALSE && binding->integer_unsigned != CTOOL_TRUE)) {
        return cir_invalid_unit(context, &binding->location);
    }
    enum_layout = &context->unit->layout.types[binding->type];
    if (enum_layout->is_integer != CTOOL_TRUE || enum_layout->is_object != CTOOL_TRUE ||
        enum_layout->is_complete_object != CTOOL_TRUE ||
        (enum_layout->size != 4u && enum_layout->size != 8u) ||
        (enum_layout->size == 4u &&
         cir_i32_bits_are_canonical(binding->integer_bits, binding->integer_unsigned == CTOOL_FALSE
                                                               ? CTOOL_TRUE
                                                               : CTOOL_FALSE) == CTOOL_FALSE)) {
        return cir_invalid_unit(context, &binding->location);
    }
    return CTOOL_OK;
}

ctool_status_t
cir_validate_implicit_function_binding(cir_context_t *context, ctool_u32 binding_index,
                                       ctool_u32 activation_expression,
                                       const ctool_c_pp_location_t *owner_location) {
    const ctool_c_block_binding_t *binding;
    const ctool_c_binding_t *linked;
    const ctool_c_expression_t *identifier;
    const ctool_c_type_node_t *block_function;
    const ctool_c_type_node_t *result;
    ctool_bool compatible;
    if (binding_index >= context->unit->block_binding_count ||
        activation_expression >= context->unit->expression_count) {
        return cir_invalid_unit(context, owner_location);
    }
    binding = &context->unit->block_bindings[binding_index];
    if (binding->implicit_function_declaration != CTOOL_TRUE ||
        binding->kind != CTOOL_C_BINDING_FUNCTION || binding->storage != CTOOL_C_STORAGE_NONE ||
        binding->type >= context->unit->graph.type_count ||
        binding->linkage_binding >= context->unit->binding_count ||
        binding->initializer != CTOOL_C_AST_NONE || binding->integer_bits != 0ull ||
        binding->integer_unsigned != CTOOL_FALSE ||
        binding->activation_expression != activation_expression ||
        binding->activation_initializer != CTOOL_C_AST_NONE) {
        return cir_invalid_unit(context, &binding->location);
    }
    linked = &context->unit->bindings[binding->linkage_binding];
    identifier = &context->unit->expressions[activation_expression];
    block_function = cir_unwrapped_type(context, binding->type);
    result = block_function == (const ctool_c_type_node_t *)0
                 ? (const ctool_c_type_node_t *)0
                 : cir_unwrapped_type(context, block_function->referenced_type);
    compatible = linked->type < context->unit->graph.type_count
                     ? cir_types_compatible(context, binding->type, linked->type)
                     : CTOOL_FALSE;
    if (context->relation_status != CTOOL_OK) {
        return context->relation_status;
    }
    if (binding->name.size == 0u || linked->kind != CTOOL_C_BINDING_FUNCTION ||
        linked->linkage != CTOOL_C_LINKAGE_EXTERNAL ||
        (linked->file_scope_visible != CTOOL_FALSE && linked->file_scope_visible != CTOOL_TRUE) ||
        cir_string_equal(binding->name, linked->name) == CTOOL_FALSE ||
        block_function == (const ctool_c_type_node_t *)0 ||
        block_function->kind != CTOOL_C_TYPE_FUNCTION ||
        block_function->has_prototype != CTOOL_FALSE || block_function->variadic != CTOOL_FALSE ||
        block_function->parameter_count != 0u || result == (const ctool_c_type_node_t *)0 ||
        result->kind != CTOOL_C_TYPE_SIGNED_INT || compatible == CTOOL_FALSE ||
        identifier->kind != CTOOL_C_EXPRESSION_IDENTIFIER || identifier->type != binding->type ||
        identifier->reference != binding->linkage_binding) {
        return cir_invalid_unit(context, &binding->location);
    }
    return CTOOL_OK;
}

static ctool_bool cir_static_integer_representation_matches(const ctool_c_type_layout_t *left,
                                                            const ctool_c_type_layout_t *right) {
    return left->size == right->size && left->is_complete_object == right->is_complete_object &&
                   left->is_object == right->is_object && left->is_integer == right->is_integer &&
                   left->is_signed == right->is_signed
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_static_integer_wrapper_alignment_is_valid(const cir_context_t *context,
                                                                ctool_u32 type, ctool_u32 base,
                                                                ctool_u32 atomic_alignment) {
    ctool_u32 atomic_nodes = 0u;
    ctool_u32 scan = type;
    ctool_u32 traversed = 0u;
    for (;;) {
        const ctool_c_type_node_t *node;
        if (scan >= context->unit->graph.type_count || scan >= context->unit->layout.type_count) {
            return CTOOL_FALSE;
        }
        node = &context->unit->graph.types[scan];
        if ((node->qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u) {
            atomic_nodes++;
        }
        if (scan == base) {
            break;
        }
        if ((node->kind != CTOOL_C_TYPE_ALIGNED && node->kind != CTOOL_C_TYPE_QUALIFIED) ||
            node->referenced_type >= context->unit->graph.type_count ||
            node->referenced_type >= context->unit->layout.type_count ||
            traversed++ >= context->unit->graph.type_count) {
            return CTOOL_FALSE;
        }
        scan = node->referenced_type;
    }
    traversed = 0u;
    while (type != base) {
        const ctool_c_type_layout_t *layout;
        const ctool_c_type_layout_t *referenced_layout;
        const ctool_c_type_node_t *node;
        ctool_u32 expected_alignment;
        ctool_bool introduces_atomic;
        if (type >= context->unit->graph.type_count || type >= context->unit->layout.type_count) {
            return CTOOL_FALSE;
        }
        node = &context->unit->graph.types[type];
        if ((node->kind != CTOOL_C_TYPE_ALIGNED && node->kind != CTOOL_C_TYPE_QUALIFIED) ||
            node->referenced_type >= context->unit->graph.type_count ||
            node->referenced_type >= context->unit->layout.type_count) {
            return CTOOL_FALSE;
        }
        layout = &context->unit->layout.types[type];
        referenced_layout = &context->unit->layout.types[node->referenced_type];
        if (cir_static_integer_representation_matches(layout, referenced_layout) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
        if ((node->qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u) {
            if (atomic_nodes == 0u) {
                return CTOOL_FALSE;
            }
            atomic_nodes--;
        }
        introduces_atomic = (node->qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u && atomic_nodes == 0u
                                ? CTOOL_TRUE
                                : CTOOL_FALSE;
        if (node->kind == CTOOL_C_TYPE_ALIGNED) {
            if (node->explicit_alignment == 0u ||
                (node->explicit_alignment & (node->explicit_alignment - 1u)) != 0u) {
                return CTOOL_FALSE;
            }
            expected_alignment = node->explicit_alignment;
        } else {
            expected_alignment = referenced_layout->alignment;
        }
        if (introduces_atomic == CTOOL_TRUE && atomic_alignment > expected_alignment) {
            expected_alignment = atomic_alignment;
        }
        if (layout->alignment != expected_alignment) {
            return CTOOL_FALSE;
        }
        type = node->referenced_type;
        if (traversed++ >= context->unit->graph.type_count) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_bool cir_static_standard_integer_width(const cir_context_t *context, ctool_u32 type,
                                                    ctool_u32 *width_out) {
    const ctool_c_type_layout_t *base_layout;
    const ctool_c_type_layout_t *layout;
    const ctool_c_type_node_t *integer;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 alignment;
    ctool_u32 atomic_alignment;
    ctool_u32 base_alignment;
    ctool_u32 size;
    ctool_bool signed_value;
    if (type >= context->unit->layout.type_count ||
        cir_underlying_type(context, type, &base, &qualifiers, &integer) == CTOOL_FALSE ||
        base >= context->unit->layout.type_count) {
        return CTOOL_FALSE;
    }
    (void)qualifiers;
    switch (integer->kind) {
        case CTOOL_C_TYPE_BOOL:
            size = 1u;
            alignment = 1u;
            signed_value = CTOOL_FALSE;
            break;
        case CTOOL_C_TYPE_CHAR:
        case CTOOL_C_TYPE_SIGNED_CHAR:
            size = 1u;
            alignment = 1u;
            signed_value = CTOOL_TRUE;
            break;
        case CTOOL_C_TYPE_UNSIGNED_CHAR:
            size = 1u;
            alignment = 1u;
            signed_value = CTOOL_FALSE;
            break;
        case CTOOL_C_TYPE_SIGNED_SHORT:
            size = 2u;
            alignment = 2u;
            signed_value = CTOOL_TRUE;
            break;
        case CTOOL_C_TYPE_UNSIGNED_SHORT:
            size = 2u;
            alignment = 2u;
            signed_value = CTOOL_FALSE;
            break;
        case CTOOL_C_TYPE_SIGNED_INT:
        case CTOOL_C_TYPE_SIGNED_LONG:
            size = 4u;
            alignment = 4u;
            signed_value = CTOOL_TRUE;
            break;
        case CTOOL_C_TYPE_UNSIGNED_INT:
        case CTOOL_C_TYPE_UNSIGNED_LONG:
            size = 4u;
            alignment = 4u;
            signed_value = CTOOL_FALSE;
            break;
        case CTOOL_C_TYPE_SIGNED_LONG_LONG:
            size = 8u;
            alignment = 4u;
            signed_value = CTOOL_TRUE;
            break;
        case CTOOL_C_TYPE_UNSIGNED_LONG_LONG:
            size = 8u;
            alignment = 4u;
            signed_value = CTOOL_FALSE;
            break;
        default:
            return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[type];
    base_layout = &context->unit->layout.types[base];
    atomic_alignment = size == 8u ? 8u : alignment;
    base_alignment = alignment;
    if ((integer->qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u && atomic_alignment > base_alignment) {
        base_alignment = atomic_alignment;
    }
    if (cir_type_is_value_integer(context, type) == CTOOL_FALSE ||
        cir_type_is_value_integer(context, base) == CTOOL_FALSE ||
        cir_static_integer_representation_matches(layout, base_layout) == CTOOL_FALSE ||
        base_layout->size != size || base_layout->alignment != base_alignment ||
        base_layout->is_signed != signed_value ||
        cir_static_integer_wrapper_alignment_is_valid(context, type, base, atomic_alignment) ==
            CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    *width_out = integer->kind == CTOOL_C_TYPE_BOOL ? 1u : size * 8u;
    return CTOOL_TRUE;
}

ctool_bool
cir_static_integer_initializer_is_valid(const cir_context_t *context,
                                        const ctool_c_initializer_t *initializer) {
    const ctool_c_type_layout_t *base_layout;
    const ctool_c_type_layout_t *compatible_layout;
    const ctool_c_type_layout_t *layout;
    const ctool_c_type_node_t *integer;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_u32 atomic_alignment;
    ctool_u32 base_alignment;
    ctool_u32 width;
    ctool_u64 mask;
    if (initializer->kind != CTOOL_C_INITIALIZER_INTEGER ||
        initializer->type >= context->unit->layout.type_count ||
        cir_underlying_type(context, initializer->type, &base, &qualifiers, &integer) ==
            CTOOL_FALSE ||
        base >= context->unit->layout.type_count) {
        return CTOOL_FALSE;
    }
    (void)qualifiers;
    layout = &context->unit->layout.types[initializer->type];
    if (integer->kind == CTOOL_C_TYPE_ENUM) {
        if (integer->referenced_type >= context->unit->layout.type_count ||
            cir_static_standard_integer_width(context, integer->referenced_type, &width) ==
                CTOOL_FALSE ||
            cir_type_is_value_integer(context, initializer->type) == CTOOL_FALSE ||
            cir_type_is_value_integer(context, base) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
        base_layout = &context->unit->layout.types[base];
        compatible_layout = &context->unit->layout.types[integer->referenced_type];
        atomic_alignment = width == 64u ? 8u : compatible_layout->alignment;
        base_alignment = compatible_layout->alignment;
        if ((integer->qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u &&
            atomic_alignment > base_alignment) {
            base_alignment = atomic_alignment;
        }
        if (cir_static_integer_representation_matches(layout, base_layout) == CTOOL_FALSE ||
            cir_static_integer_representation_matches(base_layout, compatible_layout) ==
                CTOOL_FALSE ||
            base_layout->alignment != base_alignment ||
            cir_static_integer_wrapper_alignment_is_valid(context, initializer->type, base,
                                                          atomic_alignment) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    } else if (cir_static_standard_integer_width(context, initializer->type, &width) ==
               CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    mask = width == 64u ? ~(ctool_u64)0u : ((ctool_u64)1u << width) - 1u;
    return initializer->expression == CTOOL_C_AST_NONE &&
                   (initializer->integer_bits & ~mask) == 0ull &&
                   initializer->floating_high_bits == 0u &&
                   initializer->string_bytes.data == (const ctool_u8 *)0 &&
                   initializer->string_bytes.size == 0u &&
                   initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_NONE &&
                   initializer->address_reference == CTOOL_C_AST_NONE &&
                   initializer->address_addend == 0 &&
                   initializer->first_element == CTOOL_C_AST_NONE &&
                   initializer->element_count == 0u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool
cir_static_floating_initializer_is_valid(const cir_context_t *context,
                                         const ctool_c_initializer_t *initializer) {
    const ctool_c_type_layout_t *layout;
    const ctool_c_type_node_t *floating;
    ctool_u32 floating_base;
    ctool_u32 qualifiers;
    if (initializer->type >= context->unit->layout.type_count ||
        cir_underlying_type(context, initializer->type, &floating_base, &qualifiers, &floating) ==
            CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)floating_base;
    layout = &context->unit->layout.types[initializer->type];
    if (((qualifiers | floating->qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u ||
        !((floating->kind == CTOOL_C_TYPE_FLOAT && layout->size == 4u &&
           (initializer->integer_bits & 0xffffffff00000000ull) == 0ull &&
           initializer->floating_high_bits == 0u) ||
          (floating->kind == CTOOL_C_TYPE_DOUBLE && layout->size == 8u &&
           initializer->floating_high_bits == 0u) ||
          (floating->kind == CTOOL_C_TYPE_LONG_DOUBLE && layout->size == 12u &&
           cfront_decode_static_long_double_payload(
               initializer->integer_bits, initializer->floating_high_bits,
               (cfront_static_long_double_decoded_t *)0) == CTOOL_TRUE)) ||
        initializer->expression != CTOOL_C_AST_NONE ||
        initializer->string_bytes.data != (const ctool_u8 *)0 ||
        initializer->string_bytes.size != 0u ||
        initializer->address_kind != CTOOL_C_INITIALIZER_ADDRESS_NONE ||
        initializer->address_reference != CTOOL_C_AST_NONE || initializer->address_addend != 0 ||
        initializer->first_element != CTOOL_C_AST_NONE || initializer->element_count != 0u) {
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

ctool_status_t cir_validate_static_scalar_initializer_forest(cir_context_t *context,
                                                                    ctool_u32 initializer_index,
                                                                    ctool_u32 depth) {
    const ctool_c_initializer_t *initializer;
    ctool_u32 child_offset;
    if (initializer_index >= context->unit->initializer_count ||
        depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
        return cir_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    initializer = &context->unit->initializers[initializer_index];
    if ((initializer->kind == CTOOL_C_INITIALIZER_INTEGER &&
         cir_static_integer_initializer_is_valid(context, initializer) == CTOOL_FALSE) ||
        (initializer->kind != CTOOL_C_INITIALIZER_INTEGER &&
         initializer->kind != CTOOL_C_INITIALIZER_FLOATING &&
         initializer->floating_high_bits != 0u)) {
        return cir_invalid_unit(context, &initializer->location);
    }
    if (initializer->kind == CTOOL_C_INITIALIZER_FLOATING &&
        cir_static_floating_initializer_is_valid(context, initializer) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &initializer->location);
    }
    if (initializer->kind != CTOOL_C_INITIALIZER_LIST) {
        return CTOOL_OK;
    }
    if (initializer->first_element > context->unit->initializer_element_count ||
        initializer->element_count >
            context->unit->initializer_element_count - initializer->first_element) {
        return cir_invalid_unit(context, &initializer->location);
    }
    for (child_offset = 0u; child_offset < initializer->element_count; child_offset++) {
        ctool_u32 child =
            context->unit->initializer_elements[initializer->first_element + child_offset]
                .initializer;
        ctool_status_t status =
            cir_validate_static_scalar_initializer_forest(context, child, depth + 1u);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    return CTOOL_OK;
}

ctool_status_t cir_lower_declaration(cir_context_t *context,
                                            const ctool_c_statement_t *statement) {
    ctool_u32 binding_offset;
    for (binding_offset = 0u; binding_offset < statement->block_binding_count; binding_offset++) {
        const ctool_c_block_binding_t *binding;
        const ctool_c_type_layout_t *layout;
        const ctool_c_initializer_t *initializer;
        cir_initializer_object_t initializer_object;
        ctool_u32 binding_index = statement->first_block_binding + binding_offset;
        ctool_status_t status;
        if (binding_index >= context->unit->block_binding_count) {
            return cir_invalid_unit(context, &statement->location);
        }
        binding = &context->unit->block_bindings[binding_index];
        initializer_object.address_kind = CTOOL_C_IR_INSTRUCTION_LOCAL_ADDRESS;
        initializer_object.reference = binding_index;
        initializer_object.type = binding->type;
        initializer_object.location = &binding->location;
        initializer_object.physical_location = &binding->physical_location;
        if (binding->kind < CTOOL_C_BINDING_TYPEDEF || binding->kind > CTOOL_C_BINDING_ENUMERATOR ||
            binding->storage < CTOOL_C_STORAGE_NONE ||
            binding->storage > CTOOL_C_STORAGE_REGISTER ||
            (binding->implicit_function_declaration != CTOOL_FALSE &&
             binding->implicit_function_declaration != CTOOL_TRUE)) {
            return cir_invalid_unit(context, &binding->location);
        }
        if (binding->implicit_function_declaration == CTOOL_TRUE ||
            (binding->kind != CTOOL_C_BINDING_ENUMERATOR &&
             (binding->integer_bits != 0ull || binding->integer_unsigned != CTOOL_FALSE ||
              binding->activation_expression != CTOOL_C_AST_NONE ||
              binding->activation_initializer != CTOOL_C_AST_NONE))) {
            return cir_invalid_unit(context, &binding->location);
        }
        if (binding->kind == CTOOL_C_BINDING_ENUMERATOR) {
            status = cir_validate_block_enumerator(
                context, binding_index, binding->activation_expression,
                binding->activation_initializer, &statement->location);
            if (status != CTOOL_OK) {
                return status;
            }
            continue;
        }
        if (binding->kind == CTOOL_C_BINDING_TYPEDEF) {
            if (binding->storage != CTOOL_C_STORAGE_TYPEDEF ||
                binding->type >= context->unit->graph.type_count ||
                binding->linkage_binding != CTOOL_C_AST_NONE ||
                binding->initializer != CTOOL_C_AST_NONE) {
                return cir_invalid_unit(context, &binding->location);
            }
            continue;
        }
        if (binding->kind == CTOOL_C_BINDING_FUNCTION) {
            const ctool_c_binding_t *linked;
            const ctool_c_type_node_t *block_function;
            const ctool_c_type_node_t *linked_function;
            ctool_bool compatible;
            if ((binding->storage != CTOOL_C_STORAGE_NONE &&
                 binding->storage != CTOOL_C_STORAGE_EXTERN) ||
                binding->initializer != CTOOL_C_AST_NONE ||
                binding->type >= context->unit->graph.type_count ||
                binding->linkage_binding >= context->unit->binding_count) {
                return cir_invalid_unit(context, &binding->location);
            }
            linked = &context->unit->bindings[binding->linkage_binding];
            if (linked->type >= context->unit->graph.type_count) {
                return cir_invalid_unit(context, &binding->location);
            }
            block_function = cir_unwrapped_type(context, binding->type);
            linked_function = cir_unwrapped_type(context, linked->type);
            if (block_function == (const ctool_c_type_node_t *)0 ||
                linked_function == (const ctool_c_type_node_t *)0 ||
                block_function->kind != CTOOL_C_TYPE_FUNCTION ||
                linked_function->kind != CTOOL_C_TYPE_FUNCTION) {
                return cir_invalid_unit(context, &binding->location);
            }
            compatible = cir_types_compatible(context, binding->type, linked->type);
            if (context->relation_status != CTOOL_OK) {
                return context->relation_status;
            }
            if (linked->kind != CTOOL_C_BINDING_FUNCTION ||
                (linked->storage != CTOOL_C_STORAGE_NONE &&
                 linked->storage != CTOOL_C_STORAGE_EXTERN &&
                 linked->storage != CTOOL_C_STORAGE_STATIC) ||
                !((linked->storage == CTOOL_C_STORAGE_STATIC &&
                   linked->linkage == CTOOL_C_LINKAGE_INTERNAL) ||
                  ((linked->storage == CTOOL_C_STORAGE_NONE ||
                    linked->storage == CTOOL_C_STORAGE_EXTERN) &&
                   linked->linkage == CTOOL_C_LINKAGE_EXTERNAL)) ||
                (linked->file_scope_visible != CTOOL_FALSE &&
                 linked->file_scope_visible != CTOOL_TRUE) ||
                (linked->file_scope_visible == CTOOL_FALSE &&
                 linked->linkage != CTOOL_C_LINKAGE_EXTERNAL) ||
                cir_string_equal(binding->name, linked->name) == CTOOL_FALSE ||
                compatible == CTOOL_FALSE) {
                return cir_invalid_unit(context, &binding->location);
            }
            continue;
        }
        if (binding->kind != CTOOL_C_BINDING_OBJECT) {
            return cir_unsupported_statement(context, &binding->location);
        }
        if (binding->storage == CTOOL_C_STORAGE_EXTERN) {
            const ctool_c_binding_t *linked;
            ctool_bool compatible;
            if (binding->initializer != CTOOL_C_AST_NONE ||
                binding->type >= context->unit->graph.type_count ||
                binding->linkage_binding >= context->unit->binding_count) {
                return cir_invalid_unit(context, &binding->location);
            }
            linked = &context->unit->bindings[binding->linkage_binding];
            compatible = cir_types_compatible(context, binding->type, linked->type);
            if (context->relation_status != CTOOL_OK) {
                return context->relation_status;
            }
            if (linked->kind != CTOOL_C_BINDING_OBJECT ||
                linked->type >= context->unit->graph.type_count ||
                (linked->storage != CTOOL_C_STORAGE_NONE &&
                 linked->storage != CTOOL_C_STORAGE_EXTERN &&
                 linked->storage != CTOOL_C_STORAGE_STATIC) ||
                (linked->linkage != CTOOL_C_LINKAGE_INTERNAL &&
                 linked->linkage != CTOOL_C_LINKAGE_EXTERNAL) ||
                !((linked->storage == CTOOL_C_STORAGE_STATIC &&
                   linked->linkage == CTOOL_C_LINKAGE_INTERNAL) ||
                  ((linked->storage == CTOOL_C_STORAGE_NONE ||
                    linked->storage == CTOOL_C_STORAGE_EXTERN) &&
                   linked->linkage == CTOOL_C_LINKAGE_EXTERNAL)) ||
                (linked->file_scope_visible != CTOOL_FALSE &&
                 linked->file_scope_visible != CTOOL_TRUE) ||
                (linked->file_scope_visible == CTOOL_FALSE &&
                 linked->storage != CTOOL_C_STORAGE_EXTERN) ||
                cir_string_equal(binding->name, linked->name) == CTOOL_FALSE ||
                compatible == CTOOL_FALSE) {
                return cir_invalid_unit(context, &binding->location);
            }
            continue;
        }
        if (binding->storage != CTOOL_C_STORAGE_NONE && binding->storage != CTOOL_C_STORAGE_AUTO &&
            binding->storage != CTOOL_C_STORAGE_REGISTER &&
            binding->storage != CTOOL_C_STORAGE_STATIC) {
            return cir_unsupported_statement(context, &binding->location);
        }
        if (binding->linkage_binding != CTOOL_C_AST_NONE) {
            return cir_invalid_unit(context, &binding->location);
        }
        if (binding->type >= context->unit->layout.type_count) {
            return cir_invalid_unit(context, &binding->location);
        }
        layout = &context->unit->layout.types[binding->type];
        if (layout->is_complete_object == CTOOL_FALSE || layout->is_object == CTOOL_FALSE ||
            layout->size == 0u || layout->alignment == 0u ||
            (layout->alignment & (layout->alignment - 1u)) != 0u) {
            return cir_invalid_unit(context, &binding->location);
        }
        if (binding->storage == CTOOL_C_STORAGE_STATIC) {
            if (binding->initializer >= context->unit->initializer_count) {
                return cir_invalid_unit(context, &binding->location);
            }
            initializer = &context->unit->initializers[binding->initializer];
            if (initializer->type != binding->type ||
                initializer->kind < CTOOL_C_INITIALIZER_ZERO ||
                initializer->kind > CTOOL_C_INITIALIZER_FLOATING) {
                return cir_invalid_unit(context, &initializer->location);
            }
            status =
                cir_validate_static_scalar_initializer_forest(context, binding->initializer, 0u);
            if (status != CTOOL_OK) {
                return status;
            }
            continue;
        }
        if ((cir_type_is_value_scalar(context, binding->type) == CTOOL_FALSE &&
             cir_type_is_complete_aggregate_object(context, binding->type) == CTOOL_FALSE) ||
            layout->alignment > 4u) {
            return cir_unsupported_type(context, &binding->location);
        }
        if (binding->initializer == CTOOL_C_AST_NONE) {
            continue;
        }
        if (binding->initializer >= context->unit->initializer_count) {
            return cir_invalid_unit(context, &binding->location);
        }
        initializer = &context->unit->initializers[binding->initializer];
        if (cir_type_is_value_scalar(context, binding->type) == CTOOL_FALSE) {
            if (initializer->kind == CTOOL_C_INITIALIZER_LIST) {
                status = cir_lower_aggregate_initializer(context, &initializer_object,
                                                         binding->initializer, 0u);
            } else if (initializer->kind == CTOOL_C_INITIALIZER_STRING) {
                status = cir_lower_string_initializer(context, &initializer_object,
                                                      binding->initializer);
            } else if (initializer->kind == CTOOL_C_INITIALIZER_EXPRESSION) {
                status = cir_lower_expression_initializer(context, &initializer_object, initializer,
                                                          CTOOL_C_AST_NONE, 0u);
            } else {
                status = cir_invalid_unit(context, &initializer->location);
            }
            if (status != CTOOL_OK) {
                return status;
            }
            continue;
        }
        status = cir_lower_expression_initializer(context, &initializer_object, initializer,
                                                  CTOOL_C_AST_NONE, 0u);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    return CTOOL_OK;
}
