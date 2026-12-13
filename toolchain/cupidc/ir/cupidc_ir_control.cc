/**
 * @file cupidc_ir_control.cc
 * @brief Lower jumps, branches, and loops to CupidC IR.
 *
 * Handles statement lowering and tracks reachable regions and branches
 * through labels, loops, and switch dispatch.
 */

#include "cupidc_ir_internal.h"

static ctool_status_t cir_lower_return(cir_context_t *context,
                                       const ctool_c_statement_t *statement) {
    cir_stack_entry_t result;
    ctool_status_t status;
    if (statement->kind != CTOOL_C_STATEMENT_RETURN) {
        return cir_unsupported_statement(context, &statement->location);
    }
    if (cir_type_is_void(context, context->function_result_type) == CTOOL_TRUE) {
        if (statement->expression != CTOOL_C_AST_NONE) {
            return cir_invalid_unit(context, &statement->location);
        }
        return cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_RETURN_VOID, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &statement->location, &statement->physical_location, (ctool_u32 *)0);
    }
    if (statement->expression == CTOOL_C_AST_NONE) {
        return cir_invalid_unit(context, &statement->location);
    }
    status = cir_lower_expression(context, statement->expression, 0u);
    if (status == CTOOL_OK) {
        status = cir_pop(context, &result);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (result.kind != CIR_STACK_VALUE || context->stack_depth != 0u) {
        return cir_invalid_unit(context, &statement->location);
    }
    if (cir_type_is_value_scalar(context, context->function_result_type) == CTOOL_TRUE) {
        if (result.type != context->function_result_type &&
            cir_scalar_value_types_match(context, context->function_result_type, result.type) ==
                CTOOL_FALSE) {
            return cir_invalid_unit(context, &statement->location);
        }
    } else {
        status = cir_require_record_value(context, context->function_result_type,
                                             &statement->location);
        if (status == CTOOL_OK) {
            status = cir_require_record_value(context, result.type, &statement->location);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (cir_record_value_types_match(context, context->function_result_type, result.type) ==
            CTOOL_FALSE) {
            return cir_invalid_unit(context, &statement->location);
        }
    }
    return cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_RETURN_VALUE, context->function_result_type, result.type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &statement->location, &statement->physical_location, (ctool_u32 *)0);
}

static void cir_prepare_count_only_validation(cir_context_t *validation,
                                              const cir_context_t *context) {
    *validation = *context;
    validation->functions = (ctool_c_ir_function_t *)0;
    validation->instructions = (ctool_c_ir_instruction_t *)0;
    validation->instruction_count = 0u;
    validation->instruction_capacity = 0u;
    validation->argument_types = (ctool_u32 *)0;
    validation->argument_type_count = 0u;
    validation->argument_type_capacity = 0u;
    validation->function_first_instruction = 0u;
    validation->maximum_stack_depth = 0u;
    validation->count_only_validation = CTOOL_TRUE;
}

static ctool_status_t cir_finish_count_only_validation(cir_context_t *context,
                                                       const cir_context_t *validation,
                                                       ctool_arena_mark_t mark,
                                                       ctool_status_t status) {
    ctool_status_t rewind_status = ctool_arena_rewind(context->arena, mark);
    if (validation->failure_reported == CTOOL_TRUE) {
        context->failure_reported = CTOOL_TRUE;
    }
    if (status == CTOOL_OK && rewind_status == CTOOL_OK) {
        context->block_binding_cursor = validation->block_binding_cursor;
        context->visible_block_binding_end = validation->visible_block_binding_end;
        context->assembly_cursor = validation->assembly_cursor;
    }
    return rewind_status == CTOOL_OK ? status : rewind_status;
}

static ctool_status_t cir_lower_statement_from_entry(cir_context_t *context,
                                                     ctool_u32 statement_index, ctool_u32 depth,
                                                     ctool_bool entry_reachable,
                                                     ctool_bool *falls_through_out);

ctool_bool cir_label_in_function(const cir_context_t *context, ctool_u32 label) {
    return label >= context->function_first_label &&
                   label - context->function_first_label < context->function_label_count
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cir_patch_goto_jumps(cir_context_t *context, ctool_u32 label,
                                           ctool_u32 target) {
    ctool_u32 instruction;
    ctool_u64 patch = CIR_GOTO_PATCH_TAG | (ctool_u64)label;
    cir_record_patched_target(context, target);
    if (context->instructions == (ctool_c_ir_instruction_t *)0) {
        return CTOOL_OK;
    }
    for (instruction = context->function_first_instruction;
         instruction < context->instruction_count; instruction++) {
        ctool_c_ir_instruction_t *candidate = &context->instructions[instruction];
        if (candidate->kind == CTOOL_C_IR_INSTRUCTION_JUMP &&
            candidate->reference == CTOOL_C_AST_NONE && candidate->integer_bits == patch) {
            candidate->reference = target;
            candidate->integer_bits = 0u;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cir_lower_goto(cir_context_t *context, const ctool_c_statement_t *statement) {
    ctool_u32 target = CTOOL_C_AST_NONE;
    ctool_u64 patch = 0u;
    if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
        statement->expression != CTOOL_C_AST_NONE ||
        statement->first_block_binding != CTOOL_C_AST_NONE ||
        statement->block_binding_count != 0u ||
        statement->initializer_statement != CTOOL_C_AST_NONE ||
        statement->condition != CTOOL_C_AST_NONE || statement->iteration != CTOOL_C_AST_NONE ||
        statement->body != CTOOL_C_AST_NONE || statement->else_body != CTOOL_C_AST_NONE ||
        cir_label_in_function(context, statement->label) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &statement->location);
    }
    target = context->count_only_validation == CTOOL_TRUE
                 ? CTOOL_C_AST_NONE
                 : context->label_targets[statement->label];
    if (target == CTOOL_C_AST_NONE) {
        patch = CIR_GOTO_PATCH_TAG | (ctool_u64)statement->label;
    }
    return cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE,
                                  CTOOL_C_TYPE_NONE, CTOOL_C_EXPRESSION_OPERATOR_NONE,
                                  CTOOL_C_CONVERSION_NONE, target, patch, &statement->location,
                                  &statement->physical_location, (ctool_u32 *)0);
}

static ctool_status_t cir_lower_label(cir_context_t *context, ctool_u32 statement_index,
                                      const ctool_c_statement_t *statement, ctool_u32 depth,
                                      ctool_bool entry_reachable, ctool_bool *falls_through_out) {
    const ctool_c_label_t *label;
    ctool_bool label_entry_reachable;
    ctool_u32 target;
    ctool_status_t status;
    if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
        statement->expression != CTOOL_C_AST_NONE ||
        statement->first_block_binding != CTOOL_C_AST_NONE ||
        statement->block_binding_count != 0u ||
        statement->initializer_statement != CTOOL_C_AST_NONE ||
        statement->condition != CTOOL_C_AST_NONE || statement->iteration != CTOOL_C_AST_NONE ||
        statement->else_body != CTOOL_C_AST_NONE || statement->body >= statement_index ||
        statement->body >= context->unit->statement_count ||
        context->unit->statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION ||
        cir_label_in_function(context, statement->label) == CTOOL_FALSE) {
        return cir_invalid_unit(context, &statement->location);
    }
    label = &context->unit->labels[statement->label];
    if (label->statement != statement_index ||
        (context->count_only_validation == CTOOL_FALSE &&
         context->label_targets[statement->label] != CTOOL_C_AST_NONE)) {
        return cir_invalid_unit(context, &statement->location);
    }
    target = cir_function_offset(context);
    status = CTOOL_OK;
    if (context->count_only_validation == CTOOL_FALSE) {
        context->label_targets[statement->label] = target;
        status = cir_patch_goto_jumps(context, statement->label, target);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    label_entry_reachable =
        entry_reachable == CTOOL_TRUE || context->label_reachable[statement->label] == CTOOL_TRUE
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    return cir_lower_statement_from_entry(context, statement->body, depth + 1u,
                                          label_entry_reachable, falls_through_out);
}

static ctool_bool cir_statement_contains_reachable_label_inner(const cir_context_t *context,
                                                               ctool_u32 statement_index,
                                                               ctool_u32 depth,
                                                               ctool_bool switch_labels_reachable) {
    const ctool_c_statement_t *statement;
    ctool_u32 child_offset;
    if (depth >= CTOOL_C_PARSE_NESTING_LIMIT || statement_index >= context->unit->statement_count) {
        return CTOOL_FALSE;
    }
    statement = &context->unit->statements[statement_index];
    if (statement->kind == CTOOL_C_STATEMENT_LABEL) {
        if (cir_label_in_function(context, statement->label) == CTOOL_TRUE &&
            context->label_reachable[statement->label] == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
        return cir_statement_contains_reachable_label_inner(context, statement->body, depth + 1u,
                                                            switch_labels_reachable);
    }
    if (statement->kind == CTOOL_C_STATEMENT_CASE || statement->kind == CTOOL_C_STATEMENT_DEFAULT) {
        if (switch_labels_reachable == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
    }
    if (statement->kind == CTOOL_C_STATEMENT_COMPOUND) {
        if (statement->first_child > context->unit->statement_child_count ||
            statement->child_count >
                context->unit->statement_child_count - statement->first_child) {
            return CTOOL_FALSE;
        }
        for (child_offset = 0u; child_offset < statement->child_count; child_offset++) {
            ctool_u32 child =
                context->unit->statement_children[statement->first_child + child_offset];
            if (cir_statement_contains_reachable_label_inner(
                    context, child, depth + 1u, switch_labels_reachable) == CTOOL_TRUE) {
                return CTOOL_TRUE;
            }
        }
        return CTOOL_FALSE;
    }
    if (statement->kind == CTOOL_C_STATEMENT_IF) {
        if (cir_statement_contains_reachable_label_inner(context, statement->body, depth + 1u,
                                                         switch_labels_reachable) == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
        return statement->else_body != CTOOL_C_AST_NONE
                   ? cir_statement_contains_reachable_label_inner(
                         context, statement->else_body, depth + 1u, switch_labels_reachable)
                   : CTOOL_FALSE;
    }
    if (statement->kind == CTOOL_C_STATEMENT_SWITCH) {
        return cir_statement_contains_reachable_label_inner(context, statement->body, depth + 1u,
                                                            CTOOL_FALSE);
    }
    if (statement->kind == CTOOL_C_STATEMENT_WHILE || statement->kind == CTOOL_C_STATEMENT_DO ||
        statement->kind == CTOOL_C_STATEMENT_FOR || statement->kind == CTOOL_C_STATEMENT_CASE ||
        statement->kind == CTOOL_C_STATEMENT_DEFAULT) {
        return cir_statement_contains_reachable_label_inner(context, statement->body, depth + 1u,
                                                            switch_labels_reachable);
    }
    return CTOOL_FALSE;
}

ctool_bool cir_statement_contains_reachable_label(const cir_context_t *context,
                                                         ctool_u32 statement_index,
                                                         ctool_u32 depth) {
    ctool_u32 frame_index;
    ctool_bool switch_labels_reachable = CTOOL_FALSE;
    for (frame_index = context->control_depth; frame_index != 0u; frame_index--) {
        if (context->control_frames[frame_index - 1u].kind == CIR_CONTROL_SWITCH) {
            switch_labels_reachable =
                context->control_frames[frame_index - 1u].switch_entry_reachable;
            break;
        }
    }
    return cir_statement_contains_reachable_label_inner(context, statement_index, depth,
                                                        switch_labels_reachable);
}

ctool_status_t cir_validate_unreachable_statement(cir_context_t *context,
                                                         ctool_u32 statement_index,
                                                         ctool_u32 depth) {
    cir_context_t validation;
    ctool_arena_mark_t mark = ctool_arena_mark(context->arena);
    ctool_bool ignored_fallthrough = CTOOL_TRUE;
    ctool_status_t status;
    cir_prepare_count_only_validation(&validation, context);
    status =
        cir_lower_statement(&validation, statement_index, depth, CTOOL_FALSE, &ignored_fallthrough);
    return cir_finish_count_only_validation(context, &validation, mark, status);
}

static ctool_status_t cir_lower_statement_from_entry(cir_context_t *context,
                                                     ctool_u32 statement_index, ctool_u32 depth,
                                                     ctool_bool entry_reachable,
                                                     ctool_bool *falls_through_out) {
    *falls_through_out = CTOOL_FALSE;
    if (entry_reachable == CTOOL_FALSE &&
        cir_statement_contains_reachable_label(context, statement_index, depth) == CTOOL_FALSE) {
        return cir_validate_unreachable_statement(context, statement_index, depth);
    }
    return cir_lower_statement(context, statement_index, depth, entry_reachable, falls_through_out);
}

static ctool_status_t
cir_lower_discarded_expression(cir_context_t *context, ctool_u32 expression_index,
                               const ctool_c_pp_location_t *location,
                               const ctool_c_pp_location_t *physical_location) {
    cir_stack_entry_t discarded;
    ctool_u32 expression_type;
    ctool_status_t status;
    if (expression_index >= context->unit->expression_count) {
        return cir_invalid_unit(context, location);
    }
    expression_type = context->unit->expressions[expression_index].type;
    status = cir_lower_expression(context, expression_index, 0u);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cir_type_is_void(context, expression_type) == CTOOL_TRUE) {
        return context->stack_depth == 0u ? CTOOL_OK : cir_invalid_unit(context, location);
    }
    status = cir_pop(context, &discarded);
    if (status != CTOOL_OK) {
        return status;
    }
    if (discarded.kind != CIR_STACK_VALUE || discarded.type != expression_type ||
        context->stack_depth != 0u) {
        return cir_invalid_unit(context, location);
    }
    return cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_DISCARD, CTOOL_C_TYPE_NONE,
                                  expression_type, CTOOL_C_EXPRESSION_OPERATOR_NONE,
                                  CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u, location,
                                  physical_location, (ctool_u32 *)0);
}

static ctool_status_t cir_lower_expression_statement(cir_context_t *context,
                                                     const ctool_c_statement_t *statement) {
    if (statement->expression == CTOOL_C_AST_NONE) {
        return CTOOL_OK;
    }
    return cir_lower_discarded_expression(context, statement->expression, &statement->location,
                                          &statement->physical_location);
}

static ctool_status_t cir_validate_unreachable_discarded_expression(cir_context_t *context,
                                                                    ctool_u32 expression_index) {
    cir_context_t validation;
    ctool_arena_mark_t mark = ctool_arena_mark(context->arena);
    ctool_status_t status;
    cir_prepare_count_only_validation(&validation, context);
    if (expression_index >= context->unit->expression_count) {
        status = cir_invalid_unit(&validation, (const ctool_c_pp_location_t *)0);
    } else {
        const ctool_c_expression_t *expression = &context->unit->expressions[expression_index];
        status = cir_lower_discarded_expression(
            &validation, expression_index, &expression->location, &expression->physical_location);
    }
    return cir_finish_count_only_validation(context, &validation, mark, status);
}

static ctool_status_t cir_lower_compound(cir_context_t *context, ctool_u32 statement_index,
                                         const ctool_c_statement_t *statement, ctool_u32 depth,
                                         ctool_bool entry_reachable,
                                         ctool_bool *falls_through_out) {
    ctool_bool falls_through = entry_reachable;
    ctool_u32 child_offset;
    if (statement->first_child > context->unit->statement_child_count ||
        statement->child_count > context->unit->statement_child_count - statement->first_child) {
        return cir_invalid_unit(context, &statement->location);
    }
    for (child_offset = 0u; child_offset < statement->child_count; child_offset++) {
        ctool_bool child_falls_through = CTOOL_TRUE;
        ctool_u32 child = context->unit->statement_children[statement->first_child + child_offset];
        ctool_status_t status;
        if (child >= statement_index || child >= context->unit->statement_count) {
            return cir_invalid_unit(context, &statement->location);
        }
        status = cir_lower_statement_from_entry(context, child, depth + 1u, falls_through,
                                                &child_falls_through);
        if (status != CTOOL_OK) {
            return status;
        }
        if (falls_through == CTOOL_TRUE ||
            cir_statement_contains_reachable_label(context, child, depth + 1u) == CTOOL_TRUE) {
            falls_through = child_falls_through;
        }
    }
    *falls_through_out = falls_through;
    return CTOOL_OK;
}

static ctool_status_t cir_lower_scalar_condition_branch(cir_context_t *context,
                                                        ctool_u32 condition_index,
                                                        ctool_u32 *branch_out) {
    const ctool_c_expression_t *condition_expression = &context->unit->expressions[condition_index];
    cir_stack_entry_t condition;
    ctool_status_t status;
    *branch_out = CTOOL_C_AST_NONE;
    status = cir_lower_expression(context, condition_index, 0u);
    if (status == CTOOL_OK) {
        status = cir_pop(context, &condition);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (condition.kind != CIR_STACK_VALUE || context->stack_depth != 0u) {
        return cir_invalid_unit(context, &condition_expression->location);
    }
    if (cir_type_is_truth_scalar(context, condition.type) == CTOOL_FALSE) {
        return cir_unsupported_type(context, &condition_expression->location);
    }
    return cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO, CTOOL_C_TYPE_NONE, condition.type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &condition_expression->location, &condition_expression->physical_location, branch_out);
}

static ctool_status_t cir_validate_unreachable_scalar_condition(cir_context_t *context,
                                                                ctool_u32 condition_index) {
    cir_context_t validation;
    ctool_arena_mark_t mark = ctool_arena_mark(context->arena);
    ctool_u32 ignored_branch;
    ctool_status_t status;
    cir_prepare_count_only_validation(&validation, context);
    status = cir_lower_scalar_condition_branch(&validation, condition_index, &ignored_branch);
    return cir_finish_count_only_validation(context, &validation, mark, status);
}

static ctool_status_t cir_enter_loop(cir_context_t *context, ctool_u32 continue_target) {
    cir_control_frame_t *frame;
    if (context->control_depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
        return cir_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_IR_DIAG_LIMIT,
                                (const ctool_c_pp_location_t *)0,
                                "CupidC IR lowering exceeded a configured resource limit");
    }
    frame = &context->control_frames[context->control_depth++];
    frame->kind = CIR_CONTROL_LOOP;
    frame->first_instruction = context->instruction_count;
    frame->continue_target = continue_target;
    frame->condition_type = CTOOL_C_TYPE_NONE;
    frame->has_break = CTOOL_FALSE;
    frame->has_continue = CTOOL_FALSE;
    frame->switch_entry_reachable = CTOOL_FALSE;
    return CTOOL_OK;
}

static cir_control_frame_t cir_leave_loop(cir_context_t *context) {
    context->control_depth--;
    return context->control_frames[context->control_depth];
}

static ctool_status_t cir_patch_tagged_jumps(cir_context_t *context,
                                             const cir_control_frame_t *frame, ctool_u64 patch,
                                             ctool_u32 target) {
    ctool_u32 instruction;
    cir_record_patched_target(context, target);
    if (context->instructions == (ctool_c_ir_instruction_t *)0) {
        return CTOOL_OK;
    }
    if (frame->first_instruction > context->instruction_count) {
        return CTOOL_ERR_INTERNAL;
    }
    for (instruction = frame->first_instruction; instruction < context->instruction_count;
         instruction++) {
        ctool_c_ir_instruction_t *candidate = &context->instructions[instruction];
        if (candidate->kind == CTOOL_C_IR_INSTRUCTION_JUMP &&
            candidate->reference == CTOOL_C_AST_NONE && candidate->integer_bits == patch) {
            candidate->reference = target;
            candidate->integer_bits = 0u;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cir_lower_control_jump(cir_context_t *context,
                                             const ctool_c_statement_t *statement) {
    cir_control_frame_t *frame;
    ctool_u32 frame_index;
    ctool_u32 reference = CTOOL_C_AST_NONE;
    ctool_u64 patch_kind = 0u;
    if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
        statement->expression != CTOOL_C_AST_NONE ||
        statement->first_block_binding != CTOOL_C_AST_NONE ||
        statement->block_binding_count != 0u || statement->label != CTOOL_C_AST_NONE ||
        statement->initializer_statement != CTOOL_C_AST_NONE ||
        statement->condition != CTOOL_C_AST_NONE || statement->iteration != CTOOL_C_AST_NONE ||
        statement->body != CTOOL_C_AST_NONE || statement->else_body != CTOOL_C_AST_NONE ||
        context->control_depth == 0u) {
        return cir_invalid_unit(context, &statement->location);
    }
    if (statement->kind == CTOOL_C_STATEMENT_BREAK) {
        frame = &context->control_frames[context->control_depth - 1u];
        frame->has_break = CTOOL_TRUE;
        patch_kind = CIR_CONTROL_PATCH_BREAK;
    } else if (statement->kind == CTOOL_C_STATEMENT_CONTINUE) {
        frame = (cir_control_frame_t *)0;
        for (frame_index = context->control_depth; frame_index != 0u; frame_index--) {
            cir_control_frame_t *candidate = &context->control_frames[frame_index - 1u];
            if (candidate->kind == CIR_CONTROL_LOOP) {
                frame = candidate;
                break;
            }
        }
        if (frame == (cir_control_frame_t *)0) {
            return cir_invalid_unit(context, &statement->location);
        }
        frame->has_continue = CTOOL_TRUE;
        if (frame->continue_target != CTOOL_C_AST_NONE) {
            reference = frame->continue_target;
        } else {
            patch_kind = CIR_CONTROL_PATCH_CONTINUE;
        }
    } else {
        return cir_invalid_unit(context, &statement->location);
    }
    return cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, reference, patch_kind,
        &statement->location, &statement->physical_location, (ctool_u32 *)0);
}

static ctool_status_t cir_lower_loop_body(cir_context_t *context, ctool_u32 body, ctool_u32 depth,
                                          ctool_bool entry_reachable, ctool_u32 continue_target,
                                          cir_control_frame_t *frame_out,
                                          ctool_bool *falls_through_out) {
    ctool_status_t status = cir_enter_loop(context, continue_target);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cir_lower_statement_from_entry(context, body, depth + 1u, entry_reachable,
                                            falls_through_out);
    *frame_out = cir_leave_loop(context);
    return status;
}

static ctool_status_t cir_lower_if(cir_context_t *context, ctool_u32 statement_index,
                                   const ctool_c_statement_t *statement, ctool_u32 depth,
                                   ctool_bool entry_reachable, ctool_bool *falls_through_out) {
    ctool_bool body_falls_through = CTOOL_FALSE;
    ctool_bool else_falls_through = CTOOL_FALSE;
    ctool_bool body_entry_reachable = entry_reachable;
    ctool_bool else_entry_reachable = entry_reachable;
    ctool_bool condition_known = CTOOL_FALSE;
    ctool_bool constant_condition = CTOOL_FALSE;
    ctool_u32 branch;
    ctool_u32 jump = CTOOL_C_AST_NONE;
    ctool_status_t status;
    if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
        statement->expression != CTOOL_C_AST_NONE ||
        statement->first_block_binding != CTOOL_C_AST_NONE ||
        statement->block_binding_count != 0u || statement->label != CTOOL_C_AST_NONE ||
        statement->initializer_statement != CTOOL_C_AST_NONE ||
        statement->iteration != CTOOL_C_AST_NONE || statement->condition == CTOOL_C_AST_NONE ||
        statement->condition >= context->unit->expression_count ||
        statement->body >= statement_index || statement->body >= context->unit->statement_count ||
        context->unit->statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION ||
        (statement->else_body != CTOOL_C_AST_NONE &&
         (statement->else_body >= statement_index ||
          statement->else_body >= context->unit->statement_count ||
          context->unit->statements[statement->else_body].kind == CTOOL_C_STATEMENT_DECLARATION))) {
        return cir_invalid_unit(context, &statement->location);
    }
    constant_condition =
        cir_constant_condition_nonzero(context, statement->condition, &condition_known);
    if (condition_known == CTOOL_TRUE) {
        body_entry_reachable = entry_reachable == CTOOL_TRUE && constant_condition == CTOOL_TRUE
                                   ? CTOOL_TRUE
                                   : CTOOL_FALSE;
        else_entry_reachable = entry_reachable == CTOOL_TRUE && constant_condition == CTOOL_FALSE
                                   ? CTOOL_TRUE
                                   : CTOOL_FALSE;
    }
    status = cir_lower_scalar_condition_branch(context, statement->condition, &branch);
    if (status == CTOOL_OK) {
        status = cir_lower_statement_from_entry(context, statement->body, depth + 1u,
                                                body_entry_reachable, &body_falls_through);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (statement->else_body == CTOOL_C_AST_NONE) {
        status = cir_patch_reference(context, branch, cir_function_offset(context));
        if (status == CTOOL_OK) {
            *falls_through_out =
                else_entry_reachable == CTOOL_TRUE || body_falls_through == CTOOL_TRUE
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
        }
        return status;
    }
    if (body_falls_through == CTOOL_TRUE) {
        status = cir_append_instruction(context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE,
                                        CTOOL_C_TYPE_NONE, CTOOL_C_EXPRESSION_OPERATOR_NONE,
                                        CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
                                        &statement->location, &statement->physical_location, &jump);
    }
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, branch, cir_function_offset(context));
    }
    if (status == CTOOL_OK) {
        status = cir_lower_statement_from_entry(context, statement->else_body, depth + 1u,
                                                else_entry_reachable, &else_falls_through);
    }
    if (status == CTOOL_OK && jump != CTOOL_C_AST_NONE) {
        status = cir_patch_reference(context, jump, cir_function_offset(context));
    }
    if (status == CTOOL_OK) {
        *falls_through_out = body_falls_through == CTOOL_TRUE || else_falls_through == CTOOL_TRUE
                                 ? CTOOL_TRUE
                                 : CTOOL_FALSE;
    }
    return status;
}

static ctool_status_t cir_validate_loop_shape(cir_context_t *context, ctool_u32 statement_index,
                                              const ctool_c_statement_t *statement) {
    if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
        statement->expression != CTOOL_C_AST_NONE ||
        statement->first_block_binding != CTOOL_C_AST_NONE ||
        statement->block_binding_count != 0u || statement->label != CTOOL_C_AST_NONE ||
        statement->body >= statement_index || statement->body >= context->unit->statement_count ||
        context->unit->statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION ||
        statement->else_body != CTOOL_C_AST_NONE) {
        return cir_invalid_unit(context, &statement->location);
    }
    return CTOOL_OK;
}

static ctool_status_t cir_validate_loop_statement(cir_context_t *context, ctool_u32 statement_index,
                                                  const ctool_c_statement_t *statement) {
    ctool_status_t status = cir_validate_loop_shape(context, statement_index, statement);
    if (status != CTOOL_OK) {
        return status;
    }
    if (statement->initializer_statement != CTOOL_C_AST_NONE ||
        statement->iteration != CTOOL_C_AST_NONE || statement->condition == CTOOL_C_AST_NONE ||
        statement->condition >= context->unit->expression_count) {
        return cir_invalid_unit(context, &statement->location);
    }
    return CTOOL_OK;
}

ctool_bool cir_constant_condition_nonzero(const cir_context_t *context,
                                                 ctool_u32 expression_index,
                                                 ctool_bool *known_out) {
    const ctool_c_expression_t *expression;
    ctool_u32 constant_flags;
    *known_out = CTOOL_FALSE;
    if (expression_index >= context->unit->expression_count) {
        return CTOOL_FALSE;
    }
    expression = &context->unit->expressions[expression_index];
    constant_flags =
        expression->semantic_flags & (CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION |
                                      CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION_NONZERO);
    if ((constant_flags & CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION) != 0u) {
        *known_out = CTOOL_TRUE;
        return (constant_flags & CTOOL_C_EXPRESSION_SEMANTIC_CONSTANT_CONDITION_NONZERO) != 0u
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (expression->kind == CTOOL_C_EXPRESSION_INTEGER_CONSTANT && expression->child_count == 0u) {
        *known_out = CTOOL_TRUE;
        return expression->integer_bits != 0ull ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (expression->kind == CTOOL_C_EXPRESSION_IDENTIFIER && expression->child_count == 0u &&
        expression->reference < context->unit->binding_count &&
        context->unit->bindings[expression->reference].kind == CTOOL_C_BINDING_ENUMERATOR) {
        *known_out = CTOOL_TRUE;
        return context->unit->bindings[expression->reference].integer_bits != 0ull ? CTOOL_TRUE
                                                                                   : CTOOL_FALSE;
    }
    if (expression->kind == CTOOL_C_EXPRESSION_BLOCK_BINDING && expression->child_count == 0u &&
        expression->reference < context->unit->block_binding_count &&
        context->unit->block_bindings[expression->reference].kind == CTOOL_C_BINDING_ENUMERATOR) {
        *known_out = CTOOL_TRUE;
        return context->unit->block_bindings[expression->reference].integer_bits != 0ull
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    return CTOOL_FALSE;
}

static ctool_status_t cir_lower_while(cir_context_t *context, ctool_u32 statement_index,
                                      const ctool_c_statement_t *statement, ctool_u32 depth,
                                      ctool_bool entry_reachable, ctool_bool *falls_through_out) {
    cir_control_frame_t frame;
    ctool_bool body_falls_through = CTOOL_TRUE;
    ctool_bool constant_condition = CTOOL_FALSE;
    ctool_bool condition_known = CTOOL_FALSE;
    ctool_u32 condition_target;
    ctool_u32 branch;
    ctool_u32 exit_target;
    ctool_status_t status = cir_validate_loop_statement(context, statement_index, statement);
    if (status != CTOOL_OK) {
        return status;
    }
    condition_target = cir_function_offset(context);
    status = cir_lower_scalar_condition_branch(context, statement->condition, &branch);
    if (status == CTOOL_OK) {
        status = cir_lower_loop_body(context, statement->body, depth, entry_reachable,
                                     condition_target, &frame, &body_falls_through);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (body_falls_through == CTOOL_TRUE) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, condition_target, 0u,
            &statement->location, &statement->physical_location, (ctool_u32 *)0);
    }
    exit_target = cir_function_offset(context);
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, branch, exit_target);
    }
    if (status == CTOOL_OK && frame.has_break == CTOOL_TRUE) {
        status = cir_patch_tagged_jumps(context, &frame, CIR_CONTROL_PATCH_BREAK, exit_target);
    }
    if (status == CTOOL_OK) {
        constant_condition =
            cir_constant_condition_nonzero(context, statement->condition, &condition_known);
        if (condition_known == CTOOL_TRUE && constant_condition == CTOOL_TRUE) {
            *falls_through_out = frame.has_break;
        } else {
            *falls_through_out = entry_reachable == CTOOL_TRUE || frame.has_break == CTOOL_TRUE ||
                                         body_falls_through == CTOOL_TRUE ||
                                         frame.has_continue == CTOOL_TRUE
                                     ? CTOOL_TRUE
                                     : CTOOL_FALSE;
        }
    }
    return status;
}

static ctool_status_t cir_lower_do(cir_context_t *context, ctool_u32 statement_index,
                                   const ctool_c_statement_t *statement, ctool_u32 depth,
                                   ctool_bool entry_reachable, ctool_bool *falls_through_out) {
    cir_control_frame_t frame;
    ctool_bool body_falls_through = CTOOL_TRUE;
    ctool_bool constant_condition = CTOOL_FALSE;
    ctool_bool condition_known = CTOOL_FALSE;
    ctool_u32 body_target;
    ctool_u32 branch = CTOOL_C_AST_NONE;
    ctool_u32 condition_target;
    ctool_u32 exit_target;
    ctool_status_t status = cir_validate_loop_statement(context, statement_index, statement);
    if (status != CTOOL_OK) {
        return status;
    }
    body_target = cir_function_offset(context);
    status = cir_lower_loop_body(context, statement->body, depth, entry_reachable, CTOOL_C_AST_NONE,
                                 &frame, &body_falls_through);
    if (status != CTOOL_OK) {
        return status;
    }
    if (body_falls_through == CTOOL_FALSE && frame.has_continue == CTOOL_FALSE) {
        status = cir_validate_unreachable_scalar_condition(context, statement->condition);
    } else {
        condition_target = cir_function_offset(context);
        if (frame.has_continue == CTOOL_TRUE) {
            status = cir_patch_tagged_jumps(context, &frame, CIR_CONTROL_PATCH_CONTINUE,
                                            condition_target);
        }
        if (status == CTOOL_OK) {
            status = cir_lower_scalar_condition_branch(context, statement->condition, &branch);
        }
        if (status == CTOOL_OK) {
            status = cir_append_instruction(
                context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
                CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, body_target, 0u,
                &statement->location, &statement->physical_location, (ctool_u32 *)0);
        }
    }
    exit_target = cir_function_offset(context);
    if (status == CTOOL_OK && branch != CTOOL_C_AST_NONE) {
        status = cir_patch_reference(context, branch, exit_target);
    }
    if (status == CTOOL_OK && frame.has_break == CTOOL_TRUE) {
        status = cir_patch_tagged_jumps(context, &frame, CIR_CONTROL_PATCH_BREAK, exit_target);
    }
    if (status == CTOOL_OK) {
        constant_condition =
            cir_constant_condition_nonzero(context, statement->condition, &condition_known);
        if (condition_known == CTOOL_TRUE && constant_condition == CTOOL_TRUE) {
            *falls_through_out = frame.has_break;
        } else {
            *falls_through_out = frame.has_break == CTOOL_TRUE ||
                                         body_falls_through == CTOOL_TRUE ||
                                         frame.has_continue == CTOOL_TRUE
                                     ? CTOOL_TRUE
                                     : CTOOL_FALSE;
        }
    }
    return status;
}

static ctool_status_t cir_validate_for_statement(cir_context_t *context, ctool_u32 statement_index,
                                                 const ctool_c_statement_t *statement) {
    const ctool_c_statement_t *initializer;
    ctool_status_t status = cir_validate_loop_shape(context, statement_index, statement);
    if (status != CTOOL_OK) {
        return status;
    }
    if ((statement->condition != CTOOL_C_AST_NONE &&
         statement->condition >= context->unit->expression_count) ||
        (statement->iteration != CTOOL_C_AST_NONE &&
         statement->iteration >= context->unit->expression_count)) {
        return cir_invalid_unit(context, &statement->location);
    }
    if (statement->initializer_statement == CTOOL_C_AST_NONE) {
        return CTOOL_OK;
    }
    if (statement->initializer_statement >= statement_index ||
        statement->initializer_statement >= context->unit->statement_count) {
        return cir_invalid_unit(context, &statement->location);
    }
    initializer = &context->unit->statements[statement->initializer_statement];
    if (initializer->kind != CTOOL_C_STATEMENT_EXPRESSION &&
        initializer->kind != CTOOL_C_STATEMENT_DECLARATION) {
        return cir_invalid_unit(context, &statement->location);
    }
    if (initializer->kind == CTOOL_C_STATEMENT_EXPRESSION &&
        initializer->expression == CTOOL_C_AST_NONE) {
        return cir_invalid_unit(context, &initializer->location);
    }
    return CTOOL_OK;
}

static ctool_status_t cir_lower_for(cir_context_t *context, ctool_u32 statement_index,
                                    const ctool_c_statement_t *statement, ctool_u32 depth,
                                    ctool_bool entry_reachable, ctool_bool *falls_through_out) {
    const ctool_c_statement_t *initializer;
    cir_control_frame_t frame;
    ctool_bool body_falls_through = CTOOL_TRUE;
    ctool_bool constant_condition = CTOOL_FALSE;
    ctool_bool condition_known = CTOOL_FALSE;
    ctool_u32 condition_target;
    ctool_u32 exit_branch = CTOOL_C_AST_NONE;
    ctool_u32 exit_target;
    ctool_status_t status = cir_validate_for_statement(context, statement_index, statement);
    if (status != CTOOL_OK) {
        return status;
    }
    if (statement->initializer_statement != CTOOL_C_AST_NONE) {
        initializer = &context->unit->statements[statement->initializer_statement];
        if (initializer->kind == CTOOL_C_STATEMENT_DECLARATION) {
            status = cir_lower_declaration(context, initializer);
        } else {
            status = cir_lower_expression_statement(context, initializer);
        }
        if (status != CTOOL_OK) {
            return status;
        }
    }
    condition_target = cir_function_offset(context);
    if (statement->condition != CTOOL_C_AST_NONE) {
        status = cir_lower_scalar_condition_branch(context, statement->condition, &exit_branch);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_loop_body(context, statement->body, depth, entry_reachable,
                                     statement->iteration == CTOOL_C_AST_NONE ? condition_target
                                                                              : CTOOL_C_AST_NONE,
                                     &frame, &body_falls_through);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (body_falls_through == CTOOL_FALSE && frame.has_continue == CTOOL_FALSE) {
        if (statement->iteration != CTOOL_C_AST_NONE) {
            status = cir_validate_unreachable_discarded_expression(context, statement->iteration);
        }
    } else {
        if (statement->iteration != CTOOL_C_AST_NONE) {
            const ctool_c_expression_t *iteration =
                &context->unit->expressions[statement->iteration];
            if (frame.has_continue == CTOOL_TRUE) {
                status = cir_patch_tagged_jumps(context, &frame, CIR_CONTROL_PATCH_CONTINUE,
                                                cir_function_offset(context));
            }
            if (status == CTOOL_OK) {
                status = cir_lower_discarded_expression(context, statement->iteration,
                                                        &iteration->location,
                                                        &iteration->physical_location);
            }
        }
        if (status == CTOOL_OK &&
            (body_falls_through == CTOOL_TRUE || statement->iteration != CTOOL_C_AST_NONE)) {
            status = cir_append_instruction(
                context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
                CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, condition_target, 0u,
                &statement->location, &statement->physical_location, (ctool_u32 *)0);
        }
    }
    exit_target = cir_function_offset(context);
    if (status == CTOOL_OK && exit_branch != CTOOL_C_AST_NONE) {
        status = cir_patch_reference(context, exit_branch, exit_target);
    }
    if (status == CTOOL_OK && frame.has_break == CTOOL_TRUE) {
        status = cir_patch_tagged_jumps(context, &frame, CIR_CONTROL_PATCH_BREAK, exit_target);
    }
    if (status == CTOOL_OK) {
        if (statement->condition == CTOOL_C_AST_NONE) {
            *falls_through_out = frame.has_break;
        } else {
            constant_condition =
                cir_constant_condition_nonzero(context, statement->condition, &condition_known);
            if (condition_known == CTOOL_TRUE && constant_condition == CTOOL_TRUE) {
                *falls_through_out = frame.has_break;
            } else {
                *falls_through_out =
                    entry_reachable == CTOOL_TRUE || frame.has_break == CTOOL_TRUE ||
                            body_falls_through == CTOOL_TRUE || frame.has_continue == CTOOL_TRUE
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
            }
        }
    }
    return status;
}

static ctool_status_t cir_enter_switch(cir_context_t *context, ctool_u32 condition_type,
                                       ctool_bool entry_reachable) {
    cir_control_frame_t *frame;
    if (context->control_depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
        return cir_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_IR_DIAG_LIMIT,
                                (const ctool_c_pp_location_t *)0,
                                "CupidC IR lowering exceeded a configured resource limit");
    }
    frame = &context->control_frames[context->control_depth++];
    frame->kind = CIR_CONTROL_SWITCH;
    frame->first_instruction = context->instruction_count;
    frame->continue_target = CTOOL_C_AST_NONE;
    frame->condition_type = condition_type;
    frame->has_break = CTOOL_FALSE;
    frame->has_continue = CTOOL_FALSE;
    frame->switch_entry_reachable = entry_reachable;
    return CTOOL_OK;
}

static cir_control_frame_t cir_leave_switch(cir_context_t *context) {
    context->control_depth--;
    return context->control_frames[context->control_depth];
}

static ctool_status_t cir_emit_switch_case_test(cir_context_t *context, ctool_u32 statement_index,
                                                const ctool_c_statement_t *statement,
                                                ctool_u32 condition_type) {
    const ctool_c_expression_t *case_expression;
    cir_stack_entry_t case_value;
    cir_stack_entry_t comparison_left;
    cir_stack_entry_t comparison_result;
    cir_stack_entry_t switch_value;
    ctool_u32 comparison_type = cir_plain_signed_int_type(context);
    ctool_u32 base_depth = context->stack_depth;
    ctool_u32 next_case_branch;
    ctool_u64 patch = CIR_SWITCH_CASE_PATCH_TAG | (ctool_u64)statement_index;
    ctool_status_t status;
    if (statement->expression >= context->unit->expression_count ||
        comparison_type == CTOOL_C_TYPE_NONE) {
        return cir_invalid_unit(context, &statement->location);
    }
    case_expression = &context->unit->expressions[statement->expression];
    if (case_expression->kind != CTOOL_C_EXPRESSION_INTEGER_CONSTANT ||
        case_expression->type != condition_type || base_depth == 0u) {
        return cir_invalid_unit(context, &statement->location);
    }
    switch_value = context->stack[base_depth - 1u];
    status = cir_duplicate_value(context, condition_type, &case_expression->location,
                                 &case_expression->physical_location);
    if (status == CTOOL_OK) {
        status = cir_lower_expression(context, statement->expression, 0u);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &case_value);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &comparison_left);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (context->stack_depth != base_depth || comparison_left.kind != CIR_STACK_VALUE ||
        case_value.kind != CIR_STACK_VALUE || comparison_left.type != condition_type ||
        case_value.type != condition_type) {
        return cir_invalid_unit(context, &statement->location);
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_BINARY, comparison_type, condition_type,
        CTOOL_C_EXPRESSION_OPERATOR_EQUAL, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &case_expression->location, &case_expression->physical_location, (ctool_u32 *)0);
    if (status == CTOOL_OK) {
        status = cir_push(context, CIR_STACK_VALUE, comparison_type);
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &comparison_result);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (comparison_result.kind != CIR_STACK_VALUE || comparison_result.type != comparison_type ||
        context->stack_depth != base_depth) {
        return cir_invalid_unit(context, &statement->location);
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO, CTOOL_C_TYPE_NONE, comparison_type,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
        &case_expression->location, &case_expression->physical_location, &next_case_branch);
    if (status == CTOOL_OK) {
        status = cir_pop(context, &switch_value);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_DISCARD, CTOOL_C_TYPE_NONE, condition_type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &statement->location, &statement->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, patch,
            &statement->location, &statement->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_patch_reference(context, next_case_branch, cir_function_offset(context));
    }
    if (status == CTOOL_OK) {
        context->stack[base_depth - 1u] = switch_value;
        context->stack_depth = base_depth;
    }
    return status;
}

static ctool_status_t cir_emit_switch_dispatch(cir_context_t *context, ctool_u32 statement_index,
                                               ctool_u32 depth, ctool_u32 condition_type,
                                               ctool_u32 *default_statement) {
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
    if (statement->kind == CTOOL_C_STATEMENT_SWITCH) {
        return CTOOL_OK;
    }
    if (statement->kind == CTOOL_C_STATEMENT_CASE || statement->kind == CTOOL_C_STATEMENT_DEFAULT) {
        if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
            statement->first_block_binding != CTOOL_C_AST_NONE ||
            statement->block_binding_count != 0u || statement->label != CTOOL_C_AST_NONE ||
            statement->initializer_statement != CTOOL_C_AST_NONE ||
            statement->condition != CTOOL_C_AST_NONE || statement->iteration != CTOOL_C_AST_NONE ||
            statement->else_body != CTOOL_C_AST_NONE || statement->body >= statement_index ||
            statement->body >= context->unit->statement_count ||
            context->unit->statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION ||
            (statement->kind == CTOOL_C_STATEMENT_CASE &&
             statement->expression == CTOOL_C_AST_NONE) ||
            (statement->kind == CTOOL_C_STATEMENT_DEFAULT &&
             statement->expression != CTOOL_C_AST_NONE)) {
            return cir_invalid_unit(context, &statement->location);
        }
        if (statement->kind == CTOOL_C_STATEMENT_CASE) {
            status = cir_emit_switch_case_test(context, statement_index, statement, condition_type);
        } else {
            if (*default_statement != CTOOL_C_AST_NONE) {
                return cir_invalid_unit(context, &statement->location);
            }
            *default_statement = statement_index;
            status = CTOOL_OK;
        }
        if (status != CTOOL_OK) {
            return status;
        }
        return cir_emit_switch_dispatch(context, statement->body, depth + 1u, condition_type,
                                        default_statement);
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
            status = cir_emit_switch_dispatch(context, child, depth + 1u, condition_type,
                                              default_statement);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        return CTOOL_OK;
    }
    if (statement->kind == CTOOL_C_STATEMENT_IF) {
        status = cir_emit_switch_dispatch(context, statement->body, depth + 1u, condition_type,
                                          default_statement);
        if (status != CTOOL_OK || statement->else_body == CTOOL_C_AST_NONE) {
            return status;
        }
        return cir_emit_switch_dispatch(context, statement->else_body, depth + 1u, condition_type,
                                        default_statement);
    }
    if (statement->kind == CTOOL_C_STATEMENT_WHILE || statement->kind == CTOOL_C_STATEMENT_DO ||
        statement->kind == CTOOL_C_STATEMENT_FOR || statement->kind == CTOOL_C_STATEMENT_LABEL) {
        return cir_emit_switch_dispatch(context, statement->body, depth + 1u, condition_type,
                                        default_statement);
    }
    return CTOOL_OK;
}

static ctool_status_t cir_lower_switch_label(cir_context_t *context, ctool_u32 statement_index,
                                             const ctool_c_statement_t *statement, ctool_u32 depth,
                                             ctool_bool entry_reachable,
                                             ctool_bool *falls_through_out) {
    cir_control_frame_t *frame = (cir_control_frame_t *)0;
    ctool_u32 frame_index;
    ctool_u64 patch;
    ctool_status_t status;
    for (frame_index = context->control_depth; frame_index != 0u; frame_index--) {
        cir_control_frame_t *candidate = &context->control_frames[frame_index - 1u];
        if (candidate->kind == CIR_CONTROL_SWITCH) {
            frame = candidate;
            break;
        }
    }
    if (frame == (cir_control_frame_t *)0) {
        return cir_invalid_unit(context, &statement->location);
    }
    if (statement->kind == CTOOL_C_STATEMENT_CASE) {
        if (statement->expression >= context->unit->expression_count ||
            context->unit->expressions[statement->expression].type != frame->condition_type) {
            return cir_invalid_unit(context, &statement->location);
        }
    } else if (statement->kind == CTOOL_C_STATEMENT_DEFAULT) {
        if (statement->expression != CTOOL_C_AST_NONE) {
            return cir_invalid_unit(context, &statement->location);
        }
    } else {
        return cir_invalid_unit(context, &statement->location);
    }
    patch = CIR_SWITCH_CASE_PATCH_TAG | (ctool_u64)statement_index;
    status = cir_patch_tagged_jumps(context, frame, patch, cir_function_offset(context));
    if (status != CTOOL_OK) {
        return status;
    }
    return cir_lower_statement_from_entry(
        context, statement->body, depth + 1u,
        entry_reachable == CTOOL_TRUE || frame->switch_entry_reachable == CTOOL_TRUE ? CTOOL_TRUE
                                                                                     : CTOOL_FALSE,
        falls_through_out);
}

static ctool_status_t cir_lower_switch(cir_context_t *context, ctool_u32 statement_index,
                                       const ctool_c_statement_t *statement, ctool_u32 depth,
                                       ctool_bool entry_reachable, ctool_bool *falls_through_out) {
    const ctool_c_expression_t *condition_expression;
    cir_stack_entry_t condition;
    cir_control_frame_t frame;
    ctool_bool body_falls_through = CTOOL_TRUE;
    ctool_bool entered_switch = CTOOL_FALSE;
    ctool_u32 base_depth = context->stack_depth;
    ctool_u32 default_statement = CTOOL_C_AST_NONE;
    ctool_u32 exit_target;
    ctool_u64 final_patch;
    ctool_status_t status;
    if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
        statement->expression != CTOOL_C_AST_NONE ||
        statement->first_block_binding != CTOOL_C_AST_NONE ||
        statement->block_binding_count != 0u || statement->label != CTOOL_C_AST_NONE ||
        statement->initializer_statement != CTOOL_C_AST_NONE ||
        statement->condition == CTOOL_C_AST_NONE ||
        statement->condition >= context->unit->expression_count ||
        statement->iteration != CTOOL_C_AST_NONE || statement->body >= statement_index ||
        statement->body >= context->unit->statement_count ||
        context->unit->statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION ||
        statement->else_body != CTOOL_C_AST_NONE) {
        return cir_invalid_unit(context, &statement->location);
    }
    condition_expression = &context->unit->expressions[statement->condition];
    status = cir_lower_expression(context, statement->condition, 0u);
    if (status == CTOOL_OK && context->stack_depth != base_depth + 1u) {
        status = cir_invalid_unit(context, &condition_expression->location);
    }
    if (status == CTOOL_OK) {
        condition = context->stack[base_depth];
        if (condition.kind != CIR_STACK_VALUE ||
            (cir_type_is_i32_integer(context, condition.type) == CTOOL_FALSE &&
             cir_type_is_wide_integer(context, condition.type) == CTOOL_FALSE)) {
            status = cir_unsupported_type(context, &condition_expression->location);
        }
    }
    if (status == CTOOL_OK) {
        status = cir_enter_switch(context, condition.type, entry_reachable);
        if (status == CTOOL_OK) {
            entered_switch = CTOOL_TRUE;
        }
    }
    if (status == CTOOL_OK) {
        if (entry_reachable == CTOOL_TRUE) {
            status = cir_emit_switch_dispatch(context, statement->body, depth + 1u, condition.type,
                                              &default_statement);
        } else {
            cir_context_t validation;
            ctool_arena_mark_t mark = ctool_arena_mark(context->arena);
            cir_prepare_count_only_validation(&validation, context);
            status = cir_emit_switch_dispatch(&validation, statement->body, depth + 1u,
                                              condition.type, &default_statement);
            status = cir_finish_count_only_validation(context, &validation, mark, status);
        }
    }
    if (status == CTOOL_OK) {
        status = cir_pop(context, &condition);
    }
    if (status == CTOOL_OK) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_DISCARD, CTOOL_C_TYPE_NONE, condition.type,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE, 0u,
            &statement->location, &statement->physical_location, (ctool_u32 *)0);
    }
    final_patch = default_statement == CTOOL_C_AST_NONE
                      ? CIR_SWITCH_EXIT_PATCH
                      : CIR_SWITCH_CASE_PATCH_TAG | (ctool_u64)default_statement;
    if (status == CTOOL_OK && entry_reachable == CTOOL_TRUE) {
        status = cir_append_instruction(
            context, CTOOL_C_IR_INSTRUCTION_JUMP, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
            CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, CTOOL_C_AST_NONE,
            final_patch, &statement->location, &statement->physical_location, (ctool_u32 *)0);
    }
    if (status == CTOOL_OK) {
        status = cir_lower_statement_from_entry(context, statement->body, depth + 1u, CTOOL_FALSE,
                                                &body_falls_through);
    }
    if (entered_switch == CTOOL_FALSE) {
        return status;
    }
    frame = cir_leave_switch(context);
    if (status != CTOOL_OK) {
        return status;
    }
    exit_target = cir_function_offset(context);
    if (entry_reachable == CTOOL_TRUE && default_statement == CTOOL_C_AST_NONE) {
        status = cir_patch_tagged_jumps(context, &frame, CIR_SWITCH_EXIT_PATCH, exit_target);
    }
    if (status == CTOOL_OK && frame.has_break == CTOOL_TRUE) {
        status = cir_patch_tagged_jumps(context, &frame, CIR_CONTROL_PATCH_BREAK, exit_target);
    }
    if (status == CTOOL_OK) {
        *falls_through_out =
            (entry_reachable == CTOOL_TRUE && default_statement == CTOOL_C_AST_NONE) ||
                    frame.has_break == CTOOL_TRUE || body_falls_through == CTOOL_TRUE
                ? CTOOL_TRUE
                : CTOOL_FALSE;
    }
    return status;
}

ctool_status_t cir_lower_statement(cir_context_t *context, ctool_u32 statement_index,
                                          ctool_u32 depth, ctool_bool entry_reachable,
                                          ctool_bool *falls_through_out) {
    const ctool_c_statement_t *statement;
    ctool_status_t status;
    *falls_through_out = CTOOL_TRUE;
    if (depth >= CTOOL_C_PARSE_NESTING_LIMIT) {
        return cir_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_IR_DIAG_LIMIT,
                                (const ctool_c_pp_location_t *)0,
                                "CupidC IR lowering exceeded a configured resource limit");
    }
    if (statement_index >= context->unit->statement_count) {
        return cir_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    statement = &context->unit->statements[statement_index];
    if (statement->kind == CTOOL_C_STATEMENT_RETURN) {
        status = cir_lower_return(context, statement);
        if (status == CTOOL_OK) {
            *falls_through_out = CTOOL_FALSE;
        }
        return status;
    }
    if (statement->kind == CTOOL_C_STATEMENT_EXPRESSION) {
        return cir_lower_expression_statement(context, statement);
    }
    if (statement->kind == CTOOL_C_STATEMENT_DECLARATION) {
        return cir_lower_declaration(context, statement);
    }
    if (statement->kind == CTOOL_C_STATEMENT_ASSEMBLY) {
        return cir_lower_assembly_statement(context, statement_index, statement, depth);
    }
    if (statement->kind == CTOOL_C_STATEMENT_GOTO) {
        status = cir_lower_goto(context, statement);
        if (status == CTOOL_OK) {
            *falls_through_out = CTOOL_FALSE;
        }
        return status;
    }
    if (statement->kind == CTOOL_C_STATEMENT_LABEL) {
        return cir_lower_label(context, statement_index, statement, depth, entry_reachable,
                               falls_through_out);
    }
    if (statement->kind == CTOOL_C_STATEMENT_COMPOUND) {
        return cir_lower_compound(context, statement_index, statement, depth, entry_reachable,
                                  falls_through_out);
    }
    if (statement->kind == CTOOL_C_STATEMENT_IF) {
        return cir_lower_if(context, statement_index, statement, depth, entry_reachable,
                            falls_through_out);
    }
    if (statement->kind == CTOOL_C_STATEMENT_CASE || statement->kind == CTOOL_C_STATEMENT_DEFAULT) {
        return cir_lower_switch_label(context, statement_index, statement, depth, entry_reachable,
                                      falls_through_out);
    }
    if (statement->kind == CTOOL_C_STATEMENT_BREAK ||
        statement->kind == CTOOL_C_STATEMENT_CONTINUE) {
        status = cir_lower_control_jump(context, statement);
        if (status == CTOOL_OK) {
            *falls_through_out = CTOOL_FALSE;
        }
        return status;
    }
    if (statement->kind == CTOOL_C_STATEMENT_WHILE) {
        return cir_lower_while(context, statement_index, statement, depth, entry_reachable,
                               falls_through_out);
    }
    if (statement->kind == CTOOL_C_STATEMENT_DO) {
        return cir_lower_do(context, statement_index, statement, depth, entry_reachable,
                            falls_through_out);
    }
    if (statement->kind == CTOOL_C_STATEMENT_FOR) {
        return cir_lower_for(context, statement_index, statement, depth, entry_reachable,
                             falls_through_out);
    }
    if (statement->kind == CTOOL_C_STATEMENT_SWITCH) {
        return cir_lower_switch(context, statement_index, statement, depth, entry_reachable,
                                falls_through_out);
    }
    return cir_unsupported_statement(context, &statement->location);
}
