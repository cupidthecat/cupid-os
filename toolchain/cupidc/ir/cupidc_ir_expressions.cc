/**
 * @file cupidc_ir_expressions.cc
 * @brief Lower CupidC expressions and calls to IR.
 *
 * Dispatches typed expressions and lowers member access, calls, conditional
 * expressions, variadic builtins, and atomic operations.
 */

#define CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL
#include "cupidc_ir_internal.h"
#undef CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL

static ctool_bool cir_atomic_order_valid(ctool_c_expression_kind_t kind, ctool_u32 order) {
    if (order > 5u) {
        return CTOOL_FALSE;
    }
    if (kind == CTOOL_C_EXPRESSION_ATOMIC_LOAD) {
        return order == 0u || order == 1u || order == 2u || order == 5u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (kind == CTOOL_C_EXPRESSION_ATOMIC_STORE) {
        return order == 0u || order == 3u || order == 5u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

ctool_status_t cir_validate_atomic_expression_shape(
    cir_context_t *context, ctool_u32 expression_index, const ctool_c_expression_t *expression,
    ctool_u32 *pointer_child_out, ctool_u32 *value_child_out, ctool_u32 *object_type_out) {
    const ctool_u32 expected_children =
        expression->kind == CTOOL_C_EXPRESSION_ATOMIC_LOAD ? 1u : 2u;
    const ctool_c_type_node_t *pointer;
    const ctool_c_type_node_t *object;
    const ctool_c_type_layout_t *pointer_layout;
    const ctool_c_type_layout_t *object_layout;
    ctool_u32 pointer_child = CTOOL_C_AST_NONE;
    ctool_u32 value_child = CTOOL_C_AST_NONE;
    ctool_u32 pointer_base;
    ctool_u32 pointer_qualifiers;
    ctool_u32 object_base;
    ctool_u32 object_qualifiers;
    ctool_status_t status;
    if (expression->child_count != expected_children || expression->reference != CTOOL_C_AST_NONE ||
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        expression->conversion != CTOOL_C_CONVERSION_NONE ||
        expression->computation_type != CTOOL_C_TYPE_NONE || expression->semantic_flags != 0u ||
        expression->integer_bits > 5u ||
        cir_atomic_order_valid(expression->kind, (ctool_u32)expression->integer_bits) ==
            CTOOL_FALSE ||
        expression->string_bytes.data != (const ctool_u8 *)0 ||
        expression->string_bytes.size != 0u ||
        expression->first_block_binding != CTOOL_C_AST_NONE ||
        expression->block_binding_count != 0u || expression->block_binding_child_offset != 0u) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_expression_child(context, expression_index, expression, 0u, &pointer_child);
    if (status == CTOOL_OK && expected_children == 2u) {
        status = cir_expression_child(context, expression_index, expression, 1u, &value_child);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_underlying_type(context, context->unit->expressions[pointer_child].type, &pointer_base,
                            &pointer_qualifiers, &pointer) == CTOOL_FALSE ||
        pointer->kind != CTOOL_C_TYPE_POINTER || pointer_base >= context->unit->layout.type_count ||
        cir_underlying_type(context, pointer->referenced_type, &object_base, &object_qualifiers,
                            &object) == CTOOL_FALSE ||
        object_base >= context->unit->layout.type_count) {
        return cir_invalid_unit(context, &expression->location);
    }
    (void)pointer_qualifiers;
    object_qualifiers |= object->qualifiers;
    pointer_layout = &context->unit->layout.types[pointer_base];
    object_layout = &context->unit->layout.types[object_base];
    if (pointer_layout->is_object == CTOOL_FALSE ||
        pointer_layout->is_complete_object == CTOOL_FALSE || pointer_layout->size != 4u ||
        object_layout->is_integer == CTOOL_FALSE || object_layout->is_object == CTOOL_FALSE ||
        object_layout->is_complete_object == CTOOL_FALSE ||
        (object_layout->size != 1u && object_layout->size != 2u && object_layout->size != 4u) ||
        ((expression->kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_ADD ||
          expression->kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_OR) &&
         object->kind == CTOOL_C_TYPE_BOOL) ||
        (expression->kind != CTOOL_C_EXPRESSION_ATOMIC_LOAD &&
         (object_qualifiers & CTOOL_C_QUAL_CONST) != 0u) ||
        (expression->kind == CTOOL_C_EXPRESSION_ATOMIC_STORE
             ? cir_type_is_void(context, expression->type) == CTOOL_FALSE
             : cir_integer_value_types_match(context, object_base, expression->type) ==
                   CTOOL_FALSE) ||
        (value_child != CTOOL_C_AST_NONE &&
         cir_integer_value_types_match(
             context, object_base, context->unit->expressions[value_child].type) == CTOOL_FALSE)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (pointer_child_out != (ctool_u32 *)0) {
        *pointer_child_out = pointer_child;
    }
    if (value_child_out != (ctool_u32 *)0) {
        *value_child_out = value_child;
    }
    if (object_type_out != (ctool_u32 *)0) {
        *object_type_out = object_base;
    }
    return CTOOL_OK;
}

static ctool_bool cir_member_info_complete(const cir_member_info_t *info) {
    return (info->record_expression != (const ctool_c_expression_t *)0 &&
            info->member != (const ctool_c_record_member_t *)0 &&
            info->record_layout != (const ctool_c_type_layout_t *)0 &&
            info->member_type_layout != (const ctool_c_type_layout_t *)0 &&
            info->designator_layout != (const ctool_c_type_layout_t *)0 &&
            info->member_layout != (const ctool_c_member_layout_t *)0)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cir_validate_member(cir_context_t *context, ctool_u32 member_expression_index,
                                          const ctool_c_expression_t *member_expression,
                                          const ctool_c_pp_location_t *location,
                                          cir_member_info_t *info) {
    const ctool_c_type_node_t *record_node;
    const ctool_c_type_node_t *member_node;
    const ctool_c_type_node_t *designator_node;
    ctool_u32 record_base;
    ctool_u32 record_qualifiers;
    ctool_u32 designator_base;
    ctool_u32 designator_qualifiers;
    ctool_bool flexible_member;
    ctool_status_t status;
    cir_zero(info, (ctool_u32)sizeof(*info));
    if (member_expression->kind != CTOOL_C_EXPRESSION_MEMBER ||
        member_expression->child_count != 1u ||
        member_expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        member_expression->conversion != CTOOL_C_CONVERSION_NONE ||
        member_expression->computation_type != CTOOL_C_TYPE_NONE ||
        member_expression->reference >= context->unit->graph.member_count ||
        member_expression->reference >= context->unit->layout.member_count) {
        return cir_invalid_unit(context, location);
    }
    status = cir_expression_child(context, member_expression_index, member_expression, 0u,
                                  &info->record_child);
    if (status != CTOOL_OK) {
        return status;
    }
    info->record_expression = &context->unit->expressions[info->record_child];
    info->member = &context->unit->graph.members[member_expression->reference];
    if (cir_underlying_type(context, info->record_expression->type, &record_base,
                            &record_qualifiers, &record_node) == CTOOL_FALSE ||
        cir_underlying_type(context, info->member->type, &info->member_base,
                            &info->member_qualifiers, &member_node) == CTOOL_FALSE ||
        cir_underlying_type(context, member_expression->type, &designator_base,
                            &designator_qualifiers, &designator_node) == CTOOL_FALSE ||
        record_node->kind != CTOOL_C_TYPE_RECORD || record_node->record_complete == CTOOL_FALSE ||
        member_expression->reference < record_node->first_member ||
        member_expression->reference - record_node->first_member >= record_node->member_count ||
        info->member_base != designator_base ||
        designator_qualifiers !=
            (info->member_qualifiers | record_qualifiers | record_node->qualifiers)) {
        return cir_invalid_unit(context, location);
    }
    (void)member_node;
    (void)designator_node;
    if (record_base >= context->unit->layout.type_count ||
        info->member->type >= context->unit->layout.type_count ||
        member_expression->type >= context->unit->layout.type_count) {
        return cir_invalid_unit(context, location);
    }
    info->record_layout = &context->unit->layout.types[record_base];
    info->member_type_layout = &context->unit->layout.types[info->member->type];
    info->designator_layout = &context->unit->layout.types[member_expression->type];
    info->member_layout = &context->unit->layout.members[member_expression->reference];
    flexible_member =
        record_node->record_kind == CTOOL_C_RECORD_STRUCT && record_node->member_count > 1u &&
                member_expression->reference - record_node->first_member ==
                    record_node->member_count - 1u &&
                info->member->is_bit_field == CTOOL_FALSE &&
                cir_type_is_addressable_unspecified_array(context, info->member->type) ==
                    CTOOL_TRUE &&
                cir_type_is_addressable_unspecified_array(context, member_expression->type) ==
                    CTOOL_TRUE
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    if (info->record_layout->is_object == CTOOL_FALSE ||
        info->record_layout->is_complete_object == CTOOL_FALSE ||
        info->member_type_layout->is_object == CTOOL_FALSE ||
        (info->member_type_layout->is_complete_object == CTOOL_FALSE &&
         flexible_member == CTOOL_FALSE) ||
        info->designator_layout->is_object == CTOOL_FALSE ||
        (info->designator_layout->is_complete_object == CTOOL_FALSE &&
         flexible_member == CTOOL_FALSE) ||
        info->member_layout->size != info->member_type_layout->size ||
        info->designator_layout->size != info->member_type_layout->size ||
        info->member_layout->byte_offset > info->record_layout->size) {
        return cir_invalid_unit(context, location);
    }
    return CTOOL_OK;
}

ctool_status_t cir_lower_member_record_address(cir_context_t *context,
                                                      const cir_member_info_t *info,
                                                      const ctool_c_pp_location_t *location,
                                                      ctool_u32 depth) {
    cir_stack_entry_t address;
    ctool_status_t status = cir_lower_expression(context, info->record_child, depth + 1u);
    if (status == CTOOL_OK) {
        status = cir_pop(context, &address);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (address.kind != CIR_STACK_ADDRESS || address.type != info->record_expression->type) {
        return cir_invalid_unit(context, location);
    }
    return CTOOL_OK;
}

ctool_status_t
cir_require_represented_bit_field(cir_context_t *context, ctool_u32 member_expression_index,
                                  const ctool_c_expression_t *member_expression,
                                  ctool_u32 value_type, const ctool_c_pp_location_t *location,
                                  cir_member_info_t *info) {
    const ctool_c_type_node_t *value_node;
    const ctool_c_type_layout_t *value_layout;
    ctool_u32 value_base;
    ctool_u32 value_qualifiers;
    ctool_status_t status =
        cir_validate_member(context, member_expression_index, member_expression, location, info);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_member_info_complete(info) == CTOOL_FALSE) {
        return cir_invalid_unit(context, location);
    }
    if (cir_underlying_type(context, value_type, &value_base, &value_qualifiers, &value_node) ==
            CTOOL_FALSE ||
        info->member->is_bit_field != CTOOL_TRUE || info->member->bit_width == 0u ||
        info->member_base != value_base || value_qualifiers != 0u) {
        return cir_invalid_unit(context, location);
    }
    (void)value_node;
    if (value_type >= context->unit->layout.type_count) {
        return cir_invalid_unit(context, location);
    }
    value_layout = &context->unit->layout.types[value_type];
    if (value_layout->is_object == CTOOL_FALSE || value_layout->is_complete_object == CTOOL_FALSE ||
        value_layout->size != info->member_type_layout->size ||
        info->member_layout->bit_width != info->member->bit_width ||
        info->member_layout->bit_width == 0u || info->member_layout->size > 0xffffffffu / 8u ||
        info->member_layout->bit_offset >= info->member_layout->size * 8u ||
        info->member_layout->bit_width >
            info->member_layout->size * 8u - info->member_layout->bit_offset) {
        return cir_invalid_unit(context, location);
    }
    if (cir_type_has_atomic_qualification(context, member_expression->type) == CTOOL_TRUE ||
        info->member_layout->size > info->record_layout->size - info->member_layout->byte_offset) {
        return cir_unsupported_type(context, location);
    }
    if (cir_type_is_i32_integer(context, info->member->type) == CTOOL_FALSE ||
        cir_type_is_i32_integer(context, member_expression->type) == CTOOL_FALSE ||
        cir_type_is_i32_integer(context, value_type) == CTOOL_FALSE) {
        return cir_unsupported_type(context, location);
    }
    return CTOOL_OK;
}

ctool_status_t cir_lower_bit_field_load(cir_context_t *context,
                                               const ctool_c_expression_t *conversion,
                                               ctool_u32 member_expression_index,
                                               const ctool_c_expression_t *member_expression,
                                               ctool_u32 depth) {
    cir_member_info_t info;
    ctool_status_t status;
    if (conversion->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        conversion->computation_type != CTOOL_C_TYPE_NONE) {
        return cir_invalid_unit(context, &conversion->location);
    }
    status = cir_require_represented_bit_field(context, member_expression_index, member_expression,
                                               conversion->type, &conversion->location, &info);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cir_lower_member_record_address(context, &info, &conversion->location, depth);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_BIT_FIELD_LOAD, conversion->type,
        info.record_expression->type, CTOOL_C_EXPRESSION_OPERATOR_NONE,
        CTOOL_C_CONVERSION_LVALUE_TO_VALUE, member_expression->reference, 0u, &conversion->location,
        &conversion->physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, conversion->type);
}

ctool_status_t cir_lower_bit_field_store_value(cir_context_t *context,
                                                      const ctool_c_expression_t *assignment,
                                                      ctool_u32 member_expression_index,
                                                      const ctool_c_expression_t *member_expression,
                                                      ctool_u32 right_child, ctool_u32 depth) {
    cir_stack_entry_t address;
    cir_member_info_t info;
    cir_stack_entry_t value;
    ctool_u32 base_depth = context->stack_depth;
    ctool_status_t status =
        cir_require_represented_bit_field(context, member_expression_index, member_expression,
                                          assignment->type, &assignment->location, &info);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_scalar_value_types_match(context, member_expression->type, assignment->type) ==
            CTOOL_FALSE ||
        cir_scalar_value_types_match(context, context->unit->expressions[right_child].type,
                                     assignment->type) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &assignment->location);
    }
    status = cir_lower_member_record_address(context, &info, &assignment->location, depth);
    if (status == CTOOL_OK && context->stack_depth != base_depth) {
        return cir_invalid_unit(context, &assignment->location);
    }
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_ADDRESS, info.record_expression->type);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, right_child, depth + 1u);
    }
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, 2u) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + 2u)) {
        return cir_invalid_unit(context, &assignment->location);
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
    if (address.kind != CIR_STACK_ADDRESS || address.type != info.record_expression->type ||
        value.kind != CIR_STACK_VALUE ||
        cir_scalar_value_types_match(context, value.type, assignment->type) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &assignment->location);
    }
    status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_BIT_FIELD_STORE_VALUE,
                                    assignment->type, info.record_expression->type,
                                    CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                                    member_expression->reference, 0u, &assignment->location,
                                    &assignment->physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, assignment->type);
}

ctool_status_t
cir_require_bit_field_promotion_provenance(cir_context_t *context, ctool_u32 expression_index,
                                           const ctool_c_expression_t *expression, ctool_u32 child,
                                           ctool_u32 *bit_width_out) {
    const ctool_c_expression_t *load;
    const ctool_c_expression_t *member_expression;
    const ctool_c_record_member_t *member;
    const ctool_c_member_layout_t *member_layout;
    const ctool_c_type_node_t *source_type;
    ctool_u32 expected_type;
    ctool_u32 member_expression_index;
    ctool_u32 source_base;
    ctool_u32 source_qualifiers;
    ctool_status_t status;
    if (expression->conversion != CTOOL_C_CONVERSION_INTEGER_PROMOTION ||
        expression->reference >= context->unit->graph.member_count ||
        expression->reference >= context->unit->layout.member_count || child >= expression_index ||
        child >= context->unit->expression_count) {
        return cir_invalid_unit(context, &expression->location);
    }
    load = &context->unit->expressions[child];
    if (load->kind != CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION ||
        load->conversion != CTOOL_C_CONVERSION_LVALUE_TO_VALUE ||
        load->reference != CTOOL_C_AST_NONE || load->child_count != 1u) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_expression_child(context, child, load, 0u, &member_expression_index);
    if (status != CTOOL_OK) {
        return status;
    }
    if (member_expression_index >= child) {
        return cir_invalid_unit(context, &expression->location);
    }
    member_expression = &context->unit->expressions[member_expression_index];
    member = &context->unit->graph.members[expression->reference];
    member_layout = &context->unit->layout.members[expression->reference];
    if (cir_underlying_type(context, load->type, &source_base, &source_qualifiers, &source_type) ==
        CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    (void)source_base;
    (void)source_qualifiers;
    if (source_type->kind == CTOOL_C_TYPE_ENUM &&
        cir_underlying_type(context, source_type->referenced_type, &source_base, &source_qualifiers,
                            &source_type) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (member_expression->kind != CTOOL_C_EXPRESSION_MEMBER ||
        member_expression->reference != expression->reference ||
        member->is_bit_field != CTOOL_TRUE || member->bit_width == 0u || member->bit_width >= 32u ||
        member_layout->bit_width != member->bit_width ||
        source_type->kind != CTOOL_C_TYPE_UNSIGNED_INT ||
        cir_unwrapped_type(context, load->type) != cir_unwrapped_type(context, member->type) ||
        cir_represented_bit_field_promotion_type(context, load->type, member->bit_width,
                                                 &expected_type) == CTOOL_FALSE ||
        expected_type != expression->type) {
        return cir_invalid_unit(context, &expression->location);
    }
    *bit_width_out = member->bit_width;
    return CTOOL_OK;
}

static ctool_status_t cir_lower_member(cir_context_t *context, ctool_u32 expression_index,
                                       const ctool_c_expression_t *expression, ctool_u32 depth) {
    cir_stack_entry_t record;
    cir_member_info_t info;
    ctool_status_t status;
    status =
        cir_validate_member(context, expression_index, expression, &expression->location, &info);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_member_info_complete(&info) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (info.member->is_bit_field == CTOOL_TRUE) {
        return cir_unsupported_expression(context, &expression->location);
    }
    if (info.member->bit_width != 0u || info.member_layout->bit_width != 0u ||
        info.member_layout->size > info.record_layout->size - info.member_layout->byte_offset) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_lower_expression(context, info.record_child, depth + 1u);
    if (status == CTOOL_OK) {
        status = cir_pop(context, &record);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (record.type != info.record_expression->type ||
        (record.kind != CIR_STACK_ADDRESS &&
         (record.kind != CIR_STACK_VALUE ||
          cir_type_is_record_value(context, record.type) == CTOOL_FALSE))) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (record.kind == CIR_STACK_VALUE &&
        cir_type_is_value_scalar(context, expression->type) == CTOOL_FALSE) {
        return cir_unsupported_type(context, &expression->location);
    }
    status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_MEMBER_ADDRESS,
                                    expression->type, info.record_expression->type,
                                    CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                                    expression->reference, 0u, &expression->location,
                                    &expression->physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cir_push(context, CIR_STACK_ADDRESS, expression->type);
    if (status != CTOOL_OK || record.kind == CIR_STACK_ADDRESS) {
        return status;
    }
    status = cir_pop(context, &record);
    if (status != CTOOL_OK || record.kind != CIR_STACK_ADDRESS || record.type != expression->type) {
        return status == CTOOL_OK ? cir_invalid_unit(context, &expression->location) : status;
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_LOAD, expression->type, expression->type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_LVALUE_TO_VALUE, CTOOL_C_AST_NONE, 0u,
        &expression->location, &expression->physical_location, (ctool_u32 *)0);
    return status == CTOOL_OK ? cir_push(context, CIR_STACK_VALUE, expression->type) : status;
}

static ctool_status_t cir_lower_conditional(cir_context_t *context, ctool_u32 expression_index,
                                            const ctool_c_expression_t *expression,
                                            ctool_u32 depth) {
    cir_stack_entry_t condition;
    cir_stack_entry_t when_nonzero;
    cir_stack_entry_t when_zero;
    ctool_u32 children[3];
    ctool_u32 branch;
    ctool_u32 jump;
    ctool_u32 base_depth;
    ctool_status_t status;
    ctool_u32 index;
    for (index = 0u; index < 3u; index++) {
        status =
            cir_expression_child(context, expression_index, expression, index, &children[index]);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    status = cir_lower_expression(context, children[0], depth + 1u);
    if (status == CTOOL_OK) {
        status = cir_pop(context, &condition);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (condition.kind != CIR_STACK_VALUE ||
        cir_type_is_truth_scalar(context, condition.type) == CTOOL_FALSE) {
        return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
                                &expression->location,
                                "CupidC IR lowering does not yet support this value type");
    }
    if (cir_type_is_value_scalar(context, expression->type) == CTOOL_FALSE) {
        status = cir_require_record_value(context, expression->type, &expression->location);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    base_depth = context->stack_depth;
    status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO, CTOOL_C_TYPE_NONE,
                                    condition.type, CTOOL_C_EXPRESSION_OPERATOR_NONE,
                                    CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
                                    &expression->location, &expression->physical_location, &branch);
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, children[1], depth + 1u);
    }
    if (status == CTOOL_OK && context->stack_depth != base_depth + 1u) {
        status = CTOOL_ERR_INTERNAL;
    }
    if (status == CTOOL_OK) {
        when_nonzero = context->stack[context->stack_depth - 1u];
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, &jump);
    }
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, branch, cir_function_offset(context));
    }
    if (status != CTOOL_OK) {
        return status;
    }
    context->stack_depth = base_depth;
    status = cir_lower_expression(context, children[2], depth + 1u);
    if (status == CTOOL_OK && context->stack_depth != base_depth + 1u) {
        status = CTOOL_ERR_INTERNAL;
    }
    if (status == CTOOL_OK) {
        when_zero = context->stack[context->stack_depth - 1u];
        if (when_nonzero.kind != CIR_STACK_VALUE || when_zero.kind != CIR_STACK_VALUE) {
            status = cir_invalid_unit(context, &expression->location);
        } else if (cir_type_is_record_value(context, expression->type) == CTOOL_TRUE) {
            status = cir_require_record_value(context, when_nonzero.type, &expression->location);
            if (status == CTOOL_OK) {
                status =
                    cir_require_record_value(context, when_zero.type, &expression->location);
            }
            if (status == CTOOL_OK &&
                (cir_record_value_types_match(context, expression->type, when_nonzero.type) ==
                     CTOOL_FALSE ||
                 cir_record_value_types_match(context, expression->type, when_zero.type) ==
                     CTOOL_FALSE)) {
                status = cir_invalid_unit(context, &expression->location);
            }
            if (status == CTOOL_OK) {
                context->stack[context->stack_depth - 1u].type = expression->type;
            }
        } else if ((when_nonzero.type != expression->type &&
                    cir_pointer_value_types_match(context, expression->type, when_nonzero.type) ==
                        CTOOL_FALSE) ||
                   (when_zero.type != expression->type &&
                    cir_pointer_value_types_match(context, expression->type, when_zero.type) ==
                        CTOOL_FALSE)) {
            status = cir_invalid_unit(context, &expression->location);
        } else {
            context->stack[context->stack_depth - 1u].type = expression->type;
        }
    }
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, jump, cir_function_offset(context));
    }
    return status;
}

static ctool_status_t cir_lower_call(cir_context_t *context, ctool_u32 expression_index,
                                     const ctool_c_expression_t *expression, ctool_u32 depth) {
    const ctool_c_expression_t *callee;
    const ctool_c_expression_t *identifier = (const ctool_c_expression_t *)0;
    const ctool_c_binding_t *binding = (const ctool_c_binding_t *)0;
    const ctool_c_type_node_t *pointer_type;
    const ctool_c_type_node_t *function_type;
    ctool_u32 callee_index;
    ctool_u32 identifier_index = CTOOL_C_AST_NONE;
    ctool_u32 base_depth = context->stack_depth;
    ctool_u32 argument_base;
    ctool_u32 argument_count;
    ctool_u32 first_argument_type;
    ctool_u32 argument;
    ctool_bool direct = CTOOL_FALSE;
    ctool_status_t status;
    status = cir_expression_child(context, expression_index, expression, 0u, &callee_index);
    if (status != CTOOL_OK) {
        return status;
    }
    callee = &context->unit->expressions[callee_index];
    pointer_type = cir_unwrapped_type(context, callee->type);
    if (pointer_type == (const ctool_c_type_node_t *)0 ||
        pointer_type->kind != CTOOL_C_TYPE_POINTER ||
        pointer_type->referenced_type >= context->unit->graph.type_count) {
        return cir_invalid_unit(context, &expression->location);
    }
    function_type = cir_unwrapped_type(context, pointer_type->referenced_type);
    if (function_type == (const ctool_c_type_node_t *)0 ||
        cir_type_is_i32_function_pointer(context, callee->type) == CTOOL_FALSE ||
        function_type->kind != CTOOL_C_TYPE_FUNCTION ||
        function_type->referenced_type != expression->type ||
        function_type->first_parameter > context->unit->graph.parameter_type_count ||
        function_type->parameter_count >
            context->unit->graph.parameter_type_count - function_type->first_parameter ||
        expression->child_count == 0u) {
        return cir_invalid_unit(context, &expression->location);
    }
    argument_count = expression->child_count - 1u;
    if ((function_type->has_prototype == CTOOL_TRUE &&
         (argument_count < function_type->parameter_count ||
          (function_type->variadic == CTOOL_FALSE &&
           argument_count != function_type->parameter_count))) ||
        (function_type->has_prototype == CTOOL_FALSE &&
         (function_type->parameter_count != 0u || function_type->variadic == CTOOL_TRUE))) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (callee->kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION &&
        callee->conversion == CTOOL_C_CONVERSION_FUNCTION_TO_POINTER) {
        if (callee->child_count != 1u) {
            return cir_invalid_unit(context, &callee->location);
        }
        status = cir_expression_child(context, callee_index, callee, 0u, &identifier_index);
        if (status != CTOOL_OK) {
            return status;
        }
        identifier = &context->unit->expressions[identifier_index];
        if (identifier->kind == CTOOL_C_EXPRESSION_IDENTIFIER) {
            ctool_bool compatible;
            if (identifier->child_count != 0u ||
                identifier->reference >= context->unit->binding_count ||
                identifier->type >= context->unit->graph.type_count ||
                pointer_type->referenced_type != identifier->type) {
                return cir_invalid_unit(context, &identifier->location);
            }
            binding = &context->unit->bindings[identifier->reference];
            if (binding->kind != CTOOL_C_BINDING_FUNCTION ||
                binding->type >= context->unit->graph.type_count) {
                return cir_invalid_unit(context, &identifier->location);
            }
            compatible = cir_types_compatible(context, binding->type, identifier->type);
            if (context->relation_status != CTOOL_OK) {
                return context->relation_status;
            }
            if (compatible == CTOOL_FALSE) {
                return cir_invalid_unit(context, &identifier->location);
            }
            direct = CTOOL_TRUE;
        }
    }
    if (cir_type_is_void(context, expression->type) == CTOOL_FALSE &&
        cir_type_is_value_scalar(context, expression->type) == CTOOL_FALSE) {
        if (cir_type_is_record_candidate(context, expression->type) == CTOOL_FALSE) {
            return cir_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_ABI, &expression->location,
                "CupidC IR lowering supports calls with "
                "represented scalar or record arguments and void, scalar, or "
                "record results");
        }
        status = cir_require_record_value(context, expression->type, &expression->location);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (direct == CTOOL_FALSE) {
        status = cir_lower_expression(context, callee_index, depth + 1u);
        if (status != CTOOL_OK) {
            return status;
        }
        if (context->stack_depth != base_depth + 1u ||
            context->stack[base_depth].kind != CIR_STACK_VALUE ||
            cir_pointer_value_types_match(context, callee->type, context->stack[base_depth].type) ==
                CTOOL_FALSE) {
            return cir_invalid_unit(context, &callee->location);
        }
    }
    argument_base = base_depth + (direct == CTOOL_TRUE ? 0u : 1u);
    for (argument = 0u; argument < argument_count; argument++) {
        ctool_u32 child;
        ctool_u32 argument_type = CTOOL_C_TYPE_NONE;
        ctool_bool undeclared_parameter_argument =
            argument >= function_type->parameter_count ? CTOOL_TRUE : CTOOL_FALSE;
        if (undeclared_parameter_argument == CTOOL_FALSE) {
            argument_type =
                context->unit->graph.parameter_types[function_type->first_parameter + argument];
        }
        status = cir_expression_child(context, expression_index, expression, argument + 1u, &child);
        if (status != CTOOL_OK) {
            return status;
        }
        if (undeclared_parameter_argument == CTOOL_TRUE) {
            const ctool_c_expression_t *argument_expression = &context->unit->expressions[child];
            const ctool_c_type_layout_t *layout =
                argument_expression->type < context->unit->layout.type_count
                    ? &context->unit->layout.types[argument_expression->type]
                    : (const ctool_c_type_layout_t *)0;
            if (layout == (const ctool_c_type_layout_t *)0) {
                return cir_invalid_unit(context, &argument_expression->location);
            }
            if ((cir_type_is_value_scalar(context, argument_expression->type) == CTOOL_FALSE &&
                 cir_type_is_record_candidate(context, argument_expression->type) == CTOOL_FALSE) ||
                cir_type_has_atomic_qualification(context, argument_expression->type) ==
                    CTOOL_TRUE) {
                return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_ABI,
                                        &argument_expression->location,
                                        "CupidC IR lowering supports arguments without declared "
                                        "parameter types only for represented scalar or record values");
            }
            if (cir_type_is_floating_value(context, argument_expression->type) == CTOOL_TRUE &&
                layout->size <= 4u) {
                return cir_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_ABI,
                    &argument_expression->location,
                    "CupidC IR lowering requires float-to-double promotion before "
                    "an argument without a declared parameter type");
            }
            if (cir_type_is_represented_integer(context, argument_expression->type) == CTOOL_TRUE &&
                layout->size < 4u) {
                return cir_invalid_unit(context, &argument_expression->location);
            }
            argument_type = argument_expression->type;
        }
        if (argument_type >= context->unit->graph.type_count) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (cir_type_is_value_scalar(context, argument_type) == CTOOL_FALSE) {
            if (cir_type_is_record_candidate(context, argument_type) == CTOOL_FALSE) {
                return cir_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_ABI, &expression->location,
                    "CupidC IR lowering supports calls with "
                    "represented scalar or record arguments and void, scalar, or "
                    "record results");
            }
            status = cir_require_record_value(context, argument_type, &expression->location);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        status = cir_lower_expression(context, child, depth + 1u);
        if (status != CTOOL_OK) {
            return status;
        }
        if (context->stack_depth != argument_base + argument + 1u ||
            context->stack[argument_base + argument].kind != CIR_STACK_VALUE ||
            (cir_type_is_value_scalar(context, argument_type) == CTOOL_TRUE
                 ? (context->stack[argument_base + argument].type != argument_type &&
                    cir_scalar_value_types_match(context, argument_type,
                                                 context->stack[argument_base + argument].type) ==
                        CTOOL_FALSE)
                 : cir_record_value_types_match(context, argument_type,
                                                   context->stack[argument_base + argument].type) ==
                       CTOOL_FALSE)) {
            return cir_invalid_unit(context, &expression->location);
        }
    }
    first_argument_type = context->argument_type_count;
    for (argument = 0u; argument < argument_count; argument++) {
        status = cir_append_argument_type(context, context->stack[argument_base + argument].type);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    context->stack_depth = base_depth;
    {
        ctool_u32 instruction_index;
        status = cir_append_instruction(
            context,
            direct == CTOOL_TRUE ? CTOOL_C_IR_INSTRUCTION_CALL_DIRECT
                                 : CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT,
            expression->type, direct == CTOOL_TRUE ? identifier->type : callee->type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
            direct == CTOOL_TRUE ? identifier->reference : CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, &instruction_index);
        if (status == CTOOL_OK && context->instructions != (ctool_c_ir_instruction_t *)0) {
            context->instructions[instruction_index].argument_count = argument_count;
            context->instructions[instruction_index].first_argument_type = first_argument_type;
        }
    }
    if (status != CTOOL_OK || cir_type_is_void(context, expression->type) == CTOOL_TRUE) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, expression->type);
}

static ctool_bool cir_variadic_cursor_type(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *pointer;
    const ctool_c_type_node_t *character;
    ctool_u32 pointer_base;
    ctool_u32 pointer_qualifiers;
    ctool_u32 character_base;
    ctool_u32 character_qualifiers;
    if (type >= context->unit->layout.type_count ||
        cir_underlying_type(context, type, &pointer_base, &pointer_qualifiers, &pointer) ==
            CTOOL_FALSE ||
        pointer->kind != CTOOL_C_TYPE_POINTER ||
        pointer->referenced_type >= context->unit->graph.type_count ||
        cir_underlying_type(context, pointer->referenced_type, &character_base,
                            &character_qualifiers, &character) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)pointer_base;
    (void)character_base;
    return character->kind == CTOOL_C_TYPE_CHAR &&
                   ((pointer_qualifiers | pointer->qualifiers) & CTOOL_C_QUAL_CONST) == 0u &&
                   (character_qualifiers | character->qualifiers) == 0u &&
                   context->unit->layout.types[type].is_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].is_complete_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].size == 4u &&
                   cir_type_has_atomic_qualification(context, type) == CTOOL_FALSE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_variadic_argument_type(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cir_unwrapped_type(context, type);
    const ctool_c_type_layout_t *layout;
    if (node == (const ctool_c_type_node_t *)0 || type >= context->unit->layout.type_count ||
        cir_type_has_atomic_qualification(context, type) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[type];
    if (layout->is_object == CTOOL_FALSE || layout->is_complete_object == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (node->kind == CTOOL_C_TYPE_POINTER) {
        return layout->size == 4u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (node->kind == CTOOL_C_TYPE_DOUBLE || node->kind == CTOOL_C_TYPE_LONG_DOUBLE) {
        return ((node->kind == CTOOL_C_TYPE_DOUBLE && layout->size == 8u) ||
                (node->kind == CTOOL_C_TYPE_LONG_DOUBLE && layout->size == 12u))
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    return layout->is_integer == CTOOL_TRUE && (layout->size == 4u || layout->size == 8u) &&
                   (node->kind == CTOOL_C_TYPE_SIGNED_INT ||
                    node->kind == CTOOL_C_TYPE_UNSIGNED_INT ||
                    node->kind == CTOOL_C_TYPE_SIGNED_LONG ||
                    node->kind == CTOOL_C_TYPE_UNSIGNED_LONG ||
                    node->kind == CTOOL_C_TYPE_SIGNED_LONG_LONG ||
                    node->kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG ||
                    node->kind == CTOOL_C_TYPE_ENUM)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cir_lower_variadic_cursor_address(cir_context_t *context, ctool_u32 child,
                                                        ctool_u32 depth,
                                                        const ctool_c_pp_location_t *location,
                                                        cir_stack_entry_t *address_out) {
    const ctool_c_expression_t *cursor;
    ctool_u32 base_depth = context->stack_depth;
    ctool_status_t status;
    if (child >= context->unit->expression_count) {
        return cir_invalid_unit(context, location);
    }
    cursor = &context->unit->expressions[child];
    if (cir_variadic_cursor_type(context, cursor->type) == CTOOL_FALSE) {
        return cir_invalid_unit(context, location);
    }
    status = cir_lower_expression(context, child, depth + 1u);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_add_overflows(base_depth, 1u) == CTOOL_TRUE ||
        context->stack_depth != base_depth + 1u) {
        return cir_invalid_unit(context, location);
    }
    status = cir_pop(context, address_out);
    if (status != CTOOL_OK || address_out->kind != CIR_STACK_ADDRESS ||
        address_out->type != cursor->type) {
        return cir_invalid_unit(context, location);
    }
    return CTOOL_OK;
}

static ctool_status_t cir_lower_variadic_builtin(cir_context_t *context, ctool_u32 expression_index,
                                                 const ctool_c_expression_t *expression,
                                                 ctool_u32 depth) {
    cir_stack_entry_t address = {CIR_STACK_VALUE, CTOOL_C_TYPE_NONE};
    ctool_u32 cursor_child;
    ctool_u32 expected_children = expression->kind == CTOOL_C_EXPRESSION_VARIADIC_START ||
                                          expression->kind == CTOOL_C_EXPRESSION_VARIADIC_COPY
                                      ? 2u
                                      : 1u;
    ctool_status_t status;
    if (expression->child_count != expected_children || expression->reference != CTOOL_C_AST_NONE ||
        expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        expression->conversion != CTOOL_C_CONVERSION_NONE ||
        expression->computation_type != CTOOL_C_TYPE_NONE || expression->integer_bits != 0u ||
        expression->string_bytes.data != (const ctool_u8 *)0 ||
        expression->string_bytes.size != 0u ||
        ((expression->kind == CTOOL_C_EXPRESSION_VARIADIC_ARGUMENT) !=
         (cir_type_is_void(context, expression->type) == CTOOL_FALSE))) {
        return cir_invalid_unit(context, &expression->location);
    }
    status = cir_expression_child(context, expression_index, expression, 0u, &cursor_child);
    if (status != CTOOL_OK) {
        return status;
    }
    if (expression->kind == CTOOL_C_EXPRESSION_VARIADIC_START) {
        const ctool_c_expression_t *last;
        ctool_u32 last_child;
        ctool_u32 expected_last;
        if (context->function_variadic == CTOOL_FALSE || context->function_parameter_count == 0u ||
            cir_add_overflows(context->function_first_parameter,
                              context->function_parameter_count - 1u) == CTOOL_TRUE) {
            return cir_invalid_unit(context, &expression->location);
        }
        expected_last = context->function_first_parameter + context->function_parameter_count - 1u;
        status = cir_expression_child(context, expression_index, expression, 1u, &last_child);
        if (status != CTOOL_OK) {
            return status;
        }
        last = &context->unit->expressions[last_child];
        if (last->kind != CTOOL_C_EXPRESSION_PARAMETER || last->child_count != 0u ||
            last->first_child != CTOOL_C_AST_NONE ||
            last->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            last->conversion != CTOOL_C_CONVERSION_NONE ||
            last->computation_type != CTOOL_C_TYPE_NONE || last->integer_bits != 0u ||
            last->string_bytes.data != (const ctool_u8 *)0 || last->string_bytes.size != 0u ||
            last->reference != expected_last || expected_last >= context->unit->parameter_count ||
            last->type != context->unit->parameters[expected_last].type) {
            return cir_invalid_unit(context, &expression->location);
        }
        status = cir_lower_variadic_cursor_address(context, cursor_child, depth,
                                                   &expression->location, &address);
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_VARIADIC_START, CTOOL_C_TYPE_NONE, address.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, expected_last, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_VARIADIC_COPY) {
        const ctool_c_expression_t *source;
        cir_stack_entry_t value;
        ctool_u32 source_child;
        ctool_u32 base_depth = context->stack_depth;
        status = cir_expression_child(context, expression_index, expression, 1u, &source_child);
        if (status != CTOOL_OK) {
            return status;
        }
        source = &context->unit->expressions[source_child];
        if (source->kind != CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION ||
            source->conversion != CTOOL_C_CONVERSION_LVALUE_TO_VALUE ||
            cir_variadic_cursor_type(context, source->type) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &expression->location);
        }
        status = cir_lower_variadic_cursor_address(context, cursor_child, depth,
                                                   &expression->location, &address);
        if (status == CTOOL_OK) {
            status = cir_push(context, address.kind, address.type);
        }
        if (status == CTOOL_OK) {
            status = cir_lower_expression(context, source_child, depth + 1u);
        }
        if (status == CTOOL_OK && (cir_add_overflows(base_depth, 2u) == CTOOL_TRUE ||
                                   context->stack_depth != base_depth + 2u)) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (status == CTOOL_OK) {
            status = cir_pop(context, &value);
        }
        if (status == CTOOL_OK) {
            status = cir_pop(context, &address);
        }
        if (status != CTOOL_OK || address.kind != CIR_STACK_ADDRESS ||
            value.kind != CIR_STACK_VALUE ||
            cir_scalar_value_types_match(context, address.type, value.type) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &expression->location);
        }
        return cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_STORE, address.type, value.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
    }
    status = cir_lower_variadic_cursor_address(context, cursor_child, depth, &expression->location,
                                               &address);
    if (status != CTOOL_OK) {
        return status;
    }
    if (expression->kind == CTOOL_C_EXPRESSION_VARIADIC_ARGUMENT) {
        if (cir_type_is_record_candidate(context, expression->type) == CTOOL_TRUE) {
            status = cir_require_record_value(context, expression->type, &expression->location);
            if (status != CTOOL_OK) {
                return status;
            }
        } else if (cir_variadic_argument_type(context, expression->type) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_VARIADIC_ARGUMENT, expression->type, address.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
        return status == CTOOL_OK ? cir_push(context, CIR_STACK_VALUE, expression->type) : status;
    }
    return cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_VARIADIC_END, CTOOL_C_TYPE_NONE, address.type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &expression->location, &expression->physical_location, (ctool_u32 *)0);
}

static ctool_status_t cir_lower_atomic_builtin(cir_context_t *context, ctool_u32 expression_index,
                                               const ctool_c_expression_t *expression,
                                               ctool_u32 depth) {
    cir_stack_entry_t pointer = {CIR_STACK_VALUE, CTOOL_C_TYPE_NONE};
    cir_stack_entry_t value = {CIR_STACK_VALUE, CTOOL_C_TYPE_NONE};
    ctool_c_ir_instruction_kind_t instruction_kind;
    ctool_u32 pointer_child;
    ctool_u32 value_child;
    ctool_u32 object_type;
    ctool_u32 base_depth = context->stack_depth;
    ctool_u32 expected_values = expression->kind == CTOOL_C_EXPRESSION_ATOMIC_LOAD ? 1u : 2u;
    ctool_status_t status = cir_validate_atomic_expression_shape(
        context, expression_index, expression, &pointer_child, &value_child, &object_type);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cir_lower_expression(context, pointer_child, depth + 1u);
    if (status == CTOOL_OK && value_child != CTOOL_C_AST_NONE) {
        status = cir_lower_expression(context, value_child, depth + 1u);
    }
    if (status == CTOOL_OK && (cir_add_overflows(base_depth, expected_values) == CTOOL_TRUE ||
                               context->stack_depth != base_depth + expected_values)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (status == CTOOL_OK && value_child != CTOOL_C_AST_NONE) {
        status = cir_pop(context, &value);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &pointer);
    }
    if (status != CTOOL_OK || pointer.kind != CIR_STACK_VALUE ||
        pointer.type != context->unit->expressions[pointer_child].type ||
        (value_child != CTOOL_C_AST_NONE &&
         (value.kind != CIR_STACK_VALUE ||
          cir_integer_value_types_match(context, object_type, value.type) == CTOOL_FALSE))) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_ATOMIC_LOAD) {
        instruction_kind = CTOOL_C_IR_INSTRUCTION_ATOMIC_LOAD;
    } else if (expression->kind == CTOOL_C_EXPRESSION_ATOMIC_STORE) {
        instruction_kind = CTOOL_C_IR_INSTRUCTION_ATOMIC_STORE;
    } else if (expression->kind == CTOOL_C_EXPRESSION_ATOMIC_EXCHANGE) {
        instruction_kind = CTOOL_C_IR_INSTRUCTION_ATOMIC_EXCHANGE;
    } else if (expression->kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_ADD) {
        instruction_kind = CTOOL_C_IR_INSTRUCTION_ATOMIC_FETCH_ADD;
    } else {
        instruction_kind = CTOOL_C_IR_INSTRUCTION_ATOMIC_FETCH_OR;
    }
    status = cir_append_instruction(
        context, instruction_kind, object_type, pointer.type, CTOOL_C_EXPRESSION_OPERATOR_NONE,
        CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, expression->integer_bits, &expression->location,
        &expression->physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK || instruction_kind == CTOOL_C_IR_INSTRUCTION_ATOMIC_STORE) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, object_type);
}

static ctool_status_t cir_lower_enumerator_value(cir_context_t *context, ctool_u32 type,
                                                 ctool_u64 integer_bits,
                                                 ctool_bool integer_unsigned,
                                                 const ctool_c_pp_location_t *location,
                                                 const ctool_c_pp_location_t *physical_location) {
    ctool_u64 low = integer_bits & 0xffffffffu;
    ctool_status_t status;
    if (integer_unsigned != CTOOL_FALSE && integer_unsigned != CTOOL_TRUE) {
        return cir_invalid_unit(context, location);
    }
    if (cir_type_is_i32_integer(context, type) == CTOOL_FALSE) {
        return cir_unsupported_type(context, location);
    }
    if (cir_i32_bits_are_canonical(integer_bits,
                                   integer_unsigned == CTOOL_FALSE ? CTOOL_TRUE : CTOOL_FALSE) ==
        CTOOL_FALSE) {
        return cir_invalid_unit(context, location);
    }
    status =
        cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_INTEGER, type, CTOOL_C_TYPE_NONE,
                               CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                               CTOOL_C_AST_NONE, low, location, physical_location, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_push(context, CIR_STACK_VALUE, type);
}

ctool_status_t cir_lower_expression(cir_context_t *context, ctool_u32 expression_index,
                                           ctool_u32 depth) {
    const ctool_c_expression_t *expression;
    ctool_status_t status;
    if (expression_index >= context->unit->expression_count) {
        return cir_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    expression = &context->unit->expressions[expression_index];
    if (depth > CTOOL_C_PARSE_NESTING_LIMIT) {
        return cir_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_IR_DIAG_LIMIT,
                                &expression->location,
                                "CupidC IR lowering exceeded a configured resource limit");
    }
    if (expression->kind != CTOOL_C_EXPRESSION_FLOATING_CONSTANT &&
        expression->floating_high_bits != 0u) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_PARAMETER) {
        ctool_u32 parameter_end;
        if (expression->child_count != 0u ||
            cir_add_overflows(context->function_first_parameter,
                              context->function_parameter_count) == CTOOL_TRUE) {
            return cir_invalid_unit(context, &expression->location);
        }
        parameter_end = context->function_first_parameter + context->function_parameter_count;
        if (expression->reference < context->function_first_parameter ||
            expression->reference >= parameter_end ||
            expression->reference >= context->unit->parameter_count ||
            context->unit->parameters[expression->reference].type != expression->type) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (cir_type_is_value_scalar(context, expression->type) == CTOOL_FALSE) {
            status = cir_require_record_value(context, expression->type, &expression->location);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_PARAMETER_ADDRESS, expression->type, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, expression->reference, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_push(context, CIR_STACK_ADDRESS, expression->type);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_IDENTIFIER) {
        const ctool_c_binding_t *binding;
        ctool_bool compatible = CTOOL_FALSE;
        ctool_u32 definition;
        if (expression->child_count != 0u || expression->first_child != CTOOL_C_AST_NONE ||
            expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            expression->conversion != CTOOL_C_CONVERSION_NONE ||
            expression->computation_type != CTOOL_C_TYPE_NONE ||
            expression->reference >= context->unit->binding_count) {
            return cir_invalid_unit(context, &expression->location);
        }
        binding = &context->unit->bindings[expression->reference];
        if (expression->type >= context->unit->graph.type_count ||
            binding->type >= context->unit->graph.type_count) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (binding->kind == CTOOL_C_BINDING_FUNCTION) {
            const ctool_c_type_node_t *expression_function =
                cir_unwrapped_type(context, expression->type);
            const ctool_c_type_node_t *binding_function =
                cir_unwrapped_type(context, binding->type);
            if (expression_function == (const ctool_c_type_node_t *)0 ||
                binding_function == (const ctool_c_type_node_t *)0 ||
                expression_function->kind != CTOOL_C_TYPE_FUNCTION ||
                binding_function->kind != CTOOL_C_TYPE_FUNCTION) {
                return cir_invalid_unit(context, &expression->location);
            }
            compatible = cir_types_compatible(context, binding->type, expression->type);
            if (context->relation_status != CTOOL_OK) {
                return context->relation_status;
            }
            if (compatible == CTOOL_FALSE) {
                return cir_invalid_unit(context, &expression->location);
            }
        } else if (binding->type != expression->type) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (binding->kind == CTOOL_C_BINDING_ENUMERATOR) {
            if (binding->storage != CTOOL_C_STORAGE_NONE ||
                binding->linkage != CTOOL_C_LINKAGE_NONE) {
                return cir_invalid_unit(context, &expression->location);
            }
            return cir_lower_enumerator_value(context, expression->type, binding->integer_bits,
                                              binding->integer_unsigned, &expression->location,
                                              &expression->physical_location);
        }
        if (binding->kind == CTOOL_C_BINDING_FUNCTION) {
            if ((binding->attributes & CTOOL_C_DECL_ATTR_RETURNS_TWICE) != 0u) {
                return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_ABI,
                                        &expression->location,
                                        "CupidC requires returns_twice functions to be called "
                                        "directly instead of converted to a function pointer");
            }
            if (binding->linkage != CTOOL_C_LINKAGE_INTERNAL &&
                binding->linkage != CTOOL_C_LINKAGE_EXTERNAL) {
                return cir_invalid_unit(context, &expression->location);
            }
            if (binding->linkage == CTOOL_C_LINKAGE_INTERNAL) {
                for (definition = 0u; definition < context->unit->function_definition_count;
                     definition++) {
                    if (context->unit->function_definitions[definition].binding ==
                        expression->reference) {
                        break;
                    }
                }
                if (definition == context->unit->function_definition_count) {
                    return cir_invalid_unit(context, &expression->location);
                }
            }
            status = cir_append_instruction(
                context, CTOOL_C_IR_INSTRUCTION_FUNCTION_ADDRESS, expression->type,
                CTOOL_C_TYPE_NONE, CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
                expression->reference, 0u, &expression->location, &expression->physical_location,
                (ctool_u32 *)0);
            if (status != CTOOL_OK) {
                return status;
            }
            return cir_push(context, CIR_STACK_FUNCTION_DESIGNATOR, expression->type);
        }
        if (binding->kind != CTOOL_C_BINDING_OBJECT ||
            (binding->linkage != CTOOL_C_LINKAGE_INTERNAL &&
             binding->linkage != CTOOL_C_LINKAGE_EXTERNAL)) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (binding->linkage == CTOOL_C_LINKAGE_INTERNAL) {
            for (definition = 0u; definition < context->unit->object_definition_count;
                 definition++) {
                if (context->unit->object_definitions[definition].binding ==
                    expression->reference) {
                    break;
                }
            }
            if (definition == context->unit->object_definition_count) {
                return cir_invalid_unit(context, &expression->location);
            }
        }
        if (cir_type_is_value_scalar(context, expression->type) == CTOOL_FALSE &&
            cir_type_is_complete_aggregate_object(context, expression->type) == CTOOL_FALSE &&
            cir_type_is_addressable_unspecified_array(context, expression->type) == CTOOL_FALSE) {
            return cir_unsupported_type(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_FILE_ADDRESS, expression->type, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, expression->reference, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_push(context, CIR_STACK_ADDRESS, expression->type);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_BLOCK_BINDING) {
        const ctool_c_block_binding_t *binding;
        ctool_u32 binding_end;
        if (expression->child_count != 0u ||
            context->function_first_block_binding == CTOOL_C_AST_NONE ||
            cir_add_overflows(context->function_first_block_binding,
                              context->function_block_binding_count) == CTOOL_TRUE) {
            return cir_invalid_unit(context, &expression->location);
        }
        binding_end = context->function_first_block_binding + context->function_block_binding_count;
        if (expression->reference < context->function_first_block_binding ||
            expression->reference >= binding_end ||
            expression->reference >= context->visible_block_binding_end ||
            expression->reference >= context->unit->block_binding_count) {
            return cir_invalid_unit(context, &expression->location);
        }
        binding = &context->unit->block_bindings[expression->reference];
        if (binding->type != expression->type || binding->storage == CTOOL_C_STORAGE_EXTERN ||
            binding->linkage_binding != CTOOL_C_AST_NONE) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (binding->kind == CTOOL_C_BINDING_ENUMERATOR) {
            if (binding->storage != CTOOL_C_STORAGE_NONE ||
                binding->initializer != CTOOL_C_AST_NONE) {
                return cir_invalid_unit(context, &expression->location);
            }
            return cir_lower_enumerator_value(context, expression->type, binding->integer_bits,
                                              binding->integer_unsigned, &expression->location,
                                              &expression->physical_location);
        }
        if (binding->kind != CTOOL_C_BINDING_OBJECT || binding->integer_bits != 0ull ||
            binding->integer_unsigned != CTOOL_FALSE) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (cir_type_is_value_scalar(context, expression->type) == CTOOL_FALSE &&
            cir_type_is_complete_aggregate_object(context, expression->type) == CTOOL_FALSE) {
            return cir_unsupported_type(context, &expression->location);
        }
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_LOCAL_ADDRESS, expression->type, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, expression->reference, 0u,
            &expression->location, &expression->physical_location, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_push(context, CIR_STACK_ADDRESS, expression->type);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_COMPOUND_LITERAL) {
        return cir_lower_compound_literal_expression(context, expression_index, expression, depth);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_VARIADIC_START ||
        expression->kind == CTOOL_C_EXPRESSION_VARIADIC_ARGUMENT ||
        expression->kind == CTOOL_C_EXPRESSION_VARIADIC_COPY ||
        expression->kind == CTOOL_C_EXPRESSION_VARIADIC_END) {
        return cir_lower_variadic_builtin(context, expression_index, expression, depth);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_ATOMIC_LOAD ||
        expression->kind == CTOOL_C_EXPRESSION_ATOMIC_STORE ||
        expression->kind == CTOOL_C_EXPRESSION_ATOMIC_EXCHANGE ||
        expression->kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_ADD ||
        expression->kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_OR) {
        return cir_lower_atomic_builtin(context, expression_index, expression, depth);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_STRING) {
        ctool_status_t string_status;
        if (expression->child_count != 0u || expression->first_child != CTOOL_C_AST_NONE ||
            expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            expression->conversion != CTOOL_C_CONVERSION_NONE ||
            expression->computation_type != CTOOL_C_TYPE_NONE ||
            expression->reference != CTOOL_C_AST_NONE || expression->integer_bits != 0u ||
            expression->string_bytes.data == (const ctool_u8 *)0 ||
            expression->string_bytes.size == 0u ||
            cir_type_is_character_array(context, expression->type) == CTOOL_FALSE ||
            expression->type >= context->unit->layout.type_count ||
            expression->string_bytes.size != context->unit->layout.types[expression->type].size) {
            return cir_invalid_unit(context, &expression->location);
        }
        string_status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_STRING_LITERAL_ADDRESS, expression->type,
            CTOOL_C_TYPE_NONE, CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE,
            expression_index, 0u, &expression->location, &expression->physical_location,
            (ctool_u32 *)0);
        if (string_status != CTOOL_OK) {
            return string_status;
        }
        return cir_push(context, CIR_STACK_ADDRESS, expression->type);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_INTEGER_CONSTANT) {
        ctool_bool is_signed;
        ctool_u64 integer_bits;
        if (expression->child_count != 0u ||
            cir_type_is_value_integer(context, expression->type) == CTOOL_FALSE) {
            return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                    CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE, &expression->location,
                                    "CupidC IR lowering does not yet support this value type");
        }
        is_signed = context->unit->layout.types[expression->type].is_signed;
        if (is_signed != CTOOL_FALSE && is_signed != CTOOL_TRUE) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (cir_type_is_wide_integer(context, expression->type) == CTOOL_FALSE &&
            cir_i32_bits_are_canonical(expression->integer_bits, is_signed) == CTOOL_FALSE) {
            return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                    CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE, &expression->location,
                                    "CupidC IR lowering does not yet support this value type");
        }
        integer_bits = cir_type_is_wide_integer(context, expression->type) == CTOOL_TRUE
                           ? expression->integer_bits
                           : expression->integer_bits & 0xffffffffu;
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_INTEGER, expression->type, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE,
            integer_bits, &expression->location, &expression->physical_location, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_FLOATING_CONSTANT) {
        const ctool_c_type_node_t *type = cir_unwrapped_type(context, expression->type);
        ctool_u32 instruction_index = CTOOL_C_AST_NONE;
        if (expression->child_count != 0u || expression->first_child != CTOOL_C_AST_NONE ||
            expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
            expression->conversion != CTOOL_C_CONVERSION_NONE ||
            expression->computation_type != CTOOL_C_TYPE_NONE ||
            expression->reference != CTOOL_C_AST_NONE || type == (const ctool_c_type_node_t *)0 ||
            (type->kind != CTOOL_C_TYPE_FLOAT && type->kind != CTOOL_C_TYPE_DOUBLE &&
             type->kind != CTOOL_C_TYPE_LONG_DOUBLE) ||
            cir_type_is_floating_value(context, expression->type) == CTOOL_FALSE ||
            (type->kind == CTOOL_C_TYPE_FLOAT && expression->integer_bits > 0xffffffffull) ||
            (type->kind != CTOOL_C_TYPE_LONG_DOUBLE && expression->floating_high_bits != 0u) ||
            (type->kind == CTOOL_C_TYPE_LONG_DOUBLE &&
             cfront_decode_static_long_double_payload(
                 expression->integer_bits, expression->floating_high_bits,
                 (cfront_static_long_double_decoded_t *)0) == CTOOL_FALSE)) {
            return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                    CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE, &expression->location,
                                    "CupidC IR lowering does not yet support this value type");
        }
        status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_FLOATING, expression->type,
                                        CTOOL_C_TYPE_NONE, CTOOL_C_EXPRESSION_OPERATOR_NONE,
                                        CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE,
                                        expression->integer_bits, &expression->location,
                                        &expression->physical_location, &instruction_index);
        if (status != CTOOL_OK) {
            return status;
        }
        if (context->instructions != (ctool_c_ir_instruction_t *)0) {
            context->instructions[instruction_index].floating_high_bits =
                expression->floating_high_bits;
        }
        return cir_push(context, CIR_STACK_VALUE, expression->type);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION) {
        if (expression->child_count != 1u) {
            return cir_invalid_unit(context, &expression->location);
        }
        return cir_lower_conversion(context, expression_index, expression, depth);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_UNARY) {
        if (expression->child_count != 1u) {
            return cir_invalid_unit(context, &expression->location);
        }
        return cir_lower_unary(context, expression_index, expression, depth);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_BINARY) {
        if (expression->child_count != 2u) {
            return cir_invalid_unit(context, &expression->location);
        }
        if (expression->operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_AND) {
            return cir_lower_logical_and(context, expression_index, expression, depth);
        }
        if (expression->operation == CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_OR) {
            return cir_lower_logical_or(context, expression_index, expression, depth);
        }
        if (expression->operation == CTOOL_C_EXPRESSION_OPERATOR_COMMA) {
            return cir_lower_comma(context, expression_index, expression, depth);
        }
        return cir_lower_binary(context, expression_index, expression, depth);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_ASSIGNMENT) {
        if (expression->child_count != 2u) {
            return cir_invalid_unit(context, &expression->location);
        }
        return cir_lower_assignment(context, expression_index, expression, depth);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_UPDATE) {
        if (expression->child_count != 1u) {
            return cir_invalid_unit(context, &expression->location);
        }
        return cir_lower_update(context, expression_index, expression, depth);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_MEMBER) {
        if (expression->child_count != 1u) {
            return cir_invalid_unit(context, &expression->location);
        }
        return cir_lower_member(context, expression_index, expression, depth);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_CONDITIONAL) {
        if (expression->child_count != 3u) {
            return cir_invalid_unit(context, &expression->location);
        }
        return cir_lower_conditional(context, expression_index, expression, depth);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_CALL) {
        if (expression->child_count == 0u) {
            return cir_invalid_unit(context, &expression->location);
        }
        return cir_lower_call(context, expression_index, expression, depth);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_CAST) {
        if (expression->child_count != 1u) {
            return cir_invalid_unit(context, &expression->location);
        }
        return cir_lower_cast(context, expression_index, expression, depth);
    }
    return cir_unsupported_expression(context, &expression->location);
}
