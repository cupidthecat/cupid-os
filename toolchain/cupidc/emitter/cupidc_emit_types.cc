/**
 * @file cupidc_emit_types.cc
 * @brief Validate the types used by the CupidC object emitter.
 *
 * Checks IR value representations, call signatures, object layouts, and
 * integer and floating conversions before encoding.
 */

#include "cupidc_emit_internal.h"

static const ctool_c_type_node_t *cemit_type_node(const cemit_context_t *context, ctool_u32 type) {
    return type < context->unit->graph.type_count ? &context->unit->graph.types[type]
                                                  : (const ctool_c_type_node_t *)0;
}

const ctool_c_type_node_t *cemit_unwrapped_type(const cemit_context_t *context,
                                                       ctool_u32 type) {
    const ctool_c_type_node_t *node = cemit_type_node(context, type);
    ctool_u32 traversed = 0u;
    while (node != (const ctool_c_type_node_t *)0 &&
           (node->kind == CTOOL_C_TYPE_ALIGNED || node->kind == CTOOL_C_TYPE_QUALIFIED)) {
        if (traversed++ >= context->unit->graph.type_count) {
            return (const ctool_c_type_node_t *)0;
        }
        node = cemit_type_node(context, node->referenced_type);
    }
    return node;
}

ctool_bool cemit_underlying_type(const cemit_context_t *context, ctool_u32 type,
                                        ctool_u32 *qualifiers_out,
                                        const ctool_c_type_node_t **node_out) {
    const ctool_c_type_node_t *node;
    ctool_u32 qualifiers = 0u;
    ctool_u32 traversed = 0u;
    if (qualifiers_out == (ctool_u32 *)0 || node_out == (const ctool_c_type_node_t **)0) {
        return CTOOL_FALSE;
    }
    *qualifiers_out = 0u;
    *node_out = (const ctool_c_type_node_t *)0;
    for (;;) {
        node = cemit_type_node(context, type);
        if (node == (const ctool_c_type_node_t *)0) {
            return CTOOL_FALSE;
        }
        qualifiers |= node->qualifiers;
        if (node->kind != CTOOL_C_TYPE_ALIGNED && node->kind != CTOOL_C_TYPE_QUALIFIED) {
            *qualifiers_out = qualifiers;
            *node_out = node;
            return CTOOL_TRUE;
        }
        type = node->referenced_type;
        if (traversed++ >= context->unit->graph.type_count) {
            return CTOOL_FALSE;
        }
    }
}

ctool_bool cemit_type_has_atomic_qualification(const cemit_context_t *context,
                                                      ctool_u32 type) {
    const ctool_c_type_node_t *node;
    ctool_u32 qualifiers;
    return cemit_underlying_type(context, type, &qualifiers, &node) == CTOOL_TRUE &&
                   (qualifiers & CTOOL_C_QUAL_ATOMIC) != 0u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_validate_member_instruction(
    const cemit_context_t *context, const ctool_c_ir_instruction_t *ir_instruction,
    ctool_c_conversion_kind_t expected_conversion, cemit_member_info_t *info) {
    ctool_bool flexible_member;
    if (ir_instruction->input_type >= context->unit->graph.type_count ||
        ir_instruction->input_type >= context->unit->layout.type_count ||
        ir_instruction->type >= context->unit->graph.type_count ||
        ir_instruction->type >= context->unit->layout.type_count ||
        ir_instruction->reference >= context->unit->graph.member_count ||
        ir_instruction->reference >= context->unit->layout.member_count ||
        ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        ir_instruction->conversion != expected_conversion || ir_instruction->integer_bits != 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    info->record = cemit_unwrapped_type(context, ir_instruction->input_type);
    info->member = &context->unit->graph.members[ir_instruction->reference];
    if (info->member->type >= context->unit->graph.type_count ||
        info->member->type >= context->unit->layout.type_count) {
        return CTOOL_ERR_INTERNAL;
    }
    info->member_type = cemit_unwrapped_type(context, info->member->type);
    info->result_type = cemit_unwrapped_type(context, ir_instruction->type);
    info->record_layout = &context->unit->layout.types[ir_instruction->input_type];
    info->member_type_layout = &context->unit->layout.types[info->member->type];
    info->result_layout = &context->unit->layout.types[ir_instruction->type];
    info->member_layout = &context->unit->layout.members[ir_instruction->reference];
    flexible_member =
        ir_instruction->kind == CTOOL_C_IR_INSTRUCTION_MEMBER_ADDRESS &&
                info->record != (const ctool_c_type_node_t *)0 &&
                info->record->kind == CTOOL_C_TYPE_RECORD &&
                info->record->record_kind == CTOOL_C_RECORD_STRUCT &&
                info->record->member_count > 1u &&
                ir_instruction->reference >= info->record->first_member &&
                ir_instruction->reference - info->record->first_member ==
                    info->record->member_count - 1u &&
                info->member->is_bit_field == CTOOL_FALSE &&
                cemit_ir_type_is_addressable_unspecified_array(context, info->member->type) ==
                    CTOOL_TRUE &&
                cemit_ir_type_is_addressable_unspecified_array(context, ir_instruction->type) ==
                    CTOOL_TRUE
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    if (info->record == (const ctool_c_type_node_t *)0 ||
        info->record->kind != CTOOL_C_TYPE_RECORD || info->record->record_complete == CTOOL_FALSE ||
        ir_instruction->reference < info->record->first_member ||
        ir_instruction->reference - info->record->first_member >= info->record->member_count ||
        info->member_type == (const ctool_c_type_node_t *)0 ||
        info->member_type != info->result_type || info->record_layout->is_object == CTOOL_FALSE ||
        info->record_layout->is_complete_object == CTOOL_FALSE ||
        info->member_type_layout->is_object == CTOOL_FALSE ||
        (info->member_type_layout->is_complete_object == CTOOL_FALSE &&
         flexible_member == CTOOL_FALSE) ||
        info->result_layout->is_object == CTOOL_FALSE ||
        (info->result_layout->is_complete_object == CTOOL_FALSE &&
         flexible_member == CTOOL_FALSE) ||
        info->member_layout->size != info->member_type_layout->size ||
        info->result_layout->size != info->member_type_layout->size ||
        info->member_layout->byte_offset > info->record_layout->size ||
        info->member_layout->size > info->record_layout->size - info->member_layout->byte_offset) {
        return CTOOL_ERR_INTERNAL;
    }
    return CTOOL_OK;
}

ctool_status_t cemit_validate_i32_bit_field_instruction(
    const cemit_context_t *context, const ctool_c_ir_instruction_t *ir_instruction,
    ctool_c_conversion_kind_t expected_conversion, cemit_member_info_t *info) {
    ctool_status_t status =
        cemit_validate_member_instruction(context, ir_instruction, expected_conversion, info);
    if (status != CTOOL_OK) {
        return status;
    }
    if (info->member->is_bit_field != CTOOL_TRUE || info->member->bit_width == 0u ||
        info->member_type_layout->is_integer == CTOOL_FALSE ||
        info->member_type_layout->size != 4u || info->result_layout->is_integer == CTOOL_FALSE ||
        info->result_layout->size != 4u ||
        info->result_layout->is_signed != info->member_type_layout->is_signed ||
        info->member_layout->size != 4u ||
        info->member_layout->bit_width != info->member->bit_width ||
        info->member_layout->bit_width == 0u || info->member_layout->bit_offset >= 32u ||
        info->member_layout->bit_width > 32u - info->member_layout->bit_offset) {
        return CTOOL_ERR_INTERNAL;
    }
    return CTOOL_OK;
}

ctool_bool
cemit_bit_field_promotion_is_valid(const cemit_context_t *context,
                                   const ctool_c_ir_instruction_t *ir_instruction) {
    const ctool_c_type_node_t *source;
    const ctool_c_type_node_t *target;
    const ctool_c_type_node_t *member_type;
    const ctool_c_type_node_t *compatible;
    const ctool_c_record_member_t *member;
    const ctool_c_type_layout_t *source_layout;
    const ctool_c_type_layout_t *target_layout;
    const ctool_c_type_layout_t *member_type_layout;
    const ctool_c_member_layout_t *member_layout;
    if (ir_instruction->conversion != CTOOL_C_CONVERSION_INTEGER_PROMOTION ||
        ir_instruction->input_type >= context->unit->graph.type_count ||
        ir_instruction->input_type >= context->unit->layout.type_count ||
        ir_instruction->type >= context->unit->graph.type_count ||
        ir_instruction->type >= context->unit->layout.type_count ||
        ir_instruction->reference >= context->unit->graph.member_count ||
        ir_instruction->reference >= context->unit->layout.member_count) {
        return CTOOL_FALSE;
    }
    member = &context->unit->graph.members[ir_instruction->reference];
    if (member->type >= context->unit->graph.type_count ||
        member->type >= context->unit->layout.type_count) {
        return CTOOL_FALSE;
    }
    source = cemit_unwrapped_type(context, ir_instruction->input_type);
    target = cemit_unwrapped_type(context, ir_instruction->type);
    member_type = cemit_unwrapped_type(context, member->type);
    if (source == (const ctool_c_type_node_t *)0 || target == (const ctool_c_type_node_t *)0 ||
        member_type == (const ctool_c_type_node_t *)0 || source != member_type) {
        return CTOOL_FALSE;
    }
    compatible = source;
    if (compatible->kind == CTOOL_C_TYPE_ENUM) {
        compatible = cemit_unwrapped_type(context, compatible->referenced_type);
    }
    source_layout = &context->unit->layout.types[ir_instruction->input_type];
    target_layout = &context->unit->layout.types[ir_instruction->type];
    member_type_layout = &context->unit->layout.types[member->type];
    member_layout = &context->unit->layout.members[ir_instruction->reference];
    return compatible != (const ctool_c_type_node_t *)0 &&
                   compatible->kind == CTOOL_C_TYPE_UNSIGNED_INT &&
                   target->kind == CTOOL_C_TYPE_SIGNED_INT && member->is_bit_field == CTOOL_TRUE &&
                   member->bit_width != 0u && member->bit_width < 32u &&
                   source_layout->is_integer == CTOOL_TRUE &&
                   source_layout->is_signed == CTOOL_FALSE && source_layout->size == 4u &&
                   target_layout->is_integer == CTOOL_TRUE &&
                   target_layout->is_signed == CTOOL_TRUE && target_layout->size == 4u &&
                   member_type_layout->is_integer == CTOOL_TRUE &&
                   member_type_layout->is_signed == CTOOL_FALSE && member_type_layout->size == 4u &&
                   member_layout->size == 4u && member_layout->bit_width == member->bit_width &&
                   member_layout->bit_offset < 32u &&
                   member_layout->bit_width <= 32u - member_layout->bit_offset
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_type_is_const(const cemit_context_t *context, ctool_u32 type) {
    ctool_u32 traversed = 0u;
    const ctool_c_type_node_t *node = cemit_type_node(context, type);
    while (node != (const ctool_c_type_node_t *)0 &&
           traversed++ < context->unit->graph.type_count) {
        if ((node->qualifiers & CTOOL_C_QUAL_CONST) != 0u) {
            return CTOOL_TRUE;
        }
        if (node->kind == CTOOL_C_TYPE_ALIGNED || node->kind == CTOOL_C_TYPE_QUALIFIED ||
            node->kind == CTOOL_C_TYPE_ARRAY) {
            node = cemit_type_node(context, node->referenced_type);
        } else {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_FALSE;
}

ctool_bool cemit_binding_has_function_definition(const ctool_c_translation_unit_t *unit,
                                                        ctool_u32 binding) {
    ctool_u32 index;
    for (index = 0u; index < unit->function_definition_count; index++) {
        if (unit->function_definitions[index].binding == binding) {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_i32_integer(const cemit_context_t *context, ctool_u32 type) {
    return type < context->unit->layout.type_count &&
                   context->unit->layout.types[type].is_integer == CTOOL_TRUE &&
                   context->unit->layout.types[type].size == 4u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_represented_integer(const cemit_context_t *context,
                                                       ctool_u32 type) {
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

ctool_bool cemit_ir_type_is_wide_integer(const cemit_context_t *context, ctool_u32 type) {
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

ctool_bool cemit_ir_type_is_value_integer(const cemit_context_t *context, ctool_u32 type) {
    return cemit_ir_type_is_represented_integer(context, type) == CTOOL_TRUE ||
                   cemit_ir_type_is_wide_integer(context, type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_i32_pointer(const cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
    const ctool_c_type_node_t *referent =
        node != (const ctool_c_type_node_t *)0 && node->kind == CTOOL_C_TYPE_POINTER
            ? cemit_unwrapped_type(context, node->referenced_type)
            : (const ctool_c_type_node_t *)0;
    return type < context->unit->layout.type_count && node != (const ctool_c_type_node_t *)0 &&
                   node->kind == CTOOL_C_TYPE_POINTER &&
                   node->referenced_type < context->unit->layout.type_count &&
                   referent != (const ctool_c_type_node_t *)0 &&
                   (context->unit->layout.types[node->referenced_type].is_object == CTOOL_TRUE ||
                    referent->kind == CTOOL_C_TYPE_VOID) &&
                   context->unit->layout.types[type].is_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].is_complete_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].size == 4u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_i32_function_pointer(const cemit_context_t *context,
                                                        ctool_u32 type) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
    const ctool_c_type_node_t *referent =
        node != (const ctool_c_type_node_t *)0 && node->kind == CTOOL_C_TYPE_POINTER
            ? cemit_unwrapped_type(context, node->referenced_type)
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

ctool_bool cemit_ir_function_pointer_cast_is_valid(const cemit_context_t *context,
                                                          ctool_u32 source_type,
                                                          ctool_u32 target_type) {
    ctool_bool source_is_function_pointer =
        cemit_ir_type_is_i32_function_pointer(context, source_type);
    ctool_bool target_is_function_pointer =
        cemit_ir_type_is_i32_function_pointer(context, target_type);
    return (source_is_function_pointer == CTOOL_TRUE &&
            (target_is_function_pointer == CTOOL_TRUE ||
             cemit_ir_type_is_i32_integer(context, target_type) == CTOOL_TRUE)) ||
                   (target_is_function_pointer == CTOOL_TRUE &&
                    cemit_ir_type_is_i32_integer(context, source_type) == CTOOL_TRUE)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_i32_pointer_value(const cemit_context_t *context,
                                                     ctool_u32 type) {
    return cemit_ir_type_is_i32_pointer(context, type) == CTOOL_TRUE ||
                   cemit_ir_type_is_i32_function_pointer(context, type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_i32_void_pointer(const cemit_context_t *context,
                                                    ctool_u32 type) {
    const ctool_c_type_node_t *pointer;
    const ctool_c_type_node_t *referent;
    ctool_u32 pointer_qualifiers;
    ctool_u32 referent_qualifiers;
    if (cemit_underlying_type(context, type, &pointer_qualifiers, &pointer) == CTOOL_FALSE ||
        pointer->kind != CTOOL_C_TYPE_POINTER ||
        cemit_underlying_type(context, pointer->referenced_type, &referent_qualifiers, &referent) ==
            CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    return cemit_ir_type_is_i32_pointer(context, type) == CTOOL_TRUE &&
                   (pointer_qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u &&
                   referent->kind == CTOOL_C_TYPE_VOID && referent_qualifiers == 0u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_i32_scalar(const cemit_context_t *context, ctool_u32 type) {
    return cemit_ir_type_is_i32_integer(context, type) == CTOOL_TRUE ||
                   cemit_ir_type_is_i32_pointer_value(context, type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_floating_value(const cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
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

ctool_bool cemit_ir_type_is_represented_scalar(const cemit_context_t *context,
                                                      ctool_u32 type) {
    return cemit_ir_type_is_represented_integer(context, type) == CTOOL_TRUE ||
                   cemit_ir_type_is_i32_pointer_value(context, type) == CTOOL_TRUE ||
                   (cemit_ir_type_is_floating_value(context, type) == CTOOL_TRUE &&
                    context->unit->layout.types[type].size == 4u)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_value_scalar(const cemit_context_t *context, ctool_u32 type) {
    return cemit_ir_type_is_represented_scalar(context, type) == CTOOL_TRUE ||
                   cemit_ir_type_is_wide_integer(context, type) == CTOOL_TRUE ||
                   cemit_ir_type_is_floating_value(context, type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_truth_scalar(const cemit_context_t *context, ctool_u32 type) {
    return cemit_ir_type_is_value_integer(context, type) == CTOOL_TRUE ||
                   cemit_ir_type_is_i32_pointer_value(context, type) == CTOOL_TRUE ||
                   (cemit_ir_type_is_floating_value(context, type) == CTOOL_TRUE &&
                    cemit_type_has_atomic_qualification(context, type) == CTOOL_FALSE)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_variadic_cursor(const cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *pointer = cemit_unwrapped_type(context, type);
    const ctool_c_type_node_t *character =
        pointer != (const ctool_c_type_node_t *)0 && pointer->kind == CTOOL_C_TYPE_POINTER
            ? cemit_unwrapped_type(context, pointer->referenced_type)
            : (const ctool_c_type_node_t *)0;
    return type < context->unit->layout.type_count && pointer != (const ctool_c_type_node_t *)0 &&
                   pointer->kind == CTOOL_C_TYPE_POINTER &&
                   pointer->referenced_type < context->unit->layout.type_count &&
                   character != (const ctool_c_type_node_t *)0 &&
                   character->kind == CTOOL_C_TYPE_CHAR && character->qualifiers == 0u &&
                   context->unit->layout.types[type].is_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].is_complete_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].size == 4u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_variadic_argument(const cemit_context_t *context,
                                                     ctool_u32 type) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
    const ctool_c_type_layout_t *layout;
    if (node == (const ctool_c_type_node_t *)0 || type >= context->unit->layout.type_count) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[type];
    if (layout->is_object == CTOOL_FALSE || layout->is_complete_object == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (node->kind == CTOOL_C_TYPE_RECORD) {
        return cemit_ir_type_is_record_value(context, type);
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

ctool_bool cemit_ir_pointer_arithmetic_size(const cemit_context_t *context, ctool_u32 type,
                                                   ctool_u32 *size_out) {
    const ctool_c_type_node_t *pointer = cemit_unwrapped_type(context, type);
    if (size_out == (ctool_u32 *)0 || cemit_ir_type_is_i32_pointer(context, type) == CTOOL_FALSE ||
        pointer == (const ctool_c_type_node_t *)0 ||
        pointer->referenced_type >= context->unit->layout.type_count ||
        context->unit->layout.types[pointer->referenced_type].is_complete_object == CTOOL_FALSE ||
        context->unit->layout.types[pointer->referenced_type].size == 0u) {
        return CTOOL_FALSE;
    }
    *size_out = context->unit->layout.types[pointer->referenced_type].size;
    return CTOOL_TRUE;
}

static ctool_bool cemit_ir_relation_result(cemit_context_t *context, ctool_status_t status,
                                           ctool_bool result) {
    if (status != CTOOL_OK) {
        if (context->relation_status == CTOOL_OK) {
            context->relation_status = status;
        }
        return CTOOL_FALSE;
    }
    return result;
}

ctool_bool cemit_ir_function_types_match(cemit_context_t *context, ctool_u32 left,
                                                ctool_u32 right) {
    ctool_bool compatible = CTOOL_FALSE;
    ctool_status_t status =
        ctool_c_ir_function_types_compatible(context->job, context->unit, left, right, &compatible);
    return cemit_ir_relation_result(context, status, compatible);
}

ctool_bool cemit_ir_pointer_types_match(cemit_context_t *context, ctool_u32 object_type,
                                               ctool_u32 value_type) {
    ctool_bool compatible = CTOOL_FALSE;
    ctool_status_t status;
    if (cemit_ir_type_is_i32_pointer_value(context, object_type) == CTOOL_FALSE ||
        cemit_ir_type_is_i32_pointer_value(context, value_type) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    status = ctool_c_ir_pointer_value_types_compatible(context->job, context->unit, object_type,
                                                       value_type, &compatible);
    return cemit_ir_relation_result(context, status, compatible);
}

ctool_bool cemit_ir_scalar_types_match(cemit_context_t *context, ctool_u32 object_type,
                                              ctool_u32 value_type) {
    if (cemit_ir_type_is_value_integer(context, object_type) == CTOOL_TRUE &&
        cemit_ir_type_is_value_integer(context, value_type) == CTOOL_TRUE) {
        const ctool_c_type_node_t *object_node;
        const ctool_c_type_node_t *value_node;
        if (object_type == value_type) {
            return CTOOL_TRUE;
        }
        object_node = cemit_unwrapped_type(context, object_type);
        value_node = cemit_unwrapped_type(context, value_type);
        if (object_node == (const ctool_c_type_node_t *)0 ||
            value_node == (const ctool_c_type_node_t *)0 || object_node->kind != value_node->kind ||
            (object_node->kind == CTOOL_C_TYPE_ENUM && object_node != value_node)) {
            return CTOOL_FALSE;
        }
        return CTOOL_TRUE;
    }
    if (cemit_ir_type_is_floating_value(context, object_type) == CTOOL_TRUE &&
        cemit_ir_type_is_floating_value(context, value_type) == CTOOL_TRUE) {
        const ctool_c_type_node_t *object_node = cemit_unwrapped_type(context, object_type);
        const ctool_c_type_node_t *value_node = cemit_unwrapped_type(context, value_type);
        return object_node != (const ctool_c_type_node_t *)0 &&
                       value_node != (const ctool_c_type_node_t *)0 &&
                       object_node->kind == value_node->kind
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    return cemit_ir_pointer_types_match(context, object_type, value_type);
}

static ctool_bool cemit_ir_narrow_integer_kind(ctool_c_type_kind_t kind) {
    return kind == CTOOL_C_TYPE_BOOL || kind == CTOOL_C_TYPE_CHAR ||
                   kind == CTOOL_C_TYPE_SIGNED_CHAR || kind == CTOOL_C_TYPE_UNSIGNED_CHAR ||
                   kind == CTOOL_C_TYPE_SIGNED_SHORT || kind == CTOOL_C_TYPE_UNSIGNED_SHORT
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_ir_promoted_i32_integer_kind(ctool_c_type_kind_t kind) {
    return kind == CTOOL_C_TYPE_SIGNED_INT || kind == CTOOL_C_TYPE_UNSIGNED_INT ||
                   kind == CTOOL_C_TYPE_SIGNED_LONG || kind == CTOOL_C_TYPE_UNSIGNED_LONG
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_ir_wide_standard_integer_kind(ctool_c_type_kind_t kind) {
    return kind == CTOOL_C_TYPE_SIGNED_LONG_LONG || kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_ir_integer_promotion_is_valid(const cemit_context_t *context,
                                                      ctool_u32 source_type,
                                                      ctool_u32 target_type) {
    const ctool_c_type_node_t *source = cemit_unwrapped_type(context, source_type);
    const ctool_c_type_node_t *target = cemit_unwrapped_type(context, target_type);
    ctool_c_type_kind_t expected;
    if (source == (const ctool_c_type_node_t *)0 || target == (const ctool_c_type_node_t *)0) {
        return CTOOL_FALSE;
    }
    if (source->kind == CTOOL_C_TYPE_ENUM) {
        const ctool_c_type_node_t *compatible =
            cemit_unwrapped_type(context, source->referenced_type);
        if (compatible == (const ctool_c_type_node_t *)0) {
            return CTOOL_FALSE;
        }
        expected = cemit_ir_narrow_integer_kind(compatible->kind) == CTOOL_TRUE
                       ? CTOOL_C_TYPE_SIGNED_INT
                       : compatible->kind;
    } else if (cemit_ir_narrow_integer_kind(source->kind) == CTOOL_TRUE) {
        expected = CTOOL_C_TYPE_SIGNED_INT;
    } else {
        return CTOOL_FALSE;
    }
    if (target->kind != expected) {
        return CTOOL_FALSE;
    }
    if (cemit_ir_type_is_i32_integer(context, target_type) == CTOOL_TRUE) {
        return cemit_ir_promoted_i32_integer_kind(expected);
    }
    return cemit_ir_type_is_wide_integer(context, target_type) == CTOOL_TRUE
               ? cemit_ir_wide_standard_integer_kind(expected)
               : CTOOL_FALSE;
}

static ctool_bool cemit_ir_usual_integer_conversion_is_valid(const cemit_context_t *context,
                                                             ctool_u32 source_type,
                                                             ctool_u32 target_type) {
    const ctool_c_type_node_t *source = cemit_unwrapped_type(context, source_type);
    const ctool_c_type_node_t *target = cemit_unwrapped_type(context, target_type);
    if (source == (const ctool_c_type_node_t *)0 || target == (const ctool_c_type_node_t *)0 ||
        cemit_ir_type_is_i32_integer(context, source_type) == CTOOL_FALSE ||
        cemit_ir_type_is_i32_integer(context, target_type) == CTOOL_FALSE ||
        cemit_ir_promoted_i32_integer_kind(source->kind) == CTOOL_FALSE ||
        cemit_ir_promoted_i32_integer_kind(target->kind) == CTOOL_FALSE) {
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

static ctool_bool cemit_ir_wide_usual_integer_conversion_is_valid(const cemit_context_t *context,
                                                                  ctool_u32 source_type,
                                                                  ctool_u32 target_type) {
    const ctool_c_type_node_t *source = cemit_unwrapped_type(context, source_type);
    const ctool_c_type_node_t *target = cemit_unwrapped_type(context, target_type);
    if (source == (const ctool_c_type_node_t *)0 || target == (const ctool_c_type_node_t *)0 ||
        cemit_ir_type_is_wide_integer(context, target_type) == CTOOL_FALSE ||
        cemit_ir_wide_standard_integer_kind(target->kind) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (cemit_ir_type_is_wide_integer(context, source_type) == CTOOL_TRUE) {
        return source->kind == CTOOL_C_TYPE_SIGNED_LONG_LONG &&
                       target->kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    return cemit_ir_type_is_i32_integer(context, source_type) == CTOOL_TRUE
               ? cemit_ir_promoted_i32_integer_kind(source->kind)
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_integer_conversion_is_valid(const cemit_context_t *context,
                                                       ctool_u32 source_type, ctool_u32 target_type,
                                                       ctool_c_conversion_kind_t conversion) {
    const ctool_c_type_node_t *target;
    const ctool_c_type_node_t *source;
    ctool_bool source_wide = cemit_ir_type_is_wide_integer(context, source_type);
    ctool_bool target_wide = cemit_ir_type_is_wide_integer(context, target_type);
    if (source_wide == CTOOL_TRUE || target_wide == CTOOL_TRUE) {
        if (cemit_ir_type_is_value_integer(context, source_type) == CTOOL_FALSE ||
            cemit_ir_type_is_value_integer(context, target_type) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
        if (conversion == CTOOL_C_CONVERSION_NONE || conversion == CTOOL_C_CONVERSION_ASSIGNMENT) {
            return CTOOL_TRUE;
        }
        if (conversion == CTOOL_C_CONVERSION_USUAL_ARITHMETIC) {
            return cemit_ir_wide_usual_integer_conversion_is_valid(context, source_type,
                                                                   target_type);
        }
        if (conversion == CTOOL_C_CONVERSION_INTEGER_PROMOTION) {
            return source_wide == CTOOL_TRUE && target_wide == CTOOL_TRUE
                       ? cemit_ir_integer_promotion_is_valid(context, source_type, target_type)
                       : CTOOL_FALSE;
        }
        if (conversion != CTOOL_C_CONVERSION_QUALIFICATION || source_wide == CTOOL_FALSE ||
            target_wide == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
        source = cemit_unwrapped_type(context, source_type);
        target = cemit_unwrapped_type(context, target_type);
        return source != (const ctool_c_type_node_t *)0 &&
                       target != (const ctool_c_type_node_t *)0 && source->kind == target->kind
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (cemit_ir_type_is_represented_integer(context, source_type) == CTOOL_FALSE ||
        cemit_ir_type_is_represented_integer(context, target_type) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (conversion == CTOOL_C_CONVERSION_NONE || conversion == CTOOL_C_CONVERSION_ASSIGNMENT) {
        return CTOOL_TRUE;
    }
    source = cemit_unwrapped_type(context, source_type);
    target = cemit_unwrapped_type(context, target_type);
    if (source == (const ctool_c_type_node_t *)0 || target == (const ctool_c_type_node_t *)0) {
        return CTOOL_FALSE;
    }
    if (conversion == CTOOL_C_CONVERSION_QUALIFICATION) {
        return source->kind == target->kind &&
                       (source->kind != CTOOL_C_TYPE_ENUM || source == target)
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (conversion == CTOOL_C_CONVERSION_USUAL_ARITHMETIC) {
        return cemit_ir_usual_integer_conversion_is_valid(context, source_type, target_type);
    }
    return conversion == CTOOL_C_CONVERSION_INTEGER_PROMOTION
               ? cemit_ir_integer_promotion_is_valid(context, source_type, target_type)
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_floating_conversion_is_valid(const cemit_context_t *context,
                                                        ctool_u32 source_type,
                                                        ctool_u32 target_type,
                                                        ctool_c_conversion_kind_t conversion) {
    const ctool_c_type_node_t *source = cemit_unwrapped_type(context, source_type);
    const ctool_c_type_node_t *target = cemit_unwrapped_type(context, target_type);
    ctool_bool source_floating;
    ctool_bool target_floating;
    if (source == (const ctool_c_type_node_t *)0 || target == (const ctool_c_type_node_t *)0 ||
        source_type >= context->unit->layout.type_count ||
        target_type >= context->unit->layout.type_count ||
        cemit_type_has_atomic_qualification(context, source_type) == CTOOL_TRUE ||
        cemit_type_has_atomic_qualification(context, target_type) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    source_floating =
        cemit_ir_type_is_floating_value(context, source_type) == CTOOL_TRUE &&
                (source->kind == CTOOL_C_TYPE_FLOAT || source->kind == CTOOL_C_TYPE_DOUBLE ||
                 source->kind == CTOOL_C_TYPE_LONG_DOUBLE)
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    target_floating =
        cemit_ir_type_is_floating_value(context, target_type) == CTOOL_TRUE &&
                (target->kind == CTOOL_C_TYPE_FLOAT || target->kind == CTOOL_C_TYPE_DOUBLE ||
                 target->kind == CTOOL_C_TYPE_LONG_DOUBLE)
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    if (source_floating == CTOOL_TRUE && target_floating == CTOOL_FALSE) {
        const ctool_c_type_layout_t *layout = &context->unit->layout.types[target_type];
        ctool_bool long_double_conversion =
            source->kind == CTOOL_C_TYPE_LONG_DOUBLE &&
                    cemit_ir_type_is_value_integer(context, target_type) == CTOOL_TRUE &&
                    (conversion == CTOOL_C_CONVERSION_NONE ||
                     conversion == CTOOL_C_CONVERSION_ASSIGNMENT)
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool represented_conversion =
            source->kind != CTOOL_C_TYPE_LONG_DOUBLE &&
                    cemit_ir_type_is_represented_integer(context, target_type) == CTOOL_TRUE &&
                    (target->kind == CTOOL_C_TYPE_BOOL || layout->is_signed == CTOOL_TRUE ||
                     layout->size <= 4u) &&
                    (conversion == CTOOL_C_CONVERSION_NONE ||
                     conversion == CTOOL_C_CONVERSION_ASSIGNMENT)
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool unsigned_wide_conversion =
            source->kind == CTOOL_C_TYPE_DOUBLE &&
                    target->kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG &&
                    cemit_ir_type_is_wide_integer(context, target_type) == CTOOL_TRUE &&
                    layout->is_signed == CTOOL_FALSE && conversion == CTOOL_C_CONVERSION_NONE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool assignment_conversion =
            cemit_ir_type_is_value_integer(context, target_type) == CTOOL_TRUE &&
                    conversion == CTOOL_C_CONVERSION_ASSIGNMENT
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        return long_double_conversion == CTOOL_TRUE || represented_conversion == CTOOL_TRUE ||
                       unsigned_wide_conversion == CTOOL_TRUE || assignment_conversion == CTOOL_TRUE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (source_floating == CTOOL_FALSE && target_floating == CTOOL_TRUE) {
        return cemit_ir_type_is_value_integer(context, source_type) == CTOOL_TRUE &&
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

ctool_bool cemit_ir_pointer_conversion_is_valid(cemit_context_t *context,
                                                       ctool_u32 source_type, ctool_u32 target_type,
                                                       ctool_c_conversion_kind_t conversion) {
    ctool_bool valid = CTOOL_FALSE;
    ctool_status_t status = ctool_c_ir_pointer_conversion_is_valid(
        context->job, context->unit, source_type, target_type, conversion, &valid);
    return cemit_ir_relation_result(context, status, valid);
}

ctool_bool cemit_ir_pointer_comparison_types_match(cemit_context_t *context,
                                                          ctool_u32 left_type, ctool_u32 right_type,
                                                          ctool_bool require_object_referents) {
    ctool_bool compatible = CTOOL_FALSE;
    ctool_status_t status = ctool_c_ir_pointer_comparison_types_compatible(
        context->job, context->unit, left_type, right_type, require_object_referents, &compatible);
    return cemit_ir_relation_result(context, status, compatible);
}

ctool_bool cemit_ir_pointer_arithmetic_types_match(cemit_context_t *context,
                                                          ctool_u32 left_type,
                                                          ctool_u32 right_type) {
    ctool_bool compatible = CTOOL_FALSE;
    ctool_status_t status = ctool_c_ir_pointer_arithmetic_types_compatible(
        context->job, context->unit, left_type, right_type, &compatible);
    return cemit_ir_relation_result(context, status, compatible);
}

ctool_bool cemit_ir_array_decay_types_match(cemit_context_t *context, ctool_u32 array_type,
                                                   ctool_u32 pointer_type) {
    ctool_bool compatible = CTOOL_FALSE;
    ctool_status_t status = ctool_c_ir_array_decay_types_compatible(
        context->job, context->unit, array_type, pointer_type, &compatible);
    return cemit_ir_relation_result(context, status, compatible);
}

ctool_bool cemit_ir_type_is_plain_signed_int(const cemit_context_t *context,
                                                    ctool_u32 type) {
    return type < context->unit->graph.type_count &&
                   context->unit->graph.types[type].kind == CTOOL_C_TYPE_SIGNED_INT &&
                   context->unit->graph.types[type].qualifiers == 0u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_x86_mnemonic_t cemit_comparison_predicate(ctool_c_expression_operator_t operation,
                                                       ctool_bool is_signed) {
    if (operation == CTOOL_C_EXPRESSION_OPERATOR_EQUAL) {
        return CTOOL_X86_MN_SETE;
    }
    if (operation == CTOOL_C_EXPRESSION_OPERATOR_NOT_EQUAL) {
        return CTOOL_X86_MN_SETNE;
    }
    if (operation == CTOOL_C_EXPRESSION_OPERATOR_LESS) {
        return is_signed == CTOOL_TRUE ? CTOOL_X86_MN_SETL : CTOOL_X86_MN_SETB;
    }
    if (operation == CTOOL_C_EXPRESSION_OPERATOR_LESS_EQUAL) {
        return is_signed == CTOOL_TRUE ? CTOOL_X86_MN_SETLE : CTOOL_X86_MN_SETBE;
    }
    if (operation == CTOOL_C_EXPRESSION_OPERATOR_GREATER) {
        return is_signed == CTOOL_TRUE ? CTOOL_X86_MN_SETG : CTOOL_X86_MN_SETA;
    }
    return is_signed == CTOOL_TRUE ? CTOOL_X86_MN_SETGE : CTOOL_X86_MN_SETAE;
}

ctool_status_t cemit_x86_push_wide_comparison(cemit_context_t *context,
                                                     ctool_c_expression_operator_t operation,
                                                     ctool_bool is_signed) {
    ctool_u32 equal_patch = CTOOL_C_AST_NONE;
    ctool_u32 equal_after = CTOOL_C_AST_NONE;
    ctool_u32 done_patch = CTOOL_C_AST_NONE;
    ctool_u32 done_after = CTOOL_C_AST_NONE;
    ctool_u32 equal_target;
    ctool_u32 done_target;
    ctool_x86_mnemonic_t predicate;
    ctool_status_t status;
    if (is_signed != CTOOL_FALSE && is_signed != CTOOL_TRUE) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 0u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, CTOOL_X86_MN_CMP, 2u, 1u, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JE, &equal_patch, &equal_after);
    }
    predicate = cemit_comparison_predicate(operation, is_signed);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, predicate, CTOOL_X86_REG_GPR8, 2u, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOVZX, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR8, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JMP, &done_patch, &done_after);
    }
    equal_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, equal_patch, equal_after, equal_target);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_register_at_register(context, 2u, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_binary_register_at_register(context, CTOOL_X86_MN_CMP, 2u, 1u, 0u);
    }
    predicate = cemit_comparison_predicate(operation, CTOOL_FALSE);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, predicate, CTOOL_X86_REG_GPR8, 2u, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOVZX, CTOOL_X86_REG_GPR32, 2u,
                                         CTOOL_X86_REG_GPR8, 2u, 32u);
    }
    done_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, done_patch, done_after, done_target);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    return status;
}

ctool_bool cemit_ir_type_is_complete_aggregate_object(const cemit_context_t *context,
                                                             ctool_u32 type) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
    return type < context->unit->layout.type_count && node != (const ctool_c_type_node_t *)0 &&
                   ((node->kind == CTOOL_C_TYPE_ARRAY &&
                     node->array_bound_kind == CTOOL_C_ARRAY_FIXED) ||
                    (node->kind == CTOOL_C_TYPE_RECORD && node->record_complete == CTOOL_TRUE)) &&
                   context->unit->layout.types[type].is_object == CTOOL_TRUE &&
                   context->unit->layout.types[type].is_complete_object == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_addressable_unspecified_array(const cemit_context_t *context,
                                                                 ctool_u32 type) {
    const ctool_c_type_node_t *array = cemit_unwrapped_type(context, type);
    const ctool_c_type_layout_t *array_layout;
    const ctool_c_type_layout_t *element_layout;
    if (type >= context->unit->layout.type_count || array == (const ctool_c_type_node_t *)0 ||
        array->kind != CTOOL_C_TYPE_ARRAY || array->array_bound_kind != CTOOL_C_ARRAY_UNSPECIFIED ||
        array->referenced_type >= context->unit->layout.type_count ||
        cemit_type_has_atomic_qualification(context, type) == CTOOL_TRUE ||
        cemit_type_has_atomic_qualification(context, array->referenced_type) == CTOOL_TRUE) {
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

ctool_bool cemit_ir_type_is_record_value(const cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
    const ctool_c_type_layout_t *layout = type < context->unit->layout.type_count
                                              ? &context->unit->layout.types[type]
                                              : (const ctool_c_type_layout_t *)0;
    return node != (const ctool_c_type_node_t *)0 && layout != (const ctool_c_type_layout_t *)0 &&
                   node->kind == CTOOL_C_TYPE_RECORD &&
                   (node->record_kind == CTOOL_C_RECORD_STRUCT ||
                    node->record_kind == CTOOL_C_RECORD_UNION) &&
                   node->record_complete == CTOOL_TRUE && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size != 0u &&
                   layout->alignment != 0u && layout->alignment <= 4u &&
                   cemit_power_of_two(layout->alignment) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_complete_record_object(const cemit_context_t *context,
                                                          ctool_u32 type) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
    return node != (const ctool_c_type_node_t *)0 && node->kind == CTOOL_C_TYPE_RECORD &&
                   cemit_ir_type_is_complete_aggregate_object(context, type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_record_types_match(const cemit_context_t *context, ctool_u32 left,
                                                 ctool_u32 right) {
    const ctool_c_type_node_t *left_node = cemit_unwrapped_type(context, left);
    const ctool_c_type_node_t *right_node = cemit_unwrapped_type(context, right);
    return cemit_ir_type_is_record_value(context, left) == CTOOL_TRUE &&
                   cemit_ir_type_is_record_value(context, right) == CTOOL_TRUE &&
                   left_node == right_node &&
                   context->unit->layout.types[left].size == context->unit->layout.types[right].size
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_ir_argument_size(const cemit_context_t *context, ctool_u32 type,
                                             ctool_u32 *size_out) {
    if (size_out == (ctool_u32 *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    *size_out = 0u;
    if (cemit_ir_type_is_represented_scalar(context, type) == CTOOL_TRUE) {
        *size_out = 4u;
        return CTOOL_OK;
    }
    if (cemit_ir_type_is_wide_integer(context, type) == CTOOL_TRUE) {
        *size_out = 8u;
        return CTOOL_OK;
    }
    if (cemit_ir_type_is_floating_value(context, type) == CTOOL_TRUE) {
        *size_out = context->unit->layout.types[type].size;
        return CTOOL_OK;
    }
    if (cemit_ir_type_is_record_value(context, type) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    return cemit_align_value(context->unit->layout.types[type].size, 4u, size_out);
}

ctool_bool cemit_ir_function_returns_record(const cemit_context_t *context,
                                                      const ctool_c_type_node_t *function_type) {
    return function_type != (const ctool_c_type_node_t *)0 &&
                   function_type->kind == CTOOL_C_TYPE_FUNCTION &&
                   cemit_ir_type_is_record_value(context, function_type->referenced_type) ==
                       CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_ir_parameter_offset(const cemit_context_t *context,
                                                const ctool_c_type_node_t *function_type,
                                                ctool_u32 relative_parameter,
                                                ctool_u32 *offset_out) {
    ctool_u32 offset;
    ctool_u32 parameter;
    if (offset_out == (ctool_u32 *)0 || function_type == (const ctool_c_type_node_t *)0 ||
        function_type->kind != CTOOL_C_TYPE_FUNCTION ||
        relative_parameter >= function_type->parameter_count ||
        function_type->first_parameter > context->unit->graph.parameter_type_count ||
        function_type->parameter_count >
            context->unit->graph.parameter_type_count - function_type->first_parameter) {
        return CTOOL_ERR_INTERNAL;
    }
    offset = cemit_ir_function_returns_record(context, function_type) == CTOOL_TRUE ? 12u : 8u;
    for (parameter = 0u; parameter < relative_parameter; parameter++) {
        ctool_u32 parameter_size;
        ctool_status_t status = cemit_ir_argument_size(
            context,
            context->unit->graph.parameter_types[function_type->first_parameter + parameter],
            &parameter_size);
        if (status != CTOOL_OK) {
            return status;
        }
        if (cemit_add_overflows(offset, parameter_size) == CTOOL_TRUE ||
            offset + parameter_size > 0x7fffffffu) {
            return CTOOL_ERR_OVERFLOW;
        }
        offset += parameter_size;
    }
    *offset_out = offset;
    return CTOOL_OK;
}

ctool_bool cemit_ir_type_is_automatic_object(const cemit_context_t *context,
                                                    ctool_u32 type) {
    const ctool_c_type_layout_t *layout;
    if (type >= context->unit->layout.type_count) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[type];
    return (cemit_ir_type_is_value_scalar(context, type) == CTOOL_TRUE ||
            cemit_ir_type_is_complete_aggregate_object(context, type) == CTOOL_TRUE) &&
                   layout->is_object == CTOOL_TRUE && layout->is_complete_object == CTOOL_TRUE &&
                   layout->size != 0u && layout->alignment != 0u && layout->alignment <= 4u &&
                   cemit_power_of_two(layout->alignment) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_initializable_aggregate_object(const cemit_context_t *context,
                                                                  ctool_u32 type) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
    return node != (const ctool_c_type_node_t *)0 &&
                   cemit_ir_type_is_automatic_object(context, type) == CTOOL_TRUE &&
                   ((node->kind == CTOOL_C_TYPE_ARRAY &&
                     node->array_bound_kind == CTOOL_C_ARRAY_FIXED) ||
                    (node->kind == CTOOL_C_TYPE_RECORD &&
                     (node->record_kind == CTOOL_C_RECORD_STRUCT ||
                      node->record_kind == CTOOL_C_RECORD_UNION) &&
                     node->record_complete == CTOOL_TRUE))
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_ir_type_is_character_array(const cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *array = cemit_unwrapped_type(context, type);
    const ctool_c_type_node_t *element =
        array != (const ctool_c_type_node_t *)0 && array->kind == CTOOL_C_TYPE_ARRAY
            ? cemit_unwrapped_type(context, array->referenced_type)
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

ctool_bool cemit_ir_type_is_void(const cemit_context_t *context, ctool_u32 type) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
    return node != (const ctool_c_type_node_t *)0 && node->kind == CTOOL_C_TYPE_VOID ? CTOOL_TRUE
                                                                                     : CTOOL_FALSE;
}
