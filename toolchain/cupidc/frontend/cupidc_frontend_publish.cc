/**
 * @file cupidc_frontend_publish.cc
 * @brief Publish the typed CupidC translation unit.
 *
 * Validates retained node references, computes layouts, and copies
 * completed parser data to the output graph.
 */

#define CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL
#include "cupidc_frontend_internal.h"
#undef CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL

ctool_status_t cfront_freeze(cfront_context_t *context, ctool_c_translation_unit_t *unit) {
    ctool_c_type_node_t *types = (ctool_c_type_node_t *)0;
    ctool_c_record_member_t *members = (ctool_c_record_member_t *)0;
    ctool_u32 *parameter_types = (ctool_u32 *)0;
    ctool_c_parameter_t *parameters = (ctool_c_parameter_t *)0;
    ctool_c_binding_t *bindings = (ctool_c_binding_t *)0;
    ctool_c_tag_t *tags = (ctool_c_tag_t *)0;
    ctool_c_object_definition_t *object_definitions = (ctool_c_object_definition_t *)0;
    ctool_c_block_binding_t *block_bindings = (ctool_c_block_binding_t *)0;
    ctool_c_label_t *labels = (ctool_c_label_t *)0;
    ctool_c_initializer_t *initializers = (ctool_c_initializer_t *)0;
    ctool_c_initializer_element_t *initializer_elements = (ctool_c_initializer_element_t *)0;
    ctool_c_function_definition_t *function_definitions = (ctool_c_function_definition_t *)0;
    ctool_c_statement_t *statements = (ctool_c_statement_t *)0;
    ctool_u32 *statement_children = (ctool_u32 *)0;
    ctool_c_assembly_t *assemblies = (ctool_c_assembly_t *)0;
    ctool_c_assembly_t *file_assemblies = (ctool_c_assembly_t *)0;
    ctool_c_assembly_operand_t *assembly_operands = (ctool_c_assembly_operand_t *)0;
    ctool_c_expression_t *expressions = (ctool_c_expression_t *)0;
    ctool_u32 *expression_children = (ctool_u32 *)0;
    ctool_u32 index;
    ctool_u32 initializer_element_cursor = 0u;
    ctool_u32 statement_assembly_cursor = 0u;
    if (context->active_block_binding_indices.count != 0u ||
        context->block_scope_marks.count != 0u ||
        context->has_pending_block_binding == CTOOL_TRUE ||
        context->pending_initializer_elements.count != 0u ||
        context->breakable_statement_depth != 0u || context->iteration_statement_depth != 0u ||
        context->static_initializer_depth != 0u || context->switch_contexts.count != 0u ||
        context->switch_case_values.count != 0u || context->in_function_body != CTOOL_FALSE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
            "block scope, initializer, loop, switch, or function remained active "
            "at freeze");
    }
    ctool_status_t status = cfront_alloc_array(context, context->types.count,
                                               (ctool_u32)sizeof(*types), (void **)&types);
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->members.count, (ctool_u32)sizeof(*members),
                                    (void **)&members);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->parameter_types.count,
                                    (ctool_u32)sizeof(*parameter_types), (void **)&parameter_types);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->parameters.count,
                                    (ctool_u32)sizeof(*parameters), (void **)&parameters);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->bindings.count, (ctool_u32)sizeof(*bindings),
                                    (void **)&bindings);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->tags.count, (ctool_u32)sizeof(*tags),
                                    (void **)&tags);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->object_definitions.count,
                                    (ctool_u32)sizeof(*object_definitions),
                                    (void **)&object_definitions);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->block_bindings.count,
                                    (ctool_u32)sizeof(*block_bindings), (void **)&block_bindings);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->labels.count, (ctool_u32)sizeof(*labels),
                                    (void **)&labels);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->initializers.count,
                                    (ctool_u32)sizeof(*initializers), (void **)&initializers);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->initializer_elements.count,
                                    (ctool_u32)sizeof(*initializer_elements),
                                    (void **)&initializer_elements);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->function_definitions.count,
                                    (ctool_u32)sizeof(*function_definitions),
                                    (void **)&function_definitions);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->statements.count,
                                    (ctool_u32)sizeof(*statements), (void **)&statements);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->statement_children.count,
                                    (ctool_u32)sizeof(*statement_children),
                                    (void **)&statement_children);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->assemblies.count,
                                    (ctool_u32)sizeof(*assemblies), (void **)&assemblies);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->file_assemblies.count,
                                    (ctool_u32)sizeof(*file_assemblies), (void **)&file_assemblies);
    }
    if (status == CTOOL_OK) {
        status =
            cfront_alloc_array(context, context->assembly_operands.count,
                               (ctool_u32)sizeof(*assembly_operands), (void **)&assembly_operands);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->expressions.count,
                                    (ctool_u32)sizeof(*expressions), (void **)&expressions);
    }
    if (status == CTOOL_OK) {
        status = cfront_alloc_array(context, context->expression_children.count,
                                    (ctool_u32)sizeof(*expression_children),
                                    (void **)&expression_children);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    for (index = 0u; index < context->types.count; index++) {
        status = cfront_type_get(context, index, &types[index]);
        if (status == CTOOL_OK) {
            status =
                cfront_copy_location_owned(context, &types[index].location, &types[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &types[index].physical_location,
                                                &types[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->members.count; index++) {
        status = cfront_vector_get(&context->members, index, &members[index]);
        if (status == CTOOL_OK) {
            status = cfront_copy_string_owned(context, members[index].name, &members[index].name);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &members[index].location,
                                                &members[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &members[index].physical_location,
                                                &members[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->parameter_types.count; index++) {
        status = cfront_vector_get(&context->parameter_types, index, &parameter_types[index]);
        if (status == CTOOL_OK) {
            status = cfront_vector_get(&context->parameters, index, &parameters[index]);
        }
        if (status == CTOOL_OK) {
            status =
                cfront_copy_string_owned(context, parameters[index].name, &parameters[index].name);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &parameters[index].location,
                                                &parameters[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &parameters[index].physical_location,
                                                &parameters[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->bindings.count; index++) {
        status = cfront_vector_get(&context->bindings, index, &bindings[index]);
        if (status == CTOOL_OK) {
            status = cfront_copy_string_owned(context, bindings[index].name, &bindings[index].name);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &bindings[index].location,
                                                &bindings[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &bindings[index].physical_location,
                                                &bindings[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->bindings.count; index++) {
        const ctool_c_binding_t *binding = &bindings[index];
        if ((binding->file_scope_visible != CTOOL_FALSE &&
             binding->file_scope_visible != CTOOL_TRUE) ||
            (binding->file_scope_visible == CTOOL_FALSE &&
             !((binding->kind == CTOOL_C_BINDING_OBJECT &&
                binding->storage == CTOOL_C_STORAGE_EXTERN &&
                binding->linkage == CTOOL_C_LINKAGE_EXTERNAL) ||
               (binding->kind == CTOOL_C_BINDING_FUNCTION &&
                (binding->storage == CTOOL_C_STORAGE_NONE ||
                 binding->storage == CTOOL_C_STORAGE_EXTERN) &&
                binding->linkage == CTOOL_C_LINKAGE_EXTERNAL)))) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen file-binding visibility is invalid");
        }
    }
    for (index = 0u; index < context->tags.count; index++) {
        status = cfront_vector_get(&context->tags, index, &tags[index]);
        if (status == CTOOL_OK) {
            status = cfront_copy_string_owned(context, tags[index].name, &tags[index].name);
        }
        if (status == CTOOL_OK) {
            status =
                cfront_copy_location_owned(context, &tags[index].location, &tags[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &tags[index].physical_location,
                                                &tags[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->object_definitions.count; index++) {
        cfront_object_definition_t definition;
        status = cfront_vector_get(&context->object_definitions, index, &definition);
        if (status == CTOOL_OK) {
            object_definitions[index] = definition.definition;
            status = cfront_copy_location_owned(context, &object_definitions[index].location,
                                                &object_definitions[index].location);
        }
        if (status == CTOOL_OK) {
            status =
                cfront_copy_location_owned(context, &object_definitions[index].physical_location,
                                           &object_definitions[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->parameters.count; index++) {
        if (parameters[index].type >= context->types.count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen parameter object type is invalid");
        }
    }
    for (index = 0u; index < context->block_bindings.count; index++) {
        status = cfront_vector_get(&context->block_bindings, index, &block_bindings[index]);
        if (status == CTOOL_OK) {
            status = cfront_copy_string_owned(context, block_bindings[index].name,
                                              &block_bindings[index].name);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &block_bindings[index].location,
                                                &block_bindings[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &block_bindings[index].physical_location,
                                                &block_bindings[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->labels.count; index++) {
        cfront_function_label_t label = {0};
        status = cfront_vector_get(&context->labels, index, &label);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (label.defined == CTOOL_FALSE || label.label.statement == CTOOL_C_AST_NONE) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "unresolved function label reached freeze");
        }
        labels[index] = label.label;
        status = cfront_copy_string_owned(context, labels[index].name, &labels[index].name);
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &labels[index].location,
                                                &labels[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &labels[index].physical_location,
                                                &labels[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->initializers.count; index++) {
        status = cfront_vector_get(&context->initializers, index, &initializers[index]);
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &initializers[index].location,
                                                &initializers[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &initializers[index].physical_location,
                                                &initializers[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->initializer_elements.count; index++) {
        status =
            cfront_vector_get(&context->initializer_elements, index, &initializer_elements[index]);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->function_definitions.count; index++) {
        status =
            cfront_vector_get(&context->function_definitions, index, &function_definitions[index]);
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &function_definitions[index].location,
                                                &function_definitions[index].location);
        }
        if (status == CTOOL_OK) {
            status =
                cfront_copy_location_owned(context, &function_definitions[index].physical_location,
                                           &function_definitions[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->statements.count; index++) {
        status = cfront_vector_get(&context->statements, index, &statements[index]);
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &statements[index].location,
                                                &statements[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &statements[index].physical_location,
                                                &statements[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->statement_children.count; index++) {
        status = cfront_vector_get(&context->statement_children, index, &statement_children[index]);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->assemblies.count; index++) {
        status = cfront_vector_get(&context->assemblies, index, &assemblies[index]);
        if (status == CTOOL_OK) {
            status = cfront_copy_string_owned(context, assemblies[index].template_text,
                                              &assemblies[index].template_text);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &assemblies[index].location,
                                                &assemblies[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &assemblies[index].physical_location,
                                                &assemblies[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->file_assemblies.count; index++) {
        status = cfront_vector_get(&context->file_assemblies, index, &file_assemblies[index]);
        if (status == CTOOL_OK) {
            status = cfront_copy_string_owned(context, file_assemblies[index].template_text,
                                              &file_assemblies[index].template_text);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &file_assemblies[index].location,
                                                &file_assemblies[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &file_assemblies[index].physical_location,
                                                &file_assemblies[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->assembly_operands.count; index++) {
        status = cfront_vector_get(&context->assembly_operands, index, &assembly_operands[index]);
        if (status == CTOOL_OK) {
            status = cfront_copy_string_owned(context, assembly_operands[index].constraint,
                                              &assembly_operands[index].constraint);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &assembly_operands[index].location,
                                                &assembly_operands[index].location);
        }
        if (status == CTOOL_OK) {
            status =
                cfront_copy_location_owned(context, &assembly_operands[index].physical_location,
                                           &assembly_operands[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->expressions.count; index++) {
        status = cfront_vector_get(&context->expressions, index, &expressions[index]);
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &expressions[index].location,
                                                &expressions[index].location);
        }
        if (status == CTOOL_OK) {
            status = cfront_copy_location_owned(context, &expressions[index].physical_location,
                                                &expressions[index].physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    for (index = 0u; index < context->expression_children.count; index++) {
        status =
            cfront_vector_get(&context->expression_children, index, &expression_children[index]);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    {
        ctool_u32 operand_cursor = 0u;
        for (index = 0u; index < context->assemblies.count; index++) {
            const ctool_c_assembly_t *assembly = &assemblies[index];
            ctool_string_t direct_callee = {0};
            ctool_bool direct_wrapper =
                cfront_naked_ipi_wrapper_template(assembly->template_text, &direct_callee);
            ctool_bool direct_binding_valid = CTOOL_TRUE;
            ctool_u32 operand_offset;
            if (direct_wrapper == CTOOL_TRUE) {
                if (assembly->direct_call_binding_plus_one == 0u ||
                    assembly->direct_call_binding_plus_one > context->bindings.count) {
                    direct_binding_valid = CTOOL_FALSE;
                } else {
                    const ctool_c_binding_t *direct_binding =
                        &bindings[assembly->direct_call_binding_plus_one - 1u];
                    if (direct_binding->kind != CTOOL_C_BINDING_FUNCTION ||
                        cfront_string_equal(direct_binding->name, direct_callee) == CTOOL_FALSE) {
                        direct_binding_valid = CTOOL_FALSE;
                    }
                }
            } else if (assembly->direct_call_binding_plus_one != 0u) {
                direct_binding_valid = CTOOL_FALSE;
            }
            if ((assembly->flags &
                 ~(CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_BASIC |
                   CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_XMM0_CLOBBER |
                   CTOOL_C_ASSEMBLY_AX_CLOBBER | CTOOL_C_ASSEMBLY_CC_CLOBBER |
                   CTOOL_C_ASSEMBLY_EAX_CLOBBER | CTOOL_C_ASSEMBLY_ECX_CLOBBER |
                   CTOOL_C_ASSEMBLY_EDI_CLOBBER | CTOOL_C_ASSEMBLY_XMM1_CLOBBER |
                   CTOOL_C_ASSEMBLY_XMM2_CLOBBER | CTOOL_C_ASSEMBLY_XMM3_CLOBBER |
                   CTOOL_C_ASSEMBLY_XMM4_CLOBBER | CTOOL_C_ASSEMBLY_XMM5_CLOBBER |
                   CTOOL_C_ASSEMBLY_XMM6_CLOBBER | CTOOL_C_ASSEMBLY_XMM7_CLOBBER)) != 0u ||
                direct_binding_valid == CTOOL_FALSE ||
                (assembly->template_text.data == (const char *)0 &&
                 assembly->template_text.size != 0u) ||
                assembly->first_operand != operand_cursor ||
                (assembly->output_count == 0u &&
                 (assembly->flags & CTOOL_C_ASSEMBLY_VOLATILE) == 0u) ||
                (((assembly->flags & CTOOL_C_ASSEMBLY_BASIC) != 0u) &&
                 (assembly->flags != (CTOOL_C_ASSEMBLY_BASIC | CTOOL_C_ASSEMBLY_VOLATILE) ||
                  assembly->output_count != 0u || assembly->input_count != 0u)) ||
                assembly->first_operand > context->assembly_operands.count ||
                assembly->output_count >
                    context->assembly_operands.count - assembly->first_operand ||
                assembly->input_count > context->assembly_operands.count - assembly->first_operand -
                                            assembly->output_count) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen inline assembly record is invalid");
            }
            for (operand_offset = 0u;
                 operand_offset < assembly->output_count + assembly->input_count;
                 operand_offset++) {
                const ctool_c_assembly_operand_t *operand =
                    &assembly_operands[assembly->first_operand + operand_offset];
                ctool_bool output =
                    operand_offset < assembly->output_count ? CTOOL_TRUE : CTOOL_FALSE;
                if (operand->constraint.data == (const char *)0 || operand->constraint.size == 0u ||
                    operand->expression >= context->expressions.count ||
                    operand->type >= context->types.count ||
                    expressions[operand->expression].type != operand->type ||
                    (output == CTOOL_TRUE && operand->matching_output != CTOOL_C_AST_NONE) ||
                    (output == CTOOL_FALSE && operand->matching_output != CTOOL_C_AST_NONE &&
                     operand->matching_output >= assembly->output_count)) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen inline assembly operand is invalid");
                }
            }
            operand_cursor += assembly->output_count + assembly->input_count;
        }
        if (operand_cursor != context->assembly_operands.count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen inline assembly operands are not owned");
        }
    }
    for (index = 0u; index < context->file_assemblies.count; index++) {
        const ctool_c_assembly_t *assembly = &file_assemblies[index];
        if (assembly->flags != (CTOOL_C_ASSEMBLY_BASIC | CTOOL_C_ASSEMBLY_VOLATILE) ||
            assembly->template_text.data == (const char *)0 || assembly->template_text.size == 0u ||
            assembly->first_operand != 0u || assembly->output_count != 0u ||
            assembly->input_count != 0u) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen file-scope assembly record is invalid");
        }
    }
    {
        ctool_u32 statement_cursor = 0u;
        ctool_u32 label_cursor = 0u;
        for (index = 0u; index < context->function_definitions.count; index++) {
            const ctool_c_function_definition_t *definition = &function_definitions[index];
            ctool_u32 statement_index;
            ctool_u32 block_binding_index;
            ctool_u32 label_index;
            if (definition->binding >= context->bindings.count ||
                definition->declared_type >= context->types.count ||
                definition->first_block_binding > context->block_bindings.count ||
                definition->block_binding_count >
                    context->block_bindings.count - definition->first_block_binding ||
                definition->body < statement_cursor ||
                definition->body >= context->statements.count ||
                statements[definition->body].kind != CTOOL_C_STATEMENT_COMPOUND ||
                definition->first_label != label_cursor ||
                definition->first_label > context->labels.count ||
                definition->label_count > context->labels.count - definition->first_label) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen function definition is invalid");
            }
            for (block_binding_index = definition->first_block_binding;
                 block_binding_index <
                 definition->first_block_binding + definition->block_binding_count;
                 block_binding_index++) {
                if (block_bindings[block_binding_index].kind != CTOOL_C_BINDING_ENUMERATOR ||
                    block_bindings[block_binding_index].activation_expression != CTOOL_C_AST_NONE ||
                    block_bindings[block_binding_index].activation_initializer !=
                        CTOOL_C_AST_NONE) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                        cfront_peek(context),
                        "function definition block-binding prefix is invalid");
                }
            }
            for (label_index = definition->first_label;
                 label_index < definition->first_label + definition->label_count; label_index++) {
                const ctool_c_label_t *label = &labels[label_index];
                if (label->name.size == 0u || label->statement < statement_cursor ||
                    label->statement > definition->body ||
                    statements[label->statement].kind != CTOOL_C_STATEMENT_LABEL ||
                    statements[label->statement].label != label_index) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen function label is invalid");
                }
            }
            for (statement_index = statement_cursor; statement_index <= definition->body;
                 statement_index++) {
                const ctool_c_statement_t *statement = &statements[statement_index];
                if ((statement->kind == CTOOL_C_STATEMENT_LABEL ||
                     statement->kind == CTOOL_C_STATEMENT_GOTO) &&
                    (statement->label < definition->first_label ||
                     statement->label >= definition->first_label + definition->label_count)) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                        cfront_peek(context),
                        "frozen statement refers outside its function labels");
                }
            }
            statement_cursor = definition->body + 1u;
            label_cursor += definition->label_count;
        }
        if (statement_cursor != context->statements.count ||
            label_cursor != context->labels.count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen statements or labels are not owned by a function");
        }
    }
    for (index = 0u; index < context->initializers.count; index++) {
        const ctool_c_initializer_t *initializer = &initializers[index];
        cfront_integer_type_t integer;
        ctool_bool is_integer = CTOOL_FALSE;
        ctool_bool no_address = initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_NONE &&
                                        initializer->address_reference == CTOOL_C_AST_NONE &&
                                        initializer->address_addend == 0
                                    ? CTOOL_TRUE
                                    : CTOOL_FALSE;
        ctool_bool no_elements =
            initializer->first_element == CTOOL_C_AST_NONE && initializer->element_count == 0u
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        ctool_bool no_string = initializer->string_bytes.data == (const ctool_u8 *)0 &&
                                       initializer->string_bytes.size == 0u
                                   ? CTOOL_TRUE
                                   : CTOOL_FALSE;
        ctool_bool valid = initializer->type < context->types.count ? CTOOL_TRUE : CTOOL_FALSE;
        if (initializer->kind != CTOOL_C_INITIALIZER_FLOATING &&
            initializer->floating_high_bits != 0u) {
            valid = CTOOL_FALSE;
        }
        if ((initializer->first_block_binding == CTOOL_C_AST_NONE &&
             initializer->block_binding_count != 0u) ||
            (initializer->first_block_binding != CTOOL_C_AST_NONE &&
             (initializer->block_binding_count == 0u ||
              initializer->first_block_binding > context->block_bindings.count ||
              initializer->block_binding_count >
                  context->block_bindings.count - initializer->first_block_binding))) {
            valid = CTOOL_FALSE;
        }
        if (valid == CTOOL_TRUE && initializer->first_block_binding != CTOOL_C_AST_NONE) {
            ctool_u32 binding_offset;
            for (binding_offset = 0u;
                 valid == CTOOL_TRUE && binding_offset < initializer->block_binding_count;
                 binding_offset++) {
                const ctool_c_block_binding_t *binding =
                    &block_bindings[initializer->first_block_binding + binding_offset];
                if (binding->kind != CTOOL_C_BINDING_ENUMERATOR ||
                    binding->activation_expression != CTOOL_C_AST_NONE ||
                    binding->activation_initializer != index) {
                    valid = CTOOL_FALSE;
                }
            }
        }
        if (valid == CTOOL_TRUE && initializer->kind == CTOOL_C_INITIALIZER_EXPRESSION) {
            valid = initializer->expression < context->expressions.count &&
                            initializer->integer_bits == 0ull && no_string == CTOOL_TRUE &&
                            no_address == CTOOL_TRUE && no_elements == CTOOL_TRUE
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
        } else if (valid == CTOOL_TRUE && initializer->kind == CTOOL_C_INITIALIZER_ZERO) {
            valid = initializer->expression == CTOOL_C_AST_NONE &&
                            initializer->integer_bits == 0ull && no_string == CTOOL_TRUE &&
                            no_address == CTOOL_TRUE && no_elements == CTOOL_TRUE
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
        } else if (valid == CTOOL_TRUE && initializer->kind == CTOOL_C_INITIALIZER_INTEGER) {
            ctool_u64 mask;
            status = cfront_integer_type(context, initializer->type, &integer, &is_integer);
            mask = status == CTOOL_OK && is_integer == CTOOL_TRUE && integer.width < 64u
                       ? (1ull << integer.width) - 1ull
                       : 0xffffffffffffffffull;
            valid = status == CTOOL_OK && is_integer == CTOOL_TRUE &&
                            initializer->expression == CTOOL_C_AST_NONE &&
                            no_string == CTOOL_TRUE && no_address == CTOOL_TRUE &&
                            no_elements == CTOOL_TRUE && (initializer->integer_bits & ~mask) == 0ull
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
        } else if (valid == CTOOL_TRUE && initializer->kind == CTOOL_C_INITIALIZER_FLOATING) {
            ctool_c_type_node_t floating;
            ctool_u32 floating_base;
            ctool_u32 floating_qualifiers;
            status = cfront_underlying_type(context, initializer->type, &floating_base,
                                            &floating_qualifiers, &floating);
            (void)floating_base;
            valid =
                status == CTOOL_OK &&
                        (floating.kind == CTOOL_C_TYPE_FLOAT ||
                         floating.kind == CTOOL_C_TYPE_DOUBLE ||
                         floating.kind == CTOOL_C_TYPE_LONG_DOUBLE) &&
                        ((floating_qualifiers | floating.qualifiers) & CTOOL_C_QUAL_ATOMIC) == 0u &&
                        initializer->expression == CTOOL_C_AST_NONE && no_string == CTOOL_TRUE &&
                        no_address == CTOOL_TRUE && no_elements == CTOOL_TRUE &&
                        ((floating.kind == CTOOL_C_TYPE_FLOAT &&
                          initializer->floating_high_bits == 0u &&
                          (initializer->integer_bits & 0xffffffff00000000ull) == 0ull) ||
                         (floating.kind == CTOOL_C_TYPE_DOUBLE &&
                          initializer->floating_high_bits == 0u) ||
                         (floating.kind == CTOOL_C_TYPE_LONG_DOUBLE &&
                          cfront_decode_static_long_double_payload(
                              initializer->integer_bits, initializer->floating_high_bits,
                              (cfront_static_long_double_decoded_t *)0) == CTOOL_TRUE))
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
        } else if (valid == CTOOL_TRUE && initializer->kind == CTOOL_C_INITIALIZER_STRING) {
            ctool_c_type_node_t array;
            ctool_c_type_node_t element;
            ctool_u32 array_base;
            ctool_u32 element_qualifiers;
            status = cfront_inspect_initializer_target(context, initializer->type, &array_base,
                                                       &array, &element, &element_qualifiers);
            (void)array_base;
            valid = status == CTOOL_OK && array.kind == CTOOL_C_TYPE_ARRAY &&
                            array.array_bound_kind == CTOOL_C_ARRAY_FIXED &&
                            cfront_character_type_kind(element.kind) == CTOOL_TRUE &&
                            (element_qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u &&
                            initializer->expression == CTOOL_C_AST_NONE &&
                            initializer->integer_bits == 0ull &&
                            initializer->string_bytes.data != (const ctool_u8 *)0 &&
                            initializer->string_bytes.size != 0u &&
                            initializer->string_bytes.size <= array.element_count &&
                            no_address == CTOOL_TRUE && no_elements == CTOOL_TRUE
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
        } else if (valid == CTOOL_TRUE && initializer->kind == CTOOL_C_INITIALIZER_ADDRESS) {
            ctool_c_type_node_t pointer = {0};
            ctool_u32 pointer_base;
            ctool_u32 pointer_qualifiers;
            status = cfront_underlying_type(context, initializer->type, &pointer_base,
                                            &pointer_qualifiers, &pointer);
            (void)pointer_base;
            (void)pointer_qualifiers;
            valid = status == CTOOL_OK && pointer.kind == CTOOL_C_TYPE_POINTER &&
                            initializer->expression == CTOOL_C_AST_NONE &&
                            initializer->integer_bits == 0ull && no_elements == CTOOL_TRUE
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
            if (valid == CTOOL_TRUE &&
                initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_STRING) {
                ctool_bool compatible = CTOOL_FALSE;
                status = cfront_static_string_pointer_compatible(context, &pointer, &compatible);
                valid =
                    status == CTOOL_OK && compatible == CTOOL_TRUE &&
                            initializer->string_bytes.data != (const ctool_u8 *)0 &&
                            initializer->string_bytes.size != 0u &&
                            initializer->string_bytes.data[initializer->string_bytes.size - 1u] ==
                                0u &&
                            initializer->address_reference == CTOOL_C_AST_NONE &&
                            initializer->address_addend == 0
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
            } else if (valid == CTOOL_TRUE &&
                       initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_BINDING) {
                const ctool_c_binding_t *binding =
                    initializer->address_reference < context->bindings.count
                        ? &bindings[initializer->address_reference]
                        : (const ctool_c_binding_t *)0;
                valid = binding != (const ctool_c_binding_t *)0 &&
                                (binding->kind == CTOOL_C_BINDING_OBJECT ||
                                 binding->kind == CTOOL_C_BINDING_FUNCTION) &&
                                binding->linkage != CTOOL_C_LINKAGE_NONE && no_string == CTOOL_TRUE
                            ? CTOOL_TRUE
                            : CTOOL_FALSE;
            } else if (valid == CTOOL_TRUE &&
                       initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_BLOCK_BINDING) {
                const ctool_c_block_binding_t *binding =
                    initializer->address_reference < context->block_bindings.count
                        ? &block_bindings[initializer->address_reference]
                        : (const ctool_c_block_binding_t *)0;
                valid = binding != (const ctool_c_block_binding_t *)0 &&
                                binding->kind == CTOOL_C_BINDING_OBJECT &&
                                binding->storage == CTOOL_C_STORAGE_STATIC &&
                                no_string == CTOOL_TRUE
                            ? CTOOL_TRUE
                            : CTOOL_FALSE;
            } else {
                valid = CTOOL_FALSE;
            }
        } else if (valid == CTOOL_TRUE && initializer->kind == CTOOL_C_INITIALIZER_LIST) {
            ctool_c_type_node_t aggregate = {0};
            ctool_u32 aggregate_base;
            ctool_u32 aggregate_qualifiers;
            ctool_u32 child_offset;
            ctool_u32 highest_subobject = 0u;
            status = cfront_underlying_type(context, initializer->type, &aggregate_base,
                                            &aggregate_qualifiers, &aggregate);
            (void)aggregate_base;
            (void)aggregate_qualifiers;
            valid = status == CTOOL_OK && initializer->expression == CTOOL_C_AST_NONE &&
                            initializer->integer_bits == 0ull && no_string == CTOOL_TRUE &&
                            no_address == CTOOL_TRUE && initializer->element_count != 0u &&
                            initializer->first_element == initializer_element_cursor &&
                            initializer->first_element <= context->initializer_elements.count &&
                            initializer->element_count <=
                                context->initializer_elements.count - initializer->first_element &&
                            ((aggregate.kind == CTOOL_C_TYPE_ARRAY &&
                              aggregate.array_bound_kind == CTOOL_C_ARRAY_FIXED &&
                              initializer->element_count <= aggregate.element_count) ||
                             (aggregate.kind == CTOOL_C_TYPE_RECORD &&
                              aggregate.record_complete == CTOOL_TRUE &&
                              ((aggregate.record_kind == CTOOL_C_RECORD_STRUCT &&
                                initializer->element_count <= aggregate.member_count) ||
                               (aggregate.record_kind == CTOOL_C_RECORD_UNION &&
                                initializer->element_count == 1u))))
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
            for (child_offset = 0u;
                 valid == CTOOL_TRUE && child_offset < initializer->element_count; child_offset++) {
                const ctool_c_initializer_element_t *edge =
                    &initializer_elements[initializer->first_element + child_offset];
                ctool_u32 child_type = CTOOL_C_TYPE_NONE;
                if (edge->subobject > highest_subobject) {
                    highest_subobject = edge->subobject;
                } else {
                    for (ctool_u32 previous_offset = 0u;
                         valid == CTOOL_TRUE && previous_offset < child_offset; previous_offset++) {
                        const ctool_c_initializer_element_t *previous =
                            &initializer_elements[initializer->first_element + previous_offset];
                        if (previous->subobject == edge->subobject) {
                            valid = CTOOL_FALSE;
                        }
                    }
                }
                if (valid == CTOOL_TRUE && aggregate.kind == CTOOL_C_TYPE_ARRAY) {
                    valid = edge->subobject < aggregate.element_count ? CTOOL_TRUE : CTOOL_FALSE;
                    child_type = aggregate.referenced_type;
                } else if (valid == CTOOL_TRUE) {
                    ctool_c_record_member_t member;
                    ctool_u32 member_offset = CTOOL_C_AST_NONE;
                    ctool_u32 member_index = CTOOL_C_AST_NONE;
                    ctool_bool eligible = CTOOL_FALSE;
                    valid = edge->subobject >= aggregate.first_member ? CTOOL_TRUE : CTOOL_FALSE;
                    if (valid == CTOOL_TRUE) {
                        member_offset = edge->subobject - aggregate.first_member;
                        valid = member_offset < aggregate.member_count ? CTOOL_TRUE : CTOOL_FALSE;
                    }
                    if (valid == CTOOL_TRUE) {
                        status = cfront_record_initializer_member_at(
                            context, &aggregate, member_offset, &member_index, &member, &eligible);
                        valid = status == CTOOL_OK && eligible == CTOOL_TRUE &&
                                        member_index == edge->subobject
                                    ? CTOOL_TRUE
                                    : CTOOL_FALSE;
                    }
                    if (valid == CTOOL_TRUE) {
                        child_type = member.type;
                    }
                }
                if (valid == CTOOL_TRUE && (edge->initializer >= index ||
                                            initializers[edge->initializer].type != child_type)) {
                    valid = CTOOL_FALSE;
                }
            }
            if (valid == CTOOL_TRUE) {
                initializer_element_cursor += initializer->element_count;
            }
        } else {
            valid = CTOOL_FALSE;
        }
        if (valid == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen object initializer is invalid");
        }
    }
    if (initializer_element_cursor != context->initializer_elements.count) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context), "frozen initializer elements are unowned");
    }
    for (index = 0u; index < context->object_definitions.count; index++) {
        const ctool_c_object_definition_t *definition = &object_definitions[index];
        const ctool_c_binding_t *binding = definition->binding < context->bindings.count
                                               ? &bindings[definition->binding]
                                               : (const ctool_c_binding_t *)0;
        const ctool_c_initializer_t *initializer =
            definition->initializer < context->initializers.count
                ? &initializers[definition->initializer]
                : (const ctool_c_initializer_t *)0;
        ctool_u32 previous;
        ctool_bool duplicate = CTOOL_FALSE;
        for (previous = 0u; previous < index; previous++) {
            if (object_definitions[previous].binding == definition->binding) {
                duplicate = CTOOL_TRUE;
            }
        }
        if (binding == (const ctool_c_binding_t *)0 || binding->kind != CTOOL_C_BINDING_OBJECT ||
            definition->declared_type >= context->types.count ||
            definition->initializer >= context->initializers.count ||
            initializer == (const ctool_c_initializer_t *)0 ||
            initializer->type != definition->declared_type ||
            (definition->storage != CTOOL_C_STORAGE_NONE &&
             definition->storage != CTOOL_C_STORAGE_EXTERN &&
             definition->storage != CTOOL_C_STORAGE_STATIC) ||
            (definition->kind != CTOOL_C_OBJECT_DEFINITION_EXPLICIT &&
             definition->kind != CTOOL_C_OBJECT_DEFINITION_TENTATIVE) ||
            (definition->kind == CTOOL_C_OBJECT_DEFINITION_TENTATIVE &&
             (definition->storage == CTOOL_C_STORAGE_EXTERN ||
              definition->declared_type != binding->type ||
              initializer->kind != CTOOL_C_INITIALIZER_ZERO)) ||
            duplicate == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen file-scope object definition is invalid");
        }
    }
    for (index = 0u; index < context->block_bindings.count; index++) {
        const ctool_c_block_binding_t *binding = &block_bindings[index];
        const ctool_c_binding_t *linked = binding->linkage_binding < context->bindings.count
                                              ? &bindings[binding->linkage_binding]
                                              : (const ctool_c_binding_t *)0;
        const ctool_c_initializer_t *initializer =
            binding->initializer < context->initializers.count ? &initializers[binding->initializer]
                                                               : (const ctool_c_initializer_t *)0;
        ctool_bool linked_compatible = CTOOL_FALSE;
        if (cfront_bool_valid(binding->implicit_function_declaration) == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen block implicit-function flag is invalid");
        }
        if (binding->kind != CTOOL_C_BINDING_ENUMERATOR &&
            binding->implicit_function_declaration == CTOOL_FALSE &&
            (binding->integer_bits != 0ull || binding->integer_unsigned != CTOOL_FALSE ||
             binding->activation_expression != CTOOL_C_AST_NONE ||
             binding->activation_initializer != CTOOL_C_AST_NONE)) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context), "frozen block binding has enum data");
        }
        if (binding->kind == CTOOL_C_BINDING_ENUMERATOR) {
            cfront_integer_type_t integer;
            cfront_integer_kind_t value_kind;
            ctool_bool is_integer = CTOOL_FALSE;
            ctool_status_t enum_status = CTOOL_ERR_INVALID_ARGUMENT;
            if (binding->type < context->types.count) {
                enum_status = cfront_integer_type(context, binding->type, &integer, &is_integer);
            }
            if (binding->implicit_function_declaration != CTOOL_FALSE ||
                binding->storage != CTOOL_C_STORAGE_NONE || binding->type >= context->types.count ||
                binding->name.size == 0u || binding->linkage_binding != CTOOL_C_AST_NONE ||
                binding->initializer != CTOOL_C_AST_NONE ||
                cfront_bool_valid(binding->integer_unsigned) == CTOOL_FALSE ||
                (binding->activation_expression != CTOOL_C_AST_NONE &&
                 binding->activation_initializer != CTOOL_C_AST_NONE) ||
                (binding->activation_expression != CTOOL_C_AST_NONE &&
                 (binding->activation_expression >= context->expressions.count ||
                  expressions[binding->activation_expression].first_block_binding > index ||
                  index - expressions[binding->activation_expression].first_block_binding >=
                      expressions[binding->activation_expression].block_binding_count)) ||
                (binding->activation_initializer != CTOOL_C_AST_NONE &&
                 (binding->activation_initializer >= context->initializers.count ||
                  initializers[binding->activation_initializer].first_block_binding > index ||
                  index - initializers[binding->activation_initializer].first_block_binding >=
                      initializers[binding->activation_initializer].block_binding_count)) ||
                enum_status != CTOOL_OK || is_integer == CTOOL_FALSE ||
                (integer.width != 32u && integer.width != 64u)) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen block enumerator is invalid");
            }
            value_kind = integer.width == 64u
                             ? (binding->integer_unsigned == CTOOL_TRUE ? CFRONT_INTEGER_UNSIGNED_64
                                                                        : CFRONT_INTEGER_SIGNED_64)
                             : (binding->integer_unsigned == CTOOL_TRUE ? CFRONT_INTEGER_UNSIGNED_32
                                                                        : CFRONT_INTEGER_SIGNED_32);
            if (cfront_integer_normalize_bits(binding->integer_bits, value_kind) !=
                binding->integer_bits) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen block enumerator value is not canonical");
            }
            continue;
        }
        if (binding->kind == CTOOL_C_BINDING_TYPEDEF) {
            if (binding->implicit_function_declaration != CTOOL_FALSE ||
                binding->storage != CTOOL_C_STORAGE_TYPEDEF ||
                binding->type >= context->types.count || binding->name.size == 0u ||
                binding->linkage_binding != CTOOL_C_AST_NONE ||
                binding->initializer != CTOOL_C_AST_NONE) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context), "frozen block typedef is invalid");
            }
            continue;
        }
        if (binding->linkage_binding != CTOOL_C_AST_NONE &&
            linked != (const ctool_c_binding_t *)0) {
            status =
                cfront_types_compatible(context, binding->type, linked->type, &linked_compatible);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        if (binding->kind == CTOOL_C_BINDING_FUNCTION) {
            ctool_c_type_node_t block_function;
            ctool_c_type_node_t linked_function;
            ctool_u32 block_base;
            ctool_u32 block_qualifiers;
            ctool_u32 linked_base;
            ctool_u32 linked_qualifiers;
            ctool_bool function_types_valid = CTOOL_FALSE;
            if (binding->type < context->types.count && linked != (const ctool_c_binding_t *)0 &&
                linked->type < context->types.count) {
                status = cfront_underlying_type(context, binding->type, &block_base,
                                                &block_qualifiers, &block_function);
                if (status == CTOOL_OK) {
                    status = cfront_underlying_type(context, linked->type, &linked_base,
                                                    &linked_qualifiers, &linked_function);
                }
                (void)block_base;
                (void)block_qualifiers;
                (void)linked_base;
                (void)linked_qualifiers;
                if (status != CTOOL_OK) {
                    return status;
                }
                function_types_valid = block_function.kind == CTOOL_C_TYPE_FUNCTION &&
                                               linked_function.kind == CTOOL_C_TYPE_FUNCTION
                                           ? CTOOL_TRUE
                                           : CTOOL_FALSE;
            }
            if ((binding->storage != CTOOL_C_STORAGE_NONE &&
                 binding->storage != CTOOL_C_STORAGE_EXTERN) ||
                binding->type >= context->types.count || binding->name.size == 0u ||
                binding->initializer != CTOOL_C_AST_NONE ||
                binding->linkage_binding >= context->bindings.count ||
                linked == (const ctool_c_binding_t *)0 ||
                linked->kind != CTOOL_C_BINDING_FUNCTION || function_types_valid == CTOOL_FALSE ||
                (linked->storage != CTOOL_C_STORAGE_NONE &&
                 linked->storage != CTOOL_C_STORAGE_EXTERN &&
                 linked->storage != CTOOL_C_STORAGE_STATIC) ||
                (linked->linkage != CTOOL_C_LINKAGE_INTERNAL &&
                 linked->linkage != CTOOL_C_LINKAGE_EXTERNAL) ||
                cfront_string_equal(binding->name, linked->name) == CTOOL_FALSE ||
                linked_compatible == CTOOL_FALSE ||
                (binding->implicit_function_declaration == CTOOL_TRUE &&
                 (binding->storage != CTOOL_C_STORAGE_NONE ||
                  linked->linkage != CTOOL_C_LINKAGE_EXTERNAL || binding->integer_bits != 0ull ||
                  binding->integer_unsigned != CTOOL_FALSE ||
                  binding->activation_expression >= context->expressions.count ||
                  binding->activation_initializer != CTOOL_C_AST_NONE))) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen block function is invalid");
            }
            continue;
        }
        if (binding->implicit_function_declaration != CTOOL_FALSE ||
            binding->kind != CTOOL_C_BINDING_OBJECT ||
            (binding->storage != CTOOL_C_STORAGE_NONE && binding->storage != CTOOL_C_STORAGE_AUTO &&
             binding->storage != CTOOL_C_STORAGE_REGISTER &&
             binding->storage != CTOOL_C_STORAGE_EXTERN &&
             binding->storage != CTOOL_C_STORAGE_STATIC) ||
            binding->type >= context->types.count || binding->name.size == 0u ||
            (binding->storage == CTOOL_C_STORAGE_EXTERN &&
             (binding->linkage_binding >= context->bindings.count ||
              binding->initializer != CTOOL_C_AST_NONE || linked == (const ctool_c_binding_t *)0 ||
              linked->kind != CTOOL_C_BINDING_OBJECT ||
              (linked->linkage != CTOOL_C_LINKAGE_INTERNAL &&
               linked->linkage != CTOOL_C_LINKAGE_EXTERNAL) ||
              cfront_string_equal(binding->name, linked->name) == CTOOL_FALSE ||
              linked_compatible == CTOOL_FALSE)) ||
            (binding->storage != CTOOL_C_STORAGE_EXTERN &&
             binding->linkage_binding != CTOOL_C_AST_NONE) ||
            (binding->storage == CTOOL_C_STORAGE_STATIC &&
             initializer == (const ctool_c_initializer_t *)0) ||
            (binding->storage != CTOOL_C_STORAGE_STATIC &&
             binding->initializer != CTOOL_C_AST_NONE &&
             initializer == (const ctool_c_initializer_t *)0) ||
            (initializer != (const ctool_c_initializer_t *)0 &&
             (initializer->type != binding->type ||
              (binding->storage == CTOOL_C_STORAGE_STATIC &&
               initializer->kind == CTOOL_C_INITIALIZER_EXPRESSION) ||
              (binding->storage != CTOOL_C_STORAGE_STATIC &&
               initializer->kind != CTOOL_C_INITIALIZER_EXPRESSION &&
               initializer->kind != CTOOL_C_INITIALIZER_LIST &&
               initializer->kind != CTOOL_C_INITIALIZER_STRING)))) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context), "frozen block binding is invalid");
        }
    }
    {
        ctool_arena_t *arena = ctool_job_arena(context->job);
        ctool_arena_mark_t ownership_mark = ctool_arena_mark(arena);
        ctool_u32 *owners = (ctool_u32 *)0;
        cfront_initializer_domain_t *storage_domains = (cfront_initializer_domain_t *)0;
        ctool_u32 *expression_limits = (ctool_u32 *)0;
        ctool_bool ownership_valid = CTOOL_TRUE;
        ctool_status_t rewind_status;
        status = cfront_alloc_array(context, context->initializers.count,
                                    (ctool_u32)sizeof(*owners), (void **)&owners);
        if (status == CTOOL_OK) {
            status =
                cfront_alloc_array(context, context->initializers.count,
                                   (ctool_u32)sizeof(*storage_domains), (void **)&storage_domains);
        }
        if (status == CTOOL_OK) {
            status = cfront_alloc_array(context, context->initializers.count,
                                        (ctool_u32)sizeof(*expression_limits),
                                        (void **)&expression_limits);
        }
        for (index = 0u; status == CTOOL_OK && ownership_valid == CTOOL_TRUE &&
                         index < context->initializers.count;
             index++) {
            const ctool_c_initializer_t *initializer = &initializers[index];
            ctool_u32 child_offset;
            if (initializer->kind != CTOOL_C_INITIALIZER_LIST) {
                continue;
            }
            for (child_offset = 0u; child_offset < initializer->element_count; child_offset++) {
                ctool_u32 child =
                    initializer_elements[initializer->first_element + child_offset].initializer;
                if (child >= context->initializers.count || owners[child] != 0u) {
                    ownership_valid = CTOOL_FALSE;
                    break;
                }
                owners[child] = 1u;
            }
        }
        for (index = 0u; status == CTOOL_OK && ownership_valid == CTOOL_TRUE &&
                         index < context->object_definitions.count;
             index++) {
            ctool_u32 root = object_definitions[index].initializer;
            if (root >= context->initializers.count || owners[root] != 0u) {
                ownership_valid = CTOOL_FALSE;
                break;
            }
            owners[root] = 1u;
            storage_domains[root] = CFRONT_INITIALIZER_DOMAIN_STATIC;
        }
        for (index = 0u; status == CTOOL_OK && ownership_valid == CTOOL_TRUE &&
                         index < context->block_bindings.count;
             index++) {
            ctool_u32 root = block_bindings[index].initializer;
            if (root == CTOOL_C_AST_NONE) {
                continue;
            }
            if (root >= context->initializers.count || owners[root] != 0u) {
                ownership_valid = CTOOL_FALSE;
                break;
            }
            owners[root] = 1u;
            storage_domains[root] = block_bindings[index].storage == CTOOL_C_STORAGE_STATIC
                                        ? CFRONT_INITIALIZER_DOMAIN_STATIC
                                        : CFRONT_INITIALIZER_DOMAIN_AUTOMATIC;
        }
        for (index = 0u; status == CTOOL_OK && ownership_valid == CTOOL_TRUE &&
                         index < context->expressions.count;
             index++) {
            ctool_u32 root;
            if (expressions[index].kind != CTOOL_C_EXPRESSION_COMPOUND_LITERAL) {
                continue;
            }
            root = expressions[index].reference;
            if (root >= context->initializers.count || owners[root] != 0u ||
                index == CFRONT_U32_MAX) {
                ownership_valid = CTOOL_FALSE;
                break;
            }
            owners[root] = 1u;
            storage_domains[root] = CFRONT_INITIALIZER_DOMAIN_AUTOMATIC;
            expression_limits[root] = index + 1u;
        }
        for (index = context->initializers.count;
             status == CTOOL_OK && ownership_valid == CTOOL_TRUE && index != 0u;) {
            const ctool_c_initializer_t *initializer;
            ctool_u32 child_offset;
            index--;
            initializer = &initializers[index];
            if (storage_domains[index] == CFRONT_INITIALIZER_DOMAIN_NONE) {
                ownership_valid = CTOOL_FALSE;
                break;
            }
            if ((storage_domains[index] == CFRONT_INITIALIZER_DOMAIN_AUTOMATIC &&
                 initializer->kind != CTOOL_C_INITIALIZER_EXPRESSION &&
                 initializer->kind != CTOOL_C_INITIALIZER_LIST &&
                 initializer->kind != CTOOL_C_INITIALIZER_STRING) ||
                (storage_domains[index] == CFRONT_INITIALIZER_DOMAIN_STATIC &&
                 initializer->kind != CTOOL_C_INITIALIZER_ZERO &&
                 initializer->kind != CTOOL_C_INITIALIZER_INTEGER &&
                 initializer->kind != CTOOL_C_INITIALIZER_FLOATING &&
                 initializer->kind != CTOOL_C_INITIALIZER_STRING &&
                 initializer->kind != CTOOL_C_INITIALIZER_ADDRESS &&
                 initializer->kind != CTOOL_C_INITIALIZER_LIST)) {
                ownership_valid = CTOOL_FALSE;
                break;
            }
            if (expression_limits[index] != 0u &&
                initializer->kind == CTOOL_C_INITIALIZER_EXPRESSION &&
                initializer->expression >= expression_limits[index] - 1u) {
                ownership_valid = CTOOL_FALSE;
                break;
            }
            if (initializer->kind != CTOOL_C_INITIALIZER_LIST) {
                continue;
            }
            for (child_offset = 0u; child_offset < initializer->element_count; child_offset++) {
                ctool_u32 child =
                    initializer_elements[initializer->first_element + child_offset].initializer;
                if (child >= index || storage_domains[child] != CFRONT_INITIALIZER_DOMAIN_NONE) {
                    ownership_valid = CTOOL_FALSE;
                    break;
                }
                storage_domains[child] = storage_domains[index];
                expression_limits[child] = expression_limits[index];
            }
        }
        for (index = 0u; status == CTOOL_OK && ownership_valid == CTOOL_TRUE &&
                         index < context->initializers.count;
             index++) {
            if (owners[index] != 1u) {
                ownership_valid = CTOOL_FALSE;
            }
        }
        rewind_status = ctool_arena_rewind(arena, ownership_mark);
        if (rewind_status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "initializer ownership scratch rewind failed");
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (ownership_valid == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen initializers do not form an owned forest");
        }
    }
    for (index = 0u; index < context->statements.count; index++) {
        const ctool_c_statement_t *statement = &statements[index];
        ctool_bool control_fields_none = statement->initializer_statement == CTOOL_C_AST_NONE &&
                                                 statement->condition == CTOOL_C_AST_NONE &&
                                                 statement->iteration == CTOOL_C_AST_NONE &&
                                                 statement->body == CTOOL_C_AST_NONE &&
                                                 statement->else_body == CTOOL_C_AST_NONE
                                             ? CTOOL_TRUE
                                             : CTOOL_FALSE;
        if (((statement->kind == CTOOL_C_STATEMENT_LABEL ||
              statement->kind == CTOOL_C_STATEMENT_GOTO) &&
             statement->label >= context->labels.count) ||
            ((statement->kind != CTOOL_C_STATEMENT_LABEL &&
              statement->kind != CTOOL_C_STATEMENT_GOTO) &&
             statement->label != CTOOL_C_AST_NONE)) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen statement label reference is invalid");
        }
        if ((statement->kind == CTOOL_C_STATEMENT_ASSEMBLY &&
             statement->assembly >= context->assemblies.count) ||
            (statement->kind != CTOOL_C_STATEMENT_ASSEMBLY &&
             statement->assembly != CTOOL_C_AST_NONE)) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen statement assembly reference is invalid");
        }
        if (statement->kind == CTOOL_C_STATEMENT_COMPOUND) {
            ctool_u32 child_index;
            if (statement->expression != CTOOL_C_AST_NONE ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u || control_fields_none == CTOOL_FALSE ||
                statement->first_child > context->statement_children.count ||
                statement->child_count >
                    context->statement_children.count - statement->first_child) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen statement child slice is invalid");
            }
            for (child_index = 0u; child_index < statement->child_count; child_index++) {
                if (statement_children[statement->first_child + child_index] >= index) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen statements are not in postorder");
                }
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_EXPRESSION) {
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u || control_fields_none == CTOOL_FALSE ||
                (statement->expression != CTOOL_C_AST_NONE &&
                 statement->expression >= context->expressions.count)) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen expression statement is invalid");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_DECLARATION) {
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->expression != CTOOL_C_AST_NONE || control_fields_none == CTOOL_FALSE ||
                statement->first_block_binding > context->block_bindings.count ||
                statement->block_binding_count >
                    context->block_bindings.count - statement->first_block_binding) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen block declaration statement is invalid");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_RETURN) {
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u || control_fields_none == CTOOL_FALSE ||
                (statement->expression != CTOOL_C_AST_NONE &&
                 statement->expression >= context->expressions.count)) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen return statement is invalid");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_FOR) {
            ctool_bool initializer_valid = CTOOL_TRUE;
            if (statement->initializer_statement != CTOOL_C_AST_NONE) {
                const ctool_c_statement_t *initializer_statement;
                if (statement->initializer_statement >= index) {
                    initializer_valid = CTOOL_FALSE;
                } else {
                    initializer_statement = &statements[statement->initializer_statement];
                    if ((initializer_statement->kind != CTOOL_C_STATEMENT_EXPRESSION &&
                         initializer_statement->kind != CTOOL_C_STATEMENT_DECLARATION) ||
                        (initializer_statement->kind == CTOOL_C_STATEMENT_EXPRESSION &&
                         initializer_statement->expression == CTOOL_C_AST_NONE)) {
                        initializer_valid = CTOOL_FALSE;
                    }
                }
            }
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->expression != CTOOL_C_AST_NONE ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u || statement->else_body != CTOOL_C_AST_NONE ||
                initializer_valid == CTOOL_FALSE ||
                (statement->condition != CTOOL_C_AST_NONE &&
                 statement->condition >= context->expressions.count) ||
                (statement->iteration != CTOOL_C_AST_NONE &&
                 statement->iteration >= context->expressions.count) ||
                statement->body >= index ||
                statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context), "frozen for statement is invalid");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_IF) {
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->expression != CTOOL_C_AST_NONE ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u ||
                statement->initializer_statement != CTOOL_C_AST_NONE ||
                statement->iteration != CTOOL_C_AST_NONE ||
                statement->condition == CTOOL_C_AST_NONE ||
                statement->condition >= context->expressions.count || statement->body >= index ||
                statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION ||
                (statement->else_body != CTOOL_C_AST_NONE &&
                 (statement->else_body >= index ||
                  statements[statement->else_body].kind == CTOOL_C_STATEMENT_DECLARATION))) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context), "frozen if statement is invalid");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_WHILE ||
                   statement->kind == CTOOL_C_STATEMENT_DO) {
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->expression != CTOOL_C_AST_NONE ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u ||
                statement->initializer_statement != CTOOL_C_AST_NONE ||
                statement->iteration != CTOOL_C_AST_NONE ||
                statement->else_body != CTOOL_C_AST_NONE ||
                statement->condition == CTOOL_C_AST_NONE ||
                statement->condition >= context->expressions.count || statement->body >= index ||
                statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                    statement->kind == CTOOL_C_STATEMENT_WHILE ? "frozen while statement is invalid"
                                                               : "frozen do statement is invalid");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_SWITCH) {
            cfront_integer_type_t controlling_integer;
            ctool_bool condition_is_integer = CTOOL_FALSE;
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->expression != CTOOL_C_AST_NONE ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u ||
                statement->initializer_statement != CTOOL_C_AST_NONE ||
                statement->iteration != CTOOL_C_AST_NONE ||
                statement->else_body != CTOOL_C_AST_NONE ||
                statement->condition == CTOOL_C_AST_NONE ||
                statement->condition >= context->expressions.count || statement->body >= index ||
                statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen switch statement is invalid");
            }
            status = cfront_integer_type(context, expressions[statement->condition].type,
                                         &controlling_integer, &condition_is_integer);
            if (status != CTOOL_OK || condition_is_integer == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen switch condition type is not integer");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_CASE) {
            cfront_integer_type_t case_integer;
            ctool_bool case_is_integer = CTOOL_FALSE;
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u ||
                statement->initializer_statement != CTOOL_C_AST_NONE ||
                statement->condition != CTOOL_C_AST_NONE ||
                statement->iteration != CTOOL_C_AST_NONE ||
                statement->else_body != CTOOL_C_AST_NONE ||
                statement->expression >= context->expressions.count ||
                expressions[statement->expression].kind != CTOOL_C_EXPRESSION_INTEGER_CONSTANT ||
                statement->body >= index ||
                statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen case statement is invalid");
            }
            status = cfront_integer_type(context, expressions[statement->expression].type,
                                         &case_integer, &case_is_integer);
            if (status != CTOOL_OK || case_is_integer == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen case value type is not integer");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_DEFAULT) {
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->expression != CTOOL_C_AST_NONE ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u ||
                statement->initializer_statement != CTOOL_C_AST_NONE ||
                statement->condition != CTOOL_C_AST_NONE ||
                statement->iteration != CTOOL_C_AST_NONE ||
                statement->else_body != CTOOL_C_AST_NONE || statement->body >= index ||
                statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen default statement is invalid");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_BREAK ||
                   statement->kind == CTOOL_C_STATEMENT_CONTINUE) {
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->expression != CTOOL_C_AST_NONE ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u || control_fields_none == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen control jump statement is invalid");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_LABEL) {
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->expression != CTOOL_C_AST_NONE ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u ||
                statement->initializer_statement != CTOOL_C_AST_NONE ||
                statement->condition != CTOOL_C_AST_NONE ||
                statement->iteration != CTOOL_C_AST_NONE ||
                statement->else_body != CTOOL_C_AST_NONE || statement->body >= index ||
                statements[statement->body].kind == CTOOL_C_STATEMENT_DECLARATION ||
                labels[statement->label].statement != index) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen label statement is invalid");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_GOTO) {
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->expression != CTOOL_C_AST_NONE ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u || control_fields_none == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen goto statement is invalid");
            }
        } else if (statement->kind == CTOOL_C_STATEMENT_ASSEMBLY) {
            if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
                statement->expression != CTOOL_C_AST_NONE ||
                statement->first_block_binding != CTOOL_C_AST_NONE ||
                statement->block_binding_count != 0u || control_fields_none == CTOOL_FALSE ||
                statement->assembly != statement_assembly_cursor) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen inline assembly statement is invalid");
            }
            statement_assembly_cursor++;
        } else {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context), "frozen statement kind is invalid");
        }
    }
    if (statement_assembly_cursor != context->assemblies.count) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   cfront_peek(context),
                                   "frozen inline assembly statements are not in source order");
    }
    for (index = 0u; index < context->expressions.count; index++) {
        const ctool_c_expression_t *expression = &expressions[index];
        ctool_u32 child_index;
        if (expression->type >= context->types.count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context), "frozen expression type is invalid");
        }
        if ((expression->first_block_binding == CTOOL_C_AST_NONE &&
             (expression->block_binding_count != 0u ||
              expression->block_binding_child_offset != 0u)) ||
            (expression->first_block_binding != CTOOL_C_AST_NONE &&
             (expression->block_binding_count == 0u ||
              expression->first_block_binding > context->block_bindings.count ||
              expression->block_binding_count >
                  context->block_bindings.count - expression->first_block_binding ||
              expression->block_binding_child_offset > expression->child_count))) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen expression block-binding slice is invalid");
        }
        if (expression->first_block_binding != CTOOL_C_AST_NONE) {
            ctool_u32 binding_offset;
            for (binding_offset = 0u; binding_offset < expression->block_binding_count;
                 binding_offset++) {
                const ctool_c_block_binding_t *binding =
                    &block_bindings[expression->first_block_binding + binding_offset];
                if ((binding->kind != CTOOL_C_BINDING_ENUMERATOR &&
                     (binding->kind != CTOOL_C_BINDING_FUNCTION ||
                      binding->implicit_function_declaration != CTOOL_TRUE)) ||
                    binding->activation_expression != index ||
                    binding->activation_initializer != CTOOL_C_AST_NONE) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                        cfront_peek(context),
                        "frozen expression block-binding ownership is invalid");
                }
            }
        }
        if (expression->kind == CTOOL_C_EXPRESSION_IDENTIFIER &&
            expression->reference >= context->bindings.count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen identifier reference is invalid");
        }
        if (expression->kind == CTOOL_C_EXPRESSION_PARAMETER &&
            expression->reference >= context->parameters.count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen parameter reference is invalid");
        }
        if (expression->kind == CTOOL_C_EXPRESSION_BLOCK_BINDING &&
            expression->reference >= context->block_bindings.count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen block-binding reference is invalid");
        }
        if (expression->kind == CTOOL_C_EXPRESSION_MEMBER &&
            expression->reference >= context->members.count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context), "frozen member reference is invalid");
        }
        if (expression->kind == CTOOL_C_EXPRESSION_COMPOUND_LITERAL &&
            expression->reference >= context->initializers.count) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       cfront_peek(context),
                                       "frozen compound-literal initializer reference is invalid");
        }
        if (expression->child_count != 0u) {
            if (expression->first_child > context->expression_children.count ||
                expression->child_count >
                    context->expression_children.count - expression->first_child) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen expression child slice is invalid");
            }
            for (child_index = 0u; child_index < expression->child_count; child_index++) {
                if (expression_children[expression->first_child + child_index] >= index) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen expressions are not in postorder");
                }
            }
        }
        if (expression->conversion == CTOOL_C_CONVERSION_COMPATIBILITY_POINTER) {
            ctool_bool compatibility_pointer = CTOOL_FALSE;
            ctool_u32 child = expression->child_count == 1u
                                  ? expression_children[expression->first_child]
                                  : CTOOL_C_AST_NONE;
            if (context->request->compatibility_pointer_conversions == CTOOL_FALSE ||
                child >= index ||
                (expression->kind != CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION &&
                 expression->kind != CTOOL_C_EXPRESSION_CAST)) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen compatibility pointer conversion is invalid");
            }
            status = cfront_compatibility_pointer_conversion_is_valid(
                context, expressions[child].type, expression->type, &compatibility_pointer);
            if (status != CTOOL_OK || compatibility_pointer == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen compatibility pointer types are invalid");
            }
        }
        switch (expression->kind) {
            case CTOOL_C_EXPRESSION_IDENTIFIER:
            case CTOOL_C_EXPRESSION_PARAMETER:
            case CTOOL_C_EXPRESSION_BLOCK_BINDING:
                if (expression->child_count != 0u || expression->first_child != CTOOL_C_AST_NONE ||
                    expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type != CTOOL_C_TYPE_NONE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen binding expression is invalid");
                }
                break;
            case CTOOL_C_EXPRESSION_STRING:
            case CTOOL_C_EXPRESSION_INTEGER_CONSTANT:
            case CTOOL_C_EXPRESSION_FLOATING_CONSTANT:
                if (expression->child_count != 0u || expression->first_child != CTOOL_C_AST_NONE ||
                    expression->reference != CTOOL_C_AST_NONE ||
                    expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type != CTOOL_C_TYPE_NONE ||
                    (expression->kind != CTOOL_C_EXPRESSION_FLOATING_CONSTANT &&
                     expression->floating_high_bits != 0u)) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen literal expression is invalid");
                }
                if (expression->kind == CTOOL_C_EXPRESSION_FLOATING_CONSTANT) {
                    ctool_c_type_node_t floating_type;
                    ctool_u32 floating_base;
                    ctool_u32 floating_qualifiers;
                    status = cfront_underlying_type(context, expression->type, &floating_base,
                                                    &floating_qualifiers, &floating_type);
                    (void)floating_base;
                    (void)floating_qualifiers;
                    if (status != CTOOL_OK ||
                        (floating_type.kind != CTOOL_C_TYPE_FLOAT &&
                         floating_type.kind != CTOOL_C_TYPE_DOUBLE &&
                         floating_type.kind != CTOOL_C_TYPE_LONG_DOUBLE) ||
                        (floating_type.kind != CTOOL_C_TYPE_LONG_DOUBLE &&
                         expression->floating_high_bits != 0u) ||
                        (floating_type.kind == CTOOL_C_TYPE_LONG_DOUBLE &&
                         cfront_decode_static_long_double_payload(
                             expression->integer_bits, expression->floating_high_bits,
                             (cfront_static_long_double_decoded_t *)0) == CTOOL_FALSE)) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                            cfront_peek(context), "frozen floating literal type is invalid");
                    }
                }
                break;
            case CTOOL_C_EXPRESSION_COMPOUND_LITERAL: {
                const ctool_c_initializer_t *initializer =
                    expression->reference < context->initializers.count
                        ? &initializers[expression->reference]
                        : (const ctool_c_initializer_t *)0;
                ctool_bool complete = CTOOL_FALSE;
                status = cfront_type_is_complete_object_now(context, expression->type, &complete);
                if (status != CTOOL_OK || complete == CTOOL_FALSE ||
                    initializer == (const ctool_c_initializer_t *)0 ||
                    initializer->type != expression->type ||
                    (initializer->kind != CTOOL_C_INITIALIZER_EXPRESSION &&
                     initializer->kind != CTOOL_C_INITIALIZER_STRING &&
                     initializer->kind != CTOOL_C_INITIALIZER_LIST) ||
                    expression->child_count != 0u || expression->first_child != CTOOL_C_AST_NONE ||
                    expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type != CTOOL_C_TYPE_NONE ||
                    expression->integer_bits != 0u ||
                    expression->string_bytes.data != (const ctool_u8 *)0 ||
                    expression->string_bytes.size != 0u) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen compound-literal expression is invalid");
                }
                break;
            }
            case CTOOL_C_EXPRESSION_VARIADIC_START:
            case CTOOL_C_EXPRESSION_VARIADIC_ARGUMENT:
            case CTOOL_C_EXPRESSION_VARIADIC_COPY:
            case CTOOL_C_EXPRESSION_VARIADIC_END: {
                ctool_c_type_node_t result;
                ctool_u32 result_base;
                ctool_u32 result_qualifiers;
                ctool_u32 expected_children =
                    expression->kind == CTOOL_C_EXPRESSION_VARIADIC_START ||
                            expression->kind == CTOOL_C_EXPRESSION_VARIADIC_COPY
                        ? 2u
                        : 1u;
                status = cfront_underlying_type(context, expression->type, &result_base,
                                                &result_qualifiers, &result);
                (void)result_base;
                (void)result_qualifiers;
                if (status != CTOOL_OK || expression->child_count != expected_children ||
                    expression->reference != CTOOL_C_AST_NONE ||
                    expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type != CTOOL_C_TYPE_NONE ||
                    expression->integer_bits != 0u ||
                    expression->string_bytes.data != (const ctool_u8 *)0 ||
                    expression->string_bytes.size != 0u ||
                    ((expression->kind == CTOOL_C_EXPRESSION_VARIADIC_ARGUMENT) !=
                     (result.kind != CTOOL_C_TYPE_VOID))) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen variadic builtin expression is invalid");
                }
                break;
            }
            case CTOOL_C_EXPRESSION_ATOMIC_LOAD:
            case CTOOL_C_EXPRESSION_ATOMIC_STORE:
            case CTOOL_C_EXPRESSION_ATOMIC_EXCHANGE:
            case CTOOL_C_EXPRESSION_ATOMIC_FETCH_ADD:
            case CTOOL_C_EXPRESSION_ATOMIC_FETCH_OR: {
                const ctool_u32 expected_children =
                    expression->kind == CTOOL_C_EXPRESSION_ATOMIC_LOAD ? 1u : 2u;
                const ctool_u32 pointer_child = expression->child_count == expected_children
                                                    ? expression_children[expression->first_child]
                                                    : CTOOL_C_AST_NONE;
                const ctool_u32 value_child =
                    expression->kind == CTOOL_C_EXPRESSION_ATOMIC_LOAD ||
                            expression->child_count != expected_children
                        ? CTOOL_C_AST_NONE
                        : expression_children[expression->first_child + 1u];
                ctool_c_type_node_t pointer_node;
                ctool_c_type_node_t object_node;
                ctool_c_type_node_t result_node;
                cfront_integer_type_t object_integer;
                ctool_u32 pointer_base;
                ctool_u32 pointer_qualifiers;
                ctool_u32 object_base;
                ctool_u32 object_qualifiers;
                ctool_u32 result_base;
                ctool_u32 result_qualifiers;
                ctool_bool object_is_integer = CTOOL_FALSE;
                ctool_bool type_matches = CTOOL_FALSE;
                ctool_bool value_matches = CTOOL_FALSE;
                if (expression->child_count != expected_children ||
                    expression->reference != CTOOL_C_AST_NONE ||
                    expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type != CTOOL_C_TYPE_NONE ||
                    expression->semantic_flags != 0u || expression->integer_bits > 5u ||
                    cfront_atomic_order_valid(expression->kind,
                                              (ctool_u32)expression->integer_bits) == CTOOL_FALSE ||
                    expression->string_bytes.data != (const ctool_u8 *)0 ||
                    expression->string_bytes.size != 0u || pointer_child >= index) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen atomic builtin expression is invalid");
                }
                status = cfront_underlying_type(context, expressions[pointer_child].type,
                                                &pointer_base, &pointer_qualifiers, &pointer_node);
                (void)pointer_base;
                (void)pointer_qualifiers;
                if (status == CTOOL_OK && pointer_node.kind == CTOOL_C_TYPE_POINTER) {
                    status = cfront_underlying_type(context, pointer_node.referenced_type,
                                                    &object_base, &object_qualifiers, &object_node);
                }
                if (status == CTOOL_OK && pointer_node.kind == CTOOL_C_TYPE_POINTER) {
                    object_qualifiers |= object_node.qualifiers;
                    status = cfront_integer_type(context, object_base, &object_integer,
                                                 &object_is_integer);
                }
                if (status == CTOOL_OK) {
                    status = cfront_underlying_type(context, expression->type, &result_base,
                                                    &result_qualifiers, &result_node);
                }
                (void)result_base;
                (void)result_qualifiers;
                if (status == CTOOL_OK && expression->kind != CTOOL_C_EXPRESSION_ATOMIC_STORE) {
                    status =
                        cfront_types_same(context, expression->type, object_base, &type_matches);
                } else if (status == CTOOL_OK) {
                    type_matches = result_node.kind == CTOOL_C_TYPE_VOID ? CTOOL_TRUE : CTOOL_FALSE;
                }
                if (status == CTOOL_OK && value_child != CTOOL_C_AST_NONE && value_child < index) {
                    status = cfront_types_same(context, expressions[value_child].type, object_base,
                                               &value_matches);
                } else if (status == CTOOL_OK && value_child == CTOOL_C_AST_NONE) {
                    value_matches = CTOOL_TRUE;
                }
                if (status != CTOOL_OK || pointer_node.kind != CTOOL_C_TYPE_POINTER ||
                    object_is_integer == CTOOL_FALSE ||
                    (object_integer.width != 1u && object_integer.width != 8u &&
                     object_integer.width != 16u && object_integer.width != 32u) ||
                    ((expression->kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_ADD ||
                      expression->kind == CTOOL_C_EXPRESSION_ATOMIC_FETCH_OR) &&
                     object_node.kind == CTOOL_C_TYPE_BOOL) ||
                    (expression->kind != CTOOL_C_EXPRESSION_ATOMIC_LOAD &&
                     (object_qualifiers & CTOOL_C_QUAL_CONST) != 0u) ||
                    type_matches == CTOOL_FALSE || value_matches == CTOOL_FALSE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen atomic builtin type contract is invalid");
                }
                break;
            }
            case CTOOL_C_EXPRESSION_CALL:
                if (expression->child_count == 0u || expression->reference != CTOOL_C_AST_NONE ||
                    expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type != CTOOL_C_TYPE_NONE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen call expression is invalid");
                }
                break;
            case CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION:
                if (expression->child_count != 1u ||
                    cfront_frozen_conversion_reference_is_valid(context, index, expression,
                                                                expressions, expression_children,
                                                                members) == CTOOL_FALSE ||
                    expression->conversion == CTOOL_C_CONVERSION_NONE ||
                    expression->conversion > CTOOL_C_CONVERSION_COMPATIBILITY_POINTER ||
                    expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
                    expression->computation_type != CTOOL_C_TYPE_NONE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen implicit conversion is invalid");
                }
                break;
            case CTOOL_C_EXPRESSION_UNARY:
                if (expression->child_count != 1u || expression->reference != CTOOL_C_AST_NONE ||
                    expression->operation < CTOOL_C_EXPRESSION_OPERATOR_UNARY_PLUS ||
                    expression->operation > CTOOL_C_EXPRESSION_OPERATOR_DEREFERENCE ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type != CTOOL_C_TYPE_NONE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen unary expression is invalid");
                }
                break;
            case CTOOL_C_EXPRESSION_CAST:
                if (expression->child_count != 1u || expression->reference != CTOOL_C_AST_NONE ||
                    expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
                    (expression->conversion != CTOOL_C_CONVERSION_NONE &&
                     expression->conversion != CTOOL_C_CONVERSION_COMPATIBILITY_POINTER) ||
                    expression->computation_type != CTOOL_C_TYPE_NONE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen cast expression is invalid");
                }
                break;
            case CTOOL_C_EXPRESSION_MEMBER: {
                ctool_c_record_member_t member;
                ctool_c_type_node_t record;
                ctool_c_type_node_t member_node;
                ctool_c_type_node_t result_node;
                ctool_u32 child;
                ctool_u32 record_base;
                ctool_u32 record_qualifiers;
                ctool_u32 member_base;
                ctool_u32 member_qualifiers;
                ctool_u32 result_base;
                ctool_u32 result_qualifiers;
                if (expression->child_count != 1u ||
                    expression->reference >= context->members.count ||
                    expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type != CTOOL_C_TYPE_NONE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen member expression is invalid");
                }
                child = expression_children[expression->first_child];
                if (child >= index ||
                    cfront_vector_get(&context->members, expression->reference, &member) !=
                        CTOOL_OK ||
                    cfront_underlying_type(context, expressions[child].type, &record_base,
                                           &record_qualifiers, &record) != CTOOL_OK ||
                    cfront_underlying_type(context, member.type, &member_base, &member_qualifiers,
                                           &member_node) != CTOOL_OK ||
                    cfront_underlying_type(context, expression->type, &result_base,
                                           &result_qualifiers, &result_node) != CTOOL_OK ||
                    record.kind != CTOOL_C_TYPE_RECORD ||
                    expression->reference < record.first_member ||
                    expression->reference - record.first_member >= record.member_count ||
                    result_base != member_base ||
                    result_qualifiers !=
                        (member_qualifiers | record_qualifiers | record.qualifiers)) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen member is not owned by its operand record");
                }
                break;
            }
            case CTOOL_C_EXPRESSION_BINARY:
                if (expression->child_count != 2u || expression->reference != CTOOL_C_AST_NONE ||
                    ((expression->operation < CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY ||
                      expression->operation > CTOOL_C_EXPRESSION_OPERATOR_LOGICAL_OR) &&
                     expression->operation != CTOOL_C_EXPRESSION_OPERATOR_COMMA) ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type != CTOOL_C_TYPE_NONE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen binary expression is invalid");
                }
                break;
            case CTOOL_C_EXPRESSION_CONDITIONAL:
                if (expression->child_count != 3u || expression->reference != CTOOL_C_AST_NONE ||
                    expression->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type != CTOOL_C_TYPE_NONE) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen conditional expression is invalid");
                }
                break;
            case CTOOL_C_EXPRESSION_ASSIGNMENT:
                if (expression->child_count != 2u || expression->reference != CTOOL_C_AST_NONE ||
                    (expression->operation != CTOOL_C_EXPRESSION_OPERATOR_ASSIGN &&
                     (expression->operation < CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY_ASSIGN ||
                      expression->operation > CTOOL_C_EXPRESSION_OPERATOR_BITWISE_OR_ASSIGN)) ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type >= context->types.count ||
                    (expression->operation == CTOOL_C_EXPRESSION_OPERATOR_ASSIGN &&
                     expression->computation_type != expression->type)) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen assignment expression is invalid");
                }
                break;
            case CTOOL_C_EXPRESSION_UPDATE:
                if (expression->child_count != 1u || expression->reference != CTOOL_C_AST_NONE ||
                    expression->operation < CTOOL_C_EXPRESSION_OPERATOR_PREFIX_INCREMENT ||
                    expression->operation > CTOOL_C_EXPRESSION_OPERATOR_POSTFIX_DECREMENT ||
                    expression->conversion != CTOOL_C_CONVERSION_NONE ||
                    expression->computation_type >= context->types.count) {
                    return cfront_emit_failure(context, CTOOL_ERR_INTERNAL,
                                               CTOOL_C_PARSE_DIAG_INTERNAL, cfront_peek(context),
                                               "frozen update expression is invalid");
                }
                break;
            default:
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           cfront_peek(context),
                                           "frozen expression kind is invalid");
        }
    }
    if (context->tape->token_count != 0u) {
        status = cfront_copy_location_owned(context, &context->tape->tokens[0].location,
                                            &unit->graph.location);
        if (status == CTOOL_OK) {
            status =
                cfront_copy_location_owned(context, &context->tape->tokens[0].physical_location,
                                           &unit->graph.physical_location);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    unit->graph.types = types;
    unit->graph.type_count = context->types.count;
    unit->graph.members = members;
    unit->graph.member_count = context->members.count;
    unit->graph.parameter_types = parameter_types;
    unit->graph.parameter_type_count = context->parameter_types.count;
    unit->bindings = bindings;
    unit->binding_count = context->bindings.count;
    unit->tags = tags;
    unit->tag_count = context->tags.count;
    unit->parameters = parameters;
    unit->parameter_count = context->parameters.count;
    unit->object_definitions = object_definitions;
    unit->object_definition_count = context->object_definitions.count;
    unit->block_bindings = block_bindings;
    unit->block_binding_count = context->block_bindings.count;
    unit->initializers = initializers;
    unit->initializer_count = context->initializers.count;
    unit->initializer_elements = initializer_elements;
    unit->initializer_element_count = context->initializer_elements.count;
    unit->labels = labels;
    unit->label_count = context->labels.count;
    unit->function_definitions = function_definitions;
    unit->function_definition_count = context->function_definitions.count;
    unit->statements = statements;
    unit->statement_count = context->statements.count;
    unit->statement_children = statement_children;
    unit->statement_child_count = context->statement_children.count;
    unit->assemblies = assemblies;
    unit->assembly_count = context->assemblies.count;
    unit->file_assemblies = file_assemblies;
    unit->file_assembly_count = context->file_assemblies.count;
    unit->assembly_operands = assembly_operands;
    unit->assembly_operand_count = context->assembly_operands.count;
    unit->expressions = expressions;
    unit->expression_count = context->expressions.count;
    unit->expression_children = expression_children;
    unit->expression_child_count = context->expression_children.count;
    return CTOOL_OK;
}
