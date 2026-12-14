/**
 * @file cupidc_emit.cc
 * @brief Emit an i386 ELF object from CupidC IR.
 *
 * Creates the emitter context and assembles the output sections, symbols,
 * and relocations through the shared ELF writer.
 */

#include "cupidc_emit_internal.h"

void cemit_zero(void *destination, ctool_u32 size) {
    ctool_u8 *bytes = (ctool_u8 *)destination;
    ctool_u32 index;
    for (index = 0u; index < size; index++) {
        bytes[index] = 0u;
    }
}

ctool_bool cemit_add_overflows(ctool_u32 left, ctool_u32 right) {
    return left > 0xffffffffu - right ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool cemit_multiply_overflows(ctool_u32 left, ctool_u32 right) {
    return left != 0u && right > 0xffffffffu / left ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool cemit_power_of_two(ctool_u32 value) {
    return value != 0u && (value & (value - 1u)) == 0u ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool cemit_strings_equal(ctool_string_t left, ctool_string_t right) {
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

ctool_status_t cemit_align_value(ctool_u32 value, ctool_u32 alignment,
                                        ctool_u32 *aligned_out) {
    ctool_u32 padding;
    if (aligned_out == (ctool_u32 *)0 || cemit_power_of_two(alignment) == CTOOL_FALSE) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    padding = (0u - value) & (alignment - 1u);
    if (cemit_add_overflows(value, padding) == CTOOL_TRUE) {
        return CTOOL_ERR_OVERFLOW;
    }
    *aligned_out = value + padding;
    return CTOOL_OK;
}

ctool_status_t cemit_emit_failure(cemit_context_t *context, ctool_status_t status,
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

ctool_status_t cemit_invalid_unit(cemit_context_t *context,
                                         const ctool_c_pp_location_t *location) {
    return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT, location,
                              "CupidC object emission received an invalid translation unit");
}

ctool_status_t cemit_alloc_array(cemit_context_t *context, ctool_u32 count,
                                        ctool_u32 element_size, void **array_out) {
    *array_out = (void *)0;
    if (count == 0u) {
        return CTOOL_OK;
    }
    return ctool_arena_alloc_zero(context->arena, count, element_size, (ctool_u32)sizeof(void *),
                                  array_out);
}

static ctool_status_t cemit_validate_unit_shape(cemit_context_t *context) {
    const ctool_c_translation_unit_t *unit = context->unit;
    ctool_u32 binding;
    if ((unit->graph.type_count != 0u && unit->graph.types == (const ctool_c_type_node_t *)0) ||
        (unit->graph.member_count != 0u &&
         unit->graph.members == (const ctool_c_record_member_t *)0) ||
        (unit->layout.type_count != unit->graph.type_count) ||
        (unit->layout.member_count != unit->graph.member_count) ||
        (unit->layout.type_count != 0u && unit->layout.types == (const ctool_c_type_layout_t *)0) ||
        (unit->layout.member_count != 0u &&
         unit->layout.members == (const ctool_c_member_layout_t *)0) ||
        (unit->binding_count != 0u && unit->bindings == (const ctool_c_binding_t *)0) ||
        (unit->block_binding_count != 0u &&
         unit->block_bindings == (const ctool_c_block_binding_t *)0) ||
        (unit->object_definition_count != 0u &&
         unit->object_definitions == (const ctool_c_object_definition_t *)0) ||
        (unit->initializer_count != 0u && unit->initializers == (const ctool_c_initializer_t *)0) ||
        (unit->initializer_element_count != 0u &&
         unit->initializer_elements == (const ctool_c_initializer_element_t *)0) ||
        (unit->expression_count != 0u && unit->expressions == (const ctool_c_expression_t *)0) ||
        (unit->assembly_count != 0u && unit->assemblies == (const ctool_c_assembly_t *)0) ||
        (unit->file_assembly_count == 0u) !=
            (unit->file_assemblies == (const ctool_c_assembly_t *)0) ||
        (unit->assembly_operand_count != 0u &&
         unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) ||
        (unit->function_definition_count != 0u &&
         unit->function_definitions == (const ctool_c_function_definition_t *)0)) {
        return cemit_invalid_unit(context, (const ctool_c_pp_location_t *)0);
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
             cemit_binding_has_function_definition(unit, binding) == CTOOL_FALSE) ||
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
            return cemit_invalid_unit(context, &candidate->location);
        }
    }
    return CTOOL_OK;
}

static ctool_bool cemit_has_binding_text_relocation(ctool_c_ir_instruction_kind_t kind) {
    return kind == CTOOL_C_IR_INSTRUCTION_CALL_DIRECT ||
                   kind == CTOOL_C_IR_INSTRUCTION_FILE_ADDRESS ||
                   kind == CTOOL_C_IR_INSTRUCTION_FUNCTION_ADDRESS
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_inline_can_be_omitted(const cemit_context_t *context,
                                             const ctool_c_function_definition_t *definition,
                                             const ctool_c_binding_t *binding) {
    /* Assembly templates can name symbols outside the typed C references. */
    return context->unit->assembly_count == 0u && context->unit->file_assembly_count == 0u &&
                   binding->linkage == CTOOL_C_LINKAGE_INTERNAL &&
                   (definition->function_declaration_flags & CTOOL_C_FUNCTION_DECL_INLINE) != 0u &&
                   (binding->attributes & ~CTOOL_C_DECL_ATTR_UNUSED) == 0u &&
                   binding->minimum_alignment <= 1u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cemit_index_definitions(cemit_context_t *context) {
    ctool_u32 index;
    if (context->ir.function_count != context->unit->function_definition_count ||
        (context->unit->binding_count != 0u &&
         (context->binding_symbols == (ctool_u32 *)0 ||
          context->binding_object_definitions == (ctool_u32 *)0 ||
          context->binding_function_definitions == (ctool_u32 *)0 ||
          context->binding_needed == (ctool_bool *)0)) ||
        (context->ir.function_count != 0u &&
         context->ir.functions == (const ctool_c_ir_function_t *)0) ||
        (context->ir.instruction_count != 0u &&
         context->ir.instructions == (const ctool_c_ir_instruction_t *)0)) {
        return cemit_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    for (index = 0u; index < context->unit->binding_count; index++) {
        context->binding_symbols[index] = CTOOL_C_AST_NONE;
        context->binding_object_definitions[index] = CTOOL_C_AST_NONE;
        context->binding_function_definitions[index] = CTOOL_C_AST_NONE;
    }
    for (index = 0u; index < context->unit->object_definition_count; index++) {
        const ctool_c_object_definition_t *definition = &context->unit->object_definitions[index];
        const ctool_c_binding_t *binding;
        if (definition->binding >= context->unit->binding_count ||
            definition->declared_type >= context->unit->graph.type_count ||
            definition->initializer >= context->unit->initializer_count ||
            context->binding_object_definitions[definition->binding] != CTOOL_C_AST_NONE) {
            return cemit_invalid_unit(context, &definition->location);
        }
        binding = &context->unit->bindings[definition->binding];
        if (binding->kind != CTOOL_C_BINDING_OBJECT ||
            (definition->kind != CTOOL_C_OBJECT_DEFINITION_EXPLICIT &&
             definition->kind != CTOOL_C_OBJECT_DEFINITION_TENTATIVE)) {
            return cemit_invalid_unit(context, &definition->location);
        }
        context->binding_object_definitions[definition->binding] = index;
        context->binding_needed[definition->binding] = CTOOL_TRUE;
    }
    for (index = 0u; index < context->unit->function_definition_count; index++) {
        const ctool_c_function_definition_t *definition =
            &context->unit->function_definitions[index];
        const ctool_c_ir_function_t *function = &context->ir.functions[index];
        const ctool_c_binding_t *binding;
        if (definition->binding >= context->unit->binding_count ||
            definition->declared_type >= context->unit->graph.type_count ||
            definition->body >= context->unit->statement_count ||
            context->binding_object_definitions[definition->binding] != CTOOL_C_AST_NONE ||
            context->binding_function_definitions[definition->binding] != CTOOL_C_AST_NONE ||
            function->binding != definition->binding ||
            function->declared_type != definition->declared_type ||
            function->function_codegen_attributes !=
                (context->unit->bindings[definition->binding].attributes &
                 CTOOL_C_DECL_ATTR_FUNCTION_CODEGEN) ||
            function->first_instruction > context->ir.instruction_count ||
            function->instruction_count >
                context->ir.instruction_count - function->first_instruction) {
            return cemit_invalid_unit(context, &definition->location);
        }
        binding = &context->unit->bindings[definition->binding];
        if (binding->kind != CTOOL_C_BINDING_FUNCTION ||
            cemit_strings_equal(function->section_name,
                                (binding->attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u
                                    ? binding->section_name
                                    : ctool_string("")) == CTOOL_FALSE) {
            return cemit_invalid_unit(context, &definition->location);
        }
        context->binding_function_definitions[definition->binding] = index;
        if (cemit_inline_can_be_omitted(context, definition, binding) == CTOOL_TRUE) {
            context->has_omittable_inline = CTOOL_TRUE;
        } else {
            context->binding_needed[definition->binding] = CTOOL_TRUE;
        }
    }
    for (index = 0u; index < context->ir.instruction_count; index++) {
        const ctool_c_ir_instruction_t *instruction = &context->ir.instructions[index];
        if (cemit_has_binding_text_relocation(instruction->kind) == CTOOL_TRUE) {
            const ctool_c_binding_t *binding;
            if (instruction->reference >= context->unit->binding_count) {
                return cemit_invalid_unit(context, &instruction->location);
            }
            binding = &context->unit->bindings[instruction->reference];
            if ((instruction->kind == CTOOL_C_IR_INSTRUCTION_CALL_DIRECT &&
                 (binding->kind != CTOOL_C_BINDING_FUNCTION ||
                  cemit_ir_function_types_match(context, binding->type, instruction->input_type) ==
                      CTOOL_FALSE)) ||
                (instruction->kind == CTOOL_C_IR_INSTRUCTION_FILE_ADDRESS &&
                 (binding->kind != CTOOL_C_BINDING_OBJECT || binding->type != instruction->type)) ||
                (instruction->kind == CTOOL_C_IR_INSTRUCTION_FUNCTION_ADDRESS &&
                 (binding->kind != CTOOL_C_BINDING_FUNCTION ||
                  cemit_ir_function_types_match(context, binding->type, instruction->type) ==
                      CTOOL_FALSE))) {
                return cemit_invalid_unit(context, &instruction->location);
            }
            if (context->has_omittable_inline == CTOOL_FALSE) {
                context->binding_needed[instruction->reference] = CTOOL_TRUE;
            }
        } else if (instruction->kind == CTOOL_C_IR_INSTRUCTION_ASSEMBLY) {
            const ctool_c_assembly_t *assembly;
            ctool_u32 direct_binding;
            ctool_u32 bss_start_binding;
            ctool_u32 kernel_end_binding;
            if (instruction->reference >= context->unit->assembly_count ||
                context->unit->assemblies == (const ctool_c_assembly_t *)0) {
                return cemit_invalid_unit(context, &instruction->location);
            }
            assembly = &context->unit->assemblies[instruction->reference];
            if (cemit_kernel_bss_clear_assembly_metadata_is_valid(context, assembly) ==
                CTOOL_FALSE) {
                return cemit_invalid_unit(context, &assembly->location);
            }
            if (cemit_kernel_bss_clear_template(assembly->template_text) == CTOOL_TRUE) {
                if (cemit_find_external_object_binding(context, ctool_string("_bss_start"),
                                                       &bss_start_binding) == CTOOL_FALSE ||
                    cemit_find_external_object_binding(context, ctool_string("_kernel_end"),
                                                       &kernel_end_binding) == CTOOL_FALSE) {
                    return cemit_invalid_unit(context, &assembly->location);
                }
                context->binding_needed[bss_start_binding] = CTOOL_TRUE;
                context->binding_needed[kernel_end_binding] = CTOOL_TRUE;
                continue;
            }
            if (cemit_naked_control_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
                return cemit_invalid_unit(context, &assembly->location);
            }
            if (assembly->direct_call_binding_plus_one == 0u) {
                continue;
            }
            direct_binding = assembly->direct_call_binding_plus_one - 1u;
            context->binding_needed[direct_binding] = CTOOL_TRUE;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cemit_collect_inline_references(cemit_context_t *context) {
    ctool_u32 *pending = (ctool_u32 *)0;
    ctool_u32 count = 0u;
    ctool_u32 cursor;
    ctool_u32 index;
    ctool_status_t status;
    if (context->has_omittable_inline == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    status = cemit_alloc_array(context, context->ir.function_count, (ctool_u32)sizeof(*pending),
                               (void **)&pending);
    if (status != CTOOL_OK) {
        return status;
    }
    /* Definitions and static initializers have already marked the roots. */
    for (index = 0u; index < context->ir.function_count; index++) {
        if (context->binding_needed[context->ir.functions[index].binding] == CTOOL_TRUE) {
            pending[count++] = index;
        }
    }
    for (cursor = 0u; cursor < count; cursor++) {
        const ctool_c_ir_function_t *function = &context->ir.functions[pending[cursor]];
        for (index = 0u; index < function->instruction_count; index++) {
            const ctool_c_ir_instruction_t *instruction =
                &context->ir.instructions[function->first_instruction + index];
            ctool_u32 binding = instruction->reference;
            if (cemit_has_binding_text_relocation(instruction->kind) == CTOOL_TRUE &&
                context->binding_needed[binding] == CTOOL_FALSE) {
                ctool_u32 definition = context->binding_function_definitions[binding];
                context->binding_needed[binding] = CTOOL_TRUE;
                if (definition != CTOOL_C_AST_NONE) {
                    pending[count++] = definition;
                }
            }
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cemit_build_sections(cemit_context_t *context,
                                           ctool_elf32_section_spec_t *sections,
                                           ctool_u32 *section_count_out) {
    ctool_u32 logical_count = CEMIT_SECTION_COUNT + context->named_section_count;
    ctool_u32 *section_map = (ctool_u32 *)0;
    ctool_u32 section_count = 0u;
    ctool_u32 logical;
    ctool_u32 index;
    ctool_status_t status = cemit_alloc_array(
        context, logical_count, (ctool_u32)sizeof(*section_map), (void **)&section_map);
    if (status != CTOOL_OK) {
        return status;
    }
    for (logical = 0u; logical < logical_count; logical++) {
        ctool_u32 size = logical == CEMIT_SECTION_BSS
                             ? context->bss_size
                             : ctool_buffer_view(cemit_section_buffer(context, logical)).size;
        section_map[logical] = CTOOL_ELF32_NO_SECTION;
        if (size != 0u) {
            ctool_elf32_section_spec_t *section = &sections[section_count];
            section_map[logical] = section_count++;
            section->name = cemit_section_name(context, logical);
            section->type =
                logical == CEMIT_SECTION_BSS ? CTOOL_ELF32_SHT_NOBITS : CTOOL_ELF32_SHT_PROGBITS;
            section->flags = cemit_section_flags(context, logical);
            section->alignment = cemit_section_alignment(context, logical);
            section->entry_size = 0u;
            section->size = size;
            section->contents = logical == CEMIT_SECTION_BSS
                                    ? ctool_bytes((const void *)0, 0u)
                                    : ctool_buffer_view(cemit_section_buffer(context, logical));
        }
    }
    for (index = 0u; index < context->symbol_count; index++) {
        ctool_elf32_symbol_spec_t *symbol = &context->symbols[index];
        if (symbol->placement == CTOOL_ELF32_SYMBOL_DEFINED) {
            if (symbol->section >= logical_count ||
                section_map[symbol->section] == CTOOL_ELF32_NO_SECTION) {
                return CTOOL_ERR_INTERNAL;
            }
            symbol->section = section_map[symbol->section];
        } else if (symbol->binding == CTOOL_ELF32_BIND_LOCAL) {
            return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                      (const ctool_c_pp_location_t *)0,
                                      "CupidC found an unresolved internal-linkage symbol");
        }
    }
    for (index = 0u; index < context->relocation_count; index++) {
        ctool_elf32_relocation_spec_t *relocation = &context->relocations[index];
        if (relocation->target_section >= logical_count ||
            section_map[relocation->target_section] == CTOOL_ELF32_NO_SECTION) {
            return CTOOL_ERR_INTERNAL;
        }
        relocation->target_section = section_map[relocation->target_section];
    }
    *section_count_out = section_count;
    return CTOOL_OK;
}

static ctool_status_t cemit_open_buffers(cemit_context_t *context) {
    const ctool_limits_t *limits = ctool_job_limits(context->job);
    ctool_u32 initial_capacity = limits->output_bytes < 256u ? limits->output_bytes : 256u;
    ctool_status_t status =
        ctool_job_open_buffer(context->job, initial_capacity, limits->output_bytes, &context->text);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(context->job, initial_capacity, limits->output_bytes,
                                       &context->rodata);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(context->job, initial_capacity, limits->output_bytes,
                                       &context->data);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(context->job, initial_capacity, limits->output_bytes,
                                       &context->object_output);
    }
    if (status == CTOOL_OK) {
        context->active_text = context->text;
        context->active_text_section = CEMIT_SECTION_TEXT;
    }
    return status;
}

ctool_status_t ctool_c_emit_object(ctool_job_t *job, const ctool_c_translation_unit_t *unit,
                                   ctool_buffer_t *output) {
    cemit_context_t context;
    ctool_arena_mark_t mark;
    ctool_elf32_section_spec_t *sections = (ctool_elf32_section_spec_t *)0;
    ctool_elf32_object_spec_t object;
    ctool_u32 text_relocation_count = 0u;
    ctool_u32 block_static_count = 0u;
    ctool_u32 file_assembly_symbol_count = 0u;
    ctool_u32 section_count = 0u;
    ctool_u32 symbol_capacity;
    ctool_u32 index;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    ctool_status_t rewind_status;
    if (job == (ctool_job_t *)0 || unit == (const ctool_c_translation_unit_t *)0 ||
        output == (ctool_buffer_t *)0 || ctool_buffer_view(output).size != 0u) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    cemit_zero(&context, (ctool_u32)sizeof(context));
    cemit_zero(&object, (ctool_u32)sizeof(object));
    context.job = job;
    context.unit = unit;
    context.arena = ctool_job_arena(job);
    mark = ctool_arena_mark(context.arena);
    diagnostic_count = ctool_job_diagnostic_count(job);
    status = cemit_validate_unit_shape(&context);
    if (status == CTOOL_OK && unit->binding_count > 0xffffffffu - CEMIT_SECTION_COUNT) {
        status = CTOOL_ERR_OVERFLOW;
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, CEMIT_SECTION_COUNT + unit->binding_count,
                                   (ctool_u32)sizeof(*sections), (void **)&sections);
    }
    if (status == CTOOL_OK) {
        status = ctool_c_lower_ir(job, unit, &context.ir);
    }
    if (status == CTOOL_OK) {
        status = cemit_validate_argument_type_slices(&context);
    }
    if (status == CTOOL_OK) {
        for (index = 0u; index < unit->block_binding_count; index++) {
            if (unit->block_bindings[index].storage == CTOOL_C_STORAGE_STATIC) {
                block_static_count++;
            }
        }
        for (index = 0u; index < context.ir.instruction_count; index++) {
            const ctool_c_ir_instruction_t *instruction = &context.ir.instructions[index];
            ctool_u32 added_relocations = 0u;
            if (instruction->kind == CTOOL_C_IR_INSTRUCTION_ASSEMBLY &&
                instruction->reference < unit->assembly_count &&
                cemit_kernel_bss_clear_template(
                    unit->assemblies[instruction->reference].template_text) == CTOOL_TRUE) {
                added_relocations = 2u;
            } else if (cemit_has_binding_text_relocation(instruction->kind) == CTOOL_TRUE ||
                       (instruction->kind == CTOOL_C_IR_INSTRUCTION_ASSEMBLY &&
                        instruction->reference < unit->assembly_count &&
                        unit->assemblies[instruction->reference].direct_call_binding_plus_one !=
                            0u) ||
                       instruction->kind == CTOOL_C_IR_INSTRUCTION_STRING_LITERAL_ADDRESS ||
                       instruction->kind == CTOOL_C_IR_INSTRUCTION_COPY_STRING ||
                       (instruction->kind == CTOOL_C_IR_INSTRUCTION_LOCAL_ADDRESS &&
                        instruction->reference < unit->block_binding_count &&
                        unit->block_bindings[instruction->reference].storage ==
                            CTOOL_C_STORAGE_STATIC)) {
                added_relocations = 1u;
            }
            if (cemit_add_overflows(text_relocation_count, added_relocations) == CTOOL_TRUE) {
                status = CTOOL_ERR_OVERFLOW;
                break;
            }
            text_relocation_count += added_relocations;
        }
        for (index = 0u; status == CTOOL_OK && index < context.ir.file_assembly_count; index++) {
            ctool_u32 assembly_index = context.ir.file_assemblies[index];
            cemit_file_assembly_kind_t kind;
            if (assembly_index >= unit->file_assembly_count) {
                status = CTOOL_ERR_INTERNAL;
                break;
            }
            kind = cemit_file_assembly_template_kind(
                unit->file_assemblies[assembly_index].template_text);
            if (kind == CEMIT_FILE_ASSEMBLY_FABS_MASKS ||
                kind == CEMIT_FILE_ASSEMBLY_EXP_LOG_CONSTANTS) {
                if (file_assembly_symbol_count > 0xfffffffdu) {
                    status = CTOOL_ERR_OVERFLOW;
                } else {
                    file_assembly_symbol_count += 2u;
                }
            } else if (cemit_file_assembly_has_text_relocation(kind) == CTOOL_TRUE) {
                if (text_relocation_count == 0xffffffffu) {
                    status = CTOOL_ERR_OVERFLOW;
                } else {
                    text_relocation_count++;
                }
            }
        }
    }
    if (status == CTOOL_OK &&
        cemit_add_overflows(unit->binding_count, unit->initializer_count) == CTOOL_TRUE) {
        status = CTOOL_ERR_OVERFLOW;
    }
    if (status == CTOOL_OK && cemit_add_overflows(unit->binding_count + unit->initializer_count,
                                                  unit->expression_count) == CTOOL_TRUE) {
        status = CTOOL_ERR_OVERFLOW;
    }
    if (status == CTOOL_OK &&
        cemit_add_overflows(unit->binding_count + unit->initializer_count + unit->expression_count,
                            block_static_count) == CTOOL_TRUE) {
        status = CTOOL_ERR_OVERFLOW;
    }
    if (status == CTOOL_OK && cemit_add_overflows(unit->binding_count + unit->initializer_count +
                                                      unit->expression_count + block_static_count,
                                                  file_assembly_symbol_count) == CTOOL_TRUE) {
        status = CTOOL_ERR_OVERFLOW;
    }
    if (status == CTOOL_OK &&
        cemit_add_overflows(unit->initializer_count, text_relocation_count) == CTOOL_TRUE) {
        status = CTOOL_ERR_OVERFLOW;
    }
    symbol_capacity = status == CTOOL_OK
                          ? unit->binding_count + unit->initializer_count + unit->expression_count +
                                block_static_count + file_assembly_symbol_count
                          : 0u;
    context.symbol_capacity = symbol_capacity;
    context.relocation_capacity =
        status == CTOOL_OK ? unit->initializer_count + text_relocation_count : 0u;
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, symbol_capacity,
                                   (ctool_u32)sizeof(ctool_elf32_symbol_spec_t),
                                   (void **)&context.symbols);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, context.relocation_capacity,
                                   (ctool_u32)sizeof(ctool_elf32_relocation_spec_t),
                                   (void **)&context.relocations);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, unit->binding_count, (ctool_u32)sizeof(ctool_u32),
                                   (void **)&context.binding_symbols);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, unit->binding_count, (ctool_u32)sizeof(ctool_u32),
                                   (void **)&context.binding_object_definitions);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, unit->binding_count, (ctool_u32)sizeof(ctool_u32),
                                   (void **)&context.binding_function_definitions);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, context.ir.file_assembly_count,
                                   (ctool_u32)sizeof(ctool_u32),
                                   (void **)&context.file_assembly_bindings);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, context.ir.file_assembly_count,
                                   (ctool_u32)sizeof(ctool_u32),
                                   (void **)&context.file_assembly_callee_bindings);
    }
    if (status == CTOOL_OK) {
        status =
            cemit_alloc_array(&context, context.ir.file_assembly_count,
                              (ctool_u32)sizeof(ctool_u32), (void **)&context.file_assembly_kinds);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, unit->binding_count, (ctool_u32)sizeof(ctool_bool),
                                   (void **)&context.binding_needed);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, unit->binding_count,
                                   (ctool_u32)sizeof(*context.binding_sections),
                                   (void **)&context.binding_sections);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, unit->binding_count,
                                   (ctool_u32)sizeof(*context.named_sections),
                                   (void **)&context.named_sections);
        context.named_section_capacity = unit->binding_count;
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, unit->initializer_count, (ctool_u32)sizeof(ctool_bool),
                                   (void **)&context.initializer_is_zero);
    }
    if (status == CTOOL_OK) {
        status =
            cemit_alloc_array(&context, unit->block_binding_count, (ctool_u32)sizeof(ctool_u32),
                              (void **)&context.block_binding_symbols);
    }
    if (status == CTOOL_OK) {
        status =
            cemit_alloc_array(&context, unit->block_binding_count, (ctool_u32)sizeof(ctool_u32),
                              (void **)&context.block_binding_offsets);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, unit->expression_count, (ctool_u32)sizeof(ctool_u32),
                                   (void **)&context.compound_literal_offsets);
    }
    if (status == CTOOL_OK) {
        status = cemit_alloc_array(&context, unit->expression_count, (ctool_u32)sizeof(ctool_u32),
                                   (void **)&context.compound_literal_staging_offsets);
    }
    if (status == CTOOL_OK) {
        status =
            cemit_alloc_array(&context, context.ir.instruction_count, (ctool_u32)sizeof(ctool_u32),
                              (void **)&context.value_temporary_offsets);
    }
    if (status == CTOOL_OK) {
        status =
            cemit_alloc_array(&context, context.ir.instruction_count, (ctool_u32)sizeof(ctool_u32),
                              (void **)&context.returns_twice_spill_offsets);
    }
    if (status == CTOOL_OK) {
        status = cemit_index_definitions(&context);
    }
    if (status == CTOOL_OK) {
        status = cemit_index_file_assemblies(&context);
    }
    if (status == CTOOL_OK) {
        status = cemit_index_initializers(&context);
    }
    if (status == CTOOL_OK) {
        status = cemit_collect_inline_references(&context);
    }
    if (status == CTOOL_OK) {
        status = cemit_index_file_assembly_symbols(&context);
    }
    if (status == CTOOL_OK) {
        status = cemit_index_symbols(&context);
    }
    if (status == CTOOL_OK) {
        status = cemit_index_block_static_symbols(&context);
    }
    if (status == CTOOL_OK) {
        status = cemit_open_buffers(&context);
    }
    if (status == CTOOL_OK) {
        status = cemit_index_named_sections(&context);
    }
    for (index = 0u; status == CTOOL_OK && index < context.ir.file_assembly_count; index++) {
        if (index == context.fabs_mask_assembly || index == context.exp_log_constant_assembly) {
            status = cemit_place_file_assembly(&context, index);
        }
    }
    for (index = 0u; status == CTOOL_OK && index < unit->object_definition_count; index++) {
        status = cemit_place_definition(&context, index);
    }
    for (index = 0u; status == CTOOL_OK && index < unit->block_binding_count; index++) {
        status = cemit_place_block_static(&context, index);
    }
    for (index = 0u; status == CTOOL_OK && index < context.ir.file_assembly_count; index++) {
        if (index != context.fabs_mask_assembly && index != context.exp_log_constant_assembly) {
            status = cemit_place_file_assembly(&context, index);
        }
    }
    for (index = 0u; status == CTOOL_OK && index < unit->function_definition_count; index++) {
        if (context.binding_needed[unit->function_definitions[index].binding] == CTOOL_TRUE) {
            status = cemit_place_function(&context, index);
        }
    }
    if (context.relation_status != CTOOL_OK) {
        status = context.relation_status;
    }
    if (status == CTOOL_OK) {
        status = cemit_build_sections(&context, sections, &section_count);
    }
    if (status == CTOOL_OK) {
        object.sections = sections;
        object.section_count = section_count;
        object.symbols = context.symbols;
        object.symbol_count = context.symbol_count;
        object.relocations = context.relocations;
        object.relocation_count = context.relocation_count;
        status = ctool_elf32_write(job, &object, context.object_output);
    }
    if (status == CTOOL_OK) {
        status = ctool_buffer_append(output, ctool_buffer_view(context.object_output));
    }
    if (status != CTOOL_OK && context.failure_reported == CTOOL_FALSE &&
        ctool_job_diagnostic_count(job) == diagnostic_count) {
        if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_NO_MEMORY ||
            status == CTOOL_ERR_OVERFLOW) {
            status = cemit_emit_failure(
                &context, status, CTOOL_C_EMIT_DIAG_LIMIT, (const ctool_c_pp_location_t *)0,
                "CupidC object emission exceeded a configured resource limit");
        } else {
            status = cemit_emit_failure(&context, status, CTOOL_C_EMIT_DIAG_INTERNAL,
                                        (const ctool_c_pp_location_t *)0,
                                        "CupidC object emission failed before writing an object");
        }
    }
    for (index = 0u; index < context.named_section_count; index++) {
        ctool_buffer_close(context.named_sections[index].contents);
    }
    ctool_buffer_close(context.object_output);
    ctool_buffer_close(context.data);
    ctool_buffer_close(context.rodata);
    ctool_buffer_close(context.text);
    rewind_status = ctool_arena_rewind(context.arena, mark);
    if (status == CTOOL_OK && rewind_status != CTOOL_OK) {
        status = rewind_status;
    }
    return status;
}
