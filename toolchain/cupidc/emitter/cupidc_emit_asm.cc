/**
 * @file cupidc_emit_asm.cc
 * @brief Dispatch inline assembly in the CupidC emitter.
 *
 * Selects the supported instruction and operand paths and handles
 * descriptor-table, port, and simple template forms.
 */

#include "cupidc_emit_internal.h"

typedef enum {
    CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_NONE = 0,
    CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA,
    CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_RELOAD_CODE,
    CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL,
    CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS
} cemit_descriptor_table_assembly_kind_t;

static cemit_descriptor_table_assembly_kind_t
cemit_descriptor_table_assembly_kind(ctool_string_t template_text) {
    if (cemit_string_equals_literal(template_text, "lgdt %0\n"
                                                   "mov $0x10, %%ax\n"
                                                   "mov %%ax, %%ds\n"
                                                   "mov %%ax, %%es\n"
                                                   "mov %%ax, %%ss\n") == CTOOL_TRUE) {
        return CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA;
    }
    if (cemit_string_equals_literal(template_text, "pushl $0x08\n"
                                                   "pushl $1f\n"
                                                   "lretl\n"
                                                   "1:\n") == CTOOL_TRUE) {
        return CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_RELOAD_CODE;
    }
    if (cemit_string_equals_literal(template_text, "lgdt %0\n"
                                                   "mov $0x10, %%ax\n"
                                                   "mov %%ax, %%ds\n"
                                                   "mov %%ax, %%es\n"
                                                   "mov %%ax, %%ss\n"
                                                   "ljmp $0x08, $1f\n"
                                                   "1:\n") == CTOOL_TRUE) {
        return CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL;
    }
    return cemit_string_equals_literal(template_text, "mov %0, %%gs") == CTOOL_TRUE
               ? CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS
               : CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_NONE;
}

ctool_bool cemit_assembly_uses_descriptor_table_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_descriptor_table_assembly_kind(assembly->template_text) !=
                       CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_NONE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool
cemit_descriptor_table_memory_operand_is_valid(const cemit_context_t *context,
                                               const ctool_c_assembly_operand_t *operand) {
    const ctool_c_type_node_t *node;
    const ctool_c_type_layout_t *layout;
    ctool_u32 qualifiers;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->type >= context->unit->layout.type_count ||
        operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        context->unit->expressions == (const ctool_c_expression_t *)0 ||
        context->unit->expressions[operand->expression].type != operand->type ||
        cemit_string_equals_literal(operand->constraint, "m") == CTOOL_FALSE ||
        cemit_underlying_type(context, operand->type, &qualifiers, &node) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)node;
    layout = &context->unit->layout.types[operand->type];
    return layout->is_object == CTOOL_TRUE && layout->is_complete_object == CTOOL_TRUE &&
                   layout->size == 6u && (qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool
cemit_descriptor_table_selector_operand_is_valid(const cemit_context_t *context,
                                                 const ctool_c_assembly_operand_t *operand) {
    const ctool_c_type_layout_t *layout;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->type >= context->unit->layout.type_count ||
        operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        context->unit->expressions == (const ctool_c_expression_t *)0 ||
        context->unit->expressions[operand->expression].type != operand->type ||
        cemit_string_equals_literal(operand->constraint, "r") == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[operand->type];
    return layout->is_integer == CTOOL_TRUE && layout->size == 2u ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_bool
cemit_descriptor_table_metadata_is_valid(const cemit_context_t *context,
                                         const ctool_c_assembly_t *assembly,
                                         cemit_descriptor_table_assembly_kind_t kind) {
    const ctool_c_assembly_operand_t *operand;
    ctool_u32 expected_flags = CTOOL_C_ASSEMBLY_VOLATILE;
    ctool_u32 expected_inputs = 0u;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        kind == CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_NONE) {
        return CTOOL_FALSE;
    }
    if (kind == CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA ||
        kind == CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_AX_CLOBBER;
        expected_inputs = 1u;
    } else if (kind == CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_RELOAD_CODE) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    } else if (kind == CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS) {
        expected_inputs = 1u;
    }
    if (assembly->flags != expected_flags || assembly->output_count != 0u ||
        assembly->input_count != expected_inputs ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        expected_inputs > context->unit->assembly_operand_count - assembly->first_operand ||
        (expected_inputs != 0u &&
         context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0)) {
        return CTOOL_FALSE;
    }
    if (expected_inputs == 0u) {
        return CTOOL_TRUE;
    }
    operand = &context->unit->assembly_operands[assembly->first_operand];
    return kind == CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS
               ? cemit_descriptor_table_selector_operand_is_valid(context, operand)
               : cemit_descriptor_table_memory_operand_is_valid(context, operand);
}

static ctool_status_t cemit_emit_far_code_reload(cemit_context_t *context) {
    ctool_u32 call_patch = 0u;
    ctool_u32 call_after = 0u;
    ctool_u32 jump_patch = 0u;
    ctool_u32 jump_after = 0u;
    ctool_u32 continuation;
    ctool_u32 trampoline;
    ctool_u32 done;
    ctool_status_t status = cemit_x86_push_integer(context, 0x08u);
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_CALL, &call_patch, &call_after);
    }
    continuation = ctool_buffer_mark(context->active_text);
    if (status == CTOOL_OK && continuation != call_after) {
        status = CTOOL_ERR_INTERNAL;
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_branch(context, CTOOL_X86_MN_JMP, &jump_patch, &jump_after);
    }
    trampoline = ctool_buffer_mark(context->active_text);
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_RETF);
    }
    done = ctool_buffer_mark(context->active_text);
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, call_patch, call_after, trampoline);
    }
    if (status == CTOOL_OK) {
        status = cemit_patch_branch(context->active_text, jump_patch, jump_after, done);
    }
    return status;
}

static ctool_status_t cemit_emit_descriptor_table_assembly(cemit_context_t *context,
                                                           const ctool_c_assembly_t *assembly,
                                                           ctool_u32 temporary_offset) {
    cemit_descriptor_table_assembly_kind_t kind =
        cemit_descriptor_table_assembly_kind(assembly->template_text);
    ctool_status_t status = CTOOL_OK;
    if (temporary_offset != 0u ||
        cemit_descriptor_table_metadata_is_valid(context, assembly, kind) == CTOOL_FALSE) {
        return cemit_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                                  &assembly->location,
                                  "GNU descriptor-table assembly is outside this i386 emission "
                                  "slice");
    }
    if (kind == CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA ||
        kind == CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_lgdt_memory(context, 0u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_move_ax_immediate(context, 0x10u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_move_segment_ax(context, 3u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_move_segment_ax(context, 0u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_move_segment_ax(context, 2u);
        }
    } else if (kind == CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_move_segment_ax(context, 5u);
        }
    }
    if (status == CTOOL_OK && (kind == CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_RELOAD_CODE ||
                               kind == CEMIT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL)) {
        status = cemit_emit_far_code_reload(context);
    }
    return status;
}

static ctool_bool cemit_port_io_operand_matches(const cemit_context_t *context,
                                                const ctool_c_assembly_operand_t *operand,
                                                const char *constraint, ctool_u32 size,
                                                ctool_bool pointer, ctool_bool output) {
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
    if (layout->size != size || layout->is_object == CTOOL_FALSE ||
        layout->is_complete_object == CTOOL_FALSE ||
        (output == CTOOL_TRUE && (qualifiers & (CTOOL_C_QUAL_CONST | CTOOL_C_QUAL_ATOMIC)) != 0u)) {
        return CTOOL_FALSE;
    }
    return pointer == CTOOL_TRUE ? cemit_ir_type_is_i32_pointer(context, operand->type)
                                 : layout->is_integer;
}

static ctool_bool cemit_port_io_port_operand_matches(const cemit_context_t *context,
                                                     const ctool_c_assembly_operand_t *operand) {
    return cemit_port_io_operand_matches(context, operand, "d", 2u, CTOOL_FALSE, CTOOL_FALSE) ==
                       CTOOL_TRUE ||
                   cemit_port_io_operand_matches(context, operand, "Nd", 2u, CTOOL_FALSE,
                                                 CTOOL_FALSE) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_port_io_metadata_is_valid(const cemit_context_t *context,
                                                  const ctool_c_assembly_t *assembly,
                                                  cemit_port_io_kind_t kind) {
    const ctool_c_assembly_operand_t *operands;
    ctool_u32 width;
    ctool_bool input_form;
    if (kind == CEMIT_PORT_IO_NONE || (assembly->flags & CTOOL_C_ASSEMBLY_BASIC) != 0u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    operands = &context->unit->assembly_operands[assembly->first_operand];
    if (kind == CEMIT_PORT_IO_INSW || kind == CEMIT_PORT_IO_OUTSW) {
        ctool_u32 expected_flags = kind == CEMIT_PORT_IO_INSW
                                       ? CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER
                                       : CTOOL_C_ASSEMBLY_VOLATILE;
        const char *pointer_constraint = kind == CEMIT_PORT_IO_INSW ? "+D" : "+S";
        return assembly->flags == expected_flags && assembly->output_count == 2u &&
                       assembly->input_count == 1u &&
                       assembly->first_operand <= context->unit->assembly_operand_count - 3u &&
                       cemit_port_io_operand_matches(context, &operands[0], pointer_constraint, 4u,
                                                     CTOOL_TRUE, CTOOL_TRUE) == CTOOL_TRUE &&
                       cemit_port_io_operand_matches(context, &operands[1], "+c", 4u, CTOOL_FALSE,
                                                     CTOOL_TRUE) == CTOOL_TRUE &&
                       cemit_port_io_port_operand_matches(context, &operands[2]) == CTOOL_TRUE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    input_form = kind == CEMIT_PORT_IO_INB || kind == CEMIT_PORT_IO_INW || kind == CEMIT_PORT_IO_INL
                     ? CTOOL_TRUE
                     : CTOOL_FALSE;
    width = kind == CEMIT_PORT_IO_INB || kind == CEMIT_PORT_IO_OUTB   ? 1u
            : kind == CEMIT_PORT_IO_INW || kind == CEMIT_PORT_IO_OUTW ? 2u
                                                                      : 4u;
    if (assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE ||
        assembly->output_count != (input_form == CTOOL_TRUE ? 1u : 0u) ||
        assembly->input_count != (input_form == CTOOL_TRUE ? 1u : 2u) ||
        assembly->first_operand > context->unit->assembly_operand_count - 2u) {
        return CTOOL_FALSE;
    }
    if (input_form == CTOOL_TRUE) {
        return cemit_port_io_operand_matches(context, &operands[0], "=a", width, CTOOL_FALSE,
                                             CTOOL_TRUE) == CTOOL_TRUE &&
                       cemit_port_io_port_operand_matches(context, &operands[1]) == CTOOL_TRUE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    return cemit_port_io_operand_matches(context, &operands[0], "a", width, CTOOL_FALSE,
                                         CTOOL_FALSE) == CTOOL_TRUE &&
                   cemit_port_io_port_operand_matches(context, &operands[1]) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cemit_emit_port_io_failure(cemit_context_t *context,
                                                 const ctool_c_assembly_t *assembly) {
    return cemit_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                              &assembly->location,
                              "GNU inline assembly template is outside this i386 emission slice");
}

static ctool_status_t cemit_emit_port_io_scalar(cemit_context_t *context,
                                                const ctool_c_assembly_t *assembly,
                                                cemit_port_io_kind_t kind) {
    ctool_bool input_form =
        kind == CEMIT_PORT_IO_INB || kind == CEMIT_PORT_IO_INW || kind == CEMIT_PORT_IO_INL
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    ctool_u16 width = kind == CEMIT_PORT_IO_INB || kind == CEMIT_PORT_IO_OUTB   ? 8u
                      : kind == CEMIT_PORT_IO_INW || kind == CEMIT_PORT_IO_OUTW ? 16u
                                                                                : 32u;
    ctool_x86_reg_class_t accumulator_class = width == 8u    ? CTOOL_X86_REG_GPR8
                                              : width == 16u ? CTOOL_X86_REG_GPR16
                                                             : CTOOL_X86_REG_GPR32;
    ctool_status_t status =
        cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
    if (status == CTOOL_OK && input_form == CTOOL_FALSE) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(
            context, input_form == CTOOL_TRUE ? CTOOL_X86_MN_IN : CTOOL_X86_MN_OUT,
            input_form == CTOOL_TRUE ? accumulator_class : CTOOL_X86_REG_GPR16,
            input_form == CTOOL_TRUE ? 0u : 2u,
            input_form == CTOOL_TRUE ? CTOOL_X86_REG_GPR16 : accumulator_class,
            input_form == CTOOL_TRUE ? 2u : 0u, width);
    }
    if (status == CTOOL_OK && input_form == CTOOL_TRUE) {
        const ctool_c_assembly_operand_t *output =
            &context->unit->assembly_operands[assembly->first_operand];
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 1u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status =
                cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_ecx_at_eax(context, output->type);
        }
    }
    return status;
}

static ctool_status_t cemit_emit_port_io_string(cemit_context_t *context,
                                                const ctool_c_assembly_t *assembly,
                                                cemit_port_io_kind_t kind,
                                                ctool_u32 temporary_offset) {
    const ctool_c_assembly_operand_t *outputs =
        &context->unit->assembly_operands[assembly->first_operand];
    ctool_u8 string_register = kind == CEMIT_PORT_IO_INSW ? 7u : 6u;
    ctool_x86_mnemonic_t mnemonic =
        kind == CEMIT_PORT_IO_INSW ? CTOOL_X86_MN_INSW : CTOOL_X86_MN_OUTSW;
    ctool_status_t status;
    if (temporary_offset < 12u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_store_local_register(context, temporary_offset, 8u, string_register);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 2u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 4u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_eax(context, outputs[1].type);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 1u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, 0u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_eax(context, outputs[0].type);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32,
                                         string_register, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_CLD);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_repeat_string(context, mnemonic, 16u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_local_register(context, 0u, temporary_offset, 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_ecx_at_eax(context, outputs[1].type);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 1u,
                                         CTOOL_X86_REG_GPR32, string_register, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_local_register(context, 0u, temporary_offset, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_ecx_at_eax(context, outputs[0].type);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_local_register(context, string_register, temporary_offset, 8u);
    }
    return status;
}

static ctool_status_t cemit_emit_port_io_assembly(cemit_context_t *context,
                                                  const ctool_c_assembly_t *assembly,
                                                  ctool_u32 temporary_offset) {
    cemit_port_io_kind_t kind = cemit_port_io_template_kind(assembly->template_text);
    if (cemit_port_io_metadata_is_valid(context, assembly, kind) == CTOOL_FALSE) {
        return cemit_emit_port_io_failure(context, assembly);
    }
    if (kind == CEMIT_PORT_IO_INSW || kind == CEMIT_PORT_IO_OUTSW) {
        return cemit_emit_port_io_string(context, assembly, kind, temporary_offset);
    }
    return cemit_emit_port_io_scalar(context, assembly, kind);
}

static ctool_bool cemit_assembly_output_type_is_valid(const cemit_context_t *context,
                                                      const ctool_c_assembly_operand_t *operand) {
    const ctool_c_type_node_t *node;
    const ctool_c_type_layout_t *layout;
    ctool_u32 qualifiers;
    ctool_u32 required_size;
    ctool_bool is_pointer;
    if (operand->type >= context->unit->layout.type_count ||
        cemit_underlying_type(context, operand->type, &qualifiers, &node) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)node;
    layout = &context->unit->layout.types[operand->type];
    is_pointer = cemit_ir_type_is_i32_pointer(context, operand->type);
    required_size = cemit_string_equals_literal(operand->constraint, "=qm") == CTOOL_TRUE ? 1u : 4u;
    return (qualifiers & (CTOOL_C_QUAL_CONST | CTOOL_C_QUAL_ATOMIC)) == 0u &&
                   layout->is_object == CTOOL_TRUE && layout->is_complete_object == CTOOL_TRUE &&
                   ((is_pointer == CTOOL_TRUE &&
                     cemit_string_equals_literal(operand->constraint, "=r") == CTOOL_TRUE &&
                     layout->size == 4u) ||
                    (is_pointer == CTOOL_FALSE && layout->is_integer == CTOOL_TRUE &&
                     layout->size == required_size))
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cemit_plan_assembly_registers(cemit_context_t *context,
                                                    const ctool_c_assembly_t *assembly,
                                                    ctool_u8 registers[4]) {
    ctool_u32 used = 0u;
    ctool_u32 output;
    if (assembly->output_count == 0u || assembly->output_count > 4u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        cemit_add_overflows(assembly->output_count, assembly->input_count) == CTOOL_TRUE ||
        assembly->output_count + assembly->input_count >
            context->unit->assembly_operand_count - assembly->first_operand) {
        return CTOOL_ERR_INTERNAL;
    }
    for (output = 0u; output < assembly->output_count; output++) {
        const ctool_c_assembly_operand_t *operand =
            &context->unit->assembly_operands[assembly->first_operand + output];
        ctool_u8 reg = 0u;
        if (cemit_assembly_output_fixed_register(operand->constraint, &reg) == CTOOL_TRUE) {
            if ((used & (1u << reg)) != 0u) {
                return CTOOL_ERR_INTERNAL;
            }
            registers[output] = reg;
            used |= 1u << reg;
        } else if (cemit_string_equals_literal(operand->constraint, "=r") == CTOOL_FALSE &&
                   cemit_string_equals_literal(operand->constraint, "=qm") == CTOOL_FALSE) {
            return CTOOL_ERR_INTERNAL;
        }
    }
    for (output = 0u; output < assembly->output_count; output++) {
        const ctool_c_assembly_operand_t *operand =
            &context->unit->assembly_operands[assembly->first_operand + output];
        ctool_u8 reg;
        if (cemit_assembly_output_fixed_register(operand->constraint, &reg) == CTOOL_TRUE) {
            continue;
        }
        for (reg = 0u; reg < 4u && (used & (1u << reg)) != 0u; reg++) {
        }
        if (reg == 4u) {
            return CTOOL_ERR_INTERNAL;
        }
        registers[output] = reg;
        used |= 1u << reg;
    }
    return CTOOL_OK;
}

static void cemit_assembly_skip_space(ctool_string_t text, ctool_u32 *cursor) {
    while (*cursor < text.size && (text.data[*cursor] == ' ' || text.data[*cursor] == '\t' ||
                                   text.data[*cursor] == '\r' || text.data[*cursor] == '\n')) {
        (*cursor)++;
    }
}

static ctool_bool cemit_assembly_take_literal(ctool_string_t text, ctool_u32 *cursor,
                                              const char *literal) {
    ctool_u32 start = *cursor;
    ctool_u32 index = 0u;
    if (literal == (const char *)0) {
        return CTOOL_FALSE;
    }
    while (literal[index] != '\0') {
        if (*cursor >= text.size || text.data[*cursor] != literal[index]) {
            *cursor = start;
            return CTOOL_FALSE;
        }
        (*cursor)++;
        index++;
    }
    return CTOOL_TRUE;
}

static ctool_bool cemit_assembly_take_word(ctool_string_t text, ctool_u32 *cursor,
                                           const char *word) {
    ctool_u32 start = *cursor;
    ctool_u32 index = 0u;
    while (word[index] != '\0' && *cursor < text.size && text.data[*cursor] == word[index]) {
        (*cursor)++;
        index++;
    }
    if (word[index] != '\0' ||
        (*cursor < text.size &&
         ((text.data[*cursor] >= 'a' && text.data[*cursor] <= 'z') ||
          (text.data[*cursor] >= 'A' && text.data[*cursor] <= 'Z') ||
          (text.data[*cursor] >= '0' && text.data[*cursor] <= '9') || text.data[*cursor] == '_'))) {
        *cursor = start;
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

static ctool_bool cemit_assembly_take_no_operand_instruction(ctool_string_t text, ctool_u32 *cursor,
                                                             ctool_x86_mnemonic_t *mnemonic_out) {
    if (cemit_assembly_take_word(text, cursor, "pause") == CTOOL_TRUE) {
        *mnemonic_out = CTOOL_X86_MN_PAUSE;
    } else if (cemit_assembly_take_word(text, cursor, "nop") == CTOOL_TRUE) {
        *mnemonic_out = CTOOL_X86_MN_NOP;
    } else if (cemit_assembly_take_word(text, cursor, "sti") == CTOOL_TRUE) {
        *mnemonic_out = CTOOL_X86_MN_STI;
    } else if (cemit_assembly_take_word(text, cursor, "hlt") == CTOOL_TRUE) {
        *mnemonic_out = CTOOL_X86_MN_HLT;
    } else if (cemit_assembly_take_word(text, cursor, "cli") == CTOOL_TRUE) {
        *mnemonic_out = CTOOL_X86_MN_CLI;
    } else if (cemit_assembly_take_word(text, cursor, "cld") == CTOOL_TRUE) {
        *mnemonic_out = CTOOL_X86_MN_CLD;
    } else if (cemit_assembly_take_word(text, cursor, "sfence") == CTOOL_TRUE) {
        *mnemonic_out = CTOOL_X86_MN_SFENCE;
    } else if (cemit_assembly_take_word(text, cursor, "fninit") == CTOOL_TRUE) {
        *mnemonic_out = CTOOL_X86_MN_FNINIT;
    } else {
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

static ctool_bool cemit_assembly_take_operand(ctool_string_t text, ctool_u32 *cursor,
                                              ctool_u32 *operand_out) {
    ctool_u32 operand = 0u;
    ctool_bool saw_digit = CTOOL_FALSE;
    cemit_assembly_skip_space(text, cursor);
    if (*cursor >= text.size || text.data[*cursor] != '%') {
        return CTOOL_FALSE;
    }
    (*cursor)++;
    while (*cursor < text.size && text.data[*cursor] >= '0' && text.data[*cursor] <= '9') {
        ctool_u32 digit = (ctool_u32)(text.data[*cursor] - '0');
        if (operand > (0xffffffffu - digit) / 10u) {
            return CTOOL_FALSE;
        }
        operand = operand * 10u + digit;
        (*cursor)++;
        saw_digit = CTOOL_TRUE;
    }
    if (saw_digit == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    *operand_out = operand;
    return CTOOL_TRUE;
}

static ctool_bool cemit_assembly_take_gpr32(ctool_string_t text, ctool_u32 *cursor,
                                            ctool_u8 *register_out) {
    if (cemit_assembly_take_literal(text, cursor, "%%eax") == CTOOL_TRUE) {
        *register_out = 0u;
    } else if (cemit_assembly_take_literal(text, cursor, "%%ecx") == CTOOL_TRUE) {
        *register_out = 1u;
    } else if (cemit_assembly_take_literal(text, cursor, "%%edx") == CTOOL_TRUE) {
        *register_out = 2u;
    } else if (cemit_assembly_take_literal(text, cursor, "%%ebx") == CTOOL_TRUE) {
        *register_out = 3u;
    } else if (cemit_assembly_take_literal(text, cursor, "%%esp") == CTOOL_TRUE) {
        *register_out = 4u;
    } else if (cemit_assembly_take_literal(text, cursor, "%%ebp") == CTOOL_TRUE) {
        *register_out = 5u;
    } else if (cemit_assembly_take_literal(text, cursor, "%%esi") == CTOOL_TRUE) {
        *register_out = 6u;
    } else if (cemit_assembly_take_literal(text, cursor, "%%edi") == CTOOL_TRUE) {
        *register_out = 7u;
    } else {
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

static ctool_bool cemit_assembly_register_snapshot_template(ctool_string_t text,
                                                            ctool_u8 *source_register_out) {
    ctool_u32 cursor = 0u;
    ctool_u32 operand = CTOOL_C_AST_NONE;
    cemit_assembly_skip_space(text, &cursor);
    if (cemit_assembly_take_word(text, &cursor, "mov") == CTOOL_FALSE &&
        cemit_assembly_take_word(text, &cursor, "movl") == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    cemit_assembly_skip_space(text, &cursor);
    if (cemit_assembly_take_gpr32(text, &cursor, source_register_out) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    cemit_assembly_skip_space(text, &cursor);
    if (cursor >= text.size || text.data[cursor] != ',') {
        return CTOOL_FALSE;
    }
    cursor++;
    if (cemit_assembly_take_operand(text, &cursor, &operand) == CTOOL_FALSE || operand != 0u) {
        return CTOOL_FALSE;
    }
    cemit_assembly_skip_space(text, &cursor);
    return cursor == text.size ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_bool cemit_assembly_return_slot_snapshot_template(ctool_string_t text) {
    ctool_u32 cursor = 0u;
    ctool_u32 operand = CTOOL_C_AST_NONE;
    cemit_assembly_skip_space(text, &cursor);
    if (cemit_assembly_take_word(text, &cursor, "movl") == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    cemit_assembly_skip_space(text, &cursor);
    if (cemit_assembly_take_literal(text, &cursor, "4(%%ebp)") == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    cemit_assembly_skip_space(text, &cursor);
    if (cursor >= text.size || text.data[cursor] != ',') {
        return CTOOL_FALSE;
    }
    cursor++;
    if (cemit_assembly_take_operand(text, &cursor, &operand) == CTOOL_FALSE || operand != 0u) {
        return CTOOL_FALSE;
    }
    cemit_assembly_skip_space(text, &cursor);
    return cursor == text.size ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_bool cemit_assembly_flags_snapshot_template(ctool_string_t text,
                                                         ctool_bool *disable_interrupts_out) {
    ctool_u32 cursor = 0u;
    ctool_u32 separator_start;
    ctool_u32 operand = CTOOL_C_AST_NONE;
    ctool_bool saw_line_break = CTOOL_FALSE;
    cemit_assembly_skip_space(text, &cursor);
    if (cemit_assembly_take_word(text, &cursor, "pushf") == CTOOL_FALSE &&
        cemit_assembly_take_word(text, &cursor, "pushfl") == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    separator_start = cursor;
    while (cursor < text.size && (text.data[cursor] == ' ' || text.data[cursor] == '\t' ||
                                  text.data[cursor] == '\r' || text.data[cursor] == '\n')) {
        if (text.data[cursor] == '\r' || text.data[cursor] == '\n') {
            saw_line_break = CTOOL_TRUE;
        }
        cursor++;
    }
    if (cursor < text.size && text.data[cursor] == ';') {
        cursor++;
        cemit_assembly_skip_space(text, &cursor);
    } else if (saw_line_break == CTOOL_FALSE) {
        cursor = separator_start;
        return CTOOL_FALSE;
    }
    if (cemit_assembly_take_word(text, &cursor, "pop") == CTOOL_FALSE &&
        cemit_assembly_take_word(text, &cursor, "popl") == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (cemit_assembly_take_operand(text, &cursor, &operand) == CTOOL_FALSE || operand != 0u) {
        return CTOOL_FALSE;
    }
    cemit_assembly_skip_space(text, &cursor);
    if (cursor == text.size) {
        *disable_interrupts_out = CTOOL_FALSE;
        return CTOOL_TRUE;
    }
    if (text.data[cursor] != ';') {
        return CTOOL_FALSE;
    }
    cursor++;
    cemit_assembly_skip_space(text, &cursor);
    if (cemit_assembly_take_word(text, &cursor, "cli") == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    cemit_assembly_skip_space(text, &cursor);
    if (cursor != text.size) {
        return CTOOL_FALSE;
    }
    *disable_interrupts_out = CTOOL_TRUE;
    return CTOOL_TRUE;
}

ctool_bool cemit_assembly_uses_flags_restore_path(const ctool_c_assembly_t *assembly) {
    return assembly != (const ctool_c_assembly_t *)0 &&
                   cemit_string_equals_literal(assembly->template_text, "pushl %0\n\tpopfl\n\t") ==
                       CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_flags_restore_metadata_is_valid(const cemit_context_t *context,
                                                        const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    const ctool_c_type_layout_t *layout;
    if (context == (const cemit_context_t *)0 || assembly == (const ctool_c_assembly_t *)0 ||
        cemit_assembly_uses_flags_restore_path(assembly) == CTOOL_FALSE ||
        assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_CC_CLOBBER) ||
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
        cemit_string_equals_literal(operand->constraint, "r") == CTOOL_FALSE ||
        context->unit->expressions[operand->expression].type != operand->type ||
        cemit_type_has_atomic_qualification(context, operand->type) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[operand->type];
    return layout->is_integer == CTOOL_TRUE && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size == 4u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cemit_emit_flags_restore_assembly(cemit_context_t *context,
                                                        const ctool_c_assembly_t *assembly,
                                                        ctool_u32 temporary_offset) {
    ctool_status_t status;
    if (temporary_offset != 0u ||
        cemit_flags_restore_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_PUSH, CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_POPF);
    }
    return status;
}

static ctool_bool cemit_assembly_snapshot_output_is_valid(const cemit_context_t *context,
                                                          const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand =
        assembly->output_count == 1u &&
                context->unit->assembly_operands != (const ctool_c_assembly_operand_t *)0
            ? &context->unit->assembly_operands[assembly->first_operand]
            : (const ctool_c_assembly_operand_t *)0;
    return assembly->flags == CTOOL_C_ASSEMBLY_VOLATILE && assembly->output_count == 1u &&
                   assembly->input_count == 0u &&
                   operand != (const ctool_c_assembly_operand_t *)0 &&
                   cemit_string_equals_literal(operand->constraint, "=r") == CTOOL_TRUE &&
                   cemit_ir_type_is_i32_integer(context, operand->type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t cemit_emit_kernel_bss_clear_assembly(cemit_context_t *context,
                                                           const ctool_c_assembly_t *assembly) {
    ctool_u32 bss_start_binding;
    ctool_u32 kernel_end_binding;
    ctool_u32 bss_start_symbol;
    ctool_u32 kernel_end_symbol;
    ctool_u32 stack_top;
    ctool_status_t status;
    if (cemit_kernel_bss_clear_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE ||
        cemit_kernel_bss_clear_stack_top(assembly->template_text, &stack_top) == CTOOL_FALSE ||
        cemit_find_external_object_binding(context, ctool_string("_bss_start"),
                                           &bss_start_binding) == CTOOL_FALSE ||
        cemit_find_external_object_binding(context, ctool_string("_kernel_end"),
                                           &kernel_end_binding) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_ensure_binding_symbol(context, bss_start_binding, &bss_start_symbol);
    if (status == CTOOL_OK) {
        status = cemit_ensure_binding_symbol(context, kernel_end_binding, &kernel_end_symbol);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_constant(context, 4u, stack_top);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 5u,
                                         CTOOL_X86_REG_GPR32, 4u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_symbol(context, 7u, bss_start_symbol);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_symbol(context, 1u, kernel_end_symbol);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_SUB, CTOOL_X86_REG_GPR32, 1u,
                                         CTOOL_X86_REG_GPR32, 7u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_shift_register(context, CTOOL_X86_MN_SHR, 1u, 2u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_CLD);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_repeat_string(context, CTOOL_X86_MN_STOSD, 32u);
    }
    return status;
}

static ctool_status_t cemit_emit_assembly_template(cemit_context_t *context,
                                                   const ctool_c_assembly_t *assembly,
                                                   const ctool_u8 registers[4]) {
    ctool_u32 cursor = 0u;
    ctool_u32 output;
    ctool_u8 snapshot_source_register = 0u;
    ctool_bool snapshot_disables_interrupts = CTOOL_FALSE;
    ctool_bool emitted_instruction = CTOOL_FALSE;
    ctool_bool has_pointer_output = CTOOL_FALSE;
    ctool_status_t status = CTOOL_OK;
    if (cemit_naked_ipi_wrapper_template(assembly->template_text, (ctool_string_t *)0) ==
        CTOOL_TRUE) {
        ctool_u32 symbol = CTOOL_C_AST_NONE;
        if (cemit_naked_control_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_ensure_binding_symbol(context, assembly->direct_call_binding_plus_one - 1u,
                                             &symbol);
        if (status == CTOOL_OK) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_PUSHA);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_call_symbol(context, symbol);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_POPA);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_IRET);
        }
        return status;
    }
    if (cemit_naked_panic_template(assembly->template_text) == CTOOL_TRUE) {
        ctool_u32 loop_target;
        ctool_u32 jump_patch = 0u;
        ctool_u32 jump_after = 0u;
        if (cemit_naked_control_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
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
    if (cemit_string_equals_literal(assembly->template_text, "call 1f\n1: popl %0") == CTOOL_TRUE) {
        ctool_u32 patch_offset = 0u;
        ctool_u32 after_call = 0u;
        if (cemit_assembly_snapshot_output_is_valid(context, assembly) == CTOOL_FALSE) {
            return cemit_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                                      &assembly->location,
                                      "GNU inline assembly template is outside this i386 emission "
                                      "slice");
        }
        status = cemit_x86_branch(context, CTOOL_X86_MN_CALL, &patch_offset, &after_call);
        if (status == CTOOL_OK && (patch_offset > 0xfffffffbu || after_call != patch_offset + 4u)) {
            status = CTOOL_ERR_INTERNAL;
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32,
                                            registers[0], 32u);
        }
        return status;
    }
    if (cemit_assembly_register_snapshot_template(assembly->template_text,
                                                  &snapshot_source_register) == CTOOL_TRUE) {
        if (cemit_assembly_snapshot_output_is_valid(context, assembly) == CTOOL_FALSE) {
            return cemit_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                                      &assembly->location,
                                      "GNU inline assembly template is outside this i386 emission "
                                      "slice");
        }
        return cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, registers[0],
                                       CTOOL_X86_REG_GPR32, snapshot_source_register, 32u);
    }
    if (cemit_assembly_return_slot_snapshot_template(assembly->template_text) == CTOOL_TRUE) {
        if (cemit_assembly_snapshot_output_is_valid(context, assembly) == CTOOL_FALSE) {
            return cemit_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                                      &assembly->location,
                                      "GNU inline assembly template is outside this i386 emission "
                                      "slice");
        }
        return cemit_x86_load_register_at_register(context, registers[0], 5u, 4u);
    }
    if (cemit_assembly_flags_snapshot_template(assembly->template_text,
                                               &snapshot_disables_interrupts) == CTOOL_TRUE) {
        if (cemit_assembly_snapshot_output_is_valid(context, assembly) == CTOOL_FALSE) {
            return cemit_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                                      &assembly->location,
                                      "GNU inline assembly template is outside this i386 emission "
                                      "slice");
        }
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_PUSHF);
        if (status == CTOOL_OK) {
            status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32,
                                            registers[0], 32u);
        }
        if (status == CTOOL_OK && snapshot_disables_interrupts == CTOOL_TRUE) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_CLI);
        }
        return status;
    }
    for (output = 0u; output < assembly->output_count; output++) {
        const ctool_c_assembly_operand_t *operand =
            &context->unit->assembly_operands[assembly->first_operand + output];
        if (cemit_ir_type_is_i32_pointer(context, operand->type) == CTOOL_TRUE) {
            has_pointer_output = CTOOL_TRUE;
        }
    }
    if (has_pointer_output == CTOOL_TRUE &&
        (assembly->output_count != 1u || assembly->input_count != 0u ||
         cemit_string_equals_literal(assembly->template_text, "mov %%gs:0, %0") == CTOOL_FALSE)) {
        status = CTOOL_ERR_UNSUPPORTED;
    }
    while (status == CTOOL_OK) {
        ctool_u32 operand;
        ctool_x86_mnemonic_t no_operand_mnemonic;
        cemit_assembly_skip_space(assembly->template_text, &cursor);
        if (cursor == assembly->template_text.size) {
            break;
        }
        if (cemit_assembly_take_word(assembly->template_text, &cursor, "mov") == CTOOL_TRUE) {
            cemit_assembly_skip_space(assembly->template_text, &cursor);
            if (cemit_assembly_take_literal(assembly->template_text, &cursor, "%%gs:0") ==
                CTOOL_FALSE) {
                status = CTOOL_ERR_UNSUPPORTED;
            }
            cemit_assembly_skip_space(assembly->template_text, &cursor);
            if (status == CTOOL_OK && (cursor >= assembly->template_text.size ||
                                       assembly->template_text.data[cursor] != ',')) {
                status = CTOOL_ERR_UNSUPPORTED;
            } else if (status == CTOOL_OK) {
                cursor++;
            }
            if (status == CTOOL_OK &&
                (cemit_assembly_take_operand(assembly->template_text, &cursor, &operand) ==
                     CTOOL_FALSE ||
                 assembly->output_count != 1u || assembly->input_count != 0u || operand != 0u ||
                 cemit_ir_type_is_i32_pointer(
                     context, context->unit->assembly_operands[assembly->first_operand].type) ==
                     CTOOL_FALSE ||
                 cemit_string_equals_literal(
                     context->unit->assembly_operands[assembly->first_operand].constraint, "=r") ==
                     CTOOL_FALSE)) {
                status = CTOOL_ERR_UNSUPPORTED;
            }
            if (status == CTOOL_OK) {
                status = cemit_x86_load_segment_absolute_register(context, registers[0], 5u, 0u);
            }
        } else if (cemit_assembly_take_word(assembly->template_text, &cursor, "rdtsc") ==
                   CTOOL_TRUE) {
            if (assembly->output_count != 2u || assembly->input_count != 0u ||
                !((registers[0] == 0u && registers[1] == 2u) ||
                  (registers[0] == 2u && registers[1] == 0u))) {
                status = CTOOL_ERR_UNSUPPORTED;
            } else {
                status = cemit_x86_no_operand(context, CTOOL_X86_MN_RDTSC);
            }
        } else if (cemit_assembly_take_word(assembly->template_text, &cursor, "cpuid") ==
                   CTOOL_TRUE) {
            ctool_u32 register_mask = (1u << registers[0]) | (1u << registers[1]) |
                                      (1u << registers[2]) | (1u << registers[3]);
            const ctool_c_assembly_operand_t *input =
                assembly->input_count == 1u
                    ? &context->unit
                           ->assembly_operands[assembly->first_operand + assembly->output_count]
                    : (const ctool_c_assembly_operand_t *)0;
            if (assembly->output_count != 4u || input == (const ctool_c_assembly_operand_t *)0 ||
                register_mask != 0x0fu || input->matching_output >= 4u ||
                registers[input->matching_output] != 0u) {
                status = CTOOL_ERR_UNSUPPORTED;
            } else {
                status = cemit_x86_no_operand(context, CTOOL_X86_MN_CPUID);
            }
        } else if (cemit_assembly_take_no_operand_instruction(assembly->template_text, &cursor,
                                                              &no_operand_mnemonic) == CTOOL_TRUE) {
            if (no_operand_mnemonic != CTOOL_X86_MN_NOP &&
                (assembly->output_count != 0u || assembly->input_count != 0u)) {
                status = CTOOL_ERR_UNSUPPORTED;
            } else {
                status = cemit_x86_no_operand(context, no_operand_mnemonic);
            }
        } else if (cemit_assembly_take_word(assembly->template_text, &cursor, "rdrand") ==
                   CTOOL_TRUE) {
            if (cemit_assembly_take_operand(assembly->template_text, &cursor, &operand) ==
                    CTOOL_FALSE ||
                operand >= assembly->output_count ||
                context->unit->assembly_operands[assembly->first_operand + operand].type >=
                    context->unit->layout.type_count ||
                context->unit->layout
                        .types[context->unit->assembly_operands[assembly->first_operand + operand]
                                   .type]
                        .size != 4u) {
                status = CTOOL_ERR_UNSUPPORTED;
            } else {
                status = cemit_x86_one_register(context, CTOOL_X86_MN_RDRAND, CTOOL_X86_REG_GPR32,
                                                registers[operand], 32u);
            }
        } else if (cemit_assembly_take_word(assembly->template_text, &cursor, "setc") ==
                   CTOOL_TRUE) {
            if (cemit_assembly_take_operand(assembly->template_text, &cursor, &operand) ==
                    CTOOL_FALSE ||
                operand >= assembly->output_count || registers[operand] >= 4u ||
                context->unit->assembly_operands[assembly->first_operand + operand].type >=
                    context->unit->layout.type_count ||
                context->unit->layout
                        .types[context->unit->assembly_operands[assembly->first_operand + operand]
                                   .type]
                        .size != 1u) {
                status = CTOOL_ERR_UNSUPPORTED;
            } else {
                status = cemit_x86_one_register(context, CTOOL_X86_MN_SETB, CTOOL_X86_REG_GPR8,
                                                registers[operand], 8u);
            }
        } else {
            status = CTOOL_ERR_UNSUPPORTED;
        }
        if (status == CTOOL_OK) {
            emitted_instruction = CTOOL_TRUE;
        }
        cemit_assembly_skip_space(assembly->template_text, &cursor);
        if (status == CTOOL_OK && cursor < assembly->template_text.size) {
            if (assembly->template_text.data[cursor] != ';') {
                status = CTOOL_ERR_UNSUPPORTED;
            } else {
                cursor++;
            }
        }
    }
    if (status == CTOOL_OK && emitted_instruction == CTOOL_FALSE) {
        status = CTOOL_ERR_UNSUPPORTED;
    }
    if (status == CTOOL_ERR_UNSUPPORTED) {
        return cemit_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED, &assembly->location,
            "GNU inline assembly template is outside this i386 emission slice");
    }
    return status;
}

ctool_status_t cemit_emit_assembly(cemit_context_t *context,
                                          const ctool_c_ir_instruction_t *ir_instruction,
                                          ctool_u32 temporary_offset) {
    const ctool_c_assembly_t *assembly;
    ctool_u8 registers[4] = {0u, 0u, 0u, 0u};
    ctool_u32 input;
    ctool_u32 operand_count;
    ctool_u32 output;
    ctool_u32 ebx_byte_offset;
    ctool_status_t status;
    if (ir_instruction->reference >= context->unit->assembly_count ||
        context->unit->assemblies == (const ctool_c_assembly_t *)0 ||
        ir_instruction->type != CTOOL_C_TYPE_NONE ||
        ir_instruction->input_type != CTOOL_C_TYPE_NONE ||
        ir_instruction->operation != CTOOL_C_EXPRESSION_OPERATOR_NONE ||
        ir_instruction->conversion != CTOOL_C_CONVERSION_NONE ||
        ir_instruction->argument_count != 0u ||
        ir_instruction->first_argument_type != CTOOL_C_AST_NONE ||
        ir_instruction->integer_bits != 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    assembly = &context->unit->assemblies[ir_instruction->reference];
    if ((assembly->flags & ~(CTOOL_C_ASSEMBLY_BASIC | CTOOL_C_ASSEMBLY_VOLATILE |
                             CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_XMM0_CLOBBER |
                             CTOOL_C_ASSEMBLY_AX_CLOBBER | CTOOL_C_ASSEMBLY_CC_CLOBBER |
                             CTOOL_C_ASSEMBLY_EAX_CLOBBER | CTOOL_C_ASSEMBLY_ECX_CLOBBER |
                             CTOOL_C_ASSEMBLY_EDI_CLOBBER | CTOOL_C_ASSEMBLY_XMM1_CLOBBER |
                             CTOOL_C_ASSEMBLY_XMM2_CLOBBER | CTOOL_C_ASSEMBLY_XMM3_CLOBBER |
                             CTOOL_C_ASSEMBLY_XMM4_CLOBBER | CTOOL_C_ASSEMBLY_XMM5_CLOBBER |
                             CTOOL_C_ASSEMBLY_XMM6_CLOBBER | CTOOL_C_ASSEMBLY_XMM7_CLOBBER)) !=
            0u ||
        assembly->template_text.data == (const char *)0 ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        cemit_add_overflows(assembly->output_count, assembly->input_count) == CTOOL_TRUE ||
        assembly->output_count + assembly->input_count >
            context->unit->assembly_operand_count - assembly->first_operand) {
        return CTOOL_ERR_INTERNAL;
    }
    operand_count = assembly->output_count + assembly->input_count;
    if (assembly->template_text.size == 0u) {
        return assembly->flags == (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) &&
                       operand_count == 0u && temporary_offset == 0u
                   ? CTOOL_OK
                   : CTOOL_ERR_INTERNAL;
    }
    if (cemit_kernel_bss_clear_template(assembly->template_text) == CTOOL_TRUE) {
        return operand_count == 0u && temporary_offset == 0u
                   ? cemit_emit_kernel_bss_clear_assembly(context, assembly)
                   : CTOOL_ERR_INTERNAL;
    }
    {
        cemit_privileged_assembly_kind_t privileged_kind =
            cemit_privileged_assembly_template_kind(assembly->template_text);
        if (privileged_kind != CEMIT_PRIVILEGED_ASSEMBLY_NONE) {
            return cemit_emit_privileged_assembly(context, assembly, privileged_kind);
        }
    }
    if (cemit_assembly_uses_fxsave_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_fxsave_assembly(context, assembly, temporary_offset);
    }
    {
        cemit_state_memory_input_kind_t state_input_kind =
            cemit_state_memory_input_template_kind(assembly->template_text);
        if (state_input_kind != CEMIT_STATE_MEMORY_INPUT_NONE) {
            return cemit_emit_state_memory_input_assembly(context, assembly, temporary_offset,
                                                          state_input_kind);
        }
    }
    if (cemit_assembly_uses_flags_restore_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_flags_restore_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_kernel_simd_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_kernel_simd_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_movss_memory_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_movss_memory_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_sqrtsd_register_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_sqrtsd_register_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_x87_atan2_memory_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_x87_atan2_memory_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_x87_exp_memory_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_x87_exp_memory_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_x87_sine_memory_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_x87_sine_memory_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_x87_round_down_memory_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_x87_round_down_memory_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_x87_pow_memory_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_x87_pow_memory_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_x87_powf_memory_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_x87_powf_memory_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_descriptor_table_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_descriptor_table_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_state_memory_path(assembly) == CTOOL_TRUE) {
        return cemit_emit_state_memory_assembly(context, assembly, temporary_offset);
    }
    if (cemit_assembly_uses_port_io_path(context, assembly) == CTOOL_TRUE) {
        return cemit_emit_port_io_assembly(context, assembly, temporary_offset);
    }
    if (((assembly->flags & CTOOL_C_ASSEMBLY_BASIC) != 0u &&
         (assembly->flags != (CTOOL_C_ASSEMBLY_BASIC | CTOOL_C_ASSEMBLY_VOLATILE) ||
          operand_count != 0u)) ||
        (operand_count == 0u &&
         (((assembly->flags & CTOOL_C_ASSEMBLY_VOLATILE) == 0u) || temporary_offset != 0u)) ||
        (operand_count != 0u &&
         (temporary_offset == 0u ||
          context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0))) {
        return CTOOL_ERR_INTERNAL;
    }
    if (operand_count == 0u) {
        return cemit_emit_assembly_template(context, assembly, registers);
    }
    for (output = 0u; output < assembly->output_count; output++) {
        const ctool_c_assembly_operand_t *operand =
            &context->unit->assembly_operands[assembly->first_operand + output];
        const ctool_c_type_layout_t *layout = operand->type < context->unit->layout.type_count
                                                  ? &context->unit->layout.types[operand->type]
                                                  : (const ctool_c_type_layout_t *)0;
        if (operand->expression >= context->unit->expression_count ||
            operand->matching_output != CTOOL_C_AST_NONE ||
            layout == (const ctool_c_type_layout_t *)0 ||
            cemit_assembly_output_type_is_valid(context, operand) == CTOOL_FALSE) {
            return CTOOL_ERR_INTERNAL;
        }
    }
    for (input = 0u; input < assembly->input_count; input++) {
        const ctool_c_assembly_operand_t *operand =
            &context->unit
                 ->assembly_operands[assembly->first_operand + assembly->output_count + input];
        const ctool_c_assembly_operand_t *matched;
        ctool_u8 input_register = 0u;
        ctool_u8 output_register = 0u;
        ctool_bool numeric_match;
        ctool_bool fixed_match;
        if (operand->expression >= context->unit->expression_count ||
            operand->matching_output >= assembly->output_count ||
            operand->constraint.data == (const char *)0) {
            return CTOOL_ERR_INTERNAL;
        }
        matched =
            &context->unit->assembly_operands[assembly->first_operand + operand->matching_output];
        numeric_match = operand->constraint.size == 1u && operand->constraint.data[0] ==
                                                              (char)('0' + operand->matching_output)
                            ? CTOOL_TRUE
                            : CTOOL_FALSE;
        fixed_match = cemit_assembly_input_fixed_register(operand->constraint, &input_register) ==
                                  CTOOL_TRUE &&
                              cemit_assembly_output_fixed_register(
                                  matched->constraint, &output_register) == CTOOL_TRUE &&
                              input_register == output_register
                          ? CTOOL_TRUE
                          : CTOOL_FALSE;
        if (operand->type >= context->unit->layout.type_count ||
            matched->type >= context->unit->layout.type_count ||
            (numeric_match == CTOOL_FALSE && fixed_match == CTOOL_FALSE) ||
            (fixed_match == CTOOL_TRUE &&
             (cemit_ir_type_is_represented_integer(context, operand->type) == CTOOL_FALSE ||
              cemit_ir_type_is_represented_integer(context, matched->type) == CTOOL_FALSE)) ||
            context->unit->layout.types[operand->type].size !=
                context->unit->layout.types[matched->type].size) {
            return CTOOL_ERR_INTERNAL;
        }
    }
    status = cemit_plan_assembly_registers(context, assembly, registers);
    ebx_byte_offset = assembly->output_count * 4u;
    if (status == CTOOL_OK) {
        status = cemit_x86_store_local_register(context, temporary_offset, ebx_byte_offset, 3u);
    }
    for (input = assembly->input_count; status == CTOOL_OK && input != 0u;) {
        const ctool_c_assembly_operand_t *operand;
        input--;
        operand =
            &context->unit
                 ->assembly_operands[assembly->first_operand + assembly->output_count + input];
        if (operand->matching_output >= assembly->output_count) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32,
                                        registers[operand->matching_output], 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_emit_assembly_template(context, assembly, registers);
    }
    for (output = 0u; status == CTOOL_OK && output < assembly->output_count; output++) {
        status = cemit_x86_store_local_register(context, temporary_offset, output * 4u,
                                                registers[output]);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_local_register(context, 3u, temporary_offset, ebx_byte_offset);
    }
    for (output = assembly->output_count; status == CTOOL_OK && output != 0u;) {
        const ctool_c_assembly_operand_t *operand;
        output--;
        operand = &context->unit->assembly_operands[assembly->first_operand + output];
        status = cemit_x86_one_register(context, CTOOL_X86_MN_POP, CTOOL_X86_REG_GPR32, 0u, 32u);
        if (status == CTOOL_OK) {
            status = cemit_x86_load_local_register(context, 1u, temporary_offset, output * 4u);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_store_ecx_at_eax(context, operand->type);
        }
    }
    return status;
}
