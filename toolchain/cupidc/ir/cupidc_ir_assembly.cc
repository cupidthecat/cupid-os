/**
 * @file cupidc_ir_assembly.cc
 * @brief Validate and lower inline assembly for CupidC IR.
 *
 * Checks supported i386 constraints and template shapes before recording
 * inline assembly operands and instructions.
 */

#include "cupidc_ir_internal.h"

static ctool_bool cir_x87_fraction_template_equal(ctool_string_t value,
                                                  const char *corrected_literal) {
    ctool_string_t corrected = ctool_string(corrected_literal);
    ctool_u32 corrected_index;
    ctool_bool accepted_legacy_space = CTOOL_FALSE;
    if (cir_string_equal(value, corrected) == CTOOL_TRUE) {
        return CTOOL_TRUE;
    }
    if (value.size != corrected.size || (value.data == (const char *)0 && value.size != 0u) ||
        corrected.data == (const char *)0) {
        return CTOOL_FALSE;
    }
    for (corrected_index = 0u; corrected_index < corrected.size; corrected_index++) {
        if (accepted_legacy_space == CTOOL_FALSE && corrected_index >= 4u &&
            corrected.data[corrected_index] == 'r' && corrected.data[corrected_index - 4u] == 'f' &&
            corrected.data[corrected_index - 3u] == 's' &&
            corrected.data[corrected_index - 2u] == 'u' &&
            corrected.data[corrected_index - 1u] == 'b' && corrected_index + 1u < corrected.size &&
            corrected.data[corrected_index + 1u] == ' ' && value.data[corrected_index] == ' ') {
            accepted_legacy_space = CTOOL_TRUE;
            continue;
        }
        if (value.data[corrected_index] != corrected.data[corrected_index]) {
            return CTOOL_FALSE;
        }
    }
    return accepted_legacy_space;
}

static ctool_bool cir_output_assembly_constraint_is_valid(ctool_string_t constraint) {
    if (constraint.data == (const char *)0) {
        return CTOOL_FALSE;
    }
    if (constraint.size == 2u && constraint.data[0] == '=' &&
        (constraint.data[1] == 'a' || constraint.data[1] == 'b' || constraint.data[1] == 'c' ||
         constraint.data[1] == 'd' || constraint.data[1] == 'm' || constraint.data[1] == 'r')) {
        return CTOOL_TRUE;
    }
    if (constraint.size == 2u && constraint.data[0] == '+' &&
        (constraint.data[1] == 'c' || constraint.data[1] == 'S' || constraint.data[1] == 'D')) {
        return CTOOL_TRUE;
    }
    return constraint.size == 3u && constraint.data[0] == '=' && constraint.data[1] == 'q' &&
                   constraint.data[2] == 'm'
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_u32 cir_fixed_output_assembly_register(ctool_string_t constraint) {
    if (constraint.size != 2u || constraint.data == (const char *)0) {
        return 0u;
    }
    if (constraint.data[0] == '=' && constraint.data[1] == 'a') {
        return CTOOL_C_ASSEMBLY_FIXED_A;
    }
    if (constraint.data[0] == '=' && constraint.data[1] == 'b') {
        return CTOOL_C_ASSEMBLY_FIXED_B;
    }
    if ((constraint.data[0] == '=' || constraint.data[0] == '+') && constraint.data[1] == 'c') {
        return CTOOL_C_ASSEMBLY_FIXED_C;
    }
    if (constraint.data[0] == '=' && constraint.data[1] == 'd') {
        return CTOOL_C_ASSEMBLY_FIXED_D;
    }
    if (constraint.data[0] == '+' && constraint.data[1] == 'S') {
        return CTOOL_C_ASSEMBLY_FIXED_SI;
    }
    return constraint.data[0] == '+' && constraint.data[1] == 'D' ? CTOOL_C_ASSEMBLY_FIXED_DI : 0u;
}

static ctool_u32 cir_fixed_input_assembly_register(ctool_string_t constraint) {
    if (constraint.data == (const char *)0) {
        return 0u;
    }
    if (constraint.size == 1u && constraint.data[0] == 'a') {
        return CTOOL_C_ASSEMBLY_FIXED_A;
    }
    if (constraint.size == 1u && constraint.data[0] == 'c') {
        return CTOOL_C_ASSEMBLY_FIXED_C;
    }
    return (constraint.size == 1u && constraint.data[0] == 'd') ||
                   (constraint.size == 2u && constraint.data[0] == 'N' && constraint.data[1] == 'd')
               ? CTOOL_C_ASSEMBLY_FIXED_D
               : 0u;
}

static ctool_bool cir_independent_assembly_constraint(ctool_string_t constraint,
                                                      ctool_u32 *fixed_register_out) {
    *fixed_register_out = cir_fixed_input_assembly_register(constraint);
    return *fixed_register_out != 0u ||
                   (constraint.size == 1u && constraint.data != (const char *)0 &&
                    (constraint.data[0] == 'r' || constraint.data[0] == 'm'))
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_matching_assembly_constraint(ctool_string_t constraint,
                                                   ctool_u32 *matching_output_out) {
    *matching_output_out = CTOOL_C_AST_NONE;
    if (constraint.size != 1u || constraint.data == (const char *)0 || constraint.data[0] < '0' ||
        constraint.data[0] > '9') {
        return CTOOL_FALSE;
    }
    *matching_output_out = (ctool_u32)(constraint.data[0] - '0');
    return CTOOL_TRUE;
}

static ctool_bool cir_fixed_input_overlaps_output(const cir_context_t *context,
                                                  const ctool_c_assembly_t *assembly,
                                                  const ctool_c_assembly_operand_t *operand,
                                                  ctool_u32 fixed_input_register) {
    const ctool_c_assembly_operand_t *output;
    if (context == (const cir_context_t *)0 ||
        context->unit == (const ctool_c_translation_unit_t *)0 ||
        assembly == (const ctool_c_assembly_t *)0 ||
        operand == (const ctool_c_assembly_operand_t *)0 || fixed_input_register == 0u ||
        operand->matching_output >= assembly->output_count ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0 ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        operand->matching_output >=
            context->unit->assembly_operand_count - assembly->first_operand) {
        return CTOOL_FALSE;
    }
    output = &context->unit->assembly_operands[assembly->first_operand + operand->matching_output];
    return output->constraint.data != (const char *)0 && output->constraint.size == 2u &&
                   output->constraint.data[0] == '=' &&
                   cir_fixed_output_assembly_register(output->constraint) == fixed_input_register
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_assembly_template_starts_call(ctool_string_t template_text) {
    ctool_u32 cursor = 0u;
    if (template_text.data == (const char *)0) {
        return CTOOL_FALSE;
    }
    while (cursor < template_text.size &&
           (template_text.data[cursor] == ' ' || template_text.data[cursor] == '\t' ||
            template_text.data[cursor] == '\r' || template_text.data[cursor] == '\n')) {
        cursor++;
    }
    return template_text.size - cursor >= 4u && template_text.data[cursor] == 'c' &&
                   template_text.data[cursor + 1u] == 'a' &&
                   template_text.data[cursor + 2u] == 'l' &&
                   template_text.data[cursor + 3u] == 'l' &&
                   (template_text.size - cursor == 4u || template_text.data[cursor + 4u] == ' ' ||
                    template_text.data[cursor + 4u] == '\t' ||
                    template_text.data[cursor + 4u] == '\r' ||
                    template_text.data[cursor + 4u] == '\n')
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_identifier_first_character(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
                   character == '_'
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_identifier_character(char character) {
    return cir_identifier_first_character(character) == CTOOL_TRUE ||
                   (character >= '0' && character <= '9')
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cir_naked_ipi_wrapper_template(ctool_string_t template_text,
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
    if (cir_identifier_first_character(template_text.data[prefix_size]) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    for (index = 1u; index < callee_size; index++) {
        if (cir_identifier_character(template_text.data[prefix_size + index]) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    if (callee_out != (ctool_string_t *)0) {
        callee_out->data = template_text.data + prefix_size;
        callee_out->size = callee_size;
    }
    return CTOOL_TRUE;
}

ctool_bool cir_naked_panic_template(ctool_string_t template_text) {
    return cir_string_equal(template_text, ctool_string("cli\n1: hlt\njmp 1b\n"));
}

static ctool_bool cir_kernel_bss_clear_stack_top(ctool_string_t template_text,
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

static ctool_bool cir_kernel_bss_clear_template(ctool_string_t template_text) {
    return cir_kernel_bss_clear_stack_top(template_text, (ctool_u32 *)0);
}

static ctool_bool cir_external_object_binding_exists(const cir_context_t *context,
                                                     ctool_string_t name) {
    ctool_u32 index;
    if (context == (const cir_context_t *)0 ||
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
            cir_string_equal(binding->name, name) == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

static ctool_bool
cir_kernel_bss_clear_assembly_metadata_is_valid(const cir_context_t *context,
                                                const ctool_c_assembly_t *assembly) {
    const ctool_u32 register_clobbers =
        CTOOL_C_ASSEMBLY_EAX_CLOBBER | CTOOL_C_ASSEMBLY_ECX_CLOBBER | CTOOL_C_ASSEMBLY_EDI_CLOBBER;
    if (cir_kernel_bss_clear_template(assembly->template_text) == CTOOL_FALSE) {
        return (assembly->flags & register_clobbers) == 0u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return assembly->flags == (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER |
                               register_clobbers) &&
                   assembly->output_count == 0u && assembly->input_count == 0u &&
                   assembly->direct_call_binding_plus_one == 0u &&
                   cir_external_object_binding_exists(context, ctool_string("_bss_start")) ==
                       CTOOL_TRUE &&
                   cir_external_object_binding_exists(context, ctool_string("_kernel_end")) ==
                       CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_naked_control_assembly_metadata_is_valid(const cir_context_t *context,
                                                               const ctool_c_assembly_t *assembly) {
    ctool_string_t callee = {0};
    ctool_bool wrapper = cir_naked_ipi_wrapper_template(assembly->template_text, &callee);
    ctool_bool panic = cir_naked_panic_template(assembly->template_text);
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
                       cir_string_equal(binding->name, callee) == CTOOL_TRUE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
}

static ctool_bool cir_call_next_output_type_is_valid(const cir_context_t *context, ctool_u32 type) {
    const ctool_c_type_layout_t *layout;
    ctool_u32 qualifiers = 0u;
    ctool_u32 traversed = 0u;
    const ctool_c_type_node_t *node;
    if (type >= context->unit->graph.type_count || type >= context->unit->layout.type_count) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[type];
    if (layout->is_integer == CTOOL_FALSE || layout->is_object == CTOOL_FALSE ||
        layout->is_complete_object == CTOOL_FALSE || layout->size != 4u) {
        return CTOOL_FALSE;
    }
    for (;;) {
        if (type >= context->unit->graph.type_count) {
            return CTOOL_FALSE;
        }
        node = &context->unit->graph.types[type];
        qualifiers |= node->qualifiers;
        if (node->kind != CTOOL_C_TYPE_ALIGNED && node->kind != CTOOL_C_TYPE_QUALIFIED) {
            break;
        }
        type = node->referenced_type;
        if (traversed++ >= context->unit->graph.type_count) {
            return CTOOL_FALSE;
        }
    }
    return (qualifiers & (CTOOL_C_QUAL_CONST | CTOOL_C_QUAL_ATOMIC)) == 0u ? CTOOL_TRUE
                                                                           : CTOOL_FALSE;
}

static ctool_bool cir_call_next_assembly_metadata_is_valid(const cir_context_t *context,
                                                           const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    const ctool_c_expression_t *expression;
    if (assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE || assembly->output_count != 1u ||
        assembly->input_count != 0u ||
        assembly->first_operand >= context->unit->assembly_operand_count ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    operand = &context->unit->assembly_operands[assembly->first_operand];
    if (operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        cir_string_equal(operand->constraint, ctool_string("=r")) == CTOOL_FALSE ||
        cir_call_next_output_type_is_valid(context, operand->type) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    expression = &context->unit->expressions[operand->expression];
    return expression->type == operand->type ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_bool cir_flags_restore_assembly_template(ctool_string_t template_text) {
    return cir_string_equal(template_text, ctool_string("pushl %0\n\tpopfl\n\t"));
}

static ctool_bool cir_flags_restore_assembly_metadata_is_valid(const cir_context_t *context,
                                                               const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    const ctool_c_type_layout_t *layout;
    if (cir_flags_restore_assembly_template(assembly->template_text) == CTOOL_FALSE) {
        return (assembly->flags & CTOOL_C_ASSEMBLY_CC_CLOBBER) == 0u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_CC_CLOBBER) ||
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
        cir_string_equal(operand->constraint, ctool_string("r")) == CTOOL_FALSE ||
        context->unit->expressions[operand->expression].type != operand->type ||
        cir_type_has_atomic_qualification(context, operand->type) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[operand->type];
    return layout->is_integer == CTOOL_TRUE && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size == 4u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_fxsave_assembly_metadata_is_valid(const cir_context_t *context,
                                                        const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 0u || assembly->input_count != 1u ||
        assembly->first_operand >= context->unit->assembly_operand_count ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    operand = &context->unit->assembly_operands[assembly->first_operand];
    return cir_string_equal(operand->constraint, ctool_string("r")) == CTOOL_TRUE &&
                   operand->matching_output == CTOOL_C_AST_NONE &&
                   operand->expression < context->unit->expression_count &&
                   context->unit->expressions != (const ctool_c_expression_t *)0 &&
                   context->unit->expressions[operand->expression].type == operand->type &&
                   cir_type_is_i32_pointer(context, operand->type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

typedef enum {
    CIR_MOVSS_MEMORY_NONE = 0,
    CIR_MOVSS_MEMORY_ROUND_TRIP,
    CIR_MOVSS_MEMORY_LOAD,
    CIR_MOVSS_MEMORY_STORE
} cir_movss_memory_kind_t;

typedef enum {
    CIR_KERNEL_SIMD_NONE = 0,
    CIR_KERNEL_SIMD_COPY_64,
    CIR_KERNEL_SIMD_COPY_16,
    CIR_KERNEL_SIMD_BROADCAST,
    CIR_KERNEL_SIMD_STORE_16,
    CIR_KERNEL_SIMD_BLEND_16,
    CIR_KERNEL_SIMD_ADD_16
} cir_kernel_simd_kind_t;

static cir_kernel_simd_kind_t cir_kernel_simd_template_kind(ctool_string_t template_text) {
    if (cir_string_equal(template_text, ctool_string("movdqu   (%1), %%xmm0\n\t"
                                                     "movdqu 16(%1), %%xmm1\n\t"
                                                     "movdqu 32(%1), %%xmm2\n\t"
                                                     "movdqu 48(%1), %%xmm3\n\t"
                                                     "movntdq %%xmm0,   (%0)\n\t"
                                                     "movntdq %%xmm1, 16(%0)\n\t"
                                                     "movntdq %%xmm2, 32(%0)\n\t"
                                                     "movntdq %%xmm3, 48(%0)\n\t")) == CTOOL_TRUE) {
        return CIR_KERNEL_SIMD_COPY_64;
    }
    if (cir_string_equal(template_text, ctool_string("movdqu (%1), %%xmm0\n\t"
                                                     "movntdq %%xmm0, (%0)\n\t")) == CTOOL_TRUE) {
        return CIR_KERNEL_SIMD_COPY_16;
    }
    if (cir_string_equal(template_text, ctool_string("movd %0, %%xmm0\n\t"
                                                     "pshufd $0x00, %%xmm0, %%xmm0\n\t")) ==
        CTOOL_TRUE) {
        return CIR_KERNEL_SIMD_BROADCAST;
    }
    if (cir_string_equal(template_text, ctool_string("movntdq %%xmm0, (%0)\n\t")) == CTOOL_TRUE) {
        return CIR_KERNEL_SIMD_STORE_16;
    }
    if (cir_string_equal(template_text, ctool_string("movd %2, %%xmm5\n\t"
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
                                                     "movdqu %%xmm2, (%0)\n\t")) == CTOOL_TRUE) {
        return CIR_KERNEL_SIMD_BLEND_16;
    }
    return cir_string_equal(template_text, ctool_string("movdqu (%1), %%xmm0\n\t"
                                                        "movdqu (%0), %%xmm1\n\t"
                                                        "paddusb %%xmm0, %%xmm1\n\t"
                                                        "movdqu %%xmm1, (%0)\n\t")) == CTOOL_TRUE
               ? CIR_KERNEL_SIMD_ADD_16
               : CIR_KERNEL_SIMD_NONE;
}

static cir_movss_memory_kind_t cir_movss_memory_template_kind(ctool_string_t template_text) {
    if (cir_string_equal(template_text, ctool_string("movss %1, %%xmm0\n\tmovss %%xmm0, %0\n\t")) ==
        CTOOL_TRUE) {
        return CIR_MOVSS_MEMORY_ROUND_TRIP;
    }
    if (cir_string_equal(template_text, ctool_string("movss %0, %%xmm0")) == CTOOL_TRUE) {
        return CIR_MOVSS_MEMORY_LOAD;
    }
    return cir_string_equal(template_text, ctool_string("movss %%xmm0, %0")) == CTOOL_TRUE
               ? CIR_MOVSS_MEMORY_STORE
               : CIR_MOVSS_MEMORY_NONE;
}

static ctool_bool cir_sqrtsd_register_template(ctool_string_t template_text) {
    return cir_string_equal(template_text, ctool_string("sqrtsd %1, %0"));
}

static ctool_bool cir_x87_atan2_memory_template(ctool_string_t template_text) {
    return cir_string_equal(template_text, ctool_string("fldl  %1\n\t"
                                                        "fldl  %2\n\t"
                                                        "fpatan\n\t"
                                                        "fstpl %0\n\t"));
}

static ctool_bool cir_x87_exp_memory_template(ctool_string_t template_text) {
    return cir_x87_fraction_template_equal(template_text, "fldl   %1\n\t"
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
                                                          "fstpl  %0\n\t");
}

static ctool_bool cir_x87_sine_memory_template(ctool_string_t template_text) {
    return cir_string_equal(template_text, ctool_string("fldl %1\n\tfsin\n\tfstpl %0\n\t"));
}

static ctool_bool cir_x87_round_down_memory_template(ctool_string_t template_text) {
    return cir_string_equal(template_text, ctool_string("fldl %1\n\t"
                                                        "fnstcw -2(%%esp)\n\t"
                                                        "movw  -2(%%esp), %%ax\n\t"
                                                        "movw  %%ax, -4(%%esp)\n\t"
                                                        "andw  $0xF3FF, -4(%%esp)\n\t"
                                                        "orw   $0x0400, -4(%%esp)\n\t"
                                                        "fldcw -4(%%esp)\n\t"
                                                        "frndint\n\t"
                                                        "fldcw -2(%%esp)\n\t"
                                                        "fstpl %0\n\t"));
}

static ctool_bool cir_x87_pow_memory_template(ctool_string_t template_text) {
    return cir_x87_fraction_template_equal(template_text, "fldl   %3\n\t"
                                                          "fldl   %1\n\t"
                                                          "fyl2x\n\t"
                                                          "fldl   %2\n\t"
                                                          "fmulp\n\t"
                                                          "fldl   %4\n\t"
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
                                                          "fstpl  %0\n\t");
}

static ctool_bool cir_x87_powf_memory_template(ctool_string_t template_text) {
    return cir_x87_fraction_template_equal(template_text, "fldl   %3\n\t"
                                                          "flds   %1\n\t"
                                                          "fyl2x\n\t"
                                                          "flds   %2\n\t"
                                                          "fmulp\n\t"
                                                          "fldl   %4\n\t"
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
                                                          "fstps  %0\n\t");
}

typedef enum {
    CIR_DESCRIPTOR_TABLE_ASSEMBLY_NONE = 0,
    CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA,
    CIR_DESCRIPTOR_TABLE_ASSEMBLY_RELOAD_CODE,
    CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL,
    CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS
} cir_descriptor_table_assembly_kind_t;

static cir_descriptor_table_assembly_kind_t
cir_descriptor_table_assembly_kind(ctool_string_t template_text) {
    if (cir_string_equal(template_text, ctool_string("lgdt %0\n"
                                                     "mov $0x10, %%ax\n"
                                                     "mov %%ax, %%ds\n"
                                                     "mov %%ax, %%es\n"
                                                     "mov %%ax, %%ss\n")) == CTOOL_TRUE) {
        return CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA;
    }
    if (cir_string_equal(template_text, ctool_string("pushl $0x08\n"
                                                     "pushl $1f\n"
                                                     "lretl\n"
                                                     "1:\n")) == CTOOL_TRUE) {
        return CIR_DESCRIPTOR_TABLE_ASSEMBLY_RELOAD_CODE;
    }
    if (cir_string_equal(template_text, ctool_string("lgdt %0\n"
                                                     "mov $0x10, %%ax\n"
                                                     "mov %%ax, %%ds\n"
                                                     "mov %%ax, %%es\n"
                                                     "mov %%ax, %%ss\n"
                                                     "ljmp $0x08, $1f\n"
                                                     "1:\n")) == CTOOL_TRUE) {
        return CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL;
    }
    return cir_string_equal(template_text, ctool_string("mov %0, %%gs")) == CTOOL_TRUE
               ? CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS
               : CIR_DESCRIPTOR_TABLE_ASSEMBLY_NONE;
}

static ctool_bool
cir_descriptor_table_assembly_uses_gdtr(cir_descriptor_table_assembly_kind_t kind) {
    return kind == CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA ||
                   kind == CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_x87_double_memory_template(ctool_string_t template_text) {
    return cir_x87_sine_memory_template(template_text) == CTOOL_TRUE ||
                   cir_x87_round_down_memory_template(template_text) == CTOOL_TRUE ||
                   cir_x87_pow_memory_template(template_text) == CTOOL_TRUE ||
                   cir_x87_atan2_memory_template(template_text) == CTOOL_TRUE ||
                   cir_x87_exp_memory_template(template_text) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_x87_memory_template(ctool_string_t template_text) {
    return cir_x87_double_memory_template(template_text) == CTOOL_TRUE ||
                   cir_x87_powf_memory_template(template_text) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_movss_memory_operand_is_float(const cir_context_t *context,
                                                    const ctool_c_assembly_operand_t *operand,
                                                    ctool_bool output) {
    const ctool_c_type_node_t *node;
    const ctool_c_type_layout_t *layout;
    ctool_u32 type;
    ctool_u32 qualifiers = 0u;
    ctool_u32 traversed = 0u;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->type >= context->unit->graph.type_count ||
        operand->type >= context->unit->layout.type_count ||
        operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        context->unit->expressions == (const ctool_c_expression_t *)0 ||
        context->unit->expressions[operand->expression].type != operand->type) {
        return CTOOL_FALSE;
    }
    type = operand->type;
    for (;;) {
        if (type >= context->unit->graph.type_count) {
            return CTOOL_FALSE;
        }
        node = &context->unit->graph.types[type];
        qualifiers |= node->qualifiers;
        if (node->kind != CTOOL_C_TYPE_ALIGNED && node->kind != CTOOL_C_TYPE_QUALIFIED) {
            break;
        }
        type = node->referenced_type;
        if (traversed++ >= context->unit->graph.type_count) {
            return CTOOL_FALSE;
        }
    }
    layout = &context->unit->layout.types[operand->type];
    return node->kind == CTOOL_C_TYPE_FLOAT && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size == 4u &&
                   (qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u &&
                   (output == CTOOL_FALSE || (qualifiers & CTOOL_C_QUAL_CONST) == 0u)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_x87_double_memory_operand_is_valid(const cir_context_t *context,
                                                         const ctool_c_assembly_operand_t *operand,
                                                         ctool_bool output) {
    const ctool_c_type_node_t *node;
    const ctool_c_type_layout_t *layout;
    ctool_u32 type;
    ctool_u32 qualifiers = 0u;
    ctool_u32 traversed = 0u;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->type >= context->unit->graph.type_count ||
        operand->type >= context->unit->layout.type_count ||
        operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        context->unit->expressions == (const ctool_c_expression_t *)0 ||
        context->unit->expressions[operand->expression].type != operand->type) {
        return CTOOL_FALSE;
    }
    type = operand->type;
    for (;;) {
        if (type >= context->unit->graph.type_count) {
            return CTOOL_FALSE;
        }
        node = &context->unit->graph.types[type];
        qualifiers |= node->qualifiers;
        if (node->kind != CTOOL_C_TYPE_ALIGNED && node->kind != CTOOL_C_TYPE_QUALIFIED) {
            break;
        }
        type = node->referenced_type;
        if (traversed++ >= context->unit->graph.type_count) {
            return CTOOL_FALSE;
        }
    }
    layout = &context->unit->layout.types[operand->type];
    return node->kind == CTOOL_C_TYPE_DOUBLE && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size == 8u &&
                   (qualifiers & CTOOL_C_QUAL_ATOMIC) == 0u &&
                   (output == CTOOL_FALSE || (qualifiers & CTOOL_C_QUAL_CONST) == 0u)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_movss_memory_assembly_metadata_is_valid(const cir_context_t *context,
                                                              const ctool_c_assembly_t *assembly) {
    cir_movss_memory_kind_t kind = cir_movss_memory_template_kind(assembly->template_text);
    const ctool_c_assembly_operand_t *output;
    const ctool_c_assembly_operand_t *input;
    ctool_u32 expected_outputs;
    ctool_u32 expected_inputs;
    if (kind == CIR_MOVSS_MEMORY_NONE) {
        return (assembly->flags & CTOOL_C_ASSEMBLY_XMM0_CLOBBER) == 0u ||
                       cir_kernel_simd_template_kind(assembly->template_text) !=
                           CIR_KERNEL_SIMD_NONE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    expected_outputs = kind == CIR_MOVSS_MEMORY_LOAD ? 0u : 1u;
    expected_inputs = kind == CIR_MOVSS_MEMORY_STORE ? 0u : 1u;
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
            (cir_string_equal(output->constraint, ctool_string("=m")) == CTOOL_TRUE &&
             cir_movss_memory_operand_is_float(context, output, CTOOL_TRUE) == CTOOL_TRUE)) &&
                   (input == (const ctool_c_assembly_operand_t *)0 ||
                    (cir_string_equal(input->constraint, ctool_string("m")) == CTOOL_TRUE &&
                     cir_movss_memory_operand_is_float(context, input, CTOOL_FALSE) == CTOOL_TRUE))
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_kernel_simd_operand_is_valid(const cir_context_t *context,
                                                   const ctool_c_assembly_operand_t *operand,
                                                   ctool_bool pointer) {
    const ctool_c_type_layout_t *layout;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->type >= context->unit->layout.type_count ||
        operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        context->unit->expressions == (const ctool_c_expression_t *)0 ||
        context->unit->expressions[operand->expression].type != operand->type ||
        cir_string_equal(operand->constraint, ctool_string("r")) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[operand->type];
    return pointer == CTOOL_TRUE ? cir_type_is_i32_pointer(context, operand->type)
           : layout->is_integer == CTOOL_TRUE && layout->is_object == CTOOL_TRUE &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size == 4u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cir_kernel_simd_assembly_metadata_is_valid(const cir_context_t *context,
                                                             const ctool_c_assembly_t *assembly) {
    cir_kernel_simd_kind_t kind = cir_kernel_simd_template_kind(assembly->template_text);
    ctool_u32 expected_flags = CTOOL_C_ASSEMBLY_VOLATILE;
    ctool_u32 expected_inputs = 1u;
    ctool_u32 pointer_inputs = 0u;
    ctool_u32 input;
    if (kind == CIR_KERNEL_SIMD_NONE) {
        return (assembly->flags & (CTOOL_C_ASSEMBLY_XMM1_CLOBBER | CTOOL_C_ASSEMBLY_XMM2_CLOBBER |
                                   CTOOL_C_ASSEMBLY_XMM3_CLOBBER | CTOOL_C_ASSEMBLY_XMM4_CLOBBER |
                                   CTOOL_C_ASSEMBLY_XMM5_CLOBBER | CTOOL_C_ASSEMBLY_XMM6_CLOBBER |
                                   CTOOL_C_ASSEMBLY_XMM7_CLOBBER)) == 0u
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (kind == CIR_KERNEL_SIMD_COPY_64) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_XMM0_CLOBBER |
                          CTOOL_C_ASSEMBLY_XMM1_CLOBBER | CTOOL_C_ASSEMBLY_XMM2_CLOBBER |
                          CTOOL_C_ASSEMBLY_XMM3_CLOBBER;
        expected_inputs = 2u;
        pointer_inputs = 2u;
    } else if (kind == CIR_KERNEL_SIMD_COPY_16) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_XMM0_CLOBBER;
        expected_inputs = 2u;
        pointer_inputs = 2u;
    } else if (kind == CIR_KERNEL_SIMD_BROADCAST) {
        expected_flags |= CTOOL_C_ASSEMBLY_XMM0_CLOBBER;
    } else if (kind == CIR_KERNEL_SIMD_STORE_16) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
        pointer_inputs = 1u;
    } else if (kind == CIR_KERNEL_SIMD_BLEND_16) {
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
        if (cir_kernel_simd_operand_is_valid(
                context, &context->unit->assembly_operands[assembly->first_operand + input],
                input < pointer_inputs ? CTOOL_TRUE : CTOOL_FALSE) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_bool
cir_x87_sine_memory_assembly_metadata_is_valid(const cir_context_t *context,
                                               const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *output;
    const ctool_c_assembly_operand_t *input;
    if (cir_x87_sine_memory_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_TRUE;
    }
    if (assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE || assembly->output_count != 1u ||
        assembly->input_count != 1u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        2u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    output = &context->unit->assembly_operands[assembly->first_operand];
    input = &context->unit->assembly_operands[assembly->first_operand + 1u];
    return cir_string_equal(output->constraint, ctool_string("=m")) == CTOOL_TRUE &&
                   cir_x87_double_memory_operand_is_valid(context, output, CTOOL_TRUE) ==
                       CTOOL_TRUE &&
                   cir_string_equal(input->constraint, ctool_string("m")) == CTOOL_TRUE &&
                   cir_x87_double_memory_operand_is_valid(context, input, CTOOL_FALSE) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool
cir_x87_round_down_memory_assembly_metadata_is_valid(const cir_context_t *context,
                                                     const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *output;
    const ctool_c_assembly_operand_t *input;
    if (cir_x87_round_down_memory_template(assembly->template_text) == CTOOL_FALSE) {
        return (assembly->flags & CTOOL_C_ASSEMBLY_AX_CLOBBER) == 0u ||
                       cir_descriptor_table_assembly_kind(assembly->template_text) !=
                           CIR_DESCRIPTOR_TABLE_ASSEMBLY_NONE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER |
                            CTOOL_C_ASSEMBLY_AX_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 1u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        2u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    output = &context->unit->assembly_operands[assembly->first_operand];
    input = &context->unit->assembly_operands[assembly->first_operand + 1u];
    return cir_string_equal(output->constraint, ctool_string("=m")) == CTOOL_TRUE &&
                   cir_x87_double_memory_operand_is_valid(context, output, CTOOL_TRUE) ==
                       CTOOL_TRUE &&
                   cir_string_equal(input->constraint, ctool_string("m")) == CTOOL_TRUE &&
                   cir_x87_double_memory_operand_is_valid(context, input, CTOOL_FALSE) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool
cir_x87_pow_memory_assembly_metadata_is_valid(const cir_context_t *context,
                                              const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    ctool_u32 index;
    if (cir_x87_pow_memory_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_TRUE;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 4u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        5u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < 5u; index++) {
        operand = &context->unit->assembly_operands[assembly->first_operand + index];
        if (cir_string_equal(operand->constraint, ctool_string(index == 0u ? "=m" : "m")) ==
                CTOOL_FALSE ||
            cir_x87_double_memory_operand_is_valid(
                context, operand, index == 0u ? CTOOL_TRUE : CTOOL_FALSE) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_bool
cir_x87_powf_memory_assembly_metadata_is_valid(const cir_context_t *context,
                                               const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    ctool_u32 index;
    if (cir_x87_powf_memory_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_TRUE;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 4u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        5u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < 5u; index++) {
        operand = &context->unit->assembly_operands[assembly->first_operand + index];
        if (cir_string_equal(operand->constraint, ctool_string(index == 0u ? "=m" : "m")) ==
                CTOOL_FALSE ||
            (index <= 2u ? cir_movss_memory_operand_is_float(context, operand,
                                                             index == 0u ? CTOOL_TRUE : CTOOL_FALSE)
                         : cir_x87_double_memory_operand_is_valid(context, operand, CTOOL_FALSE)) ==
                CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_bool
cir_sqrtsd_register_assembly_metadata_is_valid(const cir_context_t *context,
                                               const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *output;
    const ctool_c_assembly_operand_t *input;
    if (cir_sqrtsd_register_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_TRUE;
    }
    if (assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE || assembly->output_count != 1u ||
        assembly->input_count != 1u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        2u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    output = &context->unit->assembly_operands[assembly->first_operand];
    input = &context->unit->assembly_operands[assembly->first_operand + 1u];
    return cir_string_equal(output->constraint, ctool_string("=x")) == CTOOL_TRUE &&
                   cir_x87_double_memory_operand_is_valid(context, output, CTOOL_TRUE) ==
                       CTOOL_TRUE &&
                   cir_string_equal(input->constraint, ctool_string("x")) == CTOOL_TRUE &&
                   cir_x87_double_memory_operand_is_valid(context, input, CTOOL_FALSE) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool
cir_x87_atan2_memory_assembly_metadata_is_valid(const cir_context_t *context,
                                                const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    ctool_u32 index;
    if (cir_x87_atan2_memory_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_TRUE;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 2u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        3u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < 3u; index++) {
        operand = &context->unit->assembly_operands[assembly->first_operand + index];
        if (cir_string_equal(operand->constraint, ctool_string(index == 0u ? "=m" : "m")) ==
                CTOOL_FALSE ||
            cir_x87_double_memory_operand_is_valid(
                context, operand, index == 0u ? CTOOL_TRUE : CTOOL_FALSE) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_bool
cir_x87_exp_memory_assembly_metadata_is_valid(const cir_context_t *context,
                                              const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    ctool_u32 index;
    if (cir_x87_exp_memory_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_TRUE;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 2u ||
        assembly->first_operand > context->unit->assembly_operand_count ||
        3u > context->unit->assembly_operand_count - assembly->first_operand ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < 3u; index++) {
        operand = &context->unit->assembly_operands[assembly->first_operand + index];
        if (cir_string_equal(operand->constraint, ctool_string(index == 0u ? "=m" : "m")) ==
                CTOOL_FALSE ||
            cir_x87_double_memory_operand_is_valid(
                context, operand, index == 0u ? CTOOL_TRUE : CTOOL_FALSE) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_bool
cir_descriptor_table_memory_operand_is_valid(const cir_context_t *context,
                                             const ctool_c_assembly_operand_t *operand) {
    const ctool_c_type_layout_t *layout;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->type >= context->unit->layout.type_count ||
        operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        context->unit->expressions == (const ctool_c_expression_t *)0 ||
        context->unit->expressions[operand->expression].type != operand->type ||
        cir_string_equal(operand->constraint, ctool_string("m")) == CTOOL_FALSE ||
        cir_type_has_atomic_qualification(context, operand->type) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[operand->type];
    return layout->is_object == CTOOL_TRUE && layout->is_complete_object == CTOOL_TRUE &&
                   layout->size == 6u
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool
cir_descriptor_table_selector_operand_is_valid(const cir_context_t *context,
                                               const ctool_c_assembly_operand_t *operand) {
    const ctool_c_type_layout_t *layout;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->type >= context->unit->layout.type_count ||
        operand->expression >= context->unit->expression_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        context->unit->expressions == (const ctool_c_expression_t *)0 ||
        context->unit->expressions[operand->expression].type != operand->type ||
        cir_string_equal(operand->constraint, ctool_string("r")) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    layout = &context->unit->layout.types[operand->type];
    return layout->is_integer == CTOOL_TRUE && layout->size == 2u ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_bool
cir_descriptor_table_assembly_metadata_is_valid(const cir_context_t *context,
                                                const ctool_c_assembly_t *assembly) {
    cir_descriptor_table_assembly_kind_t kind =
        cir_descriptor_table_assembly_kind(assembly->template_text);
    const ctool_c_assembly_operand_t *operand;
    ctool_u32 expected_flags = CTOOL_C_ASSEMBLY_VOLATILE;
    ctool_u32 expected_inputs = 0u;
    if (kind == CIR_DESCRIPTOR_TABLE_ASSEMBLY_NONE) {
        return CTOOL_TRUE;
    }
    if (kind == CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA ||
        kind == CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_AX_CLOBBER;
        expected_inputs = 1u;
    } else if (kind == CIR_DESCRIPTOR_TABLE_ASSEMBLY_RELOAD_CODE) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    } else if (kind == CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS) {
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
    return kind == CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS
               ? cir_descriptor_table_selector_operand_is_valid(context, operand)
               : cir_descriptor_table_memory_operand_is_valid(context, operand);
}

static ctool_u32 cir_state_memory_input_width(ctool_string_t template_text) {
    if (cir_string_equal(template_text, ctool_string("fldcw %0")) == CTOOL_TRUE) {
        return 16u;
    }
    return cir_string_equal(template_text, ctool_string("ldmxcsr %0")) == CTOOL_TRUE ? 32u : 0u;
}

static ctool_bool
cir_state_memory_input_assembly_metadata_is_valid(const cir_context_t *context,
                                                  const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    ctool_u32 expected_width = cir_state_memory_input_width(assembly->template_text);
    ctool_u32 input;
    if (assembly->first_operand > context->unit->assembly_operand_count) {
        return CTOOL_FALSE;
    }
    if (expected_width == 0u) {
        if (cir_movss_memory_template_kind(assembly->template_text) != CIR_MOVSS_MEMORY_NONE ||
            cir_x87_memory_template(assembly->template_text) == CTOOL_TRUE ||
            cir_descriptor_table_assembly_kind(assembly->template_text) !=
                CIR_DESCRIPTOR_TABLE_ASSEMBLY_NONE) {
            return CTOOL_TRUE;
        }
        if (context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0 &&
            assembly->input_count != 0u) {
            return CTOOL_FALSE;
        }
        for (input = 0u; input < assembly->input_count; input++) {
            operand =
                &context->unit
                     ->assembly_operands[assembly->first_operand + assembly->output_count + input];
            if (cir_string_equal(operand->constraint, ctool_string("m")) == CTOOL_TRUE) {
                return CTOOL_FALSE;
            }
        }
        return CTOOL_TRUE;
    }
    if (assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE || assembly->output_count != 0u ||
        assembly->input_count != 1u ||
        assembly->first_operand >= context->unit->assembly_operand_count ||
        context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0 ||
        context->unit->expressions == (const ctool_c_expression_t *)0) {
        return CTOOL_FALSE;
    }
    operand = &context->unit->assembly_operands[assembly->first_operand];
    return cir_string_equal(operand->constraint, ctool_string("m")) == CTOOL_TRUE &&
                   operand->matching_output == CTOOL_C_AST_NONE &&
                   operand->expression < context->unit->expression_count &&
                   operand->type < context->unit->layout.type_count &&
                   context->unit->expressions[operand->expression].type == operand->type &&
                   context->unit->layout.types[operand->type].is_integer == CTOOL_TRUE &&
                   context->unit->layout.types[operand->type].is_object == CTOOL_TRUE &&
                   context->unit->layout.types[operand->type].is_complete_object == CTOOL_TRUE &&
                   context->unit->layout.types[operand->type].size == expected_width / 8u &&
                   cir_type_has_atomic_qualification(context, operand->type) == CTOOL_FALSE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_u32 cir_state_memory_assembly_width(ctool_string_t template_text) {
    if (cir_string_equal(template_text, ctool_string("fnstsw %0")) == CTOOL_TRUE ||
        cir_string_equal(template_text, ctool_string("fnstcw %0")) == CTOOL_TRUE) {
        return 16u;
    }
    return cir_string_equal(template_text, ctool_string("stmxcsr %0")) == CTOOL_TRUE ? 32u : 0u;
}

static ctool_bool cir_state_memory_assembly_metadata_is_valid(const cir_context_t *context,
                                                              const ctool_c_assembly_t *assembly) {
    const ctool_c_assembly_operand_t *operand;
    const ctool_c_expression_t *expression;
    ctool_u32 expected_width = cir_state_memory_assembly_width(assembly->template_text);
    ctool_u32 output;
    ctool_bool has_memory_output = CTOOL_FALSE;
    if (cir_movss_memory_template_kind(assembly->template_text) != CIR_MOVSS_MEMORY_NONE ||
        cir_x87_memory_template(assembly->template_text) == CTOOL_TRUE) {
        return CTOOL_TRUE;
    }
    if (assembly->first_operand > context->unit->assembly_operand_count) {
        return CTOOL_FALSE;
    }
    if (expected_width == 0u && assembly->output_count == 0u) {
        return CTOOL_TRUE;
    }
    if (context->unit->assembly_operands == (const ctool_c_assembly_operand_t *)0) {
        return CTOOL_FALSE;
    }
    for (output = 0u; output < assembly->output_count; output++) {
        operand = &context->unit->assembly_operands[assembly->first_operand + output];
        if (cir_string_equal(operand->constraint, ctool_string("=m")) == CTOOL_TRUE) {
            has_memory_output = CTOOL_TRUE;
        }
    }
    if (expected_width == 0u) {
        return has_memory_output == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
    }
    if (assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE || assembly->output_count != 1u ||
        assembly->input_count != 0u || has_memory_output == CTOOL_FALSE ||
        assembly->first_operand >= context->unit->assembly_operand_count) {
        return CTOOL_FALSE;
    }
    operand = &context->unit->assembly_operands[assembly->first_operand];
    if (operand->expression >= context->unit->expression_count ||
        operand->type >= context->unit->layout.type_count ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        context->unit->layout.types[operand->type].is_integer == CTOOL_FALSE ||
        context->unit->layout.types[operand->type].size != expected_width / 8u ||
        context->unit->expressions == (const ctool_c_expression_t *)0) {
        return CTOOL_FALSE;
    }
    expression = &context->unit->expressions[operand->expression];
    return expression->type == operand->type ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_status_t cir_validate_assembly_slices(cir_context_t *context) {
    ctool_u32 operand_cursor = 0u;
    ctool_u32 assembly_index;
    for (assembly_index = 0u; assembly_index < context->unit->assembly_count; assembly_index++) {
        const ctool_c_assembly_t *assembly = &context->unit->assemblies[assembly_index];
        ctool_bool sqrtsd_register = cir_sqrtsd_register_template(assembly->template_text);
        ctool_u32 fixed_registers = 0u;
        ctool_u32 matched_outputs = 0u;
        ctool_u32 operand_count;
        ctool_u32 operand_offset;
        if (assembly->template_text.data == (const char *)0 ||
            (assembly->flags & ~(CTOOL_C_ASSEMBLY_BASIC | CTOOL_C_ASSEMBLY_VOLATILE |
                                 CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_XMM0_CLOBBER |
                                 CTOOL_C_ASSEMBLY_AX_CLOBBER | CTOOL_C_ASSEMBLY_CC_CLOBBER |
                                 CTOOL_C_ASSEMBLY_EAX_CLOBBER | CTOOL_C_ASSEMBLY_ECX_CLOBBER |
                                 CTOOL_C_ASSEMBLY_EDI_CLOBBER | CTOOL_C_ASSEMBLY_XMM1_CLOBBER |
                                 CTOOL_C_ASSEMBLY_XMM2_CLOBBER | CTOOL_C_ASSEMBLY_XMM3_CLOBBER |
                                 CTOOL_C_ASSEMBLY_XMM4_CLOBBER | CTOOL_C_ASSEMBLY_XMM5_CLOBBER |
                                 CTOOL_C_ASSEMBLY_XMM6_CLOBBER | CTOOL_C_ASSEMBLY_XMM7_CLOBBER)) !=
                0u ||
            assembly->output_count > 4u || assembly->first_operand != operand_cursor ||
            cir_add_overflows(assembly->output_count, assembly->input_count) == CTOOL_TRUE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        operand_count = assembly->output_count + assembly->input_count;
        if ((assembly->template_text.size == 0u &&
             (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
              operand_count != 0u)) ||
            (assembly->output_count == 0u && (assembly->flags & CTOOL_C_ASSEMBLY_VOLATILE) == 0u) ||
            ((assembly->flags & CTOOL_C_ASSEMBLY_BASIC) != 0u &&
             (assembly->flags != (CTOOL_C_ASSEMBLY_BASIC | CTOOL_C_ASSEMBLY_VOLATILE) ||
              operand_count != 0u))) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (operand_cursor > context->unit->assembly_operand_count ||
            operand_count > context->unit->assembly_operand_count - operand_cursor) {
            return cir_invalid_unit(context, &assembly->location);
        }
        for (operand_offset = 0u; operand_offset < assembly->output_count; operand_offset++) {
            const ctool_c_assembly_operand_t *operand =
                &context->unit->assembly_operands[operand_cursor + operand_offset];
            ctool_u32 fixed_output_register =
                cir_fixed_output_assembly_register(operand->constraint);
            if (operand->expression >= context->unit->expression_count ||
                operand->type >= context->unit->graph.type_count ||
                operand->matching_output != CTOOL_C_AST_NONE ||
                (cir_output_assembly_constraint_is_valid(operand->constraint) == CTOOL_FALSE &&
                 !(sqrtsd_register == CTOOL_TRUE &&
                   cir_string_equal(operand->constraint, ctool_string("=x")) == CTOOL_TRUE)) ||
                (fixed_registers & fixed_output_register) != 0u) {
                return cir_invalid_unit(context, &operand->location);
            }
            fixed_registers |= fixed_output_register;
        }
        for (operand_offset = assembly->output_count; operand_offset < operand_count;
             operand_offset++) {
            const ctool_c_assembly_operand_t *operand =
                &context->unit->assembly_operands[operand_cursor + operand_offset];
            ctool_u32 matching_output;
            ctool_u32 fixed_input_register = 0u;
            ctool_bool independent =
                sqrtsd_register == CTOOL_TRUE &&
                        cir_string_equal(operand->constraint, ctool_string("x")) == CTOOL_TRUE
                    ? CTOOL_TRUE
                    : cir_independent_assembly_constraint(operand->constraint,
                                                          &fixed_input_register);
            ctool_bool matching =
                cir_matching_assembly_constraint(operand->constraint, &matching_output);
            ctool_bool fixed_overlap = independent == CTOOL_TRUE
                                           ? cir_fixed_input_overlaps_output(
                                                 context, assembly, operand, fixed_input_register)
                                           : CTOOL_FALSE;
            if (operand->expression >= context->unit->expression_count ||
                operand->type >= context->unit->graph.type_count ||
                (independent == CTOOL_FALSE && matching == CTOOL_FALSE) ||
                (independent == CTOOL_TRUE &&
                 ((fixed_overlap == CTOOL_FALSE &&
                   (operand->matching_output != CTOOL_C_AST_NONE ||
                    (fixed_input_register != 0u &&
                     (fixed_registers & fixed_input_register) != 0u))) ||
                  (fixed_overlap == CTOOL_TRUE &&
                   (matched_outputs & (1u << operand->matching_output)) != 0u))) ||
                (matching == CTOOL_TRUE && (operand->matching_output != matching_output ||
                                            matching_output >= assembly->output_count ||
                                            (matched_outputs & (1u << matching_output)) != 0u))) {
                return cir_invalid_unit(context, &operand->location);
            }
            if (independent == CTOOL_TRUE) {
                if (fixed_overlap == CTOOL_TRUE) {
                    matched_outputs |= 1u << operand->matching_output;
                } else {
                    fixed_registers |= fixed_input_register;
                }
            } else if (matching == CTOOL_TRUE) {
                matched_outputs |= 1u << matching_output;
            }
        }
        if (cir_assembly_template_starts_call(assembly->template_text) == CTOOL_TRUE &&
            (cir_string_equal(assembly->template_text, ctool_string("call 1f\n1: popl %0")) ==
                 CTOOL_FALSE ||
             cir_call_next_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE)) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_string_equal(assembly->template_text, ctool_string("fxsave (%0)")) == CTOOL_TRUE &&
            cir_fxsave_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_flags_restore_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_kernel_bss_clear_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_state_memory_input_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_kernel_simd_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_movss_memory_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_x87_sine_memory_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_x87_round_down_memory_assembly_metadata_is_valid(context, assembly) ==
            CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_x87_pow_memory_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_x87_powf_memory_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_sqrtsd_register_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_x87_atan2_memory_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_x87_exp_memory_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_descriptor_table_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_state_memory_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        if (cir_naked_control_assembly_metadata_is_valid(context, assembly) == CTOOL_FALSE) {
            return cir_invalid_unit(context, &assembly->location);
        }
        operand_cursor += operand_count;
    }
    return operand_cursor == context->unit->assembly_operand_count
               ? CTOOL_OK
               : cir_invalid_unit(context, (const ctool_c_pp_location_t *)0);
}

ctool_status_t cir_validate_file_assemblies(cir_context_t *context) {
    ctool_u32 index;
    for (index = 0u; index < context->unit->file_assembly_count; index++) {
        const ctool_c_assembly_t *assembly = &context->unit->file_assemblies[index];
        if (assembly->template_text.data == (const char *)0 || assembly->template_text.size == 0u ||
            assembly->flags != (CTOOL_C_ASSEMBLY_BASIC | CTOOL_C_ASSEMBLY_VOLATILE) ||
            assembly->first_operand != 0u || assembly->output_count != 0u ||
            assembly->input_count != 0u) {
            return cir_invalid_unit(context, &assembly->location);
        }
    }
    return CTOOL_OK;
}

static ctool_bool cir_assembly_output_type_is_valid(const cir_context_t *context,
                                                    const ctool_c_assembly_t *assembly,
                                                    const ctool_c_assembly_operand_t *operand) {
    const ctool_c_type_node_t *node;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_bool is_pointer;
    ctool_bool is_integer;
    ctool_u32 size;
    if (cir_underlying_type(context, operand->type, &base, &qualifiers, &node) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    (void)base;
    qualifiers |= node->qualifiers;
    is_pointer = cir_type_is_i32_pointer(context, operand->type);
    is_integer = cir_type_is_represented_integer(context, operand->type);
    if ((qualifiers & (CTOOL_C_QUAL_CONST | CTOOL_C_QUAL_ATOMIC)) != 0u ||
        operand->type >= context->unit->layout.type_count) {
        return CTOOL_FALSE;
    }
    size = context->unit->layout.types[operand->type].size;
    if (is_pointer == CTOOL_TRUE) {
        return size == 4u &&
                       (cir_string_equal(operand->constraint, ctool_string("=r")) == CTOOL_TRUE ||
                        cir_string_equal(operand->constraint, ctool_string("+S")) == CTOOL_TRUE ||
                        cir_string_equal(operand->constraint, ctool_string("+D")) == CTOOL_TRUE)
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (cir_string_equal(operand->constraint, ctool_string("=m")) == CTOOL_TRUE &&
        node->kind == CTOOL_C_TYPE_FLOAT) {
        return size == 4u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (cir_string_equal(operand->constraint, ctool_string("=m")) == CTOOL_TRUE &&
        node->kind == CTOOL_C_TYPE_DOUBLE) {
        return cir_x87_double_memory_template(assembly->template_text) == CTOOL_TRUE && size == 8u
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (cir_sqrtsd_register_template(assembly->template_text) == CTOOL_TRUE &&
        cir_string_equal(operand->constraint, ctool_string("=x")) == CTOOL_TRUE) {
        return node->kind == CTOOL_C_TYPE_DOUBLE && size == 8u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (is_integer == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (cir_string_equal(operand->constraint, ctool_string("=qm")) == CTOOL_TRUE) {
        return size == 1u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (cir_string_equal(operand->constraint, ctool_string("=m")) == CTOOL_TRUE) {
        return size == 2u || size == 4u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (cir_string_equal(operand->constraint, ctool_string("=r")) == CTOOL_TRUE ||
        cir_string_equal(operand->constraint, ctool_string("+c")) == CTOOL_TRUE) {
        return size == 4u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (cir_string_equal(operand->constraint, ctool_string("+S")) == CTOOL_TRUE ||
        cir_string_equal(operand->constraint, ctool_string("+D")) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    if (cir_string_equal(operand->constraint, ctool_string("=a")) == CTOOL_TRUE) {
        return size == 1u || size == 2u || size == 4u ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return size == 4u ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_status_t cir_lower_assembly_statement(cir_context_t *context,
                                                   ctool_u32 statement_index,
                                                   const ctool_c_statement_t *statement,
                                                   ctool_u32 statement_depth) {
    const ctool_c_assembly_t *assembly;
    ctool_u32 operand_count;
    ctool_u32 operand_offset;
    ctool_u32 base_depth = context->stack_depth;
    ctool_status_t status;
    if (statement->first_child != CTOOL_C_AST_NONE || statement->child_count != 0u ||
        statement->expression != CTOOL_C_AST_NONE ||
        statement->first_block_binding != CTOOL_C_AST_NONE ||
        statement->block_binding_count != 0u || statement->label != CTOOL_C_AST_NONE ||
        statement->initializer_statement != CTOOL_C_AST_NONE ||
        statement->condition != CTOOL_C_AST_NONE || statement->iteration != CTOOL_C_AST_NONE ||
        statement->body != CTOOL_C_AST_NONE || statement->else_body != CTOOL_C_AST_NONE ||
        statement->assembly != context->assembly_cursor ||
        statement->assembly >= context->unit->assembly_count) {
        return cir_invalid_unit(context, &statement->location);
    }
    assembly = &context->unit->assemblies[statement->assembly];
    if (cir_kernel_bss_clear_template(assembly->template_text) == CTOOL_TRUE &&
        cir_kernel_entry_context_is_valid(context, statement_index, statement_depth) ==
            CTOOL_FALSE) {
        return cir_invalid_unit(context, &statement->location);
    }
    operand_count = assembly->output_count + assembly->input_count;
    for (operand_offset = 0u; operand_offset < operand_count; operand_offset++) {
        const ctool_c_assembly_operand_t *operand =
            &context->unit->assembly_operands[assembly->first_operand + operand_offset];
        const ctool_c_expression_t *expression = &context->unit->expressions[operand->expression];
        const cir_stack_entry_t *entry;
        status = cir_lower_expression(context, operand->expression, 0u);
        if (status != CTOOL_OK) {
            return status;
        }
        if (context->stack_depth != base_depth + operand_offset + 1u) {
            return cir_invalid_unit(context, &operand->location);
        }
        entry = &context->stack[base_depth + operand_offset];
        if (expression->type != operand->type || entry->type != operand->type) {
            return cir_invalid_unit(context, &operand->location);
        }
        if (operand_offset < assembly->output_count) {
            if (entry->kind != CIR_STACK_ADDRESS ||
                cir_assembly_output_type_is_valid(context, assembly, operand) == CTOOL_FALSE) {
                return cir_invalid_unit(context, &operand->location);
            }
        } else {
            const ctool_c_assembly_operand_t *output;
            ctool_bool sqrtsd_input =
                cir_sqrtsd_register_template(assembly->template_text) == CTOOL_TRUE &&
                        cir_string_equal(operand->constraint, ctool_string("x")) == CTOOL_TRUE
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
            ctool_u32 fixed_input_register = 0u;
            ctool_bool independent = sqrtsd_input == CTOOL_TRUE
                                         ? CTOOL_TRUE
                                         : cir_independent_assembly_constraint(
                                               operand->constraint, &fixed_input_register);
            ctool_bool fixed_overlap = independent == CTOOL_TRUE
                                           ? cir_fixed_input_overlaps_output(
                                                 context, assembly, operand, fixed_input_register)
                                           : CTOOL_FALSE;
            ctool_bool memory_input = cir_string_equal(operand->constraint, ctool_string("m"));
            ctool_bool movss_memory =
                cir_movss_memory_template_kind(assembly->template_text) != CIR_MOVSS_MEMORY_NONE
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
            ctool_bool x87_double_memory = cir_x87_double_memory_template(assembly->template_text);
            ctool_bool x87_powf_memory = cir_x87_powf_memory_template(assembly->template_text);
            cir_descriptor_table_assembly_kind_t descriptor_kind =
                cir_descriptor_table_assembly_kind(assembly->template_text);
            ctool_bool descriptor_memory = cir_descriptor_table_assembly_uses_gdtr(descriptor_kind);
            ctool_bool descriptor_selector =
                descriptor_kind == CIR_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS ? CTOOL_TRUE : CTOOL_FALSE;
            ctool_u32 state_memory_input_width =
                cir_state_memory_input_width(assembly->template_text);
            ctool_bool valid_memory_input = CTOOL_FALSE;
            ctool_u32 input_size;
            if ((memory_input == CTOOL_TRUE && entry->kind != CIR_STACK_ADDRESS) ||
                (memory_input == CTOOL_FALSE && entry->kind != CIR_STACK_VALUE) ||
                operand->type >= context->unit->layout.type_count) {
                return cir_invalid_unit(context, &operand->location);
            }
            input_size = context->unit->layout.types[operand->type].size;
            if (memory_input == CTOOL_TRUE) {
                valid_memory_input =
                    descriptor_memory == CTOOL_TRUE
                        ? input_size == 6u && cir_descriptor_table_memory_operand_is_valid(
                                                  context, operand) == CTOOL_TRUE
                    : x87_double_memory == CTOOL_TRUE
                        ? input_size == 8u && cir_x87_double_memory_operand_is_valid(
                                                  context, operand, CTOOL_FALSE) == CTOOL_TRUE
                    : x87_powf_memory == CTOOL_TRUE
                        ? operand_offset <= 2u
                              ? input_size == 4u && cir_movss_memory_operand_is_float(
                                                        context, operand, CTOOL_FALSE) == CTOOL_TRUE
                              : input_size == 8u && cir_x87_double_memory_operand_is_valid(
                                                        context, operand, CTOOL_FALSE) == CTOOL_TRUE
                    : movss_memory == CTOOL_TRUE
                        ? input_size == 4u && cir_movss_memory_operand_is_float(
                                                  context, operand, CTOOL_FALSE) == CTOOL_TRUE
                    : state_memory_input_width != 0u
                        ? input_size == state_memory_input_width / 8u &&
                              cir_type_is_represented_integer(context, operand->type) == CTOOL_TRUE
                        : input_size == 4u &&
                              cir_type_is_represented_integer(context, operand->type) == CTOOL_TRUE;
            }
            if (independent == CTOOL_TRUE && fixed_overlap == CTOOL_FALSE) {
                if (operand->matching_output != CTOOL_C_AST_NONE ||
                    (memory_input == CTOOL_TRUE &&
                     (valid_memory_input == CTOOL_FALSE ||
                      cir_type_has_atomic_qualification(context, operand->type) == CTOOL_TRUE)) ||
                    (memory_input == CTOOL_FALSE &&
                     (sqrtsd_input == CTOOL_TRUE
                          ? input_size != 8u || cir_x87_double_memory_operand_is_valid(
                                                    context, operand, CTOOL_FALSE) == CTOOL_FALSE
                      : operand->constraint.data[0] == 'r'
                          ? (descriptor_selector == CTOOL_TRUE
                                 ? input_size != 2u || cir_type_is_represented_integer(
                                                           context, operand->type) == CTOOL_FALSE
                                 : input_size != 4u ||
                                       (cir_type_is_represented_integer(context, operand->type) ==
                                            CTOOL_FALSE &&
                                        cir_type_is_i32_pointer(context, operand->type) ==
                                            CTOOL_FALSE))
                      : operand->constraint.data[0] == 'c'
                          ? input_size != 4u || cir_type_is_represented_integer(
                                                    context, operand->type) == CTOOL_FALSE
                          : (input_size != 1u && input_size != 2u && input_size != 4u) ||
                                cir_type_is_represented_integer(context, operand->type) ==
                                    CTOOL_FALSE))) {
                    return cir_invalid_unit(context, &operand->location);
                }
                continue;
            }
            if (operand->matching_output >= assembly->output_count) {
                return cir_invalid_unit(context, &operand->location);
            }
            output = &context->unit
                          ->assembly_operands[assembly->first_operand + operand->matching_output];
            if (output->type >= context->unit->layout.type_count ||
                (fixed_overlap == CTOOL_TRUE &&
                 (cir_type_is_represented_integer(context, operand->type) == CTOOL_FALSE ||
                  cir_type_is_represented_integer(context, output->type) == CTOOL_FALSE)) ||
                input_size != context->unit->layout.types[output->type].size) {
                return cir_invalid_unit(context, &operand->location);
            }
        }
    }
    for (operand_offset = operand_count; operand_offset != 0u;) {
        const ctool_c_assembly_operand_t *operand;
        cir_stack_entry_t entry;
        cir_stack_kind_t expected_kind;
        operand_offset--;
        operand = &context->unit->assembly_operands[assembly->first_operand + operand_offset];
        expected_kind = operand_offset < assembly->output_count ? CIR_STACK_ADDRESS
                        : cir_string_equal(operand->constraint, ctool_string("m")) == CTOOL_TRUE
                            ? CIR_STACK_ADDRESS
                            : CIR_STACK_VALUE;
        status = cir_pop(context, &entry);
        if (status != CTOOL_OK || entry.kind != expected_kind || entry.type != operand->type) {
            return cir_invalid_unit(context, &operand->location);
        }
    }
    if (context->stack_depth != base_depth) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cir_append_instruction(
        context, CTOOL_C_IR_INSTRUCTION_ASSEMBLY, CTOOL_C_TYPE_NONE, CTOOL_C_TYPE_NONE,
        CTOOL_C_EXPRESSION_OPERATOR_NONE, CTOOL_C_CONVERSION_NONE, statement->assembly, 0u,
        &statement->location, &statement->physical_location, (ctool_u32 *)0);
    if (status == CTOOL_OK) {
        context->assembly_cursor++;
    }
    return status;
}
