/**
 * @file cupidc_ir_functions.cc
 * @brief Lower CupidC function bodies and publish their IR ranges.
 *
 * Prepares function-local bindings and labels, lowers the body, and
 * checks the resulting entry, exits and branch targets.
 */

#include "cupidc_ir_internal.h"

static ctool_status_t cir_scan_expression_bindings(cir_context_t *context,
                                                   ctool_u32 expression_index, ctool_u32 depth,
                                                   ctool_u32 *binding_cursor);

static ctool_status_t cir_scan_initializer_bindings(cir_context_t *context,
                                                    ctool_u32 initializer_index, ctool_u32 depth,
                                                    ctool_u32 *binding_cursor) {
    const ctool_c_initializer_t *initializer;
    ctool_u32 child_offset;
    if (depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
        return cir_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_IR_DIAG_LIMIT,
                                (const ctool_c_pp_location_t *)0,
                                "CupidC IR lowering exceeded a configured resource limit");
    }
    if (initializer_index >= context->unit->initializer_count) {
        return cir_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    initializer = &context->unit->initializers[initializer_index];
    if ((initializer->first_block_binding == CTOOL_C_AST_NONE &&
         initializer->block_binding_count != 0u) ||
        (initializer->first_block_binding != CTOOL_C_AST_NONE &&
         (initializer->block_binding_count == 0u ||
          initializer->first_block_binding > context->unit->block_binding_count ||
          initializer->block_binding_count >
              context->unit->block_binding_count - initializer->first_block_binding))) {
        return cir_invalid_unit(context, &initializer->location);
    }
    if (initializer->first_block_binding != CTOOL_C_AST_NONE) {
        ctool_u32 binding_offset;
        if (initializer->first_block_binding != *binding_cursor) {
            return cir_invalid_unit(context, &initializer->location);
        }
        for (binding_offset = 0u; binding_offset < initializer->block_binding_count;
             binding_offset++) {
            ctool_status_t status = cir_validate_block_enumerator(
                context, initializer->first_block_binding + binding_offset, CTOOL_C_AST_NONE,
                initializer_index, &initializer->location);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        *binding_cursor += initializer->block_binding_count;
    }
    if (initializer->kind == CTOOL_C_INITIALIZER_EXPRESSION) {
        return cir_scan_expression_bindings(context, initializer->expression, depth + 1u,
                                            binding_cursor);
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
            cir_scan_initializer_bindings(context, child, depth + 1u, binding_cursor);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cir_scan_expression_bindings(cir_context_t *context,
                                                   ctool_u32 expression_index, ctool_u32 depth,
                                                   ctool_u32 *binding_cursor) {
    const ctool_c_expression_t *expression;
    ctool_u32 child_offset;
    if (depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
        return cir_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_IR_DIAG_LIMIT,
                                (const ctool_c_pp_location_t *)0,
                                "CupidC IR lowering exceeded a configured resource limit");
    }
    if (expression_index >= context->unit->expression_count) {
        return cir_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    expression = &context->unit->expressions[expression_index];
    if ((expression->first_block_binding == CTOOL_C_AST_NONE &&
         (expression->block_binding_count != 0u || expression->block_binding_child_offset != 0u)) ||
        (expression->first_block_binding != CTOOL_C_AST_NONE &&
         (expression->block_binding_count == 0u ||
          expression->block_binding_child_offset > expression->child_count ||
          expression->first_block_binding > context->unit->block_binding_count ||
          expression->block_binding_count >
              context->unit->block_binding_count - expression->first_block_binding))) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (expression->child_count != 0u &&
        (expression->first_child > context->unit->expression_child_count ||
         expression->child_count >
             context->unit->expression_child_count - expression->first_child)) {
        return cir_invalid_unit(context, &expression->location);
    }
    for (child_offset = 0u; child_offset <= expression->child_count; child_offset++) {
        if (expression->first_block_binding != CTOOL_C_AST_NONE &&
            expression->block_binding_child_offset == child_offset) {
            ctool_u32 binding_offset;
            if (expression->first_block_binding != *binding_cursor) {
                return cir_invalid_unit(context, &expression->location);
            }
            for (binding_offset = 0u; binding_offset < expression->block_binding_count;
                 binding_offset++) {
                ctool_u32 binding_index = expression->first_block_binding + binding_offset;
                const ctool_c_block_binding_t *binding;
                ctool_status_t status;
                if (binding_index >= context->unit->block_binding_count) {
                    return cir_invalid_unit(context, &expression->location);
                }
                binding = &context->unit->block_bindings[binding_index];
                status =
                    binding->kind == CTOOL_C_BINDING_ENUMERATOR
                        ? cir_validate_block_enumerator(context, binding_index, expression_index,
                                                        CTOOL_C_AST_NONE, &expression->location)
                        : cir_validate_implicit_function_binding(
                              context, binding_index, expression_index, &expression->location);
                if (status != CTOOL_OK) {
                    return status;
                }
            }
            *binding_cursor += expression->block_binding_count;
        }
        if (child_offset < expression->child_count) {
            ctool_u32 child =
                context->unit->expression_children[expression->first_child + child_offset];
            ctool_status_t status;
            if (child >= expression_index || child >= context->unit->expression_count) {
                return cir_invalid_unit(context, &expression->location);
            }
            status = cir_scan_expression_bindings(context, child, depth + 1u, binding_cursor);
            if (status != CTOOL_OK) {
                return status;
            }
        }
    }
    if (expression->kind == CTOOL_C_EXPRESSION_BLOCK_BINDING &&
        (expression->reference < context->function_first_block_binding ||
         expression->reference >= *binding_cursor)) {
        return cir_invalid_unit(context, &expression->location);
    }
    if (expression->kind == CTOOL_C_EXPRESSION_COMPOUND_LITERAL) {
        return cir_scan_initializer_bindings(context, expression->reference, depth + 1u,
                                             binding_cursor);
    }
    return CTOOL_OK;
}

static ctool_status_t cir_scan_declaration_bindings(cir_context_t *context,
                                                    ctool_u32 statement_index, ctool_u32 depth,
                                                    ctool_u32 *binding_cursor) {
    const ctool_c_statement_t *statement;
    ctool_u32 child_offset;
    ctool_status_t status;
    if (depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
        return cir_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_IR_DIAG_LIMIT,
                                (const ctool_c_pp_location_t *)0,
                                "CupidC IR lowering exceeded a configured resource limit");
    }
    if (statement_index >= context->unit->statement_count) {
        return cir_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    statement = &context->unit->statements[statement_index];
    if (statement->kind == CTOOL_C_STATEMENT_DECLARATION) {
        ctool_u32 binding_end;
        if (statement->first_block_binding == CTOOL_C_AST_NONE ||
            statement->first_block_binding != *binding_cursor ||
            statement->first_block_binding > context->unit->block_binding_count ||
            statement->block_binding_count >
                context->unit->block_binding_count - statement->first_block_binding ||
            cir_add_overflows(statement->first_block_binding, statement->block_binding_count) ==
                CTOOL_TRUE) {
            return cir_invalid_unit(context, &statement->location);
        }
        binding_end = statement->first_block_binding + statement->block_binding_count;
        while (*binding_cursor < binding_end) {
            const ctool_c_block_binding_t *binding =
                &context->unit->block_bindings[*binding_cursor];
            if (binding->activation_expression != CTOOL_C_AST_NONE ||
                binding->activation_initializer != CTOOL_C_AST_NONE) {
                return cir_invalid_unit(context, &binding->location);
            }
            if (binding->kind == CTOOL_C_BINDING_ENUMERATOR) {
                status = cir_validate_block_enumerator(context, *binding_cursor, CTOOL_C_AST_NONE,
                                                       CTOOL_C_AST_NONE, &statement->location);
                if (status != CTOOL_OK) {
                    return status;
                }
            }
            (*binding_cursor)++;
            if (binding->kind == CTOOL_C_BINDING_OBJECT &&
                binding->initializer != CTOOL_C_AST_NONE) {
                status = cir_scan_initializer_bindings(context, binding->initializer, depth + 1u,
                                                       binding_cursor);
                if (status != CTOOL_OK || *binding_cursor > binding_end) {
                    return status != CTOOL_OK ? status
                                              : cir_invalid_unit(context, &statement->location);
                }
            }
        }
        return *binding_cursor == binding_end ? CTOOL_OK
                                              : cir_invalid_unit(context, &statement->location);
    }
    if (statement->kind == CTOOL_C_STATEMENT_EXPRESSION ||
        statement->kind == CTOOL_C_STATEMENT_RETURN) {
        return statement->expression == CTOOL_C_AST_NONE
                   ? CTOOL_OK
                   : cir_scan_expression_bindings(context, statement->expression, depth + 1u,
                                                  binding_cursor);
    }
    if (statement->kind == CTOOL_C_STATEMENT_COMPOUND) {
        if (statement->first_child > context->unit->statement_child_count ||
            statement->child_count >
                context->unit->statement_child_count - statement->first_child) {
            return cir_invalid_unit(context, &statement->location);
        }
        for (child_offset = 0u; child_offset < statement->child_count; child_offset++) {
            ctool_u32 child =
                context->unit->statement_children[statement->first_child + child_offset];
            if (child >= statement_index || child >= context->unit->statement_count) {
                return cir_invalid_unit(context, &statement->location);
            }
            status = cir_scan_declaration_bindings(context, child, depth + 1u, binding_cursor);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        return CTOOL_OK;
    }
    if (statement->kind == CTOOL_C_STATEMENT_FOR) {
        if (statement->initializer_statement != CTOOL_C_AST_NONE) {
            if (statement->initializer_statement >= statement_index ||
                statement->initializer_statement >= context->unit->statement_count) {
                return cir_invalid_unit(context, &statement->location);
            }
            status = cir_scan_declaration_bindings(context, statement->initializer_statement,
                                                   depth + 1u, binding_cursor);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        if (statement->condition != CTOOL_C_AST_NONE) {
            status = cir_scan_expression_bindings(context, statement->condition, depth + 1u,
                                                  binding_cursor);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        if (statement->iteration != CTOOL_C_AST_NONE) {
            status = cir_scan_expression_bindings(context, statement->iteration, depth + 1u,
                                                  binding_cursor);
            if (status != CTOOL_OK) {
                return status;
            }
        }
    } else if (statement->kind == CTOOL_C_STATEMENT_IF ||
               statement->kind == CTOOL_C_STATEMENT_WHILE ||
               statement->kind == CTOOL_C_STATEMENT_SWITCH) {
        status =
            cir_scan_expression_bindings(context, statement->condition, depth + 1u, binding_cursor);
        if (status != CTOOL_OK) {
            return status;
        }
    } else if (statement->kind == CTOOL_C_STATEMENT_CASE) {
        status = cir_scan_expression_bindings(context, statement->expression, depth + 1u,
                                              binding_cursor);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (statement->kind == CTOOL_C_STATEMENT_DO) {
        if (statement->body >= statement_index ||
            statement->body >= context->unit->statement_count) {
            return cir_invalid_unit(context, &statement->location);
        }
        status =
            cir_scan_declaration_bindings(context, statement->body, depth + 1u, binding_cursor);
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_scan_expression_bindings(context, statement->condition, depth + 1u,
                                            binding_cursor);
    }
    if (statement->kind == CTOOL_C_STATEMENT_FOR || statement->kind == CTOOL_C_STATEMENT_IF ||
        statement->kind == CTOOL_C_STATEMENT_WHILE || statement->kind == CTOOL_C_STATEMENT_SWITCH ||
        statement->kind == CTOOL_C_STATEMENT_CASE || statement->kind == CTOOL_C_STATEMENT_DEFAULT ||
        statement->kind == CTOOL_C_STATEMENT_LABEL) {
        if (statement->body >= statement_index ||
            statement->body >= context->unit->statement_count) {
            return cir_invalid_unit(context, &statement->location);
        }
        status =
            cir_scan_declaration_bindings(context, statement->body, depth + 1u, binding_cursor);
        if (status != CTOOL_OK) {
            return status;
        }
        if (statement->kind == CTOOL_C_STATEMENT_IF && statement->else_body != CTOOL_C_AST_NONE) {
            if (statement->else_body >= statement_index ||
                statement->else_body >= context->unit->statement_count) {
                return cir_invalid_unit(context, &statement->location);
            }
            return cir_scan_declaration_bindings(context, statement->else_body, depth + 1u,
                                                 binding_cursor);
        }
    }
    return CTOOL_OK;
}

static ctool_status_t
cir_prepare_function_block_bindings(cir_context_t *context,
                                    const ctool_c_function_definition_t *definition,
                                    const ctool_c_statement_t *body) {
    ctool_u32 binding_cursor = context->block_binding_cursor;
    ctool_u32 binding_offset;
    ctool_u32 child_offset;
    ctool_status_t status;
    context->function_first_block_binding = binding_cursor;
    context->function_block_binding_count = 0u;
    context->visible_block_binding_end = binding_cursor;
    if (definition->first_block_binding != binding_cursor ||
        definition->first_block_binding > context->unit->block_binding_count ||
        definition->block_binding_count >
            context->unit->block_binding_count - definition->first_block_binding) {
        return cir_invalid_unit(context, &definition->location);
    }
    for (binding_offset = 0u; binding_offset < definition->block_binding_count; binding_offset++) {
        status = cir_validate_block_enumerator(
            context, definition->first_block_binding + binding_offset, CTOOL_C_AST_NONE,
            CTOOL_C_AST_NONE, &definition->location);
        if (status != CTOOL_OK) {
            return status;
        }
        binding_cursor++;
    }
    for (child_offset = 0u; child_offset < body->child_count; child_offset++) {
        ctool_u32 child = context->unit->statement_children[body->first_child + child_offset];
        status = cir_scan_declaration_bindings(context, child, 0u, &binding_cursor);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    context->function_block_binding_count = binding_cursor - context->function_first_block_binding;
    context->block_binding_cursor = binding_cursor;
    context->visible_block_binding_end = binding_cursor;
    return CTOOL_OK;
}

static ctool_status_t cir_append_unreachable_exit(cir_context_t *context,
                                                  const ctool_c_statement_t *body) {
    cir_stack_entry_t result;
    ctool_status_t status;
    if (cir_type_is_void(context, context->function_result_type) == CTOOL_TRUE) {
        return cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_RETURN_VOID, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &body->location, &body->physical_location, (ctool_u32 *)0);
    }
    if (cir_type_is_floating_value(context, context->function_result_type) == CTOOL_TRUE) {
        return cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_RETURN_VOID, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &body->location, &body->physical_location, (ctool_u32 *)0);
    }
    if (cir_type_is_value_scalar(context, context->function_result_type) == CTOOL_FALSE) {
        status =
            cir_require_record_value(context, context->function_result_type, &body->location);
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_RETURN_VOID, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &body->location, &body->physical_location, (ctool_u32 *)0);
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_INTEGER, context->function_result_type, CTOOL_C_TYPE_NONE,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &body->location, &body->physical_location, (ctool_u32 *)0);
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, context->function_result_type);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &result);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (result.kind != CIR_STACK_VALUE || result.type != context->function_result_type) {
        return CTOOL_ERR_INTERNAL;
    }
    return cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_RETURN_VALUE, context->function_result_type, result.type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &body->location, &body->physical_location, (ctool_u32 *)0);
}

static ctool_status_t cir_lower_body(cir_context_t *context,
                                     const ctool_c_function_definition_t *definition) {
    const ctool_c_statement_t *body;
    ctool_bool falls_through = CTOOL_TRUE;
    ctool_u32 child_offset;
    ctool_u32 statement_index;
    ctool_status_t status;
    if (definition->body >= context->unit->statement_count) {
        return cir_invalid_unit(context, &definition->location);
    }
    body = &context->unit->statements[definition->body];
    if (body->kind != CTOOL_C_STATEMENT_COMPOUND ||
        body->first_child > context->unit->statement_child_count ||
        body->child_count > context->unit->statement_child_count - body->first_child) {
        return cir_invalid_unit(context, &body->location);
    }
    status = cir_prepare_function_block_bindings(context, definition, body);
    if (status != CTOOL_OK) {
        return status;
    }
    if (body->child_count == 0u) {
        if (cir_type_is_void(context, context->function_result_type) == CTOOL_FALSE) {
            return cir_unsupported_statement(context, &body->location);
        }
        return cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_RETURN_VOID, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &body->location, &body->physical_location, (ctool_u32 *)0);
    }
    for (child_offset = 0u; child_offset < body->child_count; child_offset++) {
        ctool_bool child_falls_through = CTOOL_TRUE;
        statement_index = context->unit->statement_children[body->first_child + child_offset];
        if (statement_index >= definition->body ||
            statement_index >= context->unit->statement_count) {
            return cir_invalid_unit(context, &body->location);
        }
        if (falls_through == CTOOL_FALSE &&
            cir_statement_contains_reachable_label(context, statement_index, 0u) == CTOOL_FALSE) {
            status = cir_validate_unreachable_statement(context, statement_index, 0u);
        } else {
            status = cir_lower_statement(context, statement_index, 0u, falls_through,
                                         &child_falls_through);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (falls_through == CTOOL_TRUE ||
            cir_statement_contains_reachable_label(context, statement_index, 0u) == CTOOL_TRUE) {
            falls_through = child_falls_through;
        }
    }
    if (cir_add_overflows(context->function_first_block_binding,
                          context->function_block_binding_count) == CTOOL_TRUE ||
        context->block_binding_cursor !=
            context->function_first_block_binding + context->function_block_binding_count) {
        return cir_invalid_unit(context, &body->location);
    }
    falls_through = context->function_reachable_fallthrough;
    if (falls_through == CTOOL_FALSE) {
        if (context->function_has_patched_target == CTOOL_TRUE &&
            context->function_maximum_patched_target == cir_function_offset(context)) {
            return cir_append_unreachable_exit(context, body);
        }
        return CTOOL_OK;
    }
    if (cir_type_is_void(context, context->function_result_type) == CTOOL_FALSE) {
        return cir_unsupported_statement(context, &body->location);
    }
    return cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_RETURN_VOID, CTOOL_C_TYPE_NONE,
                                  CTOOL_C_TYPE_NONE, CTOOL_C_EXPRESSION_OPERATOR_NONE,
                                  CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u, &body->location,
                                  &body->physical_location, (ctool_u32 *)0);
}

static ctool_status_t cir_prepare_function_labels(cir_context_t *context,
                                                  const ctool_c_function_definition_t *definition) {
    ctool_u32 label_index;
    ctool_u32 statement_index;
    if (definition->first_label != context->label_cursor ||
        definition->first_label > context->unit->label_count ||
        definition->label_count > context->unit->label_count - definition->first_label ||
        definition->body < context->statement_cursor ||
        definition->body >= context->unit->statement_count) {
        return cir_invalid_unit(context, &definition->location);
    }
    context->function_first_label = definition->first_label;
    context->function_label_count = definition->label_count;
    for (label_index = definition->first_label;
         label_index < definition->first_label + definition->label_count; label_index++) {
        const ctool_c_label_t *label = &context->unit->labels[label_index];
        if (label->name.size == 0u || label->name.data == (const char *)0 ||
            label->statement < context->statement_cursor || label->statement > definition->body ||
            context->unit->statements[label->statement].kind != CTOOL_C_STATEMENT_LABEL ||
            context->unit->statements[label->statement].label != label_index) {
            return cir_invalid_unit(context, &label->location);
        }
    }
    for (statement_index = context->statement_cursor; statement_index <= definition->body;
         statement_index++) {
        const ctool_c_statement_t *statement = &context->unit->statements[statement_index];
        if (statement->kind == CTOOL_C_STATEMENT_LABEL ||
            statement->kind == CTOOL_C_STATEMENT_GOTO) {
            if (cir_label_in_function(context, statement->label) == CTOOL_FALSE) {
                return cir_invalid_unit(context, &statement->location);
            }
        }
    }
    return CTOOL_OK;
}

static ctool_status_t
cir_discover_statement_labels(cir_context_t *context, ctool_u32 statement_index, ctool_u32 depth,
                              ctool_bool entry_reachable, ctool_bool *falls_through_out,
                              ctool_bool *active_out, ctool_bool *changed_out) {
    const ctool_c_statement_t *statement;
    ctool_status_t status;
    *falls_through_out = CTOOL_FALSE;
    *active_out = entry_reachable;
    if (depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
        return cir_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_IR_DIAG_LIMIT,
                                (const ctool_c_pp_location_t *)0,
                                "CupidC IR lowering exceeded a configured resource limit");
    }
    if (statement_index >= context->unit->statement_count) {
        return cir_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    statement = &context->unit->statements[statement_index];
    if (statement->kind == CTOOL_C_STATEMENT_GOTO) {
        if (cir_label_in_function(context, statement->label) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &statement->location);
        }
        if (entry_reachable == CTOOL_TRUE &&
            context->label_reachable[statement->label] == CTOOL_FALSE) {
            context->label_reachable[statement->label] = CTOOL_TRUE;
            *changed_out = CTOOL_TRUE;
        }
        return CTOOL_OK;
    }
    if (statement->kind == CTOOL_C_STATEMENT_LABEL) {
        ctool_bool label_entry;
        ctool_bool body_active;
        if (cir_label_in_function(context, statement->label) == CTOOL_FALSE ||
            statement->body >= statement_index ||
            statement->body >= context->unit->statement_count ||
            context->unit->labels[statement->label].statement != statement_index) {
            return cir_invalid_unit(context, &statement->location);
        }
        label_entry = entry_reachable == CTOOL_TRUE ||
                              context->label_reachable[statement->label] == CTOOL_TRUE
                          ? CTOOL_TRUE
                          : CTOOL_FALSE;
        status = cir_discover_statement_labels(context, statement->body, depth + 1u, label_entry,
                                               falls_through_out, &body_active, changed_out);
        if (status == CTOOL_OK) {
            *active_out =
                label_entry == CTOOL_TRUE || body_active == CTOOL_TRUE ? CTOOL_TRUE : CTOOL_FALSE;
        }
        return status;
    }
    if (statement->kind == CTOOL_C_STATEMENT_COMPOUND) {
        ctool_bool falls_through = entry_reachable;
        ctool_bool active = entry_reachable;
        ctool_u32 child_offset;
        if (statement->first_child > context->unit->statement_child_count ||
            statement->child_count >
                context->unit->statement_child_count - statement->first_child) {
            return cir_invalid_unit(context, &statement->location);
        }
        for (child_offset = 0u; child_offset < statement->child_count; child_offset++) {
            ctool_u32 child =
                context->unit->statement_children[statement->first_child + child_offset];
            ctool_bool child_falls;
            ctool_bool child_active;
            if (child >= statement_index || child >= context->unit->statement_count) {
                return cir_invalid_unit(context, &statement->location);
            }
            status = cir_discover_statement_labels(context, child, depth + 1u, falls_through,
                                                   &child_falls, &child_active, changed_out);
            if (status != CTOOL_OK) {
                return status;
            }
            if (child_active == CTOOL_TRUE) {
                active = CTOOL_TRUE;
            }
            falls_through = child_falls;
        }
        *falls_through_out = falls_through;
        *active_out = active;
        return CTOOL_OK;
    }
    if (statement->kind == CTOOL_C_STATEMENT_IF) {
        ctool_bool body_falls;
        ctool_bool body_active;
        ctool_bool body_entry_reachable = entry_reachable;
        ctool_bool else_entry_reachable = entry_reachable;
        ctool_bool constant_condition = CTOOL_FALSE;
        ctool_bool condition_known = CTOOL_FALSE;
        ctool_bool else_falls;
        ctool_bool else_active = CTOOL_FALSE;
        if (statement->body >= statement_index ||
            statement->body >= context->unit->statement_count ||
            (statement->else_body != CTOOL_C_AST_NONE &&
             (statement->else_body >= statement_index ||
              statement->else_body >= context->unit->statement_count))) {
            return cir_invalid_unit(context, &statement->location);
        }
        constant_condition =
            cir_constant_condition_nonzero(context, statement->condition, &condition_known);
        if (condition_known == CTOOL_TRUE) {
            body_entry_reachable = entry_reachable == CTOOL_TRUE && constant_condition == CTOOL_TRUE
                                       ? CTOOL_TRUE
                                       : CTOOL_FALSE;
            else_entry_reachable =
                entry_reachable == CTOOL_TRUE && constant_condition == CTOOL_FALSE ? CTOOL_TRUE
                                                                                   : CTOOL_FALSE;
        }
        else_falls = else_entry_reachable;
        status = cir_discover_statement_labels(context, statement->body, depth + 1u,
                                               body_entry_reachable, &body_falls, &body_active,
                                               changed_out);
        if (status == CTOOL_OK && statement->else_body != CTOOL_C_AST_NONE) {
            status = cir_discover_statement_labels(context, statement->else_body, depth + 1u,
                                                   else_entry_reachable, &else_falls, &else_active,
                                                   changed_out);
        }
        if (status == CTOOL_OK) {
            *falls_through_out =
                body_falls == CTOOL_TRUE || else_falls == CTOOL_TRUE ? CTOOL_TRUE : CTOOL_FALSE;
            *active_out = entry_reachable == CTOOL_TRUE || body_active == CTOOL_TRUE ||
                                  else_active == CTOOL_TRUE
                              ? CTOOL_TRUE
                              : CTOOL_FALSE;
        }
        return status;
    }
    if (statement->kind == CTOOL_C_STATEMENT_SWITCH) {
        cir_reach_control_frame_t frame;
        cir_reach_control_frame_t *active_frame;
        ctool_bool body_falls;
        ctool_bool body_active;
        if (statement->body >= statement_index ||
            statement->body >= context->unit->statement_count) {
            return cir_invalid_unit(context, &statement->location);
        }
        if (context->reach_control_depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
            return cir_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_IR_DIAG_LIMIT,
                                    &statement->location,
                                    "CupidC IR lowering exceeded a configured resource limit");
        }
        active_frame = &context->reach_control_frames[context->reach_control_depth++];
        active_frame->kind = CIR_CONTROL_SWITCH;
        active_frame->has_break = CTOOL_FALSE;
        active_frame->has_continue = CTOOL_FALSE;
        active_frame->has_default = CTOOL_FALSE;
        active_frame->switch_entry_reachable = entry_reachable;
        status = cir_discover_statement_labels(context, statement->body, depth + 1u, CTOOL_FALSE,
                                               &body_falls, &body_active, changed_out);
        context->reach_control_depth--;
        frame = context->reach_control_frames[context->reach_control_depth];
        if (status == CTOOL_OK) {
            *falls_through_out =
                (entry_reachable == CTOOL_TRUE && frame.has_default == CTOOL_FALSE) ||
                        frame.has_break == CTOOL_TRUE || body_falls == CTOOL_TRUE
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
            *active_out = entry_reachable == CTOOL_TRUE || body_active == CTOOL_TRUE ? CTOOL_TRUE
                                                                                     : CTOOL_FALSE;
        }
        return status;
    }
    if (statement->kind == CTOOL_C_STATEMENT_CASE || statement->kind == CTOOL_C_STATEMENT_DEFAULT) {
        cir_reach_control_frame_t *frame = (cir_reach_control_frame_t *)0;
        ctool_bool label_entry;
        ctool_bool body_active;
        ctool_u32 frame_index;
        if (statement->body >= statement_index ||
            statement->body >= context->unit->statement_count) {
            return cir_invalid_unit(context, &statement->location);
        }
        for (frame_index = context->reach_control_depth; frame_index != 0u; frame_index--) {
            cir_reach_control_frame_t *candidate = &context->reach_control_frames[frame_index - 1u];
            if (candidate->kind == CIR_CONTROL_SWITCH) {
                frame = candidate;
                break;
            }
        }
        if (frame == (cir_reach_control_frame_t *)0) {
            return cir_invalid_unit(context, &statement->location);
        }
        if (statement->kind == CTOOL_C_STATEMENT_DEFAULT) {
            if (frame->has_default == CTOOL_TRUE) {
                return cir_invalid_unit(context, &statement->location);
            }
            frame->has_default = CTOOL_TRUE;
        }
        label_entry = entry_reachable == CTOOL_TRUE || frame->switch_entry_reachable == CTOOL_TRUE
                          ? CTOOL_TRUE
                          : CTOOL_FALSE;
        status = cir_discover_statement_labels(context, statement->body, depth + 1u, label_entry,
                                               falls_through_out, &body_active, changed_out);
        if (status == CTOOL_OK) {
            *active_out =
                label_entry == CTOOL_TRUE || body_active == CTOOL_TRUE ? CTOOL_TRUE : CTOOL_FALSE;
        }
        return status;
    }
    if (statement->kind == CTOOL_C_STATEMENT_WHILE || statement->kind == CTOOL_C_STATEMENT_DO ||
        statement->kind == CTOOL_C_STATEMENT_FOR) {
        cir_reach_control_frame_t frame;
        cir_reach_control_frame_t *active_frame;
        ctool_bool body_falls;
        ctool_bool body_active;
        ctool_bool constant_condition = CTOOL_FALSE;
        ctool_bool condition_known = CTOOL_FALSE;
        if (statement->body >= statement_index ||
            statement->body >= context->unit->statement_count) {
            return cir_invalid_unit(context, &statement->location);
        }
        if (context->reach_control_depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
            return cir_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_IR_DIAG_LIMIT,
                                    &statement->location,
                                    "CupidC IR lowering exceeded a configured resource limit");
        }
        active_frame = &context->reach_control_frames[context->reach_control_depth++];
        active_frame->kind = CIR_CONTROL_LOOP;
        active_frame->has_break = CTOOL_FALSE;
        active_frame->has_continue = CTOOL_FALSE;
        active_frame->has_default = CTOOL_FALSE;
        active_frame->switch_entry_reachable = CTOOL_FALSE;
        status =
            cir_discover_statement_labels(context, statement->body, depth + 1u, entry_reachable,
                                          &body_falls, &body_active, changed_out);
        context->reach_control_depth--;
        frame = context->reach_control_frames[context->reach_control_depth];
        if (status == CTOOL_OK) {
            *active_out = entry_reachable == CTOOL_TRUE || body_active == CTOOL_TRUE ? CTOOL_TRUE
                                                                                     : CTOOL_FALSE;
            if (statement->kind == CTOOL_C_STATEMENT_FOR &&
                statement->condition == CTOOL_C_AST_NONE) {
                *falls_through_out = frame.has_break;
            } else if (statement->condition != CTOOL_C_AST_NONE &&
                       (constant_condition = cir_constant_condition_nonzero(
                            context, statement->condition, &condition_known)) == CTOOL_TRUE &&
                       condition_known == CTOOL_TRUE) {
                *falls_through_out = frame.has_break;
            } else if (statement->kind == CTOOL_C_STATEMENT_DO) {
                *falls_through_out = frame.has_break == CTOOL_TRUE || body_falls == CTOOL_TRUE ||
                                             frame.has_continue == CTOOL_TRUE
                                         ? CTOOL_TRUE
                                         : CTOOL_FALSE;
            } else {
                *falls_through_out =
                    entry_reachable == CTOOL_TRUE || frame.has_break == CTOOL_TRUE ||
                            body_falls == CTOOL_TRUE || frame.has_continue == CTOOL_TRUE
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
            }
        }
        return status;
    }
    if (statement->kind == CTOOL_C_STATEMENT_BREAK ||
        statement->kind == CTOOL_C_STATEMENT_CONTINUE) {
        cir_reach_control_frame_t *frame = (cir_reach_control_frame_t *)0;
        ctool_u32 frame_index;
        if (entry_reachable == CTOOL_FALSE) {
            return CTOOL_OK;
        }
        if (context->reach_control_depth == 0u) {
            return cir_invalid_unit(context, &statement->location);
        }
        if (statement->kind == CTOOL_C_STATEMENT_BREAK) {
            frame = &context->reach_control_frames[context->reach_control_depth - 1u];
            frame->has_break = CTOOL_TRUE;
        } else {
            for (frame_index = context->reach_control_depth; frame_index != 0u; frame_index--) {
                cir_reach_control_frame_t *candidate =
                    &context->reach_control_frames[frame_index - 1u];
                if (candidate->kind == CIR_CONTROL_LOOP) {
                    frame = candidate;
                    break;
                }
            }
            if (frame == (cir_reach_control_frame_t *)0) {
                return cir_invalid_unit(context, &statement->location);
            }
            frame->has_continue = CTOOL_TRUE;
        }
        return CTOOL_OK;
    }
    if (statement->kind == CTOOL_C_STATEMENT_RETURN) {
        return CTOOL_OK;
    }
    *falls_through_out = entry_reachable;
    return CTOOL_OK;
}

static ctool_status_t
cir_discover_reachable_labels(cir_context_t *context,
                              const ctool_c_function_definition_t *definition) {
    ctool_u32 iteration;
    for (iteration = 0u; iteration <= context->function_label_count; iteration++) {
        ctool_bool changed = CTOOL_FALSE;
        ctool_bool falls_through;
        ctool_bool active;
        ctool_status_t status;
        context->reach_control_depth = 0u;
        status = cir_discover_statement_labels(context, definition->body, 0u, CTOOL_TRUE,
                                               &falls_through, &active, &changed);
        (void)falls_through;
        (void)active;
        if (status != CTOOL_OK || context->reach_control_depth != 0u) {
            if (status == CTOOL_OK) {
                return CTOOL_ERR_INTERNAL;
            }
            return status;
        }
        if (changed == CTOOL_FALSE) {
            context->function_reachable_fallthrough = falls_through;
            return CTOOL_OK;
        }
    }
    return CTOOL_ERR_INTERNAL;
}

static ctool_status_t cir_validate_resolved_gotos(cir_context_t *context) {
    ctool_u32 instruction;
    if (context->instructions == (ctool_c_ir_instruction_t *)0) {
        return CTOOL_OK;
    }
    for (instruction = context->function_first_instruction;
         instruction < context->instruction_count; instruction++) {
        const ctool_c_ir_instruction_t *candidate = &context->instructions[instruction];
        if (candidate->kind == CTOOL_C_IR_INSTRUCTION_JUMP &&
            (candidate->reference == CTOOL_C_AST_NONE || candidate->integer_bits != 0u)) {
            return CTOOL_ERR_INTERNAL;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t
cir_validate_general_regs_only_codegen(cir_context_t *context, const ctool_c_binding_t *binding,
                                       const ctool_c_pp_location_t *location) {
    ctool_u32 instruction_index;
    if ((binding->attributes & CTOOL_C_DECL_ATTR_TARGET_GENERAL_REGS_ONLY) == 0u ||
        context->instructions == (ctool_c_ir_instruction_t *)0) {
        return CTOOL_OK;
    }
    for (instruction_index = context->function_first_instruction;
         instruction_index < context->instruction_count; instruction_index++) {
        const ctool_c_ir_instruction_t *instruction = &context->instructions[instruction_index];
        ctool_u32 argument;
        if (instruction->kind == CTOOL_C_IR_INSTRUCTION_FLOATING ||
            cir_type_is_floating_value(context, instruction->type) == CTOOL_TRUE ||
            cir_type_is_floating_value(context, instruction->input_type) == CTOOL_TRUE) {
            return cir_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE, location,
                "general-regs-only function cannot use compiler-generated floating "
                "code");
        }
        if (instruction->kind != CTOOL_C_IR_INSTRUCTION_CALL_DIRECT &&
            instruction->kind != CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT) {
            continue;
        }
        if (instruction->first_argument_type > context->argument_type_count ||
            instruction->argument_count >
                context->argument_type_count - instruction->first_argument_type) {
            return CTOOL_ERR_INTERNAL;
        }
        for (argument = 0u; argument < instruction->argument_count; argument++) {
            if (cir_type_is_floating_value(
                    context,
                    context->argument_types[instruction->first_argument_type + argument]) ==
                CTOOL_TRUE) {
                return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                        CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE, location,
                                        "general-regs-only function cannot use compiler-generated "
                                        "floating code");
            }
        }
    }
    return CTOOL_OK;
}

static ctool_bool cir_assembly_is_naked_control(const ctool_c_assembly_t *assembly) {
    return cir_naked_ipi_wrapper_template(assembly->template_text, (ctool_string_t *)0) ==
                       CTOOL_TRUE ||
                   cir_naked_panic_template(assembly->template_text) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cir_validate_naked_source(cir_context_t *context,
                                                const ctool_c_function_definition_t *definition,
                                                const ctool_c_binding_t *binding,
                                                const ctool_c_type_node_t *function_type) {
    const ctool_c_statement_t *body;
    const ctool_c_statement_t *statement;
    ctool_u32 statement_index;
    if ((binding->attributes & CTOOL_C_DECL_ATTR_NAKED) == 0u) {
        return CTOOL_OK;
    }
    if (function_type->has_prototype == CTOOL_FALSE || function_type->parameter_count != 0u ||
        function_type->variadic == CTOOL_TRUE ||
        cir_type_is_void(context, function_type->referenced_type) == CTOOL_FALSE) {
        return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_ABI,
                                &definition->location,
                                "naked function requires a non-variadic void(void) prototype");
    }
    body = &context->unit->statements[definition->body];
    if (body->kind != CTOOL_C_STATEMENT_COMPOUND ||
        body->first_child > context->unit->statement_child_count ||
        body->child_count > context->unit->statement_child_count - body->first_child) {
        return cir_invalid_unit(context, &definition->location);
    }
    if (body->child_count != 1u) {
        return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                CTOOL_C_IR_DIAG_UNSUPPORTED_STATEMENT, &body->location,
                                "naked function requires one represented control-transfer assembly "
                                "statement");
    }
    statement_index = context->unit->statement_children[body->first_child];
    if (statement_index >= context->unit->statement_count) {
        return cir_invalid_unit(context, &body->location);
    }
    statement = &context->unit->statements[statement_index];
    if (statement->kind != CTOOL_C_STATEMENT_ASSEMBLY ||
        statement->assembly >= context->unit->assembly_count ||
        cir_assembly_is_naked_control(&context->unit->assemblies[statement->assembly]) ==
            CTOOL_FALSE) {
        return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                CTOOL_C_IR_DIAG_UNSUPPORTED_STATEMENT, &statement->location,
                                "naked function requires one represented control-transfer assembly "
                                "statement");
    }
    return CTOOL_OK;
}

static ctool_status_t cir_validate_naked_codegen(cir_context_t *context,
                                                 const ctool_c_function_definition_t *definition,
                                                 const ctool_c_binding_t *binding) {
    ctool_u32 instruction_index;
    if (context->instructions == (ctool_c_ir_instruction_t *)0) {
        return CTOOL_OK;
    }
    if ((binding->attributes & CTOOL_C_DECL_ATTR_NAKED) == 0u) {
        for (instruction_index = context->function_first_instruction;
             instruction_index < context->instruction_count; instruction_index++) {
            const ctool_c_ir_instruction_t *instruction = &context->instructions[instruction_index];
            if (instruction->kind == CTOOL_C_IR_INSTRUCTION_ASSEMBLY &&
                instruction->reference < context->unit->assembly_count &&
                cir_assembly_is_naked_control(&context->unit->assemblies[instruction->reference]) ==
                    CTOOL_TRUE) {
                return cir_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_STATEMENT,
                    &instruction->location,
                    "naked control-transfer assembly requires a naked function");
            }
        }
        return CTOOL_OK;
    }
    if (context->instruction_count - context->function_first_instruction != 2u ||
        context->maximum_stack_depth != 0u ||
        context->instructions[context->function_first_instruction].kind !=
            CTOOL_C_IR_INSTRUCTION_ASSEMBLY ||
        context->instructions[context->function_first_instruction].reference >=
            context->unit->assembly_count ||
        cir_assembly_is_naked_control(
            &context->unit->assemblies[context->instructions[context->function_first_instruction]
                                           .reference]) == CTOOL_FALSE ||
        context->instructions[context->function_first_instruction + 1u].kind !=
            CTOOL_C_IR_INSTRUCTION_RETURN_VOID) {
        return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                CTOOL_C_IR_DIAG_UNSUPPORTED_STATEMENT, &definition->location,
                                "naked function cannot contain compiler-managed work");
    }
    return CTOOL_OK;
}

static ctool_status_t cir_lower_function(cir_context_t *context, ctool_u32 function_index) {
    const ctool_c_function_definition_t *definition =
        &context->unit->function_definitions[function_index];
    const ctool_c_type_node_t *function_type;
    const ctool_c_binding_t *binding;
    ctool_c_ir_function_t *function;
    ctool_u32 parameter;
    ctool_status_t status;
    if (definition->binding >= context->unit->binding_count ||
        definition->declared_type >= context->unit->graph.type_count ||
        definition->body >= context->unit->statement_count) {
        return cir_invalid_unit(context, &definition->location);
    }
    status = cir_prepare_function_labels(context, definition);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cir_discover_reachable_labels(context, definition);
    if (status != CTOOL_OK) {
        return status;
    }
    binding = &context->unit->bindings[definition->binding];
    function_type = cir_unwrapped_type(context, definition->declared_type);
    if ((definition->function_declaration_flags & ~CTOOL_C_FUNCTION_DEFINITION_DECL_ALL) != 0u ||
        binding->kind != CTOOL_C_BINDING_FUNCTION ||
        binding->type >= context->unit->graph.type_count ||
        function_type == (const ctool_c_type_node_t *)0 ||
        function_type->kind != CTOOL_C_TYPE_FUNCTION ||
        function_type->referenced_type >= context->unit->graph.type_count ||
        function_type->first_parameter > context->unit->graph.parameter_type_count ||
        function_type->parameter_count >
            context->unit->graph.parameter_type_count - function_type->first_parameter ||
        function_type->first_parameter > context->unit->parameter_count ||
        function_type->parameter_count >
            context->unit->parameter_count - function_type->first_parameter ||
        cir_types_compatible(context, binding->type, definition->declared_type) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &definition->location);
    }
    if ((definition->function_declaration_flags & CTOOL_C_FUNCTION_DECL_INLINE) != 0u &&
        binding->linkage == CTOOL_C_LINKAGE_EXTERNAL &&
        (binding->function_declaration_flags & CTOOL_C_FUNCTION_DECL_EXTERNAL_DEFINITION) == 0u) {
        return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_EXTERNAL_INLINE,
                                &definition->location,
                                "CupidC IR lowering does not yet emit a pure external inline "
                                "definition");
    }
    if (function_type->has_prototype == CTOOL_FALSE &&
        (function_type->parameter_count != 0u || function_type->variadic == CTOOL_TRUE)) {
        return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_ABI,
                                &definition->location,
                                "CupidC IR lowering supports old-style definitions only when their "
                                "identifier list is empty");
    }
    status = cir_validate_naked_source(context, definition, binding, function_type);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_type_is_void(context, function_type->referenced_type) == CTOOL_FALSE &&
        cir_type_is_value_scalar(context, function_type->referenced_type) == CTOOL_FALSE) {
        if (cir_type_is_record_candidate(context, function_type->referenced_type) ==
            CTOOL_FALSE) {
            return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_ABI,
                                    &definition->location,
                                    "CupidC IR lowering supports cdecl functions with represented "
                                    "scalar or record parameters and "
                                    "void, scalar, or record results");
        }
        status = cir_require_record_value(context, function_type->referenced_type,
                                             &definition->location);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    for (parameter = 0u; parameter < function_type->parameter_count; parameter++) {
        ctool_u32 absolute = function_type->first_parameter + parameter;
        ctool_u32 declared_type = context->unit->graph.parameter_types[absolute];
        ctool_u32 object_type = context->unit->parameters[absolute].type;
        if (declared_type >= context->unit->graph.type_count ||
            object_type >= context->unit->graph.type_count) {
            return cir_invalid_unit(context, &context->unit->parameters[absolute].location);
        }
        if (cir_type_is_value_scalar(context, declared_type) == CTOOL_TRUE ||
            cir_type_is_value_scalar(context, object_type) == CTOOL_TRUE) {
            if (cir_type_is_value_scalar(context, declared_type) == CTOOL_FALSE ||
                cir_type_is_value_scalar(context, object_type) == CTOOL_FALSE ||
                cir_scalar_value_types_match(context, declared_type, object_type) == CTOOL_FALSE) {
                return cir_invalid_unit(context, &context->unit->parameters[absolute].location);
            }
            continue;
        }
        if (cir_type_is_record_candidate(context, declared_type) == CTOOL_FALSE ||
            cir_type_is_record_candidate(context, object_type) == CTOOL_FALSE) {
            return cir_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_ABI,
                                    &context->unit->parameters[absolute].location,
                                    "CupidC IR lowering supports cdecl functions with represented "
                                    "scalar or record parameters and "
                                    "void, scalar, or record results");
        }
        status = cir_require_record_value(context, declared_type,
                                             &context->unit->parameters[absolute].location);
        if (status == CTOOL_OK) {
            status = cir_require_record_value(context, object_type,
                                                 &context->unit->parameters[absolute].location);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (cir_record_value_types_match(context, declared_type, object_type) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &context->unit->parameters[absolute].location);
        }
    }
    context->function_first_instruction = context->instruction_count;
    context->function_binding = definition->binding;
    context->function_declared_type = definition->declared_type;
    context->function_body_statement = definition->body;
    context->function_first_parameter = function_type->first_parameter;
    context->function_parameter_count = function_type->parameter_count;
    context->function_result_type = function_type->referenced_type;
    context->function_variadic = function_type->variadic;
    context->stack_depth = 0u;
    context->maximum_stack_depth = 0u;
    context->control_depth = 0u;
    context->function_has_patched_target = CTOOL_FALSE;
    context->function_maximum_patched_target = 0u;
    status = cir_lower_body(context, definition);
    if (status == CTOOL_OK) {
        status = cir_validate_resolved_gotos(context);
    }
    if (status == CTOOL_OK) {
        status = cir_validate_general_regs_only_codegen(context, binding, &definition->location);
    }
    if (status == CTOOL_OK) {
        status = cir_validate_naked_codegen(context, definition, binding);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (context->stack_depth != 0u || context->control_depth != 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    if (context->functions != (ctool_c_ir_function_t *)0) {
        ctool_bytes_t owned_section = {0};
        function = &context->functions[function_index];
        function->binding = definition->binding;
        function->declared_type = definition->declared_type;
        function->function_codegen_attributes =
            binding->attributes & CTOOL_C_DECL_ATTR_FUNCTION_CODEGEN;
        function->section_name = ctool_string("");
        if ((binding->attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u) {
            status = ctool_arena_copy_bytes(
                context->arena, ctool_bytes(binding->section_name.data, binding->section_name.size),
                &owned_section);
            if (status != CTOOL_OK) {
                return status;
            }
            function->section_name.data = (const char *)owned_section.data;
            function->section_name.size = owned_section.size;
        }
        function->first_instruction = context->function_first_instruction;
        function->instruction_count =
            context->instruction_count - context->function_first_instruction;
        function->maximum_stack_depth = context->maximum_stack_depth;
        function->location = definition->location;
        function->physical_location = definition->physical_location;
    }
    context->label_cursor += definition->label_count;
    context->statement_cursor = definition->body + 1u;
    return CTOOL_OK;
}

ctool_status_t cir_lower_functions(cir_context_t *context) {
    ctool_u32 function;
    ctool_status_t status = CTOOL_OK;
    context->instruction_count = 0u;
    context->argument_type_count = 0u;
    context->block_binding_cursor = 0u;
    context->label_cursor = 0u;
    context->statement_cursor = 0u;
    context->assembly_cursor = 0u;
    for (function = 0u; function < context->unit->label_count; function++) {
        context->label_targets[function] = CTOOL_C_AST_NONE;
    }
    for (function = 0u; status == CTOOL_OK && function < context->unit->function_definition_count;
         function++) {
        status = cir_lower_function(context, function);
    }
    if (status == CTOOL_OK && context->block_binding_cursor != context->unit->block_binding_count) {
        status = cir_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    if (status == CTOOL_OK && (context->label_cursor != context->unit->label_count ||
                               context->statement_cursor != context->unit->statement_count ||
                               context->assembly_cursor != context->unit->assembly_count)) {
        status = cir_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    return status;
}
