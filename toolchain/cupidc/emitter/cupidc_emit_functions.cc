/**
 * @file cupidc_emit_functions.cc
 * @brief Lay out CupidC function frames and emit their bodies.
 *
 * Computes local and spill offsets, checks stack depths and entry rules,
 * and emits a function with its branches, relocations, and local folds.
 */

#include "cupidc_emit_internal.h"

ctool_bool cemit_kernel_bss_clear_stack_top(ctool_string_t template_text,
                                                   ctool_u32 *stack_top_out) {
    static const char prefix[] = "mov $0x";
    static const char suffix[] = ", %%esp\n"
                                 "mov %%esp, %%ebp\n"
                                 "mov $_bss_start, %%edi\n"
                                 "mov $_kernel_end, %%ecx\n"
                                 "sub %%edi, %%ecx\n"
                                 "shr $2, %%ecx\n"
                                 "xor %%eax, %%eax\n"
                                 "cld\n"
                                 "rep stosl\n";
    const ctool_u32 prefix_size = (ctool_u32)sizeof(prefix) - 1u;
    const ctool_u32 suffix_size = (ctool_u32)sizeof(suffix) - 1u;
    ctool_u32 digit_count;
    ctool_u32 index;
    ctool_u32 stack_top = 0u;
    if (template_text.data == (const char *)0 || template_text.size <= prefix_size + suffix_size) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < prefix_size; index++) {
        if (template_text.data[index] != prefix[index]) {
            return CTOOL_FALSE;
        }
    }
    for (index = 0u; index < suffix_size; index++) {
        if (template_text.data[template_text.size - suffix_size + index] != suffix[index]) {
            return CTOOL_FALSE;
        }
    }
    digit_count = template_text.size - prefix_size - suffix_size;
    if (digit_count == 0u || digit_count > 8u) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < digit_count; index++) {
        char value = template_text.data[prefix_size + index];
        ctool_u32 digit;
        if (value >= '0' && value <= '9') {
            digit = (ctool_u32)(value - '0');
        } else if (value >= 'a' && value <= 'f') {
            digit = 10u + (ctool_u32)(value - 'a');
        } else if (value >= 'A' && value <= 'F') {
            digit = 10u + (ctool_u32)(value - 'A');
        } else {
            return CTOOL_FALSE;
        }
        stack_top = (stack_top << 4u) | digit;
    }
    if (stack_top == 0u || (stack_top & 0xfffu) != 0u) {
        return CTOOL_FALSE;
    }
    if (stack_top_out != (ctool_u32 *)0) {
        *stack_top_out = stack_top;
    }
    return CTOOL_TRUE;
}

ctool_bool cemit_kernel_bss_clear_template(ctool_string_t template_text) {
    return cemit_kernel_bss_clear_stack_top(template_text, (ctool_u32 *)0);
}

ctool_bool cemit_find_external_object_binding(const cemit_context_t *context,
                                                     ctool_string_t name, ctool_u32 *binding_out) {
    ctool_u32 index;
    if (context == (const cemit_context_t *)0 ||
        context->unit == (const ctool_c_translation_unit_t *)0 ||
        (context->unit->layout.type_count != 0u &&
         context->unit->layout.types == (const ctool_c_type_layout_t *)0)) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < context->unit->binding_count; index++) {
        const ctool_c_binding_t *binding = &context->unit->bindings[index];
        if (binding->kind == CTOOL_C_BINDING_OBJECT &&
            binding->linkage == CTOOL_C_LINKAGE_EXTERNAL &&
            binding->file_scope_visible == CTOOL_TRUE &&
            binding->type < context->unit->graph.type_count &&
            binding->type < context->unit->layout.type_count &&
            context->unit->layout.types[binding->type].is_object == CTOOL_TRUE &&
            cemit_strings_equal(binding->name, name) == CTOOL_TRUE) {
            if (binding_out != (ctool_u32 *)0) {
                *binding_out = index;
            }
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

ctool_bool
cemit_kernel_bss_clear_assembly_metadata_is_valid(const cemit_context_t *context,
                                                  const ctool_c_assembly_t *assembly) {
    const ctool_u32 register_clobbers =
        CTOOL_C_ASSEMBLY_EAX_CLOBBER | CTOOL_C_ASSEMBLY_ECX_CLOBBER | CTOOL_C_ASSEMBLY_EDI_CLOBBER;
    if (cemit_kernel_bss_clear_template(assembly->template_text) == CTOOL_FALSE) {
        return (assembly->flags & register_clobbers) == 0u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return assembly->flags == (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER |
                               register_clobbers) &&
                   assembly->output_count == 0u && assembly->input_count == 0u &&
                   assembly->direct_call_binding_plus_one == 0u &&
                   cemit_find_external_object_binding(context, ctool_string("_bss_start"),
                                                      (ctool_u32 *)0) == CTOOL_TRUE &&
                   cemit_find_external_object_binding(context, ctool_string("_kernel_end"),
                                                      (ctool_u32 *)0) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_identifier_first_character(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
                   character == '_'
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_identifier_character(char character) {
    return cemit_identifier_first_character(character) == CTOOL_TRUE ||
                   (character >= '0' && character <= '9')
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_naked_ipi_wrapper_template(ctool_string_t template_text,
                                                   ctool_string_t *callee_out) {
    static const char prefix[] = "pushal\ncall ";
    static const char suffix[] = "\npopal\niret\n";
    const ctool_u32 prefix_size = (ctool_u32)sizeof(prefix) - 1u;
    const ctool_u32 suffix_size = (ctool_u32)sizeof(suffix) - 1u;
    ctool_u32 callee_size;
    ctool_u32 index;
    if (template_text.data == (const char *)0 || template_text.size <= prefix_size + suffix_size) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < prefix_size; index++) {
        if (template_text.data[index] != prefix[index]) {
            return CTOOL_FALSE;
        }
    }
    for (index = 0u; index < suffix_size; index++) {
        if (template_text.data[template_text.size - suffix_size + index] != suffix[index]) {
            return CTOOL_FALSE;
        }
    }
    callee_size = template_text.size - prefix_size - suffix_size;
    if (cemit_identifier_first_character(template_text.data[prefix_size]) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    for (index = 1u; index < callee_size; index++) {
        if (cemit_identifier_character(template_text.data[prefix_size + index]) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    if (callee_out != (ctool_string_t *)0) {
        callee_out->data = template_text.data + prefix_size;
        callee_out->size = callee_size;
    }
    return CTOOL_TRUE;
}

ctool_bool cemit_naked_panic_template(ctool_string_t template_text) {
    return cemit_strings_equal(template_text, ctool_string("cli\n1: hlt\njmp 1b\n"));
}

ctool_bool
cemit_naked_control_assembly_metadata_is_valid(const cemit_context_t *context,
                                               const ctool_c_assembly_t *assembly) {
    ctool_string_t callee = {0};
    ctool_bool wrapper = cemit_naked_ipi_wrapper_template(assembly->template_text, &callee);
    ctool_bool panic = cemit_naked_panic_template(assembly->template_text);
    if (wrapper == CTOOL_FALSE && panic == CTOOL_FALSE) {
        return assembly->direct_call_binding_plus_one == 0u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_BASIC | CTOOL_C_ASSEMBLY_VOLATILE) ||
        assembly->output_count != 0u || assembly->input_count != 0u) {
        return CTOOL_FALSE;
    }
    if (panic == CTOOL_TRUE) {
        return assembly->direct_call_binding_plus_one == 0u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (assembly->direct_call_binding_plus_one == 0u ||
        assembly->direct_call_binding_plus_one > context->unit->binding_count ||
        context->unit->bindings == (const ctool_c_binding_t *)0) {
        return CTOOL_FALSE;
    }
    {
        const ctool_c_binding_t *binding =
            &context->unit->bindings[assembly->direct_call_binding_plus_one - 1u];
        return binding->kind == CTOOL_C_BINDING_FUNCTION &&
                       binding->file_scope_visible == CTOOL_TRUE &&
                       cemit_strings_equal(binding->name, callee) == CTOOL_TRUE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
}

static ctool_status_t cemit_ir_stack_effect(const cemit_context_t *context,
                                            const ctool_c_ir_instruction_t *instruction,
                                            ctool_u32 *consumed_out, ctool_u32 *produced_out) {
    ctool_u32 consumed = 0u;
    ctool_u32 produced = 0u;
    if (context == (const cemit_context_t *)0 ||
        instruction == (const ctool_c_ir_instruction_t *)0 || consumed_out == (ctool_u32 *)0 ||
        produced_out == (ctool_u32 *)0) {
        return CTOOL_ERR_INTERNAL;
    }
    switch (instruction->kind) {
        case CTOOL_C_IR_INSTRUCTION_INTEGER:
        case CTOOL_C_IR_INSTRUCTION_FLOATING:
        case CTOOL_C_IR_INSTRUCTION_PARAMETER_ADDRESS:
        case CTOOL_C_IR_INSTRUCTION_LOCAL_ADDRESS:
        case CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_ADDRESS:
        case CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_STAGING_ADDRESS:
        case CTOOL_C_IR_INSTRUCTION_STRING_LITERAL_ADDRESS:
        case CTOOL_C_IR_INSTRUCTION_FILE_ADDRESS:
        case CTOOL_C_IR_INSTRUCTION_FUNCTION_ADDRESS:
            produced = 1u;
            break;
        case CTOOL_C_IR_INSTRUCTION_LOAD:
        case CTOOL_C_IR_INSTRUCTION_CONVERT:
        case CTOOL_C_IR_INSTRUCTION_UNARY:
        case CTOOL_C_IR_INSTRUCTION_MEMBER_ADDRESS:
        case CTOOL_C_IR_INSTRUCTION_BIT_FIELD_LOAD:
        case CTOOL_C_IR_INSTRUCTION_DEREFERENCE:
        case CTOOL_C_IR_INSTRUCTION_ADDRESS_OF:
        case CTOOL_C_IR_INSTRUCTION_ARRAY_TO_POINTER:
        case CTOOL_C_IR_INSTRUCTION_FUNCTION_TO_POINTER:
        case CTOOL_C_IR_INSTRUCTION_ELEMENT_ADDRESS:
        case CTOOL_C_IR_INSTRUCTION_VARIADIC_ARGUMENT:
        case CTOOL_C_IR_INSTRUCTION_ATOMIC_LOAD:
            consumed = 1u;
            produced = 1u;
            break;
        case CTOOL_C_IR_INSTRUCTION_BINARY:
        case CTOOL_C_IR_INSTRUCTION_POINTER_BINARY:
            consumed = 2u;
            produced = 1u;
            break;
        case CTOOL_C_IR_INSTRUCTION_CALL_DIRECT:
        case CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT: {
            const ctool_c_type_node_t *call_type;
            if (instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_DIRECT) {
                call_type = cemit_unwrapped_type(context, instruction->input_type);
            } else {
                const ctool_c_type_node_t *pointer =
                    cemit_unwrapped_type(context, instruction->input_type);
                call_type = pointer != (const ctool_c_type_node_t *)0 &&
                                    pointer->kind == CTOOL_C_TYPE_POINTER
                                ? cemit_unwrapped_type(context, pointer->referenced_type)
                                : (const ctool_c_type_node_t *)0;
                consumed = 1u;
            }
            if (call_type == (const ctool_c_type_node_t *)0 ||
                call_type->kind != CTOOL_C_TYPE_FUNCTION ||
                cemit_call_argument_count_is_valid(call_type, instruction) == CTOOL_FALSE ||
                cemit_add_overflows(consumed, instruction->argument_count) == CTOOL_TRUE) {
                return CTOOL_ERR_INTERNAL;
            }
            consumed += instruction->argument_count;
            produced = cemit_ir_type_is_void(context, instruction->type) == CTOOL_TRUE ? 0u : 1u;
            break;
        }
        case CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO:
        case CTOOL_C_IR_INSTRUCTION_RETURN_VALUE:
        case CTOOL_C_IR_INSTRUCTION_DISCARD:
        case CTOOL_C_IR_INSTRUCTION_ZERO_OBJECT:
        case CTOOL_C_IR_INSTRUCTION_COPY_STRING:
        case CTOOL_C_IR_INSTRUCTION_VARIADIC_START:
        case CTOOL_C_IR_INSTRUCTION_VARIADIC_END:
            consumed = 1u;
            break;
        case CTOOL_C_IR_INSTRUCTION_JUMP:
        case CTOOL_C_IR_INSTRUCTION_RETURN_VOID:
            break;
        case CTOOL_C_IR_INSTRUCTION_STORE:
        case CTOOL_C_IR_INSTRUCTION_COPY_OBJECT:
        case CTOOL_C_IR_INSTRUCTION_ATOMIC_STORE:
            consumed = 2u;
            break;
        case CTOOL_C_IR_INSTRUCTION_STORE_VALUE:
        case CTOOL_C_IR_INSTRUCTION_BIT_FIELD_STORE_VALUE:
            consumed = 2u;
            produced = 1u;
            break;
        case CTOOL_C_IR_INSTRUCTION_BIT_FIELD_STORE_OLD_VALUE:
        case CTOOL_C_IR_INSTRUCTION_STORE_OLD_VALUE:
            consumed = 3u;
            produced = 1u;
            break;
        case CTOOL_C_IR_INSTRUCTION_ATOMIC_EXCHANGE:
        case CTOOL_C_IR_INSTRUCTION_ATOMIC_FETCH_ADD:
        case CTOOL_C_IR_INSTRUCTION_ATOMIC_FETCH_OR:
            consumed = 2u;
            produced = 1u;
            break;
        case CTOOL_C_IR_INSTRUCTION_ASSEMBLY:
            if (instruction->reference >= context->unit->assembly_count ||
                context->unit->assemblies == (const ctool_c_assembly_t *)0) {
                return CTOOL_ERR_INTERNAL;
            }
            if (cemit_add_overflows(
                    context->unit->assemblies[instruction->reference].output_count,
                    context->unit->assemblies[instruction->reference].input_count) == CTOOL_TRUE) {
                return CTOOL_ERR_OVERFLOW;
            }
            consumed = context->unit->assemblies[instruction->reference].output_count +
                       context->unit->assemblies[instruction->reference].input_count;
            break;
        case CTOOL_C_IR_INSTRUCTION_DUPLICATE_VALUE:
        case CTOOL_C_IR_INSTRUCTION_DUPLICATE_ADDRESS:
            consumed = 1u;
            produced = 2u;
            break;
        default:
            return CTOOL_ERR_INTERNAL;
    }
    *consumed_out = consumed;
    *produced_out = produced;
    return CTOOL_OK;
}

static ctool_status_t cemit_record_stack_depth(ctool_u32 instruction_count, ctool_u32 target,
                                               ctool_u32 depth, ctool_u32 *depths,
                                               ctool_u32 *worklist, ctool_u32 *worklist_count) {
    if (target >= instruction_count || depths == (ctool_u32 *)0 || worklist == (ctool_u32 *)0 ||
        worklist_count == (ctool_u32 *)0) {
        return CTOOL_ERR_INTERNAL;
    }
    if (depths[target] == CTOOL_C_AST_NONE) {
        if (*worklist_count >= instruction_count) {
            return CTOOL_ERR_INTERNAL;
        }
        depths[target] = depth;
        worklist[(*worklist_count)++] = target;
        return CTOOL_OK;
    }
    return depths[target] == depth ? CTOOL_OK : CTOOL_ERR_INTERNAL;
}

static ctool_status_t cemit_analyze_stack_depths(cemit_context_t *context,
                                                 const ctool_c_ir_function_t *function,
                                                 ctool_u32 **depths_out) {
    ctool_u32 *depths = (ctool_u32 *)0;
    ctool_u32 *worklist = (ctool_u32 *)0;
    ctool_u32 worklist_count = 0u;
    ctool_u32 worklist_cursor = 0u;
    ctool_u32 index;
    ctool_status_t status;
    if (depths_out == (ctool_u32 **)0 || function == (const ctool_c_ir_function_t *)0 ||
        function->instruction_count == 0u ||
        function->first_instruction > context->ir.instruction_count ||
        function->instruction_count > context->ir.instruction_count - function->first_instruction) {
        return CTOOL_ERR_INTERNAL;
    }
    *depths_out = (ctool_u32 *)0;
    status = cemit_alloc_array(context, function->instruction_count, (ctool_u32)sizeof(ctool_u32),
                               (void **)&depths);
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(context, function->instruction_count,
                                   (ctool_u32)sizeof(ctool_u32), (void **)&worklist);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    for (index = 0u; index < function->instruction_count; index++) {
        depths[index] = CTOOL_C_AST_NONE;
    }
    status = cemit_record_stack_depth(function->instruction_count, 0u, 0u, depths, worklist,
                                      &worklist_count);
    while (status == CTOOL_OK && worklist_cursor < worklist_count) {
        ctool_u32 relative = worklist[worklist_cursor++];
        const ctool_c_ir_instruction_t *instruction =
            &context->ir.instructions[function->first_instruction + relative];
        ctool_u32 consumed;
        ctool_u32 produced;
        ctool_u32 next_depth;
        status = cemit_ir_stack_effect(context, instruction, &consumed, &produced);
        if (status != CTOOL_OK || depths[relative] < consumed ||
            cemit_add_overflows(depths[relative] - consumed, produced) == CTOOL_TRUE) {
            return CTOOL_ERR_INTERNAL;
        }
        next_depth = depths[relative] - consumed + produced;
        if (next_depth > function->maximum_stack_depth) {
            return CTOOL_ERR_INTERNAL;
        }
        if (instruction->kind == CTOOL_C_IR_INSTRUCTION_RETURN_VALUE ||
            instruction->kind == CTOOL_C_IR_INSTRUCTION_RETURN_VOID) {
            continue;
        }
        if (instruction->kind == CTOOL_C_IR_INSTRUCTION_JUMP ||
            instruction->kind == CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO) {
            status = cemit_record_stack_depth(function->instruction_count, instruction->reference,
                                              next_depth, depths, worklist, &worklist_count);
            if (status != CTOOL_OK || instruction->kind == CTOOL_C_IR_INSTRUCTION_JUMP) {
                continue;
            }
        }
        if (relative + 1u >= function->instruction_count) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_record_stack_depth(function->instruction_count, relative + 1u, next_depth,
                                          depths, worklist, &worklist_count);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    for (index = 0u; index < function->instruction_count; index++) {
        const ctool_c_ir_instruction_t *instruction =
            &context->ir.instructions[function->first_instruction + index];
        if ((instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_DIRECT ||
             instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT) &&
            depths[index] == CTOOL_C_AST_NONE) {
            return CTOOL_ERR_INTERNAL;
        }
    }
    *depths_out = depths;
    return CTOOL_OK;
}

static ctool_status_t cemit_prepare_local_offsets(cemit_context_t *context,
                                                  const ctool_c_ir_function_t *function,
                                                  ctool_u32 *frame_size_out) {
    ctool_u32 frame_size = 0u;
    ctool_u32 index;
    *frame_size_out = 0u;
    if (context->unit->block_binding_count != 0u &&
        context->block_binding_offsets == (ctool_u32 *)0) {
        return CTOOL_ERR_INTERNAL;
    }
    if (context->unit->expression_count != 0u &&
        (context->compound_literal_offsets == (ctool_u32 *)0 ||
         context->compound_literal_staging_offsets == (ctool_u32 *)0)) {
        return CTOOL_ERR_INTERNAL;
    }
    if (function->instruction_count != 0u && context->value_temporary_offsets == (ctool_u32 *)0) {
        return CTOOL_ERR_INTERNAL;
    }
    for (index = 0u; index < context->unit->block_binding_count; index++) {
        context->block_binding_offsets[index] = CTOOL_C_AST_NONE;
    }
    for (index = 0u; index < context->unit->expression_count; index++) {
        context->compound_literal_offsets[index] = CTOOL_C_AST_NONE;
        context->compound_literal_staging_offsets[index] = CTOOL_C_AST_NONE;
    }
    for (index = 0u; index < function->instruction_count; index++) {
        ctool_u32 absolute = function->first_instruction + index;
        const ctool_c_ir_instruction_t *instruction = &context->ir.instructions[absolute];
        context->value_temporary_offsets[absolute] = CTOOL_C_AST_NONE;
        if (instruction->kind == CTOOL_C_IR_INSTRUCTION_ASSEMBLY) {
            if (instruction->reference >= context->unit->assembly_count ||
                context->unit->assemblies == (const ctool_c_assembly_t *)0) {
                return CTOOL_ERR_INTERNAL;
            }
            context->value_temporary_offsets[absolute] = 0u;
        }
        if (instruction->kind == CTOOL_C_IR_INSTRUCTION_LOCAL_ADDRESS) {
            const ctool_c_block_binding_t *binding;
            if (instruction->reference >= context->unit->block_binding_count ||
                instruction->type >= context->unit->layout.type_count) {
                return CTOOL_ERR_INTERNAL;
            }
            binding = &context->unit->block_bindings[instruction->reference];
            if (binding->kind != CTOOL_C_BINDING_OBJECT || binding->type != instruction->type) {
                return CTOOL_ERR_INTERNAL;
            }
            if (binding->storage == CTOOL_C_STORAGE_STATIC) {
                ctool_u32 symbol;
                if (context->block_binding_symbols == (ctool_u32 *)0 ||
                    (cemit_ir_type_is_value_scalar(context, instruction->type) == CTOOL_FALSE &&
                     cemit_ir_type_is_complete_aggregate_object(context, instruction->type) ==
                         CTOOL_FALSE)) {
                    return CTOOL_ERR_INTERNAL;
                }
                symbol = context->block_binding_symbols[instruction->reference];
                if (symbol == CTOOL_C_AST_NONE || symbol >= context->symbol_count) {
                    return CTOOL_ERR_INTERNAL;
                }
                continue;
            }
            if ((binding->storage != CTOOL_C_STORAGE_NONE &&
                 binding->storage != CTOOL_C_STORAGE_AUTO &&
                 binding->storage != CTOOL_C_STORAGE_REGISTER) ||
                cemit_ir_type_is_automatic_object(context, instruction->type) == CTOOL_FALSE) {
                return CTOOL_ERR_INTERNAL;
            }
            context->block_binding_offsets[instruction->reference] = 0u;
        }
        if (instruction->kind == CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_ADDRESS ||
            instruction->kind == CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_STAGING_ADDRESS) {
            const ctool_c_expression_t *expression;
            ctool_u32 *offsets =
                instruction->kind == CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_ADDRESS
                    ? context->compound_literal_offsets
                    : context->compound_literal_staging_offsets;
            if (instruction->reference >= context->unit->expression_count ||
                instruction->type >= context->unit->layout.type_count) {
                return CTOOL_ERR_INTERNAL;
            }
            expression = &context->unit->expressions[instruction->reference];
            if (expression->kind != CTOOL_C_EXPRESSION_COMPOUND_LITERAL ||
                expression->type != instruction->type ||
                expression->reference >= context->unit->initializer_count ||
                context->unit->initializers[expression->reference].type != instruction->type ||
                cemit_ir_type_is_automatic_object(context, instruction->type) == CTOOL_FALSE ||
                (instruction->kind == CTOOL_C_IR_INSTRUCTION_COMPOUND_LITERAL_STAGING_ADDRESS &&
                 (context->unit->initializers[expression->reference].kind !=
                      CTOOL_C_INITIALIZER_LIST ||
                  cemit_ir_type_is_initializable_aggregate_object(context, instruction->type) ==
                      CTOOL_FALSE))) {
                return CTOOL_ERR_INTERNAL;
            }
            offsets[instruction->reference] = 0u;
        }
        if (((instruction->kind == CTOOL_C_IR_INSTRUCTION_LOAD ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_VARIADIC_ARGUMENT ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_DIRECT ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT) &&
             cemit_ir_type_is_record_value(context, instruction->type) == CTOOL_TRUE) ||
            ((instruction->kind == CTOOL_C_IR_INSTRUCTION_INTEGER ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_LOAD ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_BINARY ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_VARIADIC_ARGUMENT ||
              (instruction->kind == CTOOL_C_IR_INSTRUCTION_UNARY &&
               (instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE ||
                instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_BITWISE_NOT)) ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_DIRECT ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT ||
              (instruction->kind == CTOOL_C_IR_INSTRUCTION_CONVERT &&
               cemit_ir_type_is_wide_integer(context, instruction->input_type) == CTOOL_FALSE)) &&
             cemit_ir_type_is_wide_integer(context, instruction->type) == CTOOL_TRUE) ||
            ((instruction->kind == CTOOL_C_IR_INSTRUCTION_FLOATING ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_LOAD ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_VARIADIC_ARGUMENT ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_BINARY ||
              (instruction->kind == CTOOL_C_IR_INSTRUCTION_UNARY &&
               instruction->operation == CTOOL_C_EXPRESSION_OPERATOR_UNARY_NEGATE) ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_DIRECT ||
              instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT ||
              (instruction->kind == CTOOL_C_IR_INSTRUCTION_CONVERT &&
               cemit_ir_floating_conversion_is_valid(context, instruction->input_type,
                                                     instruction->type,
                                                     instruction->conversion) == CTOOL_TRUE)) &&
             cemit_ir_type_is_floating_value(context, instruction->type) == CTOOL_TRUE &&
             context->unit->layout.types[instruction->type].size > 4u)) {
            context->value_temporary_offsets[absolute] = 0u;
        }
    }
    for (index = 0u; index < context->unit->expression_count; index++) {
        const ctool_c_expression_t *expression = &context->unit->expressions[index];
        ctool_bool object_used =
            context->compound_literal_offsets[index] != CTOOL_C_AST_NONE ? CTOOL_TRUE : CTOOL_FALSE;
        ctool_bool staging_used =
            context->compound_literal_staging_offsets[index] != CTOOL_C_AST_NONE ? CTOOL_TRUE
                                                                                 : CTOOL_FALSE;
        if (staging_used == CTOOL_TRUE &&
            (object_used == CTOOL_FALSE ||
             expression->kind != CTOOL_C_EXPRESSION_COMPOUND_LITERAL ||
             expression->reference >= context->unit->initializer_count ||
             context->unit->initializers[expression->reference].kind != CTOOL_C_INITIALIZER_LIST)) {
            return CTOOL_ERR_INTERNAL;
        }
        if (object_used == CTOOL_TRUE && expression->kind == CTOOL_C_EXPRESSION_COMPOUND_LITERAL &&
            expression->reference < context->unit->initializer_count &&
            context->unit->initializers[expression->reference].kind == CTOOL_C_INITIALIZER_LIST &&
            staging_used == CTOOL_FALSE) {
            return CTOOL_ERR_INTERNAL;
        }
    }
    for (index = 0u; index < context->unit->block_binding_count; index++) {
        if (context->block_binding_offsets[index] == 0u) {
            const ctool_c_block_binding_t *binding = &context->unit->block_bindings[index];
            const ctool_c_type_layout_t *layout = &context->unit->layout.types[binding->type];
            ctool_u32 alignment_mask = layout->alignment - 1u;
            ctool_u32 offset;
            if (layout->size > 0x7fffffffu || frame_size > 0x7fffffffu - layout->size) {
                return CTOOL_ERR_OVERFLOW;
            }
            offset = frame_size + layout->size;
            if (offset > 0x7fffffffu - alignment_mask) {
                return CTOOL_ERR_OVERFLOW;
            }
            offset = (offset + alignment_mask) & ~alignment_mask;
            if (offset == 0u || offset > 0x7fffffffu) {
                return CTOOL_ERR_OVERFLOW;
            }
            frame_size = offset;
            context->block_binding_offsets[index] = offset;
        }
    }
    for (index = 0u; index < context->unit->expression_count; index++) {
        if (context->compound_literal_offsets[index] == 0u) {
            const ctool_c_expression_t *expression = &context->unit->expressions[index];
            const ctool_c_type_layout_t *layout =
                expression->type < context->unit->layout.type_count
                    ? &context->unit->layout.types[expression->type]
                    : (const ctool_c_type_layout_t *)0;
            ctool_u32 alignment_mask;
            ctool_u32 offset;
            if (expression->kind != CTOOL_C_EXPRESSION_COMPOUND_LITERAL ||
                layout == (const ctool_c_type_layout_t *)0 ||
                cemit_ir_type_is_automatic_object(context, expression->type) == CTOOL_FALSE) {
                return CTOOL_ERR_INTERNAL;
            }
            if (layout->size > 0x7fffffffu || frame_size > 0x7fffffffu - layout->size) {
                return CTOOL_ERR_OVERFLOW;
            }
            alignment_mask = layout->alignment - 1u;
            offset = frame_size + layout->size;
            if (offset > 0x7fffffffu - alignment_mask) {
                return CTOOL_ERR_OVERFLOW;
            }
            offset = (offset + alignment_mask) & ~alignment_mask;
            if (offset == 0u || offset > 0x7fffffffu) {
                return CTOOL_ERR_OVERFLOW;
            }
            frame_size = offset;
            context->compound_literal_offsets[index] = offset;
        }
    }
    for (index = 0u; index < context->unit->expression_count; index++) {
        if (context->compound_literal_staging_offsets[index] == 0u) {
            const ctool_c_expression_t *expression = &context->unit->expressions[index];
            const ctool_c_type_layout_t *layout =
                expression->type < context->unit->layout.type_count
                    ? &context->unit->layout.types[expression->type]
                    : (const ctool_c_type_layout_t *)0;
            ctool_u32 alignment_mask;
            ctool_u32 offset;
            if (expression->kind != CTOOL_C_EXPRESSION_COMPOUND_LITERAL ||
                layout == (const ctool_c_type_layout_t *)0 ||
                expression->reference >= context->unit->initializer_count ||
                context->unit->initializers[expression->reference].kind !=
                    CTOOL_C_INITIALIZER_LIST ||
                cemit_ir_type_is_initializable_aggregate_object(context, expression->type) ==
                    CTOOL_FALSE) {
                return CTOOL_ERR_INTERNAL;
            }
            if (layout->size > 0x7fffffffu || frame_size > 0x7fffffffu - layout->size) {
                return CTOOL_ERR_OVERFLOW;
            }
            alignment_mask = layout->alignment - 1u;
            offset = frame_size + layout->size;
            if (offset > 0x7fffffffu - alignment_mask) {
                return CTOOL_ERR_OVERFLOW;
            }
            offset = (offset + alignment_mask) & ~alignment_mask;
            if (offset == 0u || offset > 0x7fffffffu) {
                return CTOOL_ERR_OVERFLOW;
            }
            frame_size = offset;
            context->compound_literal_staging_offsets[index] = offset;
        }
    }
    for (index = 0u; index < function->instruction_count; index++) {
        ctool_u32 absolute = function->first_instruction + index;
        if (context->value_temporary_offsets[absolute] == 0u) {
            const ctool_c_ir_instruction_t *instruction = &context->ir.instructions[absolute];
            if (instruction->kind == CTOOL_C_IR_INSTRUCTION_ASSEMBLY) {
                const ctool_c_assembly_t *assembly;
                ctool_u32 size;
                ctool_u32 offset;
                if (instruction->reference >= context->unit->assembly_count ||
                    context->unit->assemblies == (const ctool_c_assembly_t *)0) {
                    return CTOOL_ERR_INTERNAL;
                }
                assembly = &context->unit->assemblies[instruction->reference];
                if (assembly->output_count > 4u || assembly->output_count > 0x3fffffffu) {
                    return CTOOL_ERR_INTERNAL;
                }
                if (cemit_privileged_assembly_template_kind(assembly->template_text) !=
                    CEMIT_PRIVILEGED_ASSEMBLY_NONE) {
                    continue;
                }
                if (cemit_assembly_uses_fxsave_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_state_memory_input_template_kind(assembly->template_text) !=
                    CEMIT_STATE_MEMORY_INPUT_NONE) {
                    continue;
                }
                if (cemit_assembly_uses_flags_restore_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_kernel_simd_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_movss_memory_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_sqrtsd_register_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_x87_atan2_memory_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_x87_exp_memory_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_x87_sine_memory_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_x87_round_down_memory_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_x87_pow_memory_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_x87_powf_memory_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_descriptor_table_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_state_memory_path(assembly) == CTOOL_TRUE) {
                    continue;
                }
                if (cemit_assembly_uses_port_io_path(context, assembly) == CTOOL_TRUE) {
                    cemit_port_io_kind_t kind =
                        cemit_port_io_template_kind(assembly->template_text);
                    if (kind != CEMIT_PORT_IO_INSW && kind != CEMIT_PORT_IO_OUTSW) {
                        continue;
                    }
                    size = 12u;
                    if (frame_size > 0x7fffffffu - size) {
                        return CTOOL_ERR_OVERFLOW;
                    }
                    offset = frame_size + size;
                    if (offset == 0u || offset > 0x7fffffffu) {
                        return CTOOL_ERR_OVERFLOW;
                    }
                    frame_size = offset;
                    context->value_temporary_offsets[absolute] = offset;
                    continue;
                }
                if (assembly->output_count == 0u) {
                    if (assembly->input_count != 0u) {
                        return CTOOL_ERR_INTERNAL;
                    }
                    continue;
                }
                size = (assembly->output_count + 1u) * 4u;
                if (frame_size > 0x7fffffffu - size) {
                    return CTOOL_ERR_OVERFLOW;
                }
                offset = frame_size + size;
                if (offset == 0u || offset > 0x7fffffffu) {
                    return CTOOL_ERR_OVERFLOW;
                }
                frame_size = offset;
                context->value_temporary_offsets[absolute] = offset;
                continue;
            }
            const ctool_c_type_layout_t *layout =
                instruction->type < context->unit->layout.type_count
                    ? &context->unit->layout.types[instruction->type]
                    : (const ctool_c_type_layout_t *)0;
            ctool_u32 alignment_mask;
            ctool_u32 offset;
            if (layout == (const ctool_c_type_layout_t *)0 ||
                (cemit_ir_type_is_record_value(context, instruction->type) == CTOOL_FALSE &&
                 cemit_ir_type_is_wide_integer(context, instruction->type) == CTOOL_FALSE &&
                 (cemit_ir_type_is_floating_value(context, instruction->type) == CTOOL_FALSE ||
                  context->unit->layout.types[instruction->type].size <= 4u))) {
                return CTOOL_ERR_INTERNAL;
            }
            if (layout->size > 0x7fffffffu || frame_size > 0x7fffffffu - layout->size) {
                return CTOOL_ERR_OVERFLOW;
            }
            alignment_mask = layout->alignment - 1u;
            offset = frame_size + layout->size;
            if (offset > 0x7fffffffu - alignment_mask) {
                return CTOOL_ERR_OVERFLOW;
            }
            offset = (offset + alignment_mask) & ~alignment_mask;
            if (offset == 0u || offset > 0x7fffffffu) {
                return CTOOL_ERR_OVERFLOW;
            }
            frame_size = offset;
            context->value_temporary_offsets[absolute] = offset;
        }
    }
    if (frame_size > 0x7ffffffcu) {
        return CTOOL_ERR_OVERFLOW;
    }
    frame_size = (frame_size + 3u) & ~3u;
    *frame_size_out = frame_size;
    return CTOOL_OK;
}

static ctool_status_t cemit_prepare_returns_twice_spills(cemit_context_t *context,
                                                         const ctool_c_ir_function_t *function,
                                                         const ctool_u32 *stack_depths,
                                                         ctool_u32 *frame_size) {
    ctool_u32 *visited = (ctool_u32 *)0;
    ctool_u32 *worklist = (ctool_u32 *)0;
    ctool_u32 worklist_count = 0u;
    ctool_u32 worklist_cursor = 0u;
    ctool_bool has_live_prefix_call = CTOOL_FALSE;
    ctool_u32 index;
    if (function == (const ctool_c_ir_function_t *)0 || frame_size == (ctool_u32 *)0 ||
        (function->instruction_count != 0u &&
         (stack_depths == (const ctool_u32 *)0 ||
          context->returns_twice_spill_offsets == (ctool_u32 *)0))) {
        return CTOOL_ERR_INTERNAL;
    }
    for (index = 0u; index < function->instruction_count; index++) {
        ctool_u32 absolute = function->first_instruction + index;
        const ctool_c_ir_instruction_t *instruction = &context->ir.instructions[absolute];
        const ctool_c_binding_t *binding;
        context->returns_twice_spill_offsets[absolute] = CTOOL_C_AST_NONE;
        if (instruction->kind != CTOOL_C_IR_INSTRUCTION_CALL_DIRECT) {
            continue;
        }
        if (instruction->reference >= context->unit->binding_count) {
            return CTOOL_ERR_INTERNAL;
        }
        binding = &context->unit->bindings[instruction->reference];
        if ((binding->attributes & CTOOL_C_DECL_ATTR_RETURNS_TWICE) == 0u) {
            continue;
        }
        if (stack_depths[index] == CTOOL_C_AST_NONE ||
            stack_depths[index] < instruction->argument_count) {
            return CTOOL_ERR_INTERNAL;
        }
        if (stack_depths[index] > instruction->argument_count) {
            has_live_prefix_call = CTOOL_TRUE;
        }
    }
    if (has_live_prefix_call == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    {
        ctool_status_t allocation_status = cemit_alloc_array(
            context, function->instruction_count, (ctool_u32)sizeof(ctool_u32), (void **)&visited);
        if (allocation_status == CTOOL_OK) {
            allocation_status = cemit_alloc_array(context, function->instruction_count,
                                                  (ctool_u32)sizeof(ctool_u32), (void **)&worklist);
        }
        if (allocation_status != CTOOL_OK) {
            return allocation_status;
        }
    }
    for (index = 0u; index < function->instruction_count; index++) {
        visited[index] = 0u;
    }
    for (index = 0u; index < function->instruction_count; index++) {
        const ctool_c_ir_instruction_t *instruction =
            &context->ir.instructions[function->first_instruction + index];
        const ctool_c_binding_t *binding;
        ctool_u32 continuation;
        if (instruction->kind != CTOOL_C_IR_INSTRUCTION_CALL_DIRECT) {
            continue;
        }
        binding = &context->unit->bindings[instruction->reference];
        if ((binding->attributes & CTOOL_C_DECL_ATTR_RETURNS_TWICE) == 0u) {
            continue;
        }
        if (index + 1u >= function->instruction_count) {
            return CTOOL_ERR_INTERNAL;
        }
        continuation = index + 1u;
        if (visited[continuation] == 0u) {
            if (worklist_count >= function->instruction_count) {
                return CTOOL_ERR_INTERNAL;
            }
            visited[continuation] = 1u;
            worklist[worklist_count++] = continuation;
        }
    }
    while (worklist_cursor < worklist_count) {
        ctool_u32 relative = worklist[worklist_cursor++];
        const ctool_c_ir_instruction_t *candidate =
            &context->ir.instructions[function->first_instruction + relative];
        ctool_u32 successor_count = 0u;
        ctool_u32 successors[2];
        ctool_u32 successor_index;
        ctool_bool falls_through = CTOOL_TRUE;
        if (candidate->kind == CTOOL_C_IR_INSTRUCTION_CALL_DIRECT) {
            const ctool_c_binding_t *binding = &context->unit->bindings[candidate->reference];
            if ((binding->attributes & CTOOL_C_DECL_ATTR_RETURNS_TWICE) != 0u &&
                stack_depths[relative] > candidate->argument_count) {
                return cemit_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                    &candidate->location,
                    "returns_twice calls with live expression operands must not be "
                    "reachable again after a returns_twice checkpoint");
            }
        }
        if (candidate->kind == CTOOL_C_IR_INSTRUCTION_RETURN_VALUE ||
            candidate->kind == CTOOL_C_IR_INSTRUCTION_RETURN_VOID) {
            continue;
        }
        if (candidate->kind == CTOOL_C_IR_INSTRUCTION_JUMP ||
            candidate->kind == CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO) {
            successors[successor_count++] = candidate->reference;
            if (candidate->kind == CTOOL_C_IR_INSTRUCTION_JUMP) {
                falls_through = CTOOL_FALSE;
            }
        }
        if (falls_through == CTOOL_TRUE) {
            if (relative + 1u >= function->instruction_count) {
                return CTOOL_ERR_INTERNAL;
            }
            successors[successor_count++] = relative + 1u;
        }
        for (successor_index = 0u; successor_index < successor_count; successor_index++) {
            ctool_u32 successor = successors[successor_index];
            if (successor >= function->instruction_count) {
                return CTOOL_ERR_INTERNAL;
            }
            if (visited[successor] == 0u) {
                if (worklist_count >= function->instruction_count) {
                    return CTOOL_ERR_INTERNAL;
                }
                visited[successor] = 1u;
                worklist[worklist_count++] = successor;
            }
        }
    }
    for (index = 0u; index < function->instruction_count; index++) {
        ctool_u32 absolute = function->first_instruction + index;
        const ctool_c_ir_instruction_t *instruction = &context->ir.instructions[absolute];
        const ctool_c_binding_t *binding;
        ctool_u32 live_count;
        ctool_u32 spill_bytes;
        if (instruction->kind != CTOOL_C_IR_INSTRUCTION_CALL_DIRECT) {
            continue;
        }
        binding = &context->unit->bindings[instruction->reference];
        if ((binding->attributes & CTOOL_C_DECL_ATTR_RETURNS_TWICE) == 0u) {
            continue;
        }
        live_count = stack_depths[index] - instruction->argument_count;
        if (live_count == 0u) {
            continue;
        }
        if (cemit_multiply_overflows(live_count, 4u) == CTOOL_TRUE) {
            return CTOOL_ERR_OVERFLOW;
        }
        spill_bytes = live_count * 4u;
        if (*frame_size > 0x7fffffffu - spill_bytes) {
            return CTOOL_ERR_OVERFLOW;
        }
        *frame_size += spill_bytes;
        context->returns_twice_spill_offsets[absolute] = *frame_size;
    }
    return CTOOL_OK;
}

static ctool_status_t
cemit_validate_general_regs_only_codegen(cemit_context_t *context,
                                         const ctool_c_ir_function_t *function,
                                         const ctool_c_pp_location_t *location) {
    ctool_u32 instruction_index;
    if ((function->function_codegen_attributes & CTOOL_C_DECL_ATTR_TARGET_GENERAL_REGS_ONLY) ==
        0u) {
        return CTOOL_OK;
    }
    for (instruction_index = function->first_instruction;
         instruction_index < function->first_instruction + function->instruction_count;
         instruction_index++) {
        const ctool_c_ir_instruction_t *instruction = &context->ir.instructions[instruction_index];
        ctool_u32 argument;
        if (instruction->kind == CTOOL_C_IR_INSTRUCTION_FLOATING ||
            cemit_ir_type_is_floating_value(context, instruction->type) == CTOOL_TRUE ||
            cemit_ir_type_is_floating_value(context, instruction->input_type) == CTOOL_TRUE) {
            return cemit_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, location,
                "general-regs-only function cannot use compiler-generated floating "
                "code");
        }
        if (instruction->kind != CTOOL_C_IR_INSTRUCTION_CALL_DIRECT &&
            instruction->kind != CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT) {
            continue;
        }
        if (instruction->first_argument_type > context->ir.argument_type_count ||
            instruction->argument_count >
                context->ir.argument_type_count - instruction->first_argument_type) {
            return cemit_invalid_unit(context, location);
        }
        for (argument = 0u; argument < instruction->argument_count; argument++) {
            if (cemit_ir_type_is_floating_value(
                    context,
                    context->ir.argument_types[instruction->first_argument_type + argument]) ==
                CTOOL_TRUE) {
                return cemit_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, location,
                    "general-regs-only function cannot use compiler-generated "
                    "floating code");
            }
        }
    }
    return CTOOL_OK;
}

static ctool_bool cemit_assembly_is_naked_control(const ctool_c_assembly_t *assembly) {
    return cemit_naked_ipi_wrapper_template(assembly->template_text, (ctool_string_t *)0) ==
                       CTOOL_TRUE ||
                   cemit_naked_panic_template(assembly->template_text) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cemit_validate_naked_codegen(cemit_context_t *context,
                                                   const ctool_c_ir_function_t *function,
                                                   const ctool_c_type_node_t *function_type,
                                                   const ctool_c_pp_location_t *location) {
    const ctool_c_ir_instruction_t *assembly_instruction;
    const ctool_c_ir_instruction_t *return_instruction;
    ctool_u32 instruction_index;
    ctool_bool naked = (function->function_codegen_attributes & CTOOL_C_DECL_ATTR_NAKED) != 0u
                           ? CTOOL_TRUE
                           : CTOOL_FALSE;
    if (naked == CTOOL_FALSE) {
        for (instruction_index = function->first_instruction;
             instruction_index < function->first_instruction + function->instruction_count;
             instruction_index++) {
            const ctool_c_ir_instruction_t *instruction =
                &context->ir.instructions[instruction_index];
            if (instruction->kind == CTOOL_C_IR_INSTRUCTION_ASSEMBLY &&
                instruction->reference < context->unit->assembly_count &&
                cemit_assembly_is_naked_control(
                    &context->unit->assemblies[instruction->reference]) == CTOOL_TRUE) {
                return cemit_invalid_unit(context, &instruction->location);
            }
        }
        return CTOOL_OK;
    }
    if (function_type->has_prototype == CTOOL_FALSE || function_type->parameter_count != 0u ||
        function_type->variadic == CTOOL_TRUE ||
        cemit_ir_type_is_void(context, function_type->referenced_type) == CTOOL_FALSE ||
        function->instruction_count != 2u || function->maximum_stack_depth != 0u) {
        return cemit_invalid_unit(context, location);
    }
    assembly_instruction = &context->ir.instructions[function->first_instruction];
    return_instruction = &context->ir.instructions[function->first_instruction + 1u];
    if (assembly_instruction->kind != CTOOL_C_IR_INSTRUCTION_ASSEMBLY ||
        assembly_instruction->reference >= context->unit->assembly_count ||
        cemit_assembly_is_naked_control(
            &context->unit->assemblies[assembly_instruction->reference]) == CTOOL_FALSE ||
        cemit_naked_control_assembly_metadata_is_valid(
            context, &context->unit->assemblies[assembly_instruction->reference]) == CTOOL_FALSE ||
        return_instruction->kind != CTOOL_C_IR_INSTRUCTION_RETURN_VOID ||
        return_instruction->type != CTOOL_C_TYPE_NONE ||
        return_instruction->input_type != CTOOL_C_TYPE_NONE ||
        return_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        return_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
        return_instruction->argument_count != 0u ||
        return_instruction->first_argument_type != CTOOL_C_AST_NONE ||
        return_instruction->reference != CTOOL_C_AST_NONE ||
        return_instruction->integer_bits != 0u) {
        return cemit_invalid_unit(context, location);
    }
    return CTOOL_OK;
}

static ctool_bool cemit_kernel_entry_stack_reset_is_valid(const cemit_context_t *context,
                                                          const ctool_c_ir_function_t *function,
                                                          const ctool_c_binding_t *binding,
                                                          const ctool_c_type_node_t *function_type,
                                                          ctool_u32 frame_size,
                                                          const ctool_u32 *stack_depths) {
    const ctool_c_ir_instruction_t *instruction;
    if (context == (const cemit_context_t *)0 || function == (const ctool_c_ir_function_t *)0 ||
        binding == (const ctool_c_binding_t *)0 ||
        function_type == (const ctool_c_type_node_t *)0 || stack_depths == (const ctool_u32 *)0 ||
        function->instruction_count == 0u ||
        function->first_instruction >= context->ir.instruction_count) {
        return CTOOL_FALSE;
    }
    instruction = &context->ir.instructions[function->first_instruction];
    return binding->kind == CTOOL_C_BINDING_FUNCTION &&
                   binding->linkage == CTOOL_C_LINKAGE_EXTERNAL &&
                   binding->file_scope_visible == CTOOL_TRUE &&
                   cemit_strings_equal(binding->name, ctool_string("_start")) == CTOOL_TRUE &&
                   (binding->attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u &&
                   cemit_strings_equal(binding->section_name, ctool_string(".text.start")) ==
                       CTOOL_TRUE &&
                   function->function_codegen_attributes == 0u &&
                   function_type->kind == CTOOL_C_TYPE_FUNCTION &&
                   function_type->has_prototype == CTOOL_TRUE &&
                   function_type->parameter_count == 0u && function_type->variadic == CTOOL_FALSE &&
                   cemit_ir_type_is_void(context, function_type->referenced_type) == CTOOL_TRUE &&
                   frame_size == 0u && stack_depths[0] == 0u &&
                   instruction->kind == CTOOL_C_IR_INSTRUCTION_ASSEMBLY &&
                   instruction->reference < context->unit->assembly_count &&
                   cemit_kernel_bss_clear_template(
                       context->unit->assemblies[instruction->reference].template_text) ==
                       CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t
cemit_emit_kernel_entry_terminal(cemit_context_t *context,
                                 const ctool_c_ir_instruction_t *instruction) {
    ctool_u32 loop_target;
    ctool_u32 jump_patch = 0u;
    ctool_u32 jump_after = 0u;
    ctool_status_t status;
    if (instruction == (const ctool_c_ir_instruction_t *)0 ||
        instruction->kind != CTOOL_C_IR_INSTRUCTION_RETURN_VOID ||
        instruction->type != CTOOL_C_TYPE_NONE || instruction->input_type != CTOOL_C_TYPE_NONE ||
        instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        instruction->conversion != CTOOL_C_CONVERSION_NONE || instruction->argument_count != 0u ||
        instruction->first_argument_type != CTOOL_C_AST_NONE ||
        instruction->reference != CTOOL_C_AST_NONE || instruction->integer_bits != 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_no_operand(context, CTOOL_X86_MN_CLI);
    loop_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_HLT);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JMP, &jump_patch, &jump_after);
    }
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, jump_patch, jump_after, loop_target);
    }
    return status;
}

/* Match a complete pure unsigned rotate leaf, independently of its name.
 * Every semantic field is checked before replacing the original stack code. */
static ctool_bool cemit_unsigned_rotate_leaf(const cemit_context_t *context,
                                             const ctool_c_ir_function_t *function,
                                             const ctool_c_type_node_t *function_type,
                                             ctool_u32 frame_size, ctool_u32 *value_parameter,
                                             ctool_u32 *count_parameter,
                                             ctool_x86_mnemonic_t *mnemonic) {
    static const ctool_c_ir_instruction_kind_t kinds[14] = {
        CTOOL_C_IR_INSTRUCTION_PARAMETER_ADDRESS,
        CTOOL_C_IR_INSTRUCTION_LOAD,
        CTOOL_C_IR_INSTRUCTION_PARAMETER_ADDRESS,
        CTOOL_C_IR_INSTRUCTION_LOAD,
        CTOOL_C_IR_INSTRUCTION_BINARY,
        CTOOL_C_IR_INSTRUCTION_PARAMETER_ADDRESS,
        CTOOL_C_IR_INSTRUCTION_LOAD,
        CTOOL_C_IR_INSTRUCTION_INTEGER,
        CTOOL_C_IR_INSTRUCTION_PARAMETER_ADDRESS,
        CTOOL_C_IR_INSTRUCTION_LOAD,
        CTOOL_C_IR_INSTRUCTION_BINARY,
        CTOOL_C_IR_INSTRUCTION_BINARY,
        CTOOL_C_IR_INSTRUCTION_BINARY,
        CTOOL_C_IR_INSTRUCTION_RETURN_VALUE};
    const ctool_c_ir_instruction_t *instructions;
    const ctool_c_type_node_t *node;
    ctool_u32 qualifiers;
    ctool_u32 type;
    ctool_u32 value;
    ctool_u32 count;
    ctool_u32 index;
    ctool_c_expression_operator_t first_shift;
    ctool_c_expression_operator_t second_shift;
    if (function->instruction_count != 14u || frame_size != 0u ||
        function->maximum_stack_depth != 4u || function->function_codegen_attributes != 0u ||
        function_type->has_prototype != CTOOL_TRUE || function_type->variadic != CTOOL_FALSE ||
        function_type->parameter_count != 2u ||
        function_type->first_parameter > context->unit->parameter_count ||
        2u > context->unit->parameter_count - function_type->first_parameter ||
        function_type->first_parameter > context->unit->graph.parameter_type_count ||
        2u > context->unit->graph.parameter_type_count - function_type->first_parameter)
        return CTOOL_FALSE;
    type = function_type->referenced_type;
    if (cemit_underlying_type(context, type, &qualifiers, &node) == CTOOL_FALSE ||
        qualifiers != 0u ||
        (node->kind != CTOOL_C_TYPE_UNSIGNED_INT && node->kind != CTOOL_C_TYPE_UNSIGNED_LONG) ||
        context->unit->layout.types[type].size != 4u ||
        context->unit->layout.types[type].is_signed != CTOOL_FALSE)
        return CTOOL_FALSE;
    for (index = 0u; index < 2u; index++) {
        ctool_u32 parameter = function_type->first_parameter + index;
        if (context->unit->parameters[parameter].type != type ||
            context->unit->graph.parameter_types[parameter] != type)
            return CTOOL_FALSE;
    }
    instructions = &context->ir.instructions[function->first_instruction];
    value = instructions[0].reference;
    count = instructions[2].reference;
    if (value == count || value < function_type->first_parameter ||
        value - function_type->first_parameter >= 2u || count < function_type->first_parameter ||
        count - function_type->first_parameter >= 2u)
        return CTOOL_FALSE;
    first_shift = instructions[4].operation;
    second_shift = instructions[11].operation;
    if (first_shift == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT &&
        second_shift == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT)
        *mnemonic = CTOOL_X86_MN_ROR;
    else if (first_shift == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_LEFT &&
             second_shift == CTOOL_C_EXPRESSION_OPERATOR_SHIFT_RIGHT)
        *mnemonic = CTOOL_X86_MN_ROL;
    else
        return CTOOL_FALSE;
    for (index = 0u; index < 14u; index++) {
        const ctool_c_ir_instruction_t *instruction = &instructions[index];
        ctool_bool address =
            kinds[index] == CTOOL_C_IR_INSTRUCTION_PARAMETER_ADDRESS ? CTOOL_TRUE : CTOOL_FALSE;
        ctool_bool load = kinds[index] == CTOOL_C_IR_INSTRUCTION_LOAD ? CTOOL_TRUE : CTOOL_FALSE;
        ctool_u32 reference = index == 0u || index == 5u   ? value
                              : index == 2u || index == 8u ? count
                                                           : CTOOL_C_AST_NONE;
        ctool_c_expression_operator_t operation =
            index == 4u    ? first_shift
            : index == 11u ? second_shift
            : index == 10u ? CTOOL_C_EXPRESSION_OPERATOR_SUBTRACT
            : index == 12u ? CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR
                           : CTOOL_C_EXPRESSION_OPERATOR_NONE;
        if (instruction->kind != kinds[index] || instruction->type != type ||
            instruction->input_type !=
                (address == CTOOL_TRUE || index == 7u ? CTOOL_C_TYPE_NONE : type) ||
            instruction->operation != operation ||
            instruction->conversion != (load == CTOOL_TRUE ? CTOOL_C_CONVERSION_LVALUE_TO_VALUE
                                                           : CTOOL_C_CONVERSION_NONE) ||
            instruction->reference != reference || instruction->argument_count != 0u ||
            instruction->first_argument_type != CTOOL_C_AST_NONE ||
            instruction->integer_bits != (index == 7u ? 32u : 0u) ||
            instruction->floating_high_bits != 0u)
            return CTOOL_FALSE;
    }
    *value_parameter = value - function_type->first_parameter;
    *count_parameter = count - function_type->first_parameter;
    return CTOOL_TRUE;
}

static ctool_status_t cemit_emit_unsigned_rotate_leaf(cemit_context_t *context,
                                                      const ctool_c_type_node_t *function_type,
                                                      ctool_u32 value_parameter,
                                                      ctool_u32 count_parameter,
                                                      ctool_x86_mnemonic_t mnemonic) {
    ctool_u32 value_offset;
    ctool_u32 count_offset;
    ctool_x86_instruction_t instruction = cemit_x86_instruction(mnemonic, 32u);
    ctool_status_t status =
        cemit_ir_parameter_offset(context, function_type, value_parameter, &value_offset);
    if (status == CTOOL_OK)
        status = cemit_ir_parameter_offset(context, function_type, count_parameter, &count_offset);
    if (status == CTOOL_OK)
        status = cemit_x86_load_frame(context, 0u, value_offset);
    if (status == CTOOL_OK)
        status = cemit_x86_load_frame(context, 1u, count_offset);
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 0u);
    instruction.operands[1] = cemit_x86_register_operand(CTOOL_X86_REG_GPR8, 1u);
    if (status == CTOOL_OK)
        status = cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
    if (status == CTOOL_OK)
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_LEAVE);
    if (status == CTOOL_OK)
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_RET);
    return status;
}

/* Argument expressions and the ordinary call transport have already been
 * validated. A local pure rotate needs no cdecl call or argument reshuffle. */
ctool_status_t cemit_emit_unsigned_rotate_call(cemit_context_t *context,
                                                      const ctool_c_binding_t *binding,
                                                      const ctool_c_type_node_t *function_type,
                                                      const ctool_c_ir_instruction_t *instruction,
                                                      ctool_u32 stack_depth, ctool_bool *folded) {
    ctool_u32 index;
    ctool_u32 value_parameter = 0u;
    ctool_u32 count_parameter = 0u;
    ctool_x86_mnemonic_t mnemonic = CTOOL_X86_MN_ROR;
    ctool_x86_instruction_t rotate;
    ctool_status_t status;
    *folded = CTOOL_FALSE;
    if (binding->linkage != CTOOL_C_LINKAGE_INTERNAL || binding->attributes != 0u ||
        instruction->argument_count != 2u || stack_depth < 2u ||
        instruction->floating_high_bits != 0u ||
        instruction->first_argument_type > context->ir.argument_type_count ||
        2u > context->ir.argument_type_count - instruction->first_argument_type ||
        context->ir.argument_types == (const ctool_u32 *)0 ||
        context->ir.argument_types[instruction->first_argument_type] !=
            function_type->referenced_type ||
        context->ir.argument_types[instruction->first_argument_type + 1u] !=
            function_type->referenced_type)
        return CTOOL_OK;
    for (index = 0u; index < context->ir.function_count; index++) {
        const ctool_c_ir_function_t *function = &context->ir.functions[index];
        if (function->binding != instruction->reference)
            continue;
        if (index >= context->unit->function_definition_count ||
            context->unit->function_definitions[index].binding != instruction->reference ||
            context->unit->function_definitions[index].block_binding_count != 0u ||
            context->unit->function_definitions[index].label_count != 0u ||
            function->first_instruction > context->ir.instruction_count ||
            function->instruction_count >
                context->ir.instruction_count - function->first_instruction ||
            cemit_ir_function_types_match(context, function->declared_type,
                                          instruction->input_type) == CTOOL_FALSE ||
            cemit_unsigned_rotate_leaf(
                context, function, cemit_unwrapped_type(context, function->declared_type), 0u,
                &value_parameter, &count_parameter, &mnemonic) == CTOOL_FALSE)
            return CTOOL_OK;
        /* The abstract stack keeps argument zero below argument one. Reversed
         * rotate declarations therefore select the opposite first POP register. */
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32,
                                        (ctool_u8)(value_parameter == 1u ? 0u : 1u), 32u);
        if (status == CTOOL_OK)
            status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32,
                                            (ctool_u8)(value_parameter == 0u ? 0u : 1u), 32u);
        rotate = cemit_x86_instruction(mnemonic, 32u);
        rotate.operand_count = 2u;
        rotate.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 0u);
        rotate.operands[1] = cemit_x86_register_operand(CTOOL_X86_REG_GPR8, 1u);
        if (status == CTOOL_OK)
            status = cemit_x86_encode(context, &rotate, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
        if (status == CTOOL_OK)
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK)
            *folded = CTOOL_TRUE;
        return status;
    }
    return CTOOL_OK;
}

/* The preceding scalar LOAD ends with a recorded, encoded PUSH EAX.
 * The current integer handler has already validated and emitted its POP.
 * Keep both byte positions so its remaining patches and relocations stay put. */
static ctool_status_t cemit_fold_stack_transfer(cemit_context_t *context, ctool_u32 push_offset,
                                                ctool_u32 consumer_offset, ctool_bool *folded) {
    ctool_bytes_t text = ctool_buffer_view(context->active_text);
    ctool_x86_instruction_t move;
    ctool_x86_encoding_t encoding;
    ctool_u8 destination;
    ctool_status_t status;
    *folded = CTOOL_FALSE;
    if (push_offset >= text.size || consumer_offset >= text.size ||
        consumer_offset - push_offset != 1u || text.data[push_offset] != 0x50u)
        return CTOOL_OK;
    if (text.data[consumer_offset] != 0x58u && text.data[consumer_offset] != 0x59u)
        return CTOOL_OK;
    destination = (ctool_u8)(text.data[consumer_offset] - 0x58u);
    move = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    move.operand_count = 2u;
    move.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, destination);
    move.operands[1] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 0u);
    status =
        ctool_x86_encode(context->job, CTOOL_X86_MODE_32, &move, CTOOL_X86_FORM_AUTO, &encoding);
    if (status != CTOOL_OK)
        return status;
    if (encoding.size != 2u || encoding.field_count != 0u)
        return CTOOL_ERR_INTERNAL;
    status = ctool_buffer_patch_u8(context->active_text, push_offset, encoding.bytes[0]);
    if (status == CTOOL_OK)
        status = ctool_buffer_patch_u8(context->active_text, consumer_offset, encoding.bytes[1]);
    if (status == CTOOL_OK)
        *folded = CTOOL_TRUE;
    return status;
}

/* Both the literal and the proven local call have already been validated.
 * Remove their complete count-push/CL-rotate span only without a second entry. */
static ctool_status_t cemit_fold_immediate_rotate_call(cemit_context_t *context, ctool_u32 start,
                                                       ctool_bool *folded) {
    ctool_bytes_t text = ctool_buffer_view(context->active_text);
    const ctool_u8 *code;
    ctool_u32 count;
    ctool_x86_instruction_t rotate;
    ctool_status_t status;
    *folded = CTOOL_FALSE;
    if (start > text.size)
        return CTOOL_ERR_INTERNAL;
    if (text.size - start != 10u)
        return CTOOL_OK;
    code = text.data + start;
    if (code[0] != 0x68u || code[5] != 0x59u || code[6] != 0x58u || code[7] != 0xd3u ||
        (code[8] != 0xc8u && code[8] != 0xc0u) || code[9] != 0x50u)
        return CTOOL_OK;
    count = (ctool_u32)code[1] | ((ctool_u32)code[2] << 8u) | ((ctool_u32)code[3] << 16u) |
            ((ctool_u32)code[4] << 24u);
    if (count == 0u || count >= 32u)
        return CTOOL_OK;
    rotate = cemit_x86_instruction(code[8] == 0xc8u ? CTOOL_X86_MN_ROR : CTOOL_X86_MN_ROL, 32u);
    rotate.operand_count = 2u;
    rotate.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 0u);
    rotate.operands[1] = cemit_x86_value_operand(CTOOL_X86_OPERAND_IMMEDIATE, 8u, 8u, count);
    status = ctool_buffer_rewind(context->active_text, start);
    if (status == CTOOL_OK)
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK)
        status = cemit_x86_encode(context, &rotate, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
    if (status == CTOOL_OK)
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK)
        *folded = CTOOL_TRUE;
    return status;
}

/* The ordinary handlers validate and emit both IR instructions first.
 * Replace only their complete frame-address/load span, with no entry to the
 * second instruction. Preserve its single memory read and final stack value. */
static ctool_status_t cemit_fold_frame_load(cemit_context_t *context, ctool_u32 start,
                                            ctool_bool *folded) {
    ctool_bytes_t text = ctool_buffer_view(context->active_text);
    const ctool_u8 *code;
    ctool_u32 length;
    ctool_i32 displacement;
    ctool_u8 displacement_bits;
    ctool_x86_instruction_t instruction;
    ctool_status_t status;
    *folded = CTOOL_FALSE;
    if (start > text.size)
        return CTOOL_ERR_INTERNAL;
    length = text.size - start;
    code = text.data + start;
    if (length == 8u && code[0] == 0x8du && code[1] == 0x45u && code[3] == 0x50u &&
        code[4] == 0x58u && code[5] == 0x8bu && code[6] == 0x00u && code[7] == 0x50u) {
        displacement = code[2] < 128u ? (ctool_i32)code[2] : (ctool_i32)code[2] - 256;
        displacement_bits = 8u;
    } else if (length == 11u && code[0] == 0x8du && code[1] == 0x85u && code[6] == 0x50u &&
               code[7] == 0x58u && code[8] == 0x8bu && code[9] == 0x00u && code[10] == 0x50u) {
        ctool_u32 bits = (ctool_u32)code[2] | ((ctool_u32)code[3] << 8u) |
                         ((ctool_u32)code[4] << 16u) | ((ctool_u32)code[5] << 24u);
        displacement = (ctool_i32)bits;
        displacement_bits = 32u;
    } else
        return CTOOL_OK;
    instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 0u);
    instruction.operands[1] = cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_GPR32, 5u),
                                                       displacement, displacement_bits);
    status = ctool_buffer_rewind(context->active_text, start);
    if (status == CTOOL_OK)
        status = cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
    if (status == CTOOL_OK)
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK)
        *folded = CTOOL_TRUE;
    return status;
}

static ctool_status_t cemit_emit_member_sibling_jump(cemit_context_t *context, ctool_u32 symbol,
                                                     ctool_u32 member_offset) {
    ctool_x86_instruction_t instruction = cemit_x86_instruction(CTOOL_X86_MN_MOV, 32u);
    ctool_x86_operand_t memory =
        cemit_x86_memory_operand(cemit_x86_register(CTOOL_X86_REG_NONE, 0u), 0, 32u);
    ctool_x86_encoding_t encoding;
    ctool_u32 offset;
    ctool_status_t status;
    memory.as.memory.displacement.kind = CTOOL_X86_VALUE_REFERENCE;
    memory.as.memory.displacement.reference = symbol;
    instruction.operand_count = 2u;
    instruction.operands[0] = cemit_x86_register_operand(CTOOL_X86_REG_GPR32, 0u);
    instruction.operands[1] = memory;
    status = cemit_x86_encode(context, &instruction, &encoding, &offset);
    if (status != CTOOL_OK) {
        return status;
    }
    if (encoding.field_count != 1u || encoding.fields[0].kind != CTOOL_X86_FIELD_DISPLACEMENT ||
        encoding.fields[0].relocation != CTOOL_X86_RELOC_ABSOLUTE ||
        encoding.fields[0].operand_index != 1u || encoding.fields[0].byte_width != 4u ||
        encoding.fields[0].pc_bias != 0u || encoding.fields[0].reference != symbol ||
        encoding.fields[0].encoded_addend != 0 || encoding.size < 4u ||
        encoding.fields[0].byte_offset > encoding.size - 4u ||
        cemit_add_overflows(offset, encoding.fields[0].byte_offset) == CTOOL_TRUE) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_add_relocation(context, context->active_text_section,
                                  offset + encoding.fields[0].byte_offset, symbol,
                                  CTOOL_ELF32_R_386_32, 0);
    if (status != CTOOL_OK) {
        return status;
    }
    instruction = cemit_x86_instruction(CTOOL_X86_MN_JMP, 32u);
    instruction.operand_count = 1u;
    instruction.operands[0] = cemit_x86_memory_operand(
        cemit_x86_register(CTOOL_X86_REG_GPR32, 0u), (ctool_i32)member_offset, 0u);
    return cemit_x86_encode(context, &instruction, (ctool_x86_encoding_t *)0, (ctool_u32 *)0);
}

/* The ordinary emitter has validated the whole body. Replace only a call
 * through a file-scope table pointer followed immediately by its return.
 * The target sees the original cdecl argument slots and return address. */
static ctool_status_t cemit_fold_member_sibling_call(
    cemit_context_t *context, const ctool_c_ir_function_t *function,
    const ctool_c_type_node_t *function_type, ctool_u32 function_start, ctool_u32 relocation_start) {
    enum { TARGET_INSTRUCTIONS = 5, CALL_AND_RETURN = 2 };
    const ctool_c_ir_instruction_t *body = &context->ir.instructions[function->first_instruction];
    ctool_u32 count = function_type->parameter_count;
    ctool_u32 fixed_instructions = TARGET_INSTRUCTIONS + CALL_AND_RETURN;
    const ctool_c_ir_instruction_t *call;
    const ctool_c_type_node_t *pointer;
    const ctool_c_type_node_t *target;
    const ctool_elf32_relocation_spec_t *relocation;
    cemit_member_info_t member;
    ctool_u32 argument;
    ctool_u32 table_symbol;
    ctool_status_t status;
    if (function_type->has_prototype == CTOOL_FALSE || function_type->variadic == CTOOL_TRUE ||
        function->instruction_count < fixed_instructions ||
        (function->instruction_count - fixed_instructions) / 2u != count ||
        (function->instruction_count - fixed_instructions) % 2u != 0u ||
        context->relocation_count - relocation_start != 1u ||
        body[0].kind != CTOOL_C_IR_INSTRUCTION_FILE_ADDRESS ||
        body[1].kind != CTOOL_C_IR_INSTRUCTION_LOAD ||
        body[2].kind != CTOOL_C_IR_INSTRUCTION_DEREFERENCE ||
        body[3].kind != CTOOL_C_IR_INSTRUCTION_MEMBER_ADDRESS ||
        body[4].kind != CTOOL_C_IR_INSTRUCTION_LOAD ||
        body[0].type != body[1].input_type || body[1].type != body[2].input_type ||
        body[2].type != body[3].input_type || body[3].type != body[4].input_type) {
        return CTOOL_OK;
    }
    call = body + TARGET_INSTRUCTIONS + 2u * count;
    if (call->kind != CTOOL_C_IR_INSTRUCTION_CALL_INDIRECT || call->argument_count != count ||
        body[4].type != call->input_type) {
        return CTOOL_OK;
    }
    if (call[1].kind == CTOOL_C_IR_INSTRUCTION_RETURN_VOID) {
        if (cemit_ir_type_is_void(context, call->type) == CTOOL_FALSE)
            return CTOOL_OK;
    } else if (call[1].kind != CTOOL_C_IR_INSTRUCTION_RETURN_VALUE ||
               call[1].input_type != call->type ||
               cemit_ir_type_is_i32_scalar(context, call[1].type) == CTOOL_FALSE ||
               cemit_ir_type_is_i32_scalar(context, call->type) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    pointer = cemit_unwrapped_type(context, call->input_type);
    target = cemit_unwrapped_type(context, pointer->referenced_type);
    if (target->has_prototype == CTOOL_FALSE || target->variadic == CTOOL_TRUE ||
        cemit_ir_function_types_match(context, function->declared_type, pointer->referenced_type) ==
            CTOOL_FALSE) {
        return context->relation_status;
    }
    for (argument = 0u; argument < count; argument++) {
        const ctool_c_ir_instruction_t *address = body + TARGET_INSTRUCTIONS + 2u * argument;
        const ctool_c_ir_instruction_t *load = address + 1u;
        const ctool_c_type_node_t *node;
        ctool_u32 qualifiers;
        if (address->kind != CTOOL_C_IR_INSTRUCTION_PARAMETER_ADDRESS ||
            address->reference != function_type->first_parameter + argument ||
            load->kind != CTOOL_C_IR_INSTRUCTION_LOAD || load->input_type != address->type ||
            cemit_ir_type_is_i32_scalar(context, load->type) == CTOOL_FALSE ||
            cemit_underlying_type(context, address->type, &qualifiers, &node) == CTOOL_FALSE ||
            (qualifiers & (CTOOL_C_QUAL_VOLATILE | CTOOL_C_QUAL_ATOMIC)) != 0u) {
            return CTOOL_OK;
        }
    }
    relocation = &context->relocations[relocation_start];
    table_symbol = context->binding_symbols[body[0].reference];
    if (relocation->target_section != context->active_text_section ||
        relocation->offset < function_start || relocation->symbol != table_symbol ||
        relocation->type != CTOOL_ELF32_R_386_32 || relocation->addend != 0) {
        return CTOOL_OK;
    }
    status = cemit_validate_member_instruction(context, &body[3], CTOOL_C_CONVERSION_NONE, &member);
    if (status != CTOOL_OK) {
        return status;
    }
    status = ctool_buffer_rewind(context->active_text, function_start);
    if (status != CTOOL_OK) {
        return status;
    }
    context->relocation_count = relocation_start;
    return cemit_emit_member_sibling_jump(context, table_symbol, member.member_layout->byte_offset);
}

ctool_status_t cemit_place_function(cemit_context_t *context, ctool_u32 function_index) {
    const ctool_c_function_definition_t *definition =
        &context->unit->function_definitions[function_index];
    const ctool_c_ir_function_t *function = &context->ir.functions[function_index];
    const ctool_c_binding_t *binding = &context->unit->bindings[definition->binding];
    const ctool_c_type_node_t *function_type =
        cemit_unwrapped_type(context, definition->declared_type);
    ctool_u32 alignment = binding->minimum_alignment == 0u ? 1u : binding->minimum_alignment;
    ctool_u32 section = context->binding_sections[definition->binding] == CTOOL_C_AST_NONE
                            ? CEMIT_SECTION_TEXT
                            : context->binding_sections[definition->binding];
    ctool_u32 function_start;
    ctool_u32 function_size;
    ctool_u32 frame_size;
    ctool_u32 relocation_start;
    ctool_u32 symbol_index = CTOOL_C_AST_NONE;
    ctool_u32 *instruction_offsets = (ctool_u32 *)0;
    ctool_u32 *branch_patches = (ctool_u32 *)0;
    ctool_u32 *branch_afters = (ctool_u32 *)0;
    ctool_u32 *stack_depths = (ctool_u32 *)0;
    ctool_u8 *branch_targets = (ctool_u8 *)0;
    ctool_u32 stack_base_residue = 8u;
    ctool_bool kernel_entry_stack_reset = CTOOL_FALSE;
    ctool_bool rotate_leaf = CTOOL_FALSE;
    ctool_u32 rotate_value = 0u;
    ctool_u32 rotate_count = 0u;
    ctool_x86_mnemonic_t rotate_mnemonic = CTOOL_X86_MN_ROR;
    ctool_bool naked = (function->function_codegen_attributes & CTOOL_C_DECL_ATTR_NAKED) != 0u
                           ? CTOOL_TRUE
                           : CTOOL_FALSE;
    ctool_u32 index;
    ctool_status_t status;
    if (function_type == (const ctool_c_type_node_t *)0 ||
        function_type->kind != CTOOL_C_TYPE_FUNCTION ||
        cemit_power_of_two(alignment) == CTOOL_FALSE || function->instruction_count == 0u ||
        function->first_instruction > context->ir.instruction_count ||
        function->instruction_count > context->ir.instruction_count - function->first_instruction ||
        function->instruction_count == 0xffffffffu ||
        cemit_strings_equal(function->section_name,
                            (binding->attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u
                                ? binding->section_name
                                : ctool_string("")) == CTOOL_FALSE ||
        (cemit_section_flags(context, section) & CTOOL_ELF32_SHF_EXECINSTR) == 0u) {
        return cemit_invalid_unit(context, &definition->location);
    }
    status = cemit_validate_general_regs_only_codegen(context, function, &definition->location);
    if (status == CTOOL_OK) {
        status =
            cemit_validate_naked_codegen(context, function, function_type, &definition->location);
    }
    if (status == CTOOL_OK) {
        status = cemit_prepare_local_offsets(context, function, &frame_size);
    }
    if (status == CTOOL_OK) {
        status = cemit_analyze_stack_depths(context, function, &stack_depths);
    }
    if (status == CTOOL_OK) {
        status = cemit_prepare_returns_twice_spills(context, function, stack_depths, &frame_size);
    }
    if (status == CTOOL_OK && naked == CTOOL_TRUE && frame_size != 0u) {
        status = cemit_invalid_unit(context, &definition->location);
    }
    for (index = 0u; status == CTOOL_OK && index < function->instruction_count; index++) {
        const ctool_c_ir_instruction_t *instruction =
            &context->ir.instructions[function->first_instruction + index];
        if (instruction->kind == CTOOL_C_IR_INSTRUCTION_ASSEMBLY &&
            instruction->reference < context->unit->assembly_count &&
            cemit_kernel_bss_clear_template(
                context->unit->assemblies[instruction->reference].template_text) == CTOOL_TRUE) {
            if (kernel_entry_stack_reset == CTOOL_TRUE || index != 0u) {
                status = cemit_invalid_unit(context, &instruction->location);
            } else if (frame_size != 0u) {
                status = cemit_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                    &instruction->location,
                    "kernel entry stack reset cannot use a compiler-managed frame");
            } else if (cemit_kernel_entry_stack_reset_is_valid(context, function, binding,
                                                               function_type, frame_size,
                                                               stack_depths) == CTOOL_FALSE) {
                status = cemit_invalid_unit(context, &instruction->location);
            } else {
                kernel_entry_stack_reset = CTOOL_TRUE;
            }
        }
    }
    if (status == CTOOL_OK) {
        status = cemit_align_buffer(context, section, alignment);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    context->active_text = cemit_section_buffer(context, section);
    context->active_text_section = section;
    if (context->active_text == (ctool_buffer_t *)0) {
        return CTOOL_ERR_INTERNAL;
    }
    function_start = ctool_buffer_view(context->active_text).size;
    relocation_start = context->relocation_count;
    status = cemit_alloc_array(context, function->instruction_count + 1u,
                               (ctool_u32)sizeof(ctool_u32), (void **)&instruction_offsets);
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(context, function->instruction_count,
                                   (ctool_u32)sizeof(ctool_u32), (void **)&branch_patches);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(context, function->instruction_count,
                                   (ctool_u32)sizeof(ctool_u32), (void **)&branch_afters);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(context, function->instruction_count,
                                   (ctool_u32)sizeof(ctool_u8), (void **)&branch_targets);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    for (index = 0u; index < function->instruction_count; index++) {
        branch_patches[index] = CTOOL_C_AST_NONE;
        branch_afters[index] = CTOOL_C_AST_NONE;
        branch_targets[index] = 0u;
    }
    for (index = 0u; index < function->instruction_count; index++) {
        const ctool_c_ir_instruction_t *instruction =
            &context->ir.instructions[function->first_instruction + index];
        if ((instruction->kind == CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO ||
             instruction->kind == CTOOL_C_IR_INSTRUCTION_JUMP) &&
            instruction->reference < function->instruction_count)
            branch_targets[instruction->reference] = 1u;
    }
    if (naked == CTOOL_FALSE) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 5u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 5u,
                                             CTOOL_X86_REG_GPR32, 4u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_reserve_fixed_frame(context, frame_size);
        }
    } else {
        status = CTOOL_OK;
    }
    rotate_leaf = cemit_unsigned_rotate_leaf(context, function, function_type, frame_size,
                                             &rotate_value, &rotate_count, &rotate_mnemonic);
    if (status == CTOOL_OK && rotate_leaf == CTOOL_TRUE)
        status = cemit_emit_unsigned_rotate_leaf(context, function_type, rotate_value, rotate_count,
                                                 rotate_mnemonic);
    for (index = 0u;
         status == CTOOL_OK && rotate_leaf == CTOOL_FALSE && index < function->instruction_count;
         index++) {
        const ctool_c_ir_instruction_t *instruction =
            &context->ir.instructions[function->first_instruction + index];
        ctool_u32 previous_push = CTOOL_C_AST_NONE;
        instruction_offsets[index] = ctool_buffer_view(context->active_text).size - function_start;
        if (naked == CTOOL_FALSE && kernel_entry_stack_reset == CTOOL_FALSE && index != 0u &&
            branch_targets[index] == 0u &&
            (instruction->kind == CTOOL_C_IR_INSTRUCTION_BINARY ||
             instruction->kind == CTOOL_C_IR_INSTRUCTION_UNARY ||
             instruction->kind == CTOOL_C_IR_INSTRUCTION_STORE ||
             instruction->kind == CTOOL_C_IR_INSTRUCTION_STORE_VALUE ||
             instruction->kind == CTOOL_C_IR_INSTRUCTION_RETURN_VALUE) &&
            cemit_ir_type_is_i32_integer(context, instruction->type) == CTOOL_TRUE) {
            ctool_u32 previous_index = index;
            const ctool_c_ir_instruction_t *previous;
            /* A validated word conversion can retain the value without emitting
             * bytes. Its branch entry still owns the ordinary stack protocol. */
            while (previous_index != 0u) {
                previous =
                    &context->ir.instructions[function->first_instruction + previous_index - 1u];
                if (previous->kind != CTOOL_C_IR_INSTRUCTION_CONVERT ||
                    branch_targets[previous_index - 1u] != 0u ||
                    instruction_offsets[previous_index - 1u] != instruction_offsets[index] ||
                    cemit_ir_type_is_i32_integer(context, previous->type) == CTOOL_FALSE ||
                    cemit_ir_type_is_i32_integer(context, previous->input_type) == CTOOL_FALSE)
                    break;
                previous_index--;
            }
            previous =
                previous_index != 0u
                    ? &context->ir.instructions[function->first_instruction + previous_index - 1u]
                    : (const ctool_c_ir_instruction_t *)0;
            if (previous != (const ctool_c_ir_instruction_t *)0 &&
                (previous->kind == CTOOL_C_IR_INSTRUCTION_LOAD ||
                 previous->kind == CTOOL_C_IR_INSTRUCTION_BINARY ||
                 previous->kind == CTOOL_C_IR_INSTRUCTION_UNARY) &&
                cemit_ir_type_is_i32_integer(context, previous->type) == CTOOL_TRUE &&
                context->last_push_eax == CTOOL_TRUE &&
                context->last_push_text == context->active_text &&
                context->last_push_offset >=
                    function_start + instruction_offsets[previous_index - 1u] &&
                context->last_push_offset < function_start + instruction_offsets[index] &&
                function_start + instruction_offsets[index] - context->last_push_offset == 1u) {
                previous_push = context->last_push_offset;
            }
        }
        if (naked == CTOOL_TRUE && index + 1u == function->instruction_count) {
            status = CTOOL_OK;
        } else if (kernel_entry_stack_reset == CTOOL_TRUE &&
                   instruction->kind == CTOOL_C_IR_INSTRUCTION_RETURN_VOID) {
            status = cemit_emit_kernel_entry_terminal(context, instruction);
        } else {
            status = cemit_emit_ir_instruction(
                context, instruction, function_type, context->block_binding_offsets, index,
                context->value_temporary_offsets[function->first_instruction + index],
                context->returns_twice_spill_offsets[function->first_instruction + index],
                stack_base_residue, frame_size, stack_depths[index], branch_patches, branch_afters);
            if (status == CTOOL_OK && naked == CTOOL_FALSE && index != 0u &&
                instruction->kind == CTOOL_C_IR_INSTRUCTION_LOAD && branch_targets[index] == 0u) {
                const ctool_c_ir_instruction_t *previous = instruction - 1;
                if (previous->kind == CTOOL_C_IR_INSTRUCTION_PARAMETER_ADDRESS ||
                    previous->kind == CTOOL_C_IR_INSTRUCTION_LOCAL_ADDRESS) {
                    ctool_bool folded;
                    status = cemit_fold_frame_load(
                        context, function_start + instruction_offsets[index - 1u], &folded);
                    if (status == CTOOL_OK && folded == CTOOL_TRUE)
                        instruction_offsets[index] = instruction_offsets[index - 1u];
                }
            }
            if (status == CTOOL_OK && naked == CTOOL_FALSE && index != 0u &&
                instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_DIRECT &&
                branch_targets[index] == 0u &&
                (instruction - 1)->kind == CTOOL_C_IR_INSTRUCTION_INTEGER) {
                ctool_bool folded;
                status = cemit_fold_immediate_rotate_call(
                    context, function_start + instruction_offsets[index - 1u], &folded);
                if (status == CTOOL_OK && folded == CTOOL_TRUE)
                    instruction_offsets[index] = instruction_offsets[index - 1u];
            }
            if (status == CTOOL_OK && previous_push != CTOOL_C_AST_NONE) {
                ctool_bool folded;
                status = cemit_fold_stack_transfer(
                    context, previous_push, function_start + instruction_offsets[index], &folded);
                if (status == CTOOL_OK && folded == CTOOL_TRUE)
                    instruction_offsets[index] = previous_push - function_start;
            }
            if (status == CTOOL_OK && kernel_entry_stack_reset == CTOOL_TRUE && index == 0u) {
                stack_base_residue = 0u;
            }
        }
    }
    if (status != CTOOL_OK) {
        return status;
    }
    instruction_offsets[function->instruction_count] =
        ctool_buffer_view(context->active_text).size - function_start;
    for (index = 0u; index < function->instruction_count; index++) {
        const ctool_c_ir_instruction_t *instruction =
            &context->ir.instructions[function->first_instruction + index];
        if (branch_patches[index] != CTOOL_C_AST_NONE) {
            ctool_u32 target;
            if ((instruction->kind != CTOOL_C_IR_INSTRUCTION_BRANCH_ZERO &&
                 instruction->kind != CTOOL_C_IR_INSTRUCTION_JUMP) ||
                instruction->reference >= function->instruction_count) {
                return CTOOL_ERR_INTERNAL;
            }
            target = function_start + instruction_offsets[instruction->reference];
            status = cemit_patch_branch(context->active_text, branch_patches[index],
                                        branch_afters[index], target);
            if (status != CTOOL_OK) {
                return status;
            }
        }
    }
    if (frame_size == 0u && definition->label_count == 0u && binding->attributes == 0u &&
        function->function_codegen_attributes == 0u && kernel_entry_stack_reset == CTOOL_FALSE &&
        rotate_leaf == CTOOL_FALSE) {
        status = cemit_fold_member_sibling_call(context, function, function_type, function_start,
                                               relocation_start);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    function_size = ctool_buffer_view(context->active_text).size - function_start;
    if (function_size == 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_raise_section_alignment(context, section, alignment);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cemit_ensure_binding_symbol(context, definition->binding, &symbol_index);
    if (status != CTOOL_OK) {
        return status;
    }
    context->symbols[symbol_index].placement = CTOOL_ELF32_SYMBOL_DEFINED;
    context->symbols[symbol_index].section = section;
    context->symbols[symbol_index].value = function_start;
    context->symbols[symbol_index].size = function_size;
    context->symbols[symbol_index].alignment = 0u;
    return CTOOL_OK;
}
