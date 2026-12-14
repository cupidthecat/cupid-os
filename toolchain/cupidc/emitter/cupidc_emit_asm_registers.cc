/**
 * @file cupidc_emit_asm_registers.cc
 * @brief Emit inline assembly for i386 registers, state, and SIMD.
 *
 * Matches supported inline assembly templates and their operand metadata
 * before emitting register, state, and packed-memory operations.
 */

#include "cupidc_emit_internal.h"

ctool_bool cemit_string_equals_literal(ctool_string_t value, const char *literal) {
    ctool_u32 index = 0u;
    if (literal == (const char *)0 || (value.data == (const char *)0 && value.size != 0u)) {
        return CTOOL_FALSE;
    }
    while (literal[index] != '\0') {
        if (index >= value.size || value.data[index] != literal[index]) {
            return CTOOL_FALSE;
        }
        index++;
    }
    return index == value.size ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool cemit_x87_fraction_template_equal(ctool_string_t value,
                                                    const char *corrected_literal) {
    ctool_u32 corrected_index = 0u;
    ctool_bool accepted_legacy_space = CTOOL_FALSE;
    if (cemit_string_equals_literal(value, corrected_literal) == CTOOL_TRUE) {
        return CTOOL_TRUE;
    }
    if (corrected_literal == (const char *)0 ||
        (value.data == (const char *)0 && value.size != 0u)) {
        return CTOOL_FALSE;
    }
    while (corrected_literal[corrected_index] != '\0') {
        if (accepted_legacy_space == CTOOL_FALSE && corrected_index >= 4u &&
            corrected_literal[corrected_index] == 'r' &&
            corrected_literal[corrected_index - 4u] == 'f' &&
            corrected_literal[corrected_index - 3u] == 's' &&
            corrected_literal[corrected_index - 2u] == 'u' &&
            corrected_literal[corrected_index - 1u] == 'b' &&
            corrected_literal[corrected_index + 1u] == ' ' && corrected_index < value.size &&
            value.data[corrected_index] == ' ') {
            accepted_legacy_space = CTOOL_TRUE;
            corrected_index++;
            continue;
        }
        if (corrected_index >= value.size ||
            value.data[corrected_index] != corrected_literal[corrected_index]) {
            return CTOOL_FALSE;
        }
        corrected_index++;
    }
    return accepted_legacy_space == CTOOL_TRUE && corrected_index == value.size ? CTOOL_TRUE
                                                                                : CTOOL_FALSE;
}

ctool_bool cemit_x87_fraction_template_is_corrected(ctool_string_t value) {
    ctool_u32 index;
    if (value.data == (const char *)0) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index + 5u < value.size; index++) {
        if (value.data[index] == 'f' && value.data[index + 1u] == 's' &&
            value.data[index + 2u] == 'u' && value.data[index + 3u] == 'b' &&
            value.data[index + 4u] == 'r' && value.data[index + 5u] == ' ') {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

ctool_bool cemit_assembly_output_fixed_register(ctool_string_t constraint,
                                                       ctool_u8 *register_out) {
    if (cemit_string_equals_literal(constraint, "=a") == CTOOL_TRUE) {
        *register_out = 0u;
    } else if (cemit_string_equals_literal(constraint, "=c") == CTOOL_TRUE) {
        *register_out = 1u;
    } else if (cemit_string_equals_literal(constraint, "=d") == CTOOL_TRUE) {
        *register_out = 2u;
    } else if (cemit_string_equals_literal(constraint, "=b") == CTOOL_TRUE) {
        *register_out = 3u;
    } else {
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

ctool_bool cemit_assembly_input_fixed_register(ctool_string_t constraint,
                                                      ctool_u8 *register_out) {
    if (cemit_string_equals_literal(constraint, "a") == CTOOL_TRUE) {
        *register_out = 0u;
    } else if (cemit_string_equals_literal(constraint, "c") == CTOOL_TRUE) {
        *register_out = 1u;
    } else if (cemit_string_equals_literal(constraint, "d") == CTOOL_TRUE ||
               cemit_string_equals_literal(constraint, "Nd") == CTOOL_TRUE) {
        *register_out = 2u;
    } else {
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

cemit_privileged_assembly_kind_t
cemit_privileged_assembly_template_kind(ctool_string_t template_text) {
    if (cemit_string_equals_literal(template_text, "mov %%cr0, %0") == CTOOL_TRUE) {
        return CEMIT_PRIVILEGED_ASSEMBLY_READ_CR0;
    }
    if (cemit_string_equals_literal(template_text, "mov %%cr2, %0") == CTOOL_TRUE) {
        return CEMIT_PRIVILEGED_ASSEMBLY_READ_CR2;
    }
    if (cemit_string_equals_literal(template_text, "mov %%cr4, %0") == CTOOL_TRUE) {
        return CEMIT_PRIVILEGED_ASSEMBLY_READ_CR4;
    }
    if (cemit_string_equals_literal(template_text, "mov %0, %%cr0") == CTOOL_TRUE) {
        return CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR0;
    }
    if (cemit_string_equals_literal(template_text, "mov %0, %%cr3") == CTOOL_TRUE) {
        return CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR3;
    }
    if (cemit_string_equals_literal(template_text, "mov %0, %%cr4") == CTOOL_TRUE) {
        return CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR4;
    }
    return cemit_string_equals_literal(template_text, "rdmsr") == CTOOL_TRUE
               ? CEMIT_PRIVILEGED_ASSEMBLY_RDMSR
               : CEMIT_PRIVILEGED_ASSEMBLY_NONE;
}

static ctool_bool cemit_privileged_assembly_operand_matches(
    const cemit_context_t *context, const ctool_c_assembly_operand_t *operand,
    const char *constraint, ctool_bool output, ctool_bool allow_pointer) {
    const ctool_c_type_layout_t *layout;
    const ctool_c_type_node_t *node;
    ctool_u32 qualifiers;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        operand->type >= context->unit->layout.type_count ||
        cemit_string_equals_literal(operand->constraint, constraint) == CTOOL_FALSE ||
        cemit_underlying_type(context, operand->type, &qualifiers, &node) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)node;
    layout = &context->unit->layout.types[operand->type];
    if (layout->size != 4u || layout->is_object == CTOOL_FALSE ||
        layout->is_complete_object == CTOOL_FALSE ||
        (output == CTOOL_TRUE && (qualifiers & (CTOOL_C_QUAL_CONST | CTOOL_C_QUAL_ATOMIC)) != 0u)) {
        return CTOOL_FALSE;
    }
    return layout->is_integer == CTOOL_TRUE ||
                   (allow_pointer == CTOOL_TRUE &&
                    cemit_ir_type_is_i32_pointer(context, operand->type) == CTOOL_TRUE)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool
cemit_privileged_assembly_metadata_is_valid(const cemit_context_t *context,
                                            const ctool_c_assembly_t *assembly,
                                            cemit_privileged_assembly_kind_t kind) {
    const ctool_c_assembly_operand_t *operands;
    ctool_bool read;
    ctool_bool write;
    if (kind == CEMIT_PRIVILEGED_ASSEMBLY_NONE ||
        (assembly->flags & CTOOL_C_ASSEMBLY_BASIC) != 0u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    operands = &context->unit->assembly_operands[assembly->first_operand];
    read = kind == CEMIT_PRIVILEGED_ASSEMBLY_READ_CR0 ||
                   kind == CEMIT_PRIVILEGED_ASSEMBLY_READ_CR2 ||
                   kind == CEMIT_PRIVILEGED_ASSEMBLY_READ_CR4
               ? CTOOL_TRUE
               : CTOOL_FALSE;
    write = kind == CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR0 ||
                    kind == CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR3 ||
                    kind == CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR4
                ? CTOOL_TRUE
                : CTOOL_FALSE;
    if (read == CTOOL_TRUE) {
        return assembly->flags == CTOOL_C_ASSEMBLY_VOLATILE && assembly->output_count == 1u &&
                       assembly->input_count == 0u &&
                       assembly->first_operand < context->unit->assembly_operand_count &&
                       cemit_privileged_assembly_operand_matches(
                           context, &operands[0], "=r", CTOOL_TRUE, CTOOL_FALSE) == CTOOL_TRUE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (write == CTOOL_TRUE) {
        return (assembly->flags == CTOOL_C_ASSEMBLY_VOLATILE ||
                assembly->flags == (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER)) &&
                       assembly->output_count == 0u && assembly->input_count == 1u &&
                       assembly->first_operand < context->unit->assembly_operand_count &&
                       cemit_privileged_assembly_operand_matches(
                           context, &operands[0], "r", CTOOL_FALSE, CTOOL_TRUE) == CTOOL_TRUE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    return context->unit->assembly_operand_count >= 3u &&
                   assembly->flags == CTOOL_C_ASSEMBLY_VOLATILE && assembly->output_count == 2u &&
                   assembly->input_count == 1u &&
                   assembly->first_operand <= context->unit->assembly_operand_count - 3u &&
                   cemit_privileged_assembly_operand_matches(
                       context, &operands[0], "=a", CTOOL_TRUE, CTOOL_FALSE) == CTOOL_TRUE &&
                   cemit_privileged_assembly_operand_matches(
                       context, &operands[1], "=d", CTOOL_TRUE, CTOOL_FALSE) == CTOOL_TRUE &&
                   cemit_privileged_assembly_operand_matches(context, &operands[2], "c",
                                                             CTOOL_FALSE, CTOOL_FALSE) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_emit_privileged_assembly(cemit_context_t *context,
                                                     const ctool_c_assembly_t *assembly,
                                                     cemit_privileged_assembly_kind_t kind) {
    ctool_u8 control_register;
    ctool_bool read;
    ctool_bool write;
    ctool_status_t status;
    if (cemit_privileged_assembly_metadata_is_valid(context, assembly, kind) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    read = kind == CEMIT_PRIVILEGED_ASSEMBLY_READ_CR0 ||
                   kind == CEMIT_PRIVILEGED_ASSEMBLY_READ_CR2 ||
                   kind == CEMIT_PRIVILEGED_ASSEMBLY_READ_CR4
               ? CTOOL_TRUE
               : CTOOL_FALSE;
    write = kind == CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR0 ||
                    kind == CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR3 ||
                    kind == CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR4
                ? CTOOL_TRUE
                : CTOOL_FALSE;
    if (read == CTOOL_TRUE || write == CTOOL_TRUE) {
        control_register = kind == CEMIT_PRIVILEGED_ASSEMBLY_READ_CR0 ||
                                   kind == CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR0
                               ? 0u
                           : kind == CEMIT_PRIVILEGED_ASSEMBLY_READ_CR2  ? 2u
                           : kind == CEMIT_PRIVILEGED_ASSEMBLY_WRITE_CR3 ? 3u
                                                                         : 4u;
        if (read == CTOOL_TRUE) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 1u,
                                             CTOOL_X86_REG_CONTROL, control_register, 32u);
            if (status == CTOOL_OK) {
                status =
                    cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_store_register_at_register(context, 0u, 1u);
            }
            return status;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_CONTROL,
                                             control_register, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        return status;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_RDMSR);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_register_at_register(context, 1u, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_register_at_register(context, 1u, 0u);
    }
    return status;
}

static cemit_state_memory_kind_t cemit_state_memory_template_kind(ctool_string_t template_text) {
    if (cemit_string_equals_literal(template_text, "fnstsw %0") == CTOOL_TRUE) {
        return CEMIT_STATE_MEMORY_FNSTSW;
    }
    if (cemit_string_equals_literal(template_text, "fnstcw %0") == CTOOL_TRUE) {
        return CEMIT_STATE_MEMORY_FNSTCW;
    }
    return cemit_string_equals_literal(template_text, "stmxcsr %0") == CTOOL_TRUE
               ? CEMIT_STATE_MEMORY_STMXCSR
               : CEMIT_STATE_MEMORY_NONE;
}

ctool_bool cemit_assembly_uses_state_memory_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_state_memory_template_kind(assembly->template_text) !=
                       CEMIT_STATE_MEMORY_NONE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_state_memory_metadata_is_valid(const cemit_context_t *context,
                                                       const ctool_c_assembly_t *assembly,
                                                       cemit_state_memory_kind_t kind) {
    const ctool_c_assembly_operand_t *operand;
    const ctool_c_type_layout_t *layout;
    const ctool_c_type_node_t *node;
    ctool_u32 qualifiers;
    ctool_u32 expected_size = kind == CEMIT_STATE_MEMORY_STMXCSR ? 4u : 2u;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        kind == CEMIT_STATE_MEMORY_NONE || assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE ||
        assembly->output_count != 1u || assembly->input_count != 0u ||
        assembly->first_operand >= context->unit->assembly_operand_count ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    operand = &context->unit->assembly_operands[assembly->first_operand];
    if (operand->expression >= context->unit->expression_count ||
        operand->type >= context->unit->layout.type_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        cemit_string_equals_literal(operand->constraint, "=m") == CTOOL_FALSE ||
        cemit_underlying_type(context, operand->type, &qualifiers, &node) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[operand->type];
    qualifiers |= node->qualifiers;
    return layout->is_integer == CTOOL_TRUE && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size == expected_size &&
                   (qualifiers & (CTOOL_C_QUAL_CONST | CTOOL_C_QUAL_ATOMIC)) == 0u &&
                   context->unit->expressions != (const ctool_c_expression_t *)0 &&
                   context->unit->expressions[operand->expression].type == operand->type
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_emit_state_memory_assembly(cemit_context_t *context,
                                                       const ctool_c_assembly_t *assembly,
                                                       ctool_u32 temporary_offset) {
    cemit_state_memory_kind_t kind = cemit_state_memory_template_kind(assembly->template_text);
    ctool_x86_mnemonic_t mnemonic;
    ctool_u16 width_bits;
    ctool_status_t status;
    if (temporary_offset != 0u ||
        cemit_state_memory_metadata_is_valid(context, assembly, kind) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    if (kind == CEMIT_STATE_MEMORY_FNSTSW) {
        mnemonic = CTOOL_X86_MN_FNSTSW;
        width_bits = 16u;
    } else if (kind == CEMIT_STATE_MEMORY_FNSTCW) {
        mnemonic = CTOOL_X86_MN_FNSTCW;
        width_bits = 16u;
    } else {
        mnemonic = CTOOL_X86_MN_STMXCSR;
        width_bits = 32u;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_state_memory(context, mnemonic, 0u, width_bits);
    }
    return status;
}

cemit_port_io_kind_t cemit_port_io_template_kind(ctool_string_t template_text) {
    if (cemit_string_equals_literal(template_text, "in %%dx, %%al") == CTOOL_TRUE) {
        return CEMIT_PORT_IO_INB;
    }
    if (cemit_string_equals_literal(template_text, "inb %1, %0") == CTOOL_TRUE) {
        return CEMIT_PORT_IO_INB;
    }
    if (cemit_string_equals_literal(template_text, "out %%al, %%dx") == CTOOL_TRUE) {
        return CEMIT_PORT_IO_OUTB;
    }
    if (cemit_string_equals_literal(template_text, "outb %0, %1") == CTOOL_TRUE) {
        return CEMIT_PORT_IO_OUTB;
    }
    if (cemit_string_equals_literal(template_text, "in %%dx, %%ax") == CTOOL_TRUE) {
        return CEMIT_PORT_IO_INW;
    }
    if (cemit_string_equals_literal(template_text, "out %%ax, %%dx") == CTOOL_TRUE) {
        return CEMIT_PORT_IO_OUTW;
    }
    if (cemit_string_equals_literal(template_text, "in %%dx, %%eax") == CTOOL_TRUE) {
        return CEMIT_PORT_IO_INL;
    }
    if (cemit_string_equals_literal(template_text, "out %%eax, %%dx") == CTOOL_TRUE) {
        return CEMIT_PORT_IO_OUTL;
    }
    if (cemit_string_equals_literal(template_text, "cld; rep insw") == CTOOL_TRUE) {
        return CEMIT_PORT_IO_INSW;
    }
    if (cemit_string_equals_literal(template_text, "cld; rep outsw") == CTOOL_TRUE) {
        return CEMIT_PORT_IO_OUTSW;
    }
    return CEMIT_PORT_IO_NONE;
}

ctool_bool cemit_assembly_uses_port_io_path(const cemit_context_t *context,
                                                   const ctool_c_assembly_t *assembly) {
    ctool_u32 operand_count;
    ctool_u32 operand;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0 ||
        cemit_add_overflows(assembly->output_count, assembly->input_count) == CTOOL_TRUE ||
        assembly->first_operand > context->unit->assembly_operand_count) {
        return CTOOL_FALSE;
    }
    operand_count = assembly->output_count + assembly->input_count;
    if (operand_count > context->unit->assembly_operand_count - assembly->first_operand) {
        return CTOOL_FALSE;
    }
    for (operand = 0u; operand < assembly->output_count; operand++) {
        const ctool_c_assembly_operand_t *candidate =
            &context->unit->assembly_operands[assembly->first_operand + operand];
        if (candidate->type < context->unit->layout.type_count &&
            cemit_string_equals_literal(candidate->constraint, "=a") == CTOOL_TRUE &&
            context->unit->layout.types[candidate->type].size != 4u) {
            return CTOOL_TRUE;
        }
        if (candidate->constraint.size != 0u && candidate->constraint.data != (const char *)0 &&
            candidate->constraint.data[0] == '+') {
            return CTOOL_TRUE;
        }
    }
    for (operand = assembly->output_count; operand < operand_count; operand++) {
        if (context->unit->assembly_operands[assembly->first_operand + operand].matching_output ==
            CTOOL_C_AST_NONE) {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

ctool_bool cemit_assembly_uses_fxsave_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_string_equals_literal(assembly->template_text, "fxsave (%0)") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_fxsave_metadata_is_valid(const cemit_context_t *context,
                                                 const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 0u || assembly->input_count != 1u ||
        assembly->first_operand >= context->unit->assembly_operand_count ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    operand = &context->unit->assembly_operands[assembly->first_operand];
    return cemit_string_equals_literal(operand->constraint, "r") == CTOOL_TRUE &&
                   operand->matching_output == CTOOL_C_AST_NONE &&
                   operand->expression < context->unit->expression_count &&
                   context->unit->expressions != (const ctool_c_expression_t *)0 &&
                   context->unit->expressions[operand->expression].type == operand->type &&
                   cemit_ir_type_is_i32_pointer(context, operand->type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_emit_fxsave_assembly(cemit_context_t *context,
                                                 const ctool_c_assembly_t *assembly,
                                                 ctool_u32 temporary_offset) {
    ctool_status_t status;
    if (temporary_offset != 0u ||
        cemit_fxsave_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_fxsave_memory(context, 0u);
    }
    return status;
}

cemit_state_memory_input_kind_t
cemit_state_memory_input_template_kind(ctool_string_t template_text) {
    if (cemit_string_equals_literal(template_text, "fldcw %0") == CTOOL_TRUE) {
        return CEMIT_STATE_MEMORY_INPUT_FLDCW;
    }
    return cemit_string_equals_literal(template_text, "ldmxcsr %0") == CTOOL_TRUE
               ? CEMIT_STATE_MEMORY_INPUT_LDMXCSR
               : CEMIT_STATE_MEMORY_INPUT_NONE;
}

static ctool_bool cemit_state_memory_input_metadata_is_valid(const cemit_context_t *context,
                                                             const ctool_c_assembly_t *assembly,
                                                             cemit_state_memory_input_kind_t kind) {
    const ctool_c_assembly_operand_t *operand;
    const ctool_c_type_layout_t *layout;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        kind == CEMIT_STATE_MEMORY_INPUT_NONE || assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE ||
        assembly->output_count != 0u || assembly->input_count != 1u ||
        assembly->first_operand >= context->unit->assembly_operand_count ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0 ||
        context->unit->expressions == (const ctool_c_expression_t *)0) {
        return CTOOL_FALSE;
    }
    operand = &context->unit->assembly_operands[assembly->first_operand];
    if (operand->expression >= context->unit->expression_count ||
        operand->type >= context->unit->layout.type_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        cemit_string_equals_literal(operand->constraint, "m") == CTOOL_FALSE ||
        context->unit->expressions[operand->expression].type != operand->type ||
        cemit_type_has_atomic_qualification(context, operand->type) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[operand->type];
    return layout->is_integer == CTOOL_TRUE && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE &&
                   layout->size == (kind == CEMIT_STATE_MEMORY_INPUT_FLDCW ? 2u : 4u)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_emit_state_memory_input_assembly(cemit_context_t *context,
                                                             const ctool_c_assembly_t *assembly,
                                                             ctool_u32 temporary_offset,
                                                             cemit_state_memory_input_kind_t kind) {
    ctool_status_t status;
    if (temporary_offset != 0u ||
        cemit_state_memory_input_metadata_is_valid(context, assembly, kind) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK && kind == CEMIT_STATE_MEMORY_INPUT_FLDCW) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FLDCW, 0u, 0);
    } else if (status == CTOOL_OK) {
        status = cemit_x86_ldmxcsr_memory(context, 0u);
    }
    return status;
}

static cemit_kernel_simd_kind_t cemit_kernel_simd_template_kind(ctool_string_t template_text) {
    if (cemit_string_equals_literal(template_text, "movdqu   (%1), %%xmm0\n\t"
                                                   "movdqu 16(%1), %%xmm1\n\t"
                                                   "movdqu 32(%1), %%xmm2\n\t"
                                                   "movdqu 48(%1), %%xmm3\n\t"
                                                   "movntdq %%xmm0,   (%0)\n\t"
                                                   "movntdq %%xmm1, 16(%0)\n\t"
                                                   "movntdq %%xmm2, 32(%0)\n\t"
                                                   "movntdq %%xmm3, 48(%0)\n\t") == CTOOL_TRUE) {
        return CEMIT_KERNEL_SIMD_COPY_64;
    }
    if (cemit_string_equals_literal(template_text, "movdqu (%1), %%xmm0\n\t"
                                                   "movntdq %%xmm0, (%0)\n\t") == CTOOL_TRUE) {
        return CEMIT_KERNEL_SIMD_COPY_16;
    }
    if (cemit_string_equals_literal(template_text,
                                    "movd %0, %%xmm0\n\t"
                                    "pshufd $0x00, %%xmm0, %%xmm0\n\t") == CTOOL_TRUE) {
        return CEMIT_KERNEL_SIMD_BROADCAST;
    }
    if (cemit_string_equals_literal(template_text, "movntdq %%xmm0, (%0)\n\t") == CTOOL_TRUE) {
        return CEMIT_KERNEL_SIMD_STORE_16;
    }
    if (cemit_string_equals_literal(template_text, "movd %2, %%xmm5\n\t"
                                                   "movd %3, %%xmm6\n\t"
                                                   "movd %4, %%xmm7\n\t"
                                                   "punpcklwd %%xmm5, %%xmm5\n\t"
                                                   "punpcklwd %%xmm6, %%xmm6\n\t"
                                                   "punpcklwd %%xmm7, %%xmm7\n\t"
                                                   "pshufd $0x00, %%xmm5, %%xmm5\n\t"
                                                   "pshufd $0x00, %%xmm6, %%xmm6\n\t"
                                                   "pshufd $0x00, %%xmm7, %%xmm7\n\t"
                                                   "pxor %%xmm4, %%xmm4\n\t"
                                                   "movdqu (%1), %%xmm0\n\t"
                                                   "movdqu (%0), %%xmm1\n\t"
                                                   "movdqa %%xmm0, %%xmm2\n\t"
                                                   "punpcklbw %%xmm4, %%xmm2\n\t"
                                                   "movdqa %%xmm1, %%xmm3\n\t"
                                                   "punpcklbw %%xmm4, %%xmm3\n\t"
                                                   "pmullw %%xmm5, %%xmm2\n\t"
                                                   "pmullw %%xmm6, %%xmm3\n\t"
                                                   "paddw %%xmm3, %%xmm2\n\t"
                                                   "paddw %%xmm7, %%xmm2\n\t"
                                                   "psrlw $8, %%xmm2\n\t"
                                                   "punpckhbw %%xmm4, %%xmm0\n\t"
                                                   "punpckhbw %%xmm4, %%xmm1\n\t"
                                                   "pmullw %%xmm5, %%xmm0\n\t"
                                                   "pmullw %%xmm6, %%xmm1\n\t"
                                                   "paddw %%xmm1, %%xmm0\n\t"
                                                   "paddw %%xmm7, %%xmm0\n\t"
                                                   "psrlw $8, %%xmm0\n\t"
                                                   "packuswb %%xmm0, %%xmm2\n\t"
                                                   "movdqu %%xmm2, (%0)\n\t") == CTOOL_TRUE) {
        return CEMIT_KERNEL_SIMD_BLEND_16;
    }
    return cemit_string_equals_literal(template_text, "movdqu (%1), %%xmm0\n\t"
                                                      "movdqu (%0), %%xmm1\n\t"
                                                      "paddusb %%xmm0, %%xmm1\n\t"
                                                      "movdqu %%xmm1, (%0)\n\t") == CTOOL_TRUE
               ? CEMIT_KERNEL_SIMD_ADD_16
               : CEMIT_KERNEL_SIMD_NONE;
}

ctool_bool cemit_assembly_uses_kernel_simd_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_kernel_simd_template_kind(assembly->template_text) !=
                       CEMIT_KERNEL_SIMD_NONE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static cemit_movss_memory_kind_t cemit_movss_memory_template_kind(ctool_string_t template_text) {
    if (cemit_string_equals_literal(template_text, "movss %1, %%xmm0\n\tmovss %%xmm0, %0\n\t") ==
        CTOOL_TRUE) {
        return CEMIT_MOVSS_MEMORY_ROUND_TRIP;
    }
    if (cemit_string_equals_literal(template_text, "movss %0, %%xmm0") == CTOOL_TRUE) {
        return CEMIT_MOVSS_MEMORY_LOAD;
    }
    return cemit_string_equals_literal(template_text, "movss %%xmm0, %0") == CTOOL_TRUE
               ? CEMIT_MOVSS_MEMORY_STORE
               : CEMIT_MOVSS_MEMORY_NONE;
}

ctool_bool cemit_assembly_uses_movss_memory_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_movss_memory_template_kind(assembly->template_text) !=
                       CEMIT_MOVSS_MEMORY_NONE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_assembly_uses_sqrtsd_register_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_string_equals_literal(assembly->template_text, "sqrtsd %1, %0") ==
                       CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_assembly_uses_x87_atan2_memory_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_string_equals_literal(assembly->template_text,
                                               "fldl  %1\n\t"
                                               "fldl  %2\n\t"
                                               "fpatan\n\t"
                                               "fstpl %0\n\t") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_assembly_uses_x87_exp_memory_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_x87_fraction_template_equal(assembly->template_text,
                                                     "fldl   %1\n\t"
                                                     "fldl   %2\n\t"
                                                     "fmulp\n\t"
                                                     "fld    %%st(0)\n\t"
                                                     "frndint\n\t"
                                                     "fsubr  %%st, %%st(1)\n\t"
                                                     "fxch\n\t"
                                                     "f2xm1\n\t"
                                                     "fld1\n\t"
                                                     "faddp\n\t"
                                                     "fscale\n\t"
                                                     "fstp   %%st(1)\n\t"
                                                     "fstpl  %0\n\t") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cemit_movss_memory_operand_is_valid(const cemit_context_t *context,
                                                      const ctool_c_assembly_operand_t *operand,
                                                      const char *constraint, ctool_bool output) {
    const ctool_c_type_node_t *node;
    const ctool_c_type_layout_t *layout;
    ctool_u32 qualifiers;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->type >= context->unit->layout.type_count ||
        operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        context->unit->expressions == (const ctool_c_expression_t *)0 ||
        context->unit->expressions[operand->expression].type != operand->type ||
        cemit_string_equals_literal(operand->constraint, constraint) == CTOOL_FALSE ||
        cemit_underlying_type(context, operand->type, &qualifiers, &node) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[operand->type];
    return node->kind == CTOOL_C_TYPE_FLOAT && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size == 4u &&
                   (qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u &&
                   (output == CTOOL_FALSE || (qualifiers & CTOOL_C_QUAL_CONST) == 0u)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_movss_memory_metadata_is_valid(const cemit_context_t *context,
                                                       const ctool_c_assembly_t *assembly,
                                                       cemit_movss_memory_kind_t kind) {
    const ctool_c_assembly_operand_t *output;
    const ctool_c_assembly_operand_t *input;
    ctool_u32 expected_outputs;
    ctool_u32 expected_inputs;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        kind == CEMIT_MOVSS_MEMORY_NONE) {
        return CTOOL_FALSE;
    }
    expected_outputs = kind == CEMIT_MOVSS_MEMORY_LOAD ? 0u : 1u;
    expected_inputs = kind == CEMIT_MOVSS_MEMORY_STORE ? 0u : 1u;
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_XMM0_CLOBBER) ||
        assembly->output_count != expected_outputs || assembly->input_count != expected_inputs ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        expected_outputs + expected_inputs >
            context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    output = expected_outputs == 0u ? (const ctool_c_assembly_operand_t *)0
                                    : &context->unit->assembly_operands[assembly->first_operand];
    input = expected_inputs == 0u
                ? (const ctool_c_assembly_operand_t *)0
                : &context->unit->assembly_operands[assembly->first_operand + expected_outputs];
    return (output == (const ctool_c_assembly_operand_t *)0 ||
            cemit_movss_memory_operand_is_valid(context, output, "=m", CTOOL_TRUE) == CTOOL_TRUE) &&
                   (input == (const ctool_c_assembly_operand_t *)0 ||
                    cemit_movss_memory_operand_is_valid(context, input, "m", CTOOL_FALSE) ==
                        CTOOL_TRUE)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_status_t cemit_emit_movss_memory_assembly(cemit_context_t *context,
                                                       const ctool_c_assembly_t *assembly,
                                                       ctool_u32 temporary_offset) {
    cemit_movss_memory_kind_t kind = cemit_movss_memory_template_kind(assembly->template_text);
    ctool_bool has_input = kind != CEMIT_MOVSS_MEMORY_STORE ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_bool has_output = kind != CEMIT_MOVSS_MEMORY_LOAD ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_status_t status = CTOOL_OK;
    if (temporary_offset != 0u ||
        cemit_movss_memory_metadata_is_valid(context, assembly, kind) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    if (has_input == CTOOL_TRUE) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_sse_memory(context, CTOOL_X86_MN_MOVSS, CTOOL_TRUE, 0u, 0u, 0, 32u);
        }
    }
    if (status == CTOOL_OK && has_output == CTOOL_TRUE) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_sse_memory(context, CTOOL_X86_MN_MOVSS, CTOOL_FALSE, 0u, 0u, 0, 32u);
        }
    }
    return status;
}

static ctool_bool cemit_kernel_simd_operand_is_valid(const cemit_context_t *context,
                                                     const ctool_c_assembly_operand_t *operand,
                                                     ctool_bool pointer) {
    const ctool_c_type_node_t *node;
    const ctool_c_type_node_t *referent;
    const ctool_c_type_layout_t *layout;
    ctool_u32 qualifiers;
    ctool_u32 referent_qualifiers;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->type >= context->unit->layout.type_count ||
        operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        context->unit->expressions == (const ctool_c_expression_t *)0 ||
        context->unit->expressions[operand->expression].type != operand->type ||
        cemit_string_equals_literal(operand->constraint, "r") == CTOOL_FALSE ||
        cemit_underlying_type(context, operand->type, &qualifiers, &node) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[operand->type];
    if (pointer == CTOOL_FALSE) {
        return layout->is_integer == CTOOL_TRUE && layout->is_object == CTOOL_TRUE &&
                       layout->is_complete_object == CTOOL_TRUE && layout->size == 4u
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (node->kind != CTOOL_C_TYPE_POINTER ||
        cemit_underlying_type(context, node->referenced_type, &referent_qualifiers, &referent) ==
            CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)qualifiers;
    (void)referent_qualifiers;
    return referent->kind != CTOOL_C_TYPE_FUNCTION && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size == 4u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_kernel_simd_metadata_is_valid(const cemit_context_t *context,
                                                      const ctool_c_assembly_t *assembly,
                                                      cemit_kernel_simd_kind_t kind) {
    ctool_u32 expected_flags = CTOOL_C_ASSEMBLY_VOLATILE;
    ctool_u32 expected_inputs = 1u;
    ctool_u32 pointer_inputs = 0u;
    ctool_u32 input;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        kind == CEMIT_KERNEL_SIMD_NONE) {
        return CTOOL_FALSE;
    }
    if (kind == CEMIT_KERNEL_SIMD_COPY_64) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_XMM0_CLOBBER |
                          CTOOL_C_ASSEMBLY_XMM1_CLOBBER | CTOOL_C_ASSEMBLY_XMM2_CLOBBER |
                          CTOOL_C_ASSEMBLY_XMM3_CLOBBER;
        expected_inputs = 2u;
        pointer_inputs = 2u;
    } else if (kind == CEMIT_KERNEL_SIMD_COPY_16) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_XMM0_CLOBBER;
        expected_inputs = 2u;
        pointer_inputs = 2u;
    } else if (kind == CEMIT_KERNEL_SIMD_BROADCAST) {
        expected_flags |= CTOOL_C_ASSEMBLY_XMM0_CLOBBER;
    } else if (kind == CEMIT_KERNEL_SIMD_STORE_16) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
        pointer_inputs = 1u;
    } else if (kind == CEMIT_KERNEL_SIMD_BLEND_16) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_XMM0_CLOBBER |
                          CTOOL_C_ASSEMBLY_XMM1_CLOBBER | CTOOL_C_ASSEMBLY_XMM2_CLOBBER |
                          CTOOL_C_ASSEMBLY_XMM3_CLOBBER | CTOOL_C_ASSEMBLY_XMM4_CLOBBER |
                          CTOOL_C_ASSEMBLY_XMM5_CLOBBER | CTOOL_C_ASSEMBLY_XMM6_CLOBBER |
                          CTOOL_C_ASSEMBLY_XMM7_CLOBBER;
        expected_inputs = 5u;
        pointer_inputs = 2u;
    } else {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_XMM0_CLOBBER |
                          CTOOL_C_ASSEMBLY_XMM1_CLOBBER;
        expected_inputs = 2u;
        pointer_inputs = 2u;
    }
    if (assembly->flags != expected_flags || assembly->output_count != 0u ||
        assembly->input_count != expected_inputs ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        expected_inputs > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    for (input = 0u; input < expected_inputs; input++) {
        if (cemit_kernel_simd_operand_is_valid(
                context, &context->unit->assembly_operands[assembly->first_operand + input],
                input < pointer_inputs ? CTOOL_TRUE : CTOOL_FALSE) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_status_t cemit_kernel_simd_pop_pointer_pair(cemit_context_t *context) {
    ctool_status_t status =
        cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    return status;
}

static ctool_status_t cemit_emit_kernel_simd_copy(cemit_context_t *context,
                                                  cemit_kernel_simd_kind_t kind) {
    ctool_u32 lanes = kind == CEMIT_KERNEL_SIMD_COPY_64 ? 4u : 1u;
    ctool_u32 lane;
    ctool_status_t status = cemit_kernel_simd_pop_pointer_pair(context);
    for (lane = 0u; status == CTOOL_OK && lane < lanes; lane++) {
        status = cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVDQU, CTOOL_TRUE, (ctool_u8)lane, 2u,
                                       (ctool_i32)(lane * 16u), 128u);
    }
    for (lane = 0u; status == CTOOL_OK && lane < lanes; lane++) {
        status = cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVNTDQ, CTOOL_FALSE, (ctool_u8)lane,
                                       0u, (ctool_i32)(lane * 16u), 128u);
    }
    return status;
}

static ctool_status_t cemit_emit_kernel_simd_broadcast(cemit_context_t *context) {
    ctool_status_t status =
        cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOVD, CTOOL_X86_REG_XMM, 0u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_xmm_shuffle_immediate(context, 0u, 0u, 0u);
    }
    return status;
}

static ctool_status_t cemit_emit_kernel_simd_store(cemit_context_t *context) {
    ctool_status_t status =
        cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVNTDQ, CTOOL_FALSE, 0u, 0u, 0, 128u);
    }
    return status;
}

static ctool_status_t cemit_emit_kernel_simd_blend(cemit_context_t *context) {
    ctool_status_t status =
        cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVD, CTOOL_TRUE, 7u, 4u, 0, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVD, CTOOL_TRUE, 6u, 4u, 4, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVD, CTOOL_TRUE, 5u, 4u, 8, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_discard_arguments(context, 12u);
    }
    if (status == CTOOL_OK) {
        status = cemit_kernel_simd_pop_pointer_pair(context);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PUNPCKLWD, CTOOL_X86_REG_XMM, 5u,
                                         CTOOL_X86_REG_XMM, 5u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PUNPCKLWD, CTOOL_X86_REG_XMM, 6u,
                                         CTOOL_X86_REG_XMM, 6u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PUNPCKLWD, CTOOL_X86_REG_XMM, 7u,
                                         CTOOL_X86_REG_XMM, 7u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_xmm_shuffle_immediate(context, 5u, 5u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_xmm_shuffle_immediate(context, 6u, 6u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_xmm_shuffle_immediate(context, 7u, 7u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PXOR, CTOOL_X86_REG_XMM, 4u,
                                         CTOOL_X86_REG_XMM, 4u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVDQU, CTOOL_TRUE, 0u, 2u, 0, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVDQU, CTOOL_TRUE, 1u, 0u, 0, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOVDQA, CTOOL_X86_REG_XMM, 2u,
                                         CTOOL_X86_REG_XMM, 0u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PUNPCKLBW, CTOOL_X86_REG_XMM, 2u,
                                         CTOOL_X86_REG_XMM, 4u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOVDQA, CTOOL_X86_REG_XMM, 3u,
                                         CTOOL_X86_REG_XMM, 1u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PUNPCKLBW, CTOOL_X86_REG_XMM, 3u,
                                         CTOOL_X86_REG_XMM, 4u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PMULLW, CTOOL_X86_REG_XMM, 2u,
                                         CTOOL_X86_REG_XMM, 5u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PMULLW, CTOOL_X86_REG_XMM, 3u,
                                         CTOOL_X86_REG_XMM, 6u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PADDW, CTOOL_X86_REG_XMM, 2u,
                                         CTOOL_X86_REG_XMM, 3u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PADDW, CTOOL_X86_REG_XMM, 2u,
                                         CTOOL_X86_REG_XMM, 7u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_xmm_shift_immediate(context, 2u, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PUNPCKHBW, CTOOL_X86_REG_XMM, 0u,
                                         CTOOL_X86_REG_XMM, 4u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PUNPCKHBW, CTOOL_X86_REG_XMM, 1u,
                                         CTOOL_X86_REG_XMM, 4u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PMULLW, CTOOL_X86_REG_XMM, 0u,
                                         CTOOL_X86_REG_XMM, 5u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PMULLW, CTOOL_X86_REG_XMM, 1u,
                                         CTOOL_X86_REG_XMM, 6u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PADDW, CTOOL_X86_REG_XMM, 0u,
                                         CTOOL_X86_REG_XMM, 1u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PADDW, CTOOL_X86_REG_XMM, 0u,
                                         CTOOL_X86_REG_XMM, 7u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_xmm_shift_immediate(context, 0u, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PACKUSWB, CTOOL_X86_REG_XMM, 2u,
                                         CTOOL_X86_REG_XMM, 0u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVDQU, CTOOL_FALSE, 2u, 0u, 0, 128u);
    }
    return status;
}

static ctool_status_t cemit_emit_kernel_simd_add(cemit_context_t *context) {
    ctool_status_t status = cemit_kernel_simd_pop_pointer_pair(context);
    if (status == CTOOL_OK) {
        status = cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVDQU, CTOOL_TRUE, 0u, 2u, 0, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVDQU, CTOOL_TRUE, 1u, 0u, 0, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_PADDUSB, CTOOL_X86_REG_XMM, 1u,
                                         CTOOL_X86_REG_XMM, 0u, 128u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_simd_memory(context, CTOOL_X86_MN_MOVDQU, CTOOL_FALSE, 1u, 0u, 0, 128u);
    }
    return status;
}

ctool_status_t cemit_emit_kernel_simd_assembly(cemit_context_t *context,
                                                      const ctool_c_assembly_t *assembly,
                                                      ctool_u32 temporary_offset) {
    cemit_kernel_simd_kind_t kind = cemit_kernel_simd_template_kind(assembly->template_text);
    if (temporary_offset != 0u ||
        cemit_kernel_simd_metadata_is_valid(context, assembly, kind) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    if (kind == CEMIT_KERNEL_SIMD_COPY_64 || kind == CEMIT_KERNEL_SIMD_COPY_16) {
        return cemit_emit_kernel_simd_copy(context, kind);
    }
    if (kind == CEMIT_KERNEL_SIMD_BROADCAST) {
        return cemit_emit_kernel_simd_broadcast(context);
    }
    if (kind == CEMIT_KERNEL_SIMD_STORE_16) {
        return cemit_emit_kernel_simd_store(context);
    }
    if (kind == CEMIT_KERNEL_SIMD_BLEND_16) {
        return cemit_emit_kernel_simd_blend(context);
    }
    return cemit_emit_kernel_simd_add(context);
}
