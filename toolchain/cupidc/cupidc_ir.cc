/**
 * @file cupidc_ir.cc
 * @brief Lower typed CupidC functions to linear IR.
 *
 * Validates the input translation unit, prepares the lowering context,
 * and returns the instructions and argument types owned by that context.
 */

#include "cupidc_ir_internal.h"

ctool_status_t ctool_c_ir_validate_call_slices(const ctool_c_translation_unit_t *unit,
                                               const ctool_c_ir_unit_t *ir, ctool_bool *valid_out) {
    ctool_u32 cursor = 0u;
    ctool_u32 instruction_index;
    if (unit == (const ctool_c_translation_unit_t *)0 || ir == (const ctool_c_ir_unit_t *)0 ||
        valid_out == (ctool_bool *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    *valid_out = CTOOL_FALSE;
    if ((unit->graph.type_count == 0u) != (unit->graph.types == (const ctool_c_type_node_t *)0) ||
        (ir->instruction_count == 0u) !=
            (ir->instructions == (const ctool_c_ir_instruction_t *)0) ||
        (ir->argument_type_count == 0u) != (ir->argument_types == (const ctool_u32 *)0)) {
        return CTOOL_OK;
    }
    for (instruction_index = 0u; instruction_index < ir->instruction_count; instruction_index++) {
        const ctool_c_ir_instruction_t *instruction = &ir->instructions[instruction_index];
        ctool_bool call = instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_DIRECT ||
                                  instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT
                              ? CTOOL_TRUE
                              : CTOOL_FALSE;
        if (call == CTOOL_FALSE) {
            if (instruction->argument_count != 0u ||
                instruction->first_argument_type != CTOOL_C_AST_NONE) {
                return CTOOL_OK;
            }
            continue;
        }
        if (cursor > ir->argument_type_count || instruction->first_argument_type != cursor ||
            instruction->argument_count > ir->argument_type_count - cursor) {
            return CTOOL_OK;
        }
        while (cursor < instruction->first_argument_type + instruction->argument_count) {
            if (ir->argument_types[cursor] >= unit->graph.type_count) {
                return CTOOL_OK;
            }
            cursor++;
        }
    }
    *valid_out = cursor == ir->argument_type_count ? CTOOL_TRUE : CTOOL_FALSE;
    return CTOOL_OK;
}

void cir_zero(void *destination, ctool_u32 size) {
    ctool_u8 *bytes = (ctool_u8 *)destination;
    ctool_u32 index;
    if (destination == (void *)0) {
        return;
    }
    for (index = 0u; index < size; index++) {
        bytes[index] = 0u;
    }
}

static void cir_zero_result(ctool_c_ir_unit_t *result) {
    if (result != (ctool_c_ir_unit_t *)0) {
        cir_zero(result, (ctool_u32)sizeof(*result));
    }
}

ctool_bool cir_string_equal(ctool_string_t left, ctool_string_t right) {
    ctool_u32 index;
    if (left.size != right.size ||
        (left.size != 0u && (left.data == (const char *)0 || right.data == (const char *)0))) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < left.size; index++) {
        if (left.data[index] != right.data[index]) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

ctool_bool cir_add_overflows(ctool_u32 left, ctool_u32 right) {
    return left > 0xffffffffu - right ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool cir_multiply_overflows(ctool_u32 left, ctool_u32 right) {
    return left != 0u && right > 0xffffffffu / left ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_status_t cir_emit_failure(cir_context_t *context, ctool_status_t status,
                                       ctool_u32 code, const ctool_c_pp_location_t *location,
                                       const char *message) {
    ctool_diagnostic_t diagnostic;
    ctool_status_t emitted;
    diagnostic.severity = CTOOL_DIAG_ERROR;
    diagnostic.code = code;
    diagnostic.path =
        location != (const ctool_c_pp_location_t *)0 ? location->path : ctool_string("");
    diagnostic.line = location != (const ctool_c_pp_location_t *)0 ? location->line : 0u;
    diagnostic.column = location != (const ctool_c_pp_location_t *)0 ? location->column : 0u;
    diagnostic.message = ctool_string(message);
    context->failure_reported = CTOOL_TRUE;
    emitted = ctool_job_emit(context->job, &diagnostic);
    return emitted == CTOOL_OK ? status : emitted;
}

ctool_status_t cir_invalid_unit(cir_context_t *context,
                                       const ctool_c_pp_location_t *location) {
    if (context->relation_status != CTOOL_OK) {
        return context->relation_status;
    }
    return cir_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT, location,
                            "CupidC IR lowering received an invalid translation unit");
}

ctool_status_t cir_unsupported_statement(cir_context_t *context,
                                                const ctool_c_pp_location_t *location) {
    if (context->relation_status != CTOOL_OK) {
        return context->relation_status;
    }
    return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_STATEMENT,
                            location, "CupidC IR lowering does not yet support this statement");
}

ctool_status_t cir_unsupported_expression(cir_context_t *context,
                                                 const ctool_c_pp_location_t *location) {
    if (context->relation_status != CTOOL_OK) {
        return context->relation_status;
    }
    return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_EXPRESSION,
                            location, "CupidC IR lowering does not yet support this expression");
}

ctool_status_t cir_unsupported_conversion(cir_context_t *context,
                                                 const ctool_c_pp_location_t *location) {
    if (context->relation_status != CTOOL_OK) {
        return context->relation_status;
    }
    return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_CONVERSION,
                            location, "CupidC IR lowering does not yet support this conversion");
}

ctool_status_t cir_unsupported_type(cir_context_t *context,
                                           const ctool_c_pp_location_t *location) {
    if (context->relation_status != CTOOL_OK) {
        return context->relation_status;
    }
    return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
                            location, "CupidC IR lowering does not yet support this value type");
}

ctool_status_t cir_unsupported_initializer_leaf(cir_context_t *context,
                                                       const ctool_c_pp_location_t *location,
                                                       const char *message) {
    if (context->relation_status != CTOOL_OK) {
        return context->relation_status;
    }
    return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
                            location, message);
}

static ctool_bool cir_expression_semantic_flags_are_valid(const ctool_c_expression_t *expression) {
    ctool_u32 expected_null = expression->kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION &&
                                      expression->conversion == CTOOL_C_CONVERSION_NULL_POINTER &&
                                      expression->child_count == 1u
                                  ? CTOOL_C_EXPRESSION_SEMANTIC_NULL_POINTER_CONSTANT
                                  : 0u;
    ctool_u32 constant_flags =
        expression->semantic_flags & (CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION |
                                      CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION_NONZERO);
    return (expression->semantic_flags & ~CTOOL_C_EXPRESSION_SEMANTIC_ALL) == 0u &&
                   (expression->semantic_flags &
                    CTOOL_C_EXPRESSION_SEMANTIC_NULL_POINTER_CONSTANT) == expected_null &&
                   ((constant_flags & CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION_NONZERO) ==
                        0u ||
                    (constant_flags & CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION) != 0u)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_binding_has_function_definition(const ctool_c_translation_unit_t *unit,
                                                      ctool_u32 binding) {
    ctool_u32 index;
    for (index = 0u; index < unit->function_definition_count; index++) {
        if (unit->function_definitions[index].binding == binding) {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

static ctool_status_t cir_validate_unit_shape(cir_context_t *context) {
    const ctool_c_translation_unit_t *unit = context->unit;
    ctool_u32 binding;
    ctool_u32 expression;
    ctool_u32 statement;
    if ((unit->graph.type_count != 0u && unit->graph.types == (const ctool_c_type_node_t *)0) ||
        (unit->graph.member_count != 0u &&
         unit->graph.members == (const ctool_c_record_member_t *)0) ||
        (unit->graph.parameter_type_count != 0u &&
         unit->graph.parameter_types == (const ctool_u32 *)0) ||
        unit->layout.type_count != unit->graph.type_count ||
        unit->layout.member_count != unit->graph.member_count ||
        (unit->layout.type_count != 0u && unit->layout.types == (const ctool_c_type_layout_t *)0) ||
        (unit->layout.member_count != 0u &&
         unit->layout.members == (const ctool_c_member_layout_t *)0) ||
        (unit->binding_count != 0u && unit->bindings == (const ctool_c_binding_t *)0) ||
        (unit->object_definition_count != 0u &&
         unit->object_definitions == (const ctool_c_object_definition_t *)0) ||
        (unit->block_binding_count != 0u &&
         unit->block_bindings == (const ctool_c_block_binding_t *)0) ||
        (unit->initializer_count != 0u && unit->initializers == (const ctool_c_initializer_t *)0) ||
        (unit->initializer_element_count != 0u &&
         unit->initializer_elements == (const ctool_c_initializer_element_t *)0) ||
        (unit->label_count != 0u && unit->labels == (const ctool_c_label_t *)0) ||
        unit->parameter_count != unit->graph.parameter_type_count ||
        (unit->parameter_count != 0u && unit->parameters == (const ctool_c_parameter_t *)0) ||
        (unit->function_definition_count != 0u &&
         unit->function_definitions == (const ctool_c_function_definition_t *)0) ||
        (unit->statement_count != 0u && unit->statements == (const ctool_c_statement_t *)0) ||
        (unit->statement_child_count != 0u && unit->statement_children == (const ctool_u32 *)0) ||
        (unit->assembly_count == 0u) != (unit->assemblies == (const ctool_c_assembly_t *)0) ||
        (unit->file_assembly_count == 0u) !=
            (unit->file_assemblies == (const ctool_c_assembly_t *)0) ||
        (unit->assembly_operand_count == 0u) !=
            (unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) ||
        (unit->expression_count != 0u && unit->expressions == (const ctool_c_expression_t *)0) ||
        (unit->expression_child_count != 0u && unit->expression_children == (const ctool_u32 *)0)) {
        return cir_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    for (binding = 0u; binding < unit->binding_count; binding++) {
        const ctool_c_binding_t *candidate = &unit->bindings[binding];
        ctool_bool has_section =
            (candidate->attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
        ctool_bool unused =
            (candidate->attributes & CTOOL_C_DECL_ATTR_UNUSED) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
        ctool_bool used =
            (candidate->attributes & CTOOL_C_DECL_ATTR_USED) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
        ctool_bool noinline =
            (candidate->attributes & CTOOL_C_DECL_ATTR_NOINLINE) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
        ctool_bool naked =
            (candidate->attributes & CTOOL_C_DECL_ATTR_NAKED) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
        ctool_bool general_regs_only =
            (candidate->attributes & CTOOL_C_DECL_ATTR_TARGET_GENERAL_REGS_ONLY) != 0u
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool weak =
            (candidate->attributes & CTOOL_C_DECL_ATTR_WEAK) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
        ctool_bool external_definition = (candidate->function_declaration_flags &
                                          CTOOL_C_FUNCTION_DECL_EXTERNAL_DEFINITION) != 0u
                                             ? CTOOL_TRUE
                                             : CTOOL_FALSE;
        ctool_bool inline_declaration =
            (candidate->function_declaration_flags & CTOOL_C_FUNCTION_DECL_INLINE) != 0u
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if ((candidate->attributes & ~CTOOL_C_DECL_ATTR_ALL) != 0u ||
            (candidate->function_declaration_flags & ~CTOOL_C_FUNCTION_DECL_ALL) != 0u ||
            (candidate->function_declaration_flags != 0u &&
             candidate->kind != CTOOL_C_BINDING_FUNCTION) ||
            (inline_declaration == CTOOL_TRUE && candidate->linkage == CTOOL_C_LINKAGE_EXTERNAL &&
             cir_binding_has_function_definition(unit, binding) == CTOOL_FALSE) ||
            (external_definition == CTOOL_TRUE &&
             (inline_declaration == CTOOL_FALSE || candidate->linkage != CTOOL_C_LINKAGE_EXTERNAL ||
              candidate->file_scope_visible == CTOOL_FALSE)) ||
            (weak == CTOOL_TRUE && (candidate->kind != CTOOL_C_BINDING_OBJECT &&
                                    candidate->kind != CTOOL_C_BINDING_FUNCTION)) ||
            (weak == CTOOL_TRUE && candidate->linkage != CTOOL_C_LINKAGE_EXTERNAL) ||
            (has_section == CTOOL_FALSE && candidate->section_name.size != 0u) ||
            (has_section == CTOOL_TRUE && candidate->type >= unit->graph.type_count) ||
            (has_section == CTOOL_TRUE && (candidate->kind != CTOOL_C_BINDING_OBJECT &&
                                           candidate->kind != CTOOL_C_BINDING_FUNCTION)) ||
            (has_section == CTOOL_TRUE && candidate->file_scope_visible == CTOOL_FALSE) ||
            (has_section == CTOOL_TRUE &&
             ctool_c_section_name_is_valid(candidate->section_name) == CTOOL_FALSE) ||
            (unused == CTOOL_TRUE && candidate->type >= unit->graph.type_count) ||
            (unused == CTOOL_TRUE && (candidate->kind != CTOOL_C_BINDING_OBJECT &&
                                      candidate->kind != CTOOL_C_BINDING_FUNCTION)) ||
            (unused == CTOOL_TRUE && candidate->file_scope_visible == CTOOL_FALSE) ||
            (used == CTOOL_TRUE && candidate->type >= unit->graph.type_count) ||
            (used == CTOOL_TRUE && (candidate->kind != CTOOL_C_BINDING_OBJECT &&
                                    candidate->kind != CTOOL_C_BINDING_FUNCTION)) ||
            (used == CTOOL_TRUE && candidate->file_scope_visible == CTOOL_FALSE) ||
            ((noinline == CTOOL_TRUE || naked == CTOOL_TRUE || general_regs_only == CTOOL_TRUE) &&
             (candidate->kind != CTOOL_C_BINDING_FUNCTION ||
              candidate->type >= unit->graph.type_count ||
              candidate->file_scope_visible == CTOOL_FALSE))) {
            return cir_invalid_unit(context, &candidate->location);
        }
    }
    for (expression = 0u; expression < unit->expression_count; expression++) {
        const ctool_c_expression_t *candidate = &unit->expressions[expression];
        if (cir_expression_semantic_flags_are_valid(candidate) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &candidate->location);
        }
        if (candidate->kind == CTOOL_C_EXPRESSION_ATOMIC_LOAD ||
            candidate->kind == CTOOL_C_EXPRESSION_ATOMIC_STORE ||
            candidate->kind == CTOOL_C_EXPRESSION_ATOMIC_EXCHANGE ||
            candidate->kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_ADD ||
            candidate->kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_OR) {
            ctool_status_t status = cir_validate_atomic_expression_shape(
                context, expression, candidate, (ctool_u32 *)0, (ctool_u32 *)0, (ctool_u32 *)0);
            if (status != CTOOL_OK) {
                return status;
            }
        }
    }
    for (statement = 0u; statement < unit->statement_count; statement++) {
        const ctool_c_statement_t *candidate = &unit->statements[statement];
        if ((candidate->kind == CTOOL_C_STATEMENT_ASSEMBLY &&
             candidate->assembly == CTOOL_C_AST_NONE) ||
            (candidate->kind != CTOOL_C_STATEMENT_ASSEMBLY &&
             candidate->assembly != CTOOL_C_AST_NONE)) {
            return cir_invalid_unit(context, &candidate->location);
        }
    }
    {
        ctool_status_t status = cir_validate_assembly_slices(context);
        return status == CTOOL_OK ? cir_validate_file_assemblies(context) : status;
    }
}

static ctool_status_t cir_validate_argument_type_slices(const cir_context_t *context) {
    ctool_c_ir_unit_t candidate;
    ctool_bool valid = CTOOL_FALSE;
    ctool_status_t status;
    cir_zero(&candidate, (ctool_u32)sizeof(candidate));
    candidate.instructions = context->instructions;
    candidate.instruction_count = context->instruction_count;
    candidate.argument_types = context->argument_types;
    candidate.argument_type_count = context->argument_type_count;
    status = ctool_c_ir_validate_call_slices(context->unit, &candidate, &valid);
    return status == CTOOL_OK && valid == CTOOL_TRUE ? CTOOL_OK : CTOOL_ERR_INTERNAL;
}

ctool_status_t cir_alloc_array(cir_context_t *context, ctool_u32 count,
                                      ctool_u32 element_size, void **array_out) {
    *array_out = (void *)0;
    if (count == 0u) {
        return CTOOL_OK;
    }
    return ctool_arena_alloc_zero(context->arena, count, element_size, (ctool_u32)sizeof(void *),
                                  array_out);
}

static ctool_status_t cir_validate_initializer_ownership(cir_context_t *context) {
    ctool_arena_mark_t mark = ctool_arena_mark(context->arena);
    ctool_u32 *owners = (ctool_u32 *)0;
    ctool_u32 *expression_limits = (ctool_u32 *)0;
    const ctool_c_pp_location_t *invalid_location = (const ctool_c_pp_location_t *)0;
    ctool_bool valid = CTOOL_TRUE;
    ctool_status_t status = cir_alloc_array(context, context->unit->initializer_count,
                                            (ctool_u32)sizeof(*owners), (void **)&owners);
    ctool_status_t rewind_status;
    ctool_u32 element_cursor = 0u;
    ctool_u32 index;
    if (status == CTOOL_OK) {
        status =
            cir_alloc_array(context, context->unit->initializer_count,
                            (ctool_u32)sizeof(*expression_limits), (void **)&expression_limits);
    }
    for (index = 0u;
         status == CTOOL_OK && valid == CTOOL_TRUE && index < context->unit->initializer_count;
         index++) {
        const ctool_c_initializer_t *initializer = &context->unit->initializers[index];
        ctool_u32 child_offset;
        if ((initializer->kind == CTOOL_C_INITIALIZER_INTEGER &&
             cir_static_integer_initializer_is_valid(context, initializer) == CTOOL_FALSE) ||
            (initializer->kind == CTOOL_C_INITIALIZER_FLOATING &&
             cir_static_floating_initializer_is_valid(context, initializer) == CTOOL_FALSE) ||
            (initializer->kind != CTOOL_C_INITIALIZER_INTEGER &&
             initializer->kind != CTOOL_C_INITIALIZER_FLOATING &&
             initializer->floating_high_bits != 0u)) {
            invalid_location = &initializer->location;
            valid = CTOOL_FALSE;
            break;
        }
        if (initializer->kind != CTOOL_C_INITIALIZER_LIST) {
            continue;
        }
        if (initializer->element_count == 0u || initializer->first_element != element_cursor ||
            initializer->first_element > context->unit->initializer_element_count ||
            initializer->element_count >
                context->unit->initializer_element_count - initializer->first_element) {
            invalid_location = &initializer->location;
            valid = CTOOL_FALSE;
            break;
        }
        for (child_offset = 0u; valid == CTOOL_TRUE && child_offset < initializer->element_count;
             child_offset++) {
            ctool_u32 child =
                context->unit->initializer_elements[initializer->first_element + child_offset]
                    .initializer;
            if (child >= index || owners[child] != 0u) {
                invalid_location = &initializer->location;
                if (child < context->unit->initializer_count) {
                    invalid_location = &context->unit->initializers[child].location;
                }
                valid = CTOOL_FALSE;
            } else {
                owners[child] = 1u;
            }
        }
        element_cursor += initializer->element_count;
    }
    if (status == CTOOL_OK && valid == CTOOL_TRUE &&
        element_cursor != context->unit->initializer_element_count) {
        valid = CTOOL_FALSE;
    }
    for (index = 0u; status == CTOOL_OK && valid == CTOOL_TRUE &&
                     index < context->unit->object_definition_count;
         index++) {
        const ctool_c_object_definition_t *definition = &context->unit->object_definitions[index];
        ctool_u32 root = definition->initializer;
        if (root >= context->unit->initializer_count || owners[root] != 0u) {
            invalid_location = &definition->location;
            valid = CTOOL_FALSE;
        } else {
            owners[root] = 1u;
            status = cir_validate_static_scalar_initializer_forest(context, root, 0u);
        }
    }
    for (index = 0u;
         status == CTOOL_OK && valid == CTOOL_TRUE && index < context->unit->block_binding_count;
         index++) {
        const ctool_c_block_binding_t *binding = &context->unit->block_bindings[index];
        ctool_u32 root = binding->initializer;
        if (root == CTOOL_C_AST_NONE) {
            continue;
        }
        if (root >= context->unit->initializer_count || owners[root] != 0u) {
            invalid_location = &binding->location;
            valid = CTOOL_FALSE;
        } else {
            owners[root] = 1u;
        }
    }
    for (index = 0u;
         status == CTOOL_OK && valid == CTOOL_TRUE && index < context->unit->expression_count;
         index++) {
        const ctool_c_expression_t *expression = &context->unit->expressions[index];
        ctool_u32 root;
        if (expression->kind != CTOOL_C_EXPRESSION_COMPOUND_LITERAL) {
            continue;
        }
        root = expression->reference;
        if (root >= context->unit->initializer_count || owners[root] != 0u ||
            index == 0xffffffffu) {
            invalid_location = &expression->location;
            valid = CTOOL_FALSE;
        } else {
            owners[root] = 1u;
            expression_limits[root] = index + 1u;
        }
    }
    for (index = context->unit->initializer_count;
         status == CTOOL_OK && valid == CTOOL_TRUE && index != 0u;) {
        const ctool_c_initializer_t *initializer;
        ctool_u32 child_offset;
        index--;
        if (expression_limits[index] == 0u) {
            continue;
        }
        initializer = &context->unit->initializers[index];
        if (initializer->kind == CTOOL_C_INITIALIZER_EXPRESSION &&
            initializer->expression >= expression_limits[index] - 1u) {
            invalid_location = &initializer->location;
            valid = CTOOL_FALSE;
            break;
        }
        if (initializer->kind != CTOOL_C_INITIALIZER_LIST) {
            continue;
        }
        for (child_offset = 0u; valid == CTOOL_TRUE && child_offset < initializer->element_count;
             child_offset++) {
            ctool_u32 child =
                context->unit->initializer_elements[initializer->first_element + child_offset]
                    .initializer;
            if (child >= index || expression_limits[child] != 0u) {
                invalid_location = &initializer->location;
                valid = CTOOL_FALSE;
            } else {
                expression_limits[child] = expression_limits[index];
            }
        }
    }
    for (index = 0u;
         status == CTOOL_OK && valid == CTOOL_TRUE && index < context->unit->initializer_count;
         index++) {
        if (owners[index] != 1u) {
            invalid_location = &context->unit->initializers[index].location;
            valid = CTOOL_FALSE;
        }
    }
    rewind_status = ctool_arena_rewind(context->arena, mark);
    if (rewind_status != CTOOL_OK) {
        return rewind_status;
    }
    if (status != CTOOL_OK) {
        return status;
    }
    return valid == CTOOL_TRUE ? CTOOL_OK : cir_invalid_unit(context, invalid_location);
}

ctool_status_t ctool_c_lower_ir(ctool_job_t *job, const ctool_c_translation_unit_t *unit,
                                ctool_c_ir_unit_t *result_out) {
    cir_context_t context;
    ctool_arena_mark_t mark;
    ctool_u32 instruction_count = 0u;
    ctool_u32 argument_type_count = 0u;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    ctool_status_t rewind_status;
    cir_zero_result(result_out);
    if (job == (ctool_job_t *)0 || result_out == (ctool_c_ir_unit_t *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    cir_zero(&context, (ctool_u32)sizeof(context));
    context.job = job;
    context.unit = unit;
    context.arena = ctool_job_arena(job);
    mark = ctool_arena_mark(context.arena);
    diagnostic_count = ctool_job_diagnostic_count(job);
    if (unit == (const ctool_c_translation_unit_t *)0) {
        status = cir_emit_failure(&context, CTOOL_ERR_INVALID_ARGUMENT,
                                  CTOOL_C_IR_DIAG_INVALID_REQUEST, (const ctool_c_pp_location_t *)0,
                                  "CupidC IR lowering requires a typed translation unit");
    } else {
        status = cir_validate_unit_shape(&context);
    }
    if (status == CTOOL_OK) {
        status =
            cir_alloc_array(&context, unit->label_count, (ctool_u32)sizeof(*context.label_targets),
                            (void **)&context.label_targets);
    }
    if (status == CTOOL_OK) {
        status = cir_alloc_array(&context, unit->label_count,
                                 (ctool_u32)sizeof(*context.label_reachable),
                                 (void **)&context.label_reachable);
    }
    if (status == CTOOL_OK) {
        status = cir_validate_initializer_ownership(&context);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_functions(&context);
        instruction_count = context.instruction_count;
        argument_type_count = context.argument_type_count;
    }
    if (status == CTOOL_OK) {
        status =
            cir_alloc_array(&context, unit->function_definition_count,
                            (ctool_u32)sizeof(ctool_c_ir_function_t), (void **)&context.functions);
    }
    if (status == CTOOL_OK) {
        status = cir_alloc_array(&context, instruction_count,
                                 (ctool_u32)sizeof(ctool_c_ir_instruction_t),
                                 (void **)&context.instructions);
    }
    if (status == CTOOL_OK) {
        status = cir_alloc_array(&context, argument_type_count, (ctool_u32)sizeof(ctool_u32),
                                 (void **)&context.argument_types);
    }
    if (status == CTOOL_OK) {
        status = cir_alloc_array(&context, unit->file_assembly_count, (ctool_u32)sizeof(ctool_u32),
                                 (void **)&context.file_assemblies);
    }
    if (status == CTOOL_OK) {
        ctool_u32 file_assembly;
        for (file_assembly = 0u; file_assembly < unit->file_assembly_count; file_assembly++) {
            context.file_assemblies[file_assembly] = file_assembly;
        }
    }
    if (status == CTOOL_OK) {
        context.instruction_capacity = instruction_count;
        context.argument_type_capacity = argument_type_count;
        status = cir_lower_functions(&context);
        if (status == CTOOL_OK && (context.instruction_count != instruction_count ||
                                   context.argument_type_count != argument_type_count)) {
            status = CTOOL_ERR_INTERNAL;
        }
    }
    if (status == CTOOL_OK) {
        status = cir_validate_argument_type_slices(&context);
    }
    if (status != CTOOL_OK && context.failure_reported == CTOOL_FALSE &&
        ctool_job_diagnostic_count(job) == diagnostic_count) {
        if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_NO_MEMORY ||
            status == CTOOL_ERR_OVERFLOW) {
            status = cir_emit_failure(&context, status, CTOOL_C_IR_DIAG_LIMIT,
                                      (const ctool_c_pp_location_t *)0,
                                      "CupidC IR lowering exceeded a configured resource limit");
        } else {
            status = cir_emit_failure(&context, status, CTOOL_C_IR_DIAG_INTERNAL,
                                      (const ctool_c_pp_location_t *)0,
                                      "CupidC IR lowering failed before publishing a result");
        }
    }
    if (status != CTOOL_OK) {
        rewind_status = ctool_arena_rewind(context.arena, mark);
        cir_zero_result(result_out);
        return rewind_status == CTOOL_OK ? status : rewind_status;
    }
    result_out->functions = context.functions;
    result_out->function_count = unit->function_definition_count;
    result_out->file_assemblies = context.file_assemblies;
    result_out->file_assembly_count = unit->file_assembly_count;
    result_out->instructions = context.instructions;
    result_out->instruction_count = instruction_count;
    result_out->argument_types = context.argument_types;
    result_out->argument_type_count = argument_type_count;
    return CTOOL_OK;
}
