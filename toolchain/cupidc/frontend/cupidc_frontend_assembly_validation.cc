/**
 * @file cupidc_frontend_assembly_validation.cc
 * @brief Validate CupidC inline assembly statements.
 *
 * Checks the supported i386 template forms and operand metadata before
 * recording the statement in the translation unit.
 */

#include "cupidc_frontend_internal.h"

static ctool_bool cfront_assembly_template_starts_call(ctool_string_t template_text) {
    ctool_u32 cursor = 0u;
    if (template_text.data == (const char *)0) {
        return CTOOL_FALSE;
    }
    while (cursor < template_text.size &&
           (template_text.data[cursor] == ' ' || template_text.data[cursor] == '\t' ||
            template_text.data[cursor] == '\r' || template_text.data[cursor] == '\n')) {
        cursor++;
    }
    return cursor <= template_text.size && template_text.size - cursor >= 4u &&
                   template_text.data[cursor] == 'c' && template_text.data[cursor + 1u] == 'a' &&
                   template_text.data[cursor + 2u] == 'l' &&
                   template_text.data[cursor + 3u] == 'l' &&
                   (template_text.size - cursor == 4u || template_text.data[cursor + 4u] == ' ' ||
                    template_text.data[cursor + 4u] == '\t' ||
                    template_text.data[cursor + 4u] == '\r' ||
                    template_text.data[cursor + 4u] == '\n')
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cfront_identifier_first_character(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
                   character == '_'
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cfront_identifier_character(char character) {
    return cfront_identifier_first_character(character) == CTOOL_TRUE ||
                   (character >= '0' && character <= '9')
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cfront_naked_ipi_wrapper_template(ctool_string_t template_text,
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
    if (cfront_identifier_first_character(template_text.data[prefix_size]) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    for (index = 1u; index < callee_size; index++) {
        if (cfront_identifier_character(template_text.data[prefix_size + index]) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    if (callee_out != (ctool_string_t *)0) {
        callee_out->data = template_text.data + prefix_size;
        callee_out->size = callee_size;
    }
    return CTOOL_TRUE;
}

static ctool_bool cfront_naked_panic_template(ctool_string_t template_text) {
    return cfront_string_literal(template_text, "cli\n1: hlt\njmp 1b\n");
}

static ctool_bool cfront_kernel_bss_clear_stack_top(ctool_string_t template_text,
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
        ctool_u32 digit;
        if (ctool_c_digit_value(template_text.data[prefix_size + index], &digit) == CTOOL_FALSE) {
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

static ctool_bool cfront_kernel_bss_clear_template(ctool_string_t template_text) {
    return cfront_kernel_bss_clear_stack_top(template_text, (ctool_u32 *)0);
}

static ctool_bool cfront_kernel_linker_object_is_declared(const cfront_context_t *context,
                                                          const char *name) {
    ctool_c_binding_t binding;
    return cfront_find_file_binding_index(context, ctool_string(name), &binding, (ctool_u32 *)0) ==
                       CTOOL_TRUE &&
                   binding.kind == CTOOL_C_BINDING_OBJECT &&
                   binding.linkage == CTOOL_C_LINKAGE_EXTERNAL &&
                   binding.file_scope_visible == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cfront_kernel_entry_context_is_valid(const cfront_context_t *context) {
    ctool_c_binding_t binding;
    ctool_c_type_node_t function;
    ctool_c_type_node_t result;
    ctool_u32 base;
    ctool_u32 qualifiers;
    if (context->active_function_binding == CFRONT_NONE ||
        context->active_function_first_statement == CFRONT_NONE ||
        context->statement_nesting_depth != 1u ||
        context->statements.count != context->active_function_first_statement ||
        cfront_vector_get(&context->bindings, context->active_function_binding, &binding) !=
            CTOOL_OK ||
        cfront_underlying_type(context, context->active_function_type, &base, &qualifiers,
                               &function) != CTOOL_OK ||
        function.kind != CTOOL_C_TYPE_FUNCTION ||
        cfront_underlying_type(context, function.referenced_type, &base, &qualifiers, &result) !=
            CTOOL_OK) {
        return CTOOL_FALSE;
    }
    return binding.kind == CTOOL_C_BINDING_FUNCTION &&
                   binding.linkage == CTOOL_C_LINKAGE_EXTERNAL &&
                   binding.file_scope_visible == CTOOL_TRUE &&
                   cfront_string_literal(binding.name, "_start") == CTOOL_TRUE &&
                   (binding.attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u &&
                   cfront_string_literal(binding.section_name, ".text.start") == CTOOL_TRUE &&
                   function.has_prototype == CTOOL_TRUE && function.parameter_count == 0u &&
                   function.variadic == CTOOL_FALSE && result.kind == CTOOL_C_TYPE_VOID
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t
cfront_validate_kernel_bss_clear_assembly(cfront_context_t *context,
                                          const ctool_c_pp_token_t *keyword,
                                          const ctool_c_assembly_t *assembly) {
    const ctool_u32 register_clobbers =
        CTOOL_C_ASSEMBLY_EAX_CLOBBER | CTOOL_C_ASSEMBLY_ECX_CLOBBER | CTOOL_C_ASSEMBLY_EDI_CLOBBER;
    const ctool_u32 expected_flags =
        CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | register_clobbers;
    ctool_bool exact_template = cfront_kernel_bss_clear_template(assembly->template_text);
    if (exact_template == CTOOL_FALSE) {
        if ((assembly->flags & register_clobbers) != 0u) {
            return cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                "GNU eax, ecx, and edi clobbers require the supported kernel BSS clear "
                "template");
        }
        return CTOOL_OK;
    }
    if (assembly->flags != expected_flags || assembly->output_count != 0u ||
        assembly->input_count != 0u) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
            "GNU kernel BSS clear assembly requires exact eax, ecx, edi, and "
            "memory clobbers");
    }
    if (cfront_kernel_linker_object_is_declared(context, "_bss_start") == CTOOL_FALSE ||
        cfront_kernel_linker_object_is_declared(context, "_kernel_end") == CTOOL_FALSE) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
            "GNU kernel BSS clear assembly requires declared external linker "
            "objects");
    }
    if (cfront_kernel_entry_context_is_valid(context) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword,
                                   "GNU kernel BSS clear assembly requires the first statement of "
                                   "external void _start in .text.start");
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_validate_naked_control_assembly(cfront_context_t *context,
                                                             const ctool_c_pp_token_t *keyword,
                                                             ctool_c_assembly_t *assembly) {
    ctool_string_t callee = {0};
    ctool_c_binding_t binding;
    ctool_u32 binding_index = CTOOL_C_AST_NONE;
    ctool_bool wrapper = cfront_naked_ipi_wrapper_template(assembly->template_text, &callee);
    ctool_bool panic = cfront_naked_panic_template(assembly->template_text);
    if (wrapper == CTOOL_FALSE && panic == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_BASIC | CTOOL_C_ASSEMBLY_VOLATILE) ||
        assembly->output_count != 0u || assembly->input_count != 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword,
                                   "GNU naked control assembly requires volatile basic assembly "
                                   "without operands");
    }
    if (panic == CTOOL_TRUE) {
        return CTOOL_OK;
    }
    if (cfront_find_file_binding_index(context, callee, &binding, &binding_index) == CTOOL_FALSE ||
        binding.kind != CTOOL_C_BINDING_FUNCTION || binding_index == CTOOL_C_AST_NONE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                                   "GNU naked IPI wrapper call requires a declared file-scope "
                                   "function");
    }
    assembly->direct_call_binding_plus_one = binding_index + 1u;
    return CTOOL_OK;
}

static ctool_status_t cfront_validate_fxsave_assembly(cfront_context_t *context,
                                                      const ctool_c_pp_token_t *keyword,
                                                      const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t operand;
    ctool_c_type_node_t pointer;
    ctool_c_type_node_t referent;
    ctool_u32 pointer_base;
    ctool_u32 pointer_qualifiers;
    ctool_u32 referent_base;
    ctool_u32 referent_qualifiers;
    ctool_status_t status;
    if (cfront_string_literal(assembly->template_text, "fxsave (%0)") == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 0u || assembly->input_count != 1u ||
        assembly->first_operand >= context->assembly_operands.count) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword,
                                   "GNU FXSAVE assembly requires one volatile r pointer input and "
                                   "one memory clobber");
    }
    status = cfront_vector_get(&context->assembly_operands, assembly->first_operand, &operand);
    if (status == CTOOL_OK) {
        status = cfront_underlying_type(context, operand.type, &pointer_base, &pointer_qualifiers,
                                        &pointer);
    }
    if (status == CTOOL_OK && pointer.kind == CTOOL_C_TYPE_POINTER) {
        status = cfront_underlying_type(context, pointer.referenced_type, &referent_base,
                                        &referent_qualifiers, &referent);
    }
    if (status != CTOOL_OK) {
        return ctool_job_diagnostic_count(context->job) == 0u
                   ? cfront_storage_failure(context, status)
                   : status;
    }
    (void)pointer_base;
    (void)pointer_qualifiers;
    (void)referent_base;
    (void)referent_qualifiers;
    if (cfront_string_literal(operand.constraint, "r") == CTOOL_FALSE ||
        pointer.kind != CTOOL_C_TYPE_POINTER || referent.kind == CTOOL_C_TYPE_FUNCTION) {
        return cfront_emit_failure(
            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
            "GNU inline assembly r input requires an object or void pointer");
    }
    return CTOOL_OK;
}

static ctool_status_t
cfront_validate_state_memory_input_assembly(cfront_context_t *context,
                                            const ctool_c_pp_token_t *keyword,
                                            const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t operand;
    cfront_integer_type_t integer;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_u32 expected_width = cfront_state_memory_input_width(assembly->template_text);
    ctool_u32 input;
    ctool_status_t status;
    if (assembly->first_operand > context->assembly_operands.count) {
        return cfront_storage_failure(context, CTOOL_ERR_INTERNAL);
    }
    if (expected_width == 0u) {
        if (cfront_movss_memory_template_kind(assembly->template_text) !=
                CFRONT_MOVSS_MEMORY_NONE ||
            cfront_x87_memory_template(assembly->template_text) == CTOOL_TRUE ||
            cfront_descriptor_table_assembly_kind(assembly->template_text) !=
                CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_NONE) {
            return CTOOL_OK;
        }
        for (input = 0u; input < assembly->input_count; input++) {
            status = cfront_vector_get(&context->assembly_operands,
                                       assembly->first_operand + assembly->output_count + input,
                                       &operand);
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            if (cfront_string_literal(operand.constraint, "m") == CTOOL_TRUE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                    "GNU inline assembly m input template is outside this slice");
            }
        }
        return CTOOL_OK;
    }
    if (assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE || assembly->output_count != 0u ||
        assembly->input_count != 1u ||
        assembly->first_operand >= context->assembly_operands.count) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
            expected_width == 16u
                ? "GNU FLDCW assembly requires one volatile m 16-bit integer input"
                : "GNU LDMXCSR assembly requires one volatile m 32-bit integer input");
    }
    status = cfront_vector_get(&context->assembly_operands, assembly->first_operand, &operand);
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, operand.type, &integer, &is_integer);
    }
    if (status != CTOOL_OK) {
        return ctool_job_diagnostic_count(context->job) == 0u
                   ? cfront_storage_failure(context, status)
                   : status;
    }
    if (cfront_string_literal(operand.constraint, "m") == CTOOL_FALSE ||
        operand.matching_output != CTOOL_C_AST_NONE || is_integer == CTOOL_FALSE ||
        integer.width != expected_width) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
            expected_width == 16u
                ? "GNU FLDCW assembly requires one volatile m 16-bit integer input"
                : "GNU LDMXCSR assembly requires one volatile m 32-bit integer input");
    }
    return CTOOL_OK;
}

static ctool_bool cfront_movss_memory_operand_is_float(cfront_context_t *context,
                                                       const ctool_c_assembly_operand_t *operand,
                                                       ctool_bool output) {
    ctool_c_type_node_t node;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_status_t status;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        operand->expression >= context->expressions.count) {
        return CTOOL_FALSE;
    }
    status = cfront_underlying_type(context, operand->type, &base, &qualifiers, &node);
    (void)base;
    if (status != CTOOL_OK || node.kind != CTOOL_C_TYPE_FLOAT ||
        ((qualifiers | node.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u ||
        (output == CTOOL_TRUE && ((qualifiers | node.qualifiers) & CTOOL_C_QUAL_CONST) != 0u)) {
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

static ctool_bool
cfront_kernel_simd_pointer_input_is_valid(cfront_context_t *context,
                                          const ctool_c_assembly_operand_t *operand) {
    ctool_c_type_node_t pointer;
    ctool_c_type_node_t referent;
    ctool_u32 pointer_base;
    ctool_u32 pointer_qualifiers;
    ctool_u32 referent_base;
    ctool_u32 referent_qualifiers;
    ctool_status_t status;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        operand->expression >= context->expressions.count ||
        cfront_string_literal(operand->constraint, "r") == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    status = cfront_underlying_type(context, operand->type, &pointer_base, &pointer_qualifiers,
                                    &pointer);
    if (status == CTOOL_OK && pointer.kind == CTOOL_C_TYPE_POINTER) {
        status = cfront_underlying_type(context, pointer.referenced_type, &referent_base,
                                        &referent_qualifiers, &referent);
    }
    (void)pointer_base;
    (void)pointer_qualifiers;
    (void)referent_base;
    (void)referent_qualifiers;
    return status == CTOOL_OK && pointer.kind == CTOOL_C_TYPE_POINTER &&
                   referent.kind != CTOOL_C_TYPE_FUNCTION
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool
cfront_kernel_simd_integer_input_is_valid(cfront_context_t *context,
                                          const ctool_c_assembly_operand_t *operand) {
    cfront_integer_type_t integer;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_status_t status;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        operand->expression >= context->expressions.count ||
        cfront_string_literal(operand->constraint, "r") == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    status = cfront_integer_type(context, operand->type, &integer, &is_integer);
    return status == CTOOL_OK && is_integer == CTOOL_TRUE && integer.width == 32u ? CTOOL_TRUE
                                                                                  : CTOOL_FALSE;
}

static ctool_status_t cfront_validate_kernel_simd_assembly(cfront_context_t *context,
                                                           const ctool_c_pp_token_t *keyword,
                                                           const ctool_c_assembly_t *assembly) {
    cfront_kernel_simd_kind_t kind = cfront_kernel_simd_template_kind(assembly->template_text);
    ctool_u32 expected_flags;
    ctool_u32 expected_inputs;
    ctool_u32 pointer_inputs;
    ctool_u32 input;
    ctool_status_t status;
    if (kind == CFRONT_KERNEL_SIMD_NONE) {
        if ((assembly->flags & (CTOOL_C_ASSEMBLY_XMM1_CLOBBER | CTOOL_C_ASSEMBLY_XMM2_CLOBBER |
                                CTOOL_C_ASSEMBLY_XMM3_CLOBBER | CTOOL_C_ASSEMBLY_XMM4_CLOBBER |
                                CTOOL_C_ASSEMBLY_XMM5_CLOBBER | CTOOL_C_ASSEMBLY_XMM6_CLOBBER |
                                CTOOL_C_ASSEMBLY_XMM7_CLOBBER)) != 0u) {
            return cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                "GNU inline assembly XMM clobber template is outside this slice");
        }
        return CTOOL_OK;
    }
    expected_flags = CTOOL_C_ASSEMBLY_VOLATILE;
    expected_inputs = 1u;
    pointer_inputs = 0u;
    if (kind == CFRONT_KERNEL_SIMD_COPY_64) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_XMM0_CLOBBER |
                          CTOOL_C_ASSEMBLY_XMM1_CLOBBER | CTOOL_C_ASSEMBLY_XMM2_CLOBBER |
                          CTOOL_C_ASSEMBLY_XMM3_CLOBBER;
        expected_inputs = 2u;
        pointer_inputs = 2u;
    } else if (kind == CFRONT_KERNEL_SIMD_COPY_16) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_XMM0_CLOBBER;
        expected_inputs = 2u;
        pointer_inputs = 2u;
    } else if (kind == CFRONT_KERNEL_SIMD_BROADCAST) {
        expected_flags |= CTOOL_C_ASSEMBLY_XMM0_CLOBBER;
    } else if (kind == CFRONT_KERNEL_SIMD_STORE_16) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
        pointer_inputs = 1u;
    } else if (kind == CFRONT_KERNEL_SIMD_BLEND_16) {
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
        assembly->first_operand > context->assembly_operands.count ||
        expected_inputs > context->assembly_operands.count - assembly->first_operand) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
            "GNU kernel SIMD assembly requires the exact operands and clobbers");
    }
    for (input = 0u; input < expected_inputs; input++) {
        ctool_c_assembly_operand_t operand;
        status = cfront_vector_get(&context->assembly_operands, assembly->first_operand + input,
                                   &operand);
        if (status != CTOOL_OK) {
            return ctool_job_diagnostic_count(context->job) == 0u
                       ? cfront_storage_failure(context, status)
                       : status;
        }
        if ((input < pointer_inputs &&
             cfront_kernel_simd_pointer_input_is_valid(context, &operand) == CTOOL_FALSE) ||
            (input >= pointer_inputs &&
             cfront_kernel_simd_integer_input_is_valid(context, &operand) == CTOOL_FALSE)) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                input < pointer_inputs ? "GNU kernel SIMD assembly pointer inputs require "
                                         "represented object or void pointers"
                                       : "GNU kernel SIMD assembly scalar inputs require "
                                         "represented 32-bit integers");
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_validate_movss_memory_assembly(cfront_context_t *context,
                                                            const ctool_c_pp_token_t *keyword,
                                                            const ctool_c_assembly_t *assembly) {
    cfront_movss_memory_kind_t kind = cfront_movss_memory_template_kind(assembly->template_text);
    ctool_c_assembly_operand_t output;
    ctool_c_assembly_operand_t input;
    ctool_u32 expected_outputs;
    ctool_u32 expected_inputs;
    ctool_status_t status = CTOOL_OK;
    if (kind == CFRONT_MOVSS_MEMORY_NONE) {
        if ((assembly->flags & CTOOL_C_ASSEMBLY_XMM0_CLOBBER) != 0u &&
            cfront_sqrtsd_register_template(assembly->template_text) == CTOOL_FALSE &&
            cfront_kernel_simd_template_kind(assembly->template_text) == CFRONT_KERNEL_SIMD_NONE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                "GNU inline assembly xmm0 clobber template is outside this slice");
        }
        return CTOOL_OK;
    }
    expected_outputs = kind == CFRONT_MOVSS_MEMORY_LOAD ? 0u : 1u;
    expected_inputs = kind == CFRONT_MOVSS_MEMORY_STORE ? 0u : 1u;
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_XMM0_CLOBBER) ||
        assembly->output_count != expected_outputs || assembly->input_count != expected_inputs ||
        assembly->first_operand > context->assembly_operands.count ||
        expected_outputs + expected_inputs >
            context->assembly_operands.count - assembly->first_operand) {
        status = CTOOL_ERR_UNSUPPORTED;
    }
    if (status == CTOOL_OK && expected_outputs != 0u) {
        status = cfront_vector_get(&context->assembly_operands, assembly->first_operand, &output);
        if (status == CTOOL_OK &&
            (cfront_string_literal(output.constraint, "=m") == CTOOL_FALSE ||
             cfront_movss_memory_operand_is_float(context, &output, CTOOL_TRUE) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK && expected_inputs != 0u) {
        status = cfront_vector_get(&context->assembly_operands,
                                   assembly->first_operand + expected_outputs, &input);
        if (status == CTOOL_OK &&
            (cfront_string_literal(input.constraint, "m") == CTOOL_FALSE ||
             cfront_movss_memory_operand_is_float(context, &input, CTOOL_FALSE) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK) {
        return CTOOL_OK;
    }
    if (ctool_job_diagnostic_count(context->job) == 0u && status != CTOOL_ERR_UNSUPPORTED) {
        return cfront_storage_failure(context, status);
    }
    return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                               keyword,
                               "GNU MOVSS assembly requires the exact float memory operands and "
                               "xmm0 clobber");
}

static ctool_bool cfront_x87_double_memory_operand_is_valid(
    cfront_context_t *context, const ctool_c_assembly_operand_t *operand, ctool_bool output) {
    ctool_c_type_node_t node;
    ctool_u32 base;
    ctool_u32 qualifiers;
    ctool_status_t status;
    if (operand == (const ctool_c_assembly_operand_t *)0 ||
        operand->matching_output != CTOOL_C_AST_NONE ||
        operand->expression >= context->expressions.count) {
        return CTOOL_FALSE;
    }
    status = cfront_underlying_type(context, operand->type, &base, &qualifiers, &node);
    (void)base;
    if (status != CTOOL_OK || node.kind != CTOOL_C_TYPE_DOUBLE ||
        ((qualifiers | node.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u ||
        (output == CTOOL_TRUE && ((qualifiers | node.qualifiers) & CTOOL_C_QUAL_CONST) != 0u)) {
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

static ctool_status_t cfront_validate_x87_sine_memory_assembly(cfront_context_t *context,
                                                               const ctool_c_pp_token_t *keyword,
                                                               const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t output;
    ctool_c_assembly_operand_t input;
    ctool_status_t status = CTOOL_OK;
    if (cfront_x87_sine_memory_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    if (assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE || assembly->output_count != 1u ||
        assembly->input_count != 1u || assembly->first_operand > context->assembly_operands.count ||
        2u > context->assembly_operands.count - assembly->first_operand) {
        status = CTOOL_ERR_UNSUPPORTED;
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_get(&context->assembly_operands, assembly->first_operand, &output);
        if (status == CTOOL_OK && (cfront_string_literal(output.constraint, "=m") == CTOOL_FALSE ||
                                   cfront_x87_double_memory_operand_is_valid(
                                       context, &output, CTOOL_TRUE) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK) {
        status =
            cfront_vector_get(&context->assembly_operands, assembly->first_operand + 1u, &input);
        if (status == CTOOL_OK && (cfront_string_literal(input.constraint, "m") == CTOOL_FALSE ||
                                   cfront_x87_double_memory_operand_is_valid(
                                       context, &input, CTOOL_FALSE) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK) {
        return CTOOL_OK;
    }
    if (ctool_job_diagnostic_count(context->job) == 0u && status != CTOOL_ERR_UNSUPPORTED) {
        return cfront_storage_failure(context, status);
    }
    return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                               keyword,
                               "GNU x87 sine assembly requires one volatile double =m output, "
                               "one double m input, and no clobbers");
}

static ctool_status_t
cfront_validate_x87_round_down_memory_assembly(cfront_context_t *context,
                                               const ctool_c_pp_token_t *keyword,
                                               const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t output;
    ctool_c_assembly_operand_t input;
    ctool_status_t status = CTOOL_OK;
    if (cfront_x87_round_down_memory_template(assembly->template_text) == CTOOL_FALSE) {
        if ((assembly->flags & CTOOL_C_ASSEMBLY_AX_CLOBBER) != 0u &&
            cfront_x87_pow_memory_template(assembly->template_text) == CTOOL_FALSE &&
            cfront_x87_powf_memory_template(assembly->template_text) == CTOOL_FALSE &&
            cfront_x87_atan2_memory_template(assembly->template_text) == CTOOL_FALSE &&
            cfront_x87_exp_memory_template(assembly->template_text) == CTOOL_FALSE &&
            cfront_descriptor_table_assembly_kind(assembly->template_text) ==
                CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_NONE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                "GNU inline assembly ax clobber template is outside this slice");
        }
        return CTOOL_OK;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER |
                            CTOOL_C_ASSEMBLY_AX_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 1u ||
        assembly->first_operand > context->assembly_operands.count ||
        2u > context->assembly_operands.count - assembly->first_operand) {
        status = CTOOL_ERR_UNSUPPORTED;
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_get(&context->assembly_operands, assembly->first_operand, &output);
        if (status == CTOOL_OK && (cfront_string_literal(output.constraint, "=m") == CTOOL_FALSE ||
                                   cfront_x87_double_memory_operand_is_valid(
                                       context, &output, CTOOL_TRUE) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK) {
        status =
            cfront_vector_get(&context->assembly_operands, assembly->first_operand + 1u, &input);
        if (status == CTOOL_OK && (cfront_string_literal(input.constraint, "m") == CTOOL_FALSE ||
                                   cfront_x87_double_memory_operand_is_valid(
                                       context, &input, CTOOL_FALSE) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK) {
        return CTOOL_OK;
    }
    if (ctool_job_diagnostic_count(context->job) == 0u && status != CTOOL_ERR_UNSUPPORTED) {
        return cfront_storage_failure(context, status);
    }
    return cfront_emit_failure(
        context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
        "GNU x87 round-down assembly requires one volatile double =m output, "
        "one double m input, ax and memory clobbers");
}

static ctool_status_t cfront_validate_x87_pow_memory_assembly(cfront_context_t *context,
                                                              const ctool_c_pp_token_t *keyword,
                                                              const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t operand;
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;
    if (cfront_x87_pow_memory_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 4u ||
        assembly->first_operand > context->assembly_operands.count ||
        5u > context->assembly_operands.count - assembly->first_operand) {
        status = CTOOL_ERR_UNSUPPORTED;
    }
    for (index = 0u; status == CTOOL_OK && index < 5u; index++) {
        status = cfront_vector_get(&context->assembly_operands, assembly->first_operand + index,
                                   &operand);
        if (status == CTOOL_OK &&
            (cfront_string_literal(operand.constraint, index == 0u ? "=m" : "m") == CTOOL_FALSE ||
             cfront_x87_double_memory_operand_is_valid(
                 context, &operand, index == 0u ? CTOOL_TRUE : CTOOL_FALSE) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK) {
        return CTOOL_OK;
    }
    if (ctool_job_diagnostic_count(context->job) == 0u && status != CTOOL_ERR_UNSUPPORTED) {
        return cfront_storage_failure(context, status);
    }
    return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                               keyword,
                               "GNU x87 pow assembly requires one volatile double =m output, "
                               "four double m inputs, a memory clobber, and no other clobbers");
}

static ctool_status_t cfront_validate_x87_powf_memory_assembly(cfront_context_t *context,
                                                               const ctool_c_pp_token_t *keyword,
                                                               const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t operand;
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;
    if (cfront_x87_powf_memory_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 4u ||
        assembly->first_operand > context->assembly_operands.count ||
        5u > context->assembly_operands.count - assembly->first_operand) {
        status = CTOOL_ERR_UNSUPPORTED;
    }
    for (index = 0u; status == CTOOL_OK && index < 5u; index++) {
        status = cfront_vector_get(&context->assembly_operands, assembly->first_operand + index,
                                   &operand);
        if (status == CTOOL_OK &&
            (cfront_string_literal(operand.constraint, index == 0u ? "=m" : "m") == CTOOL_FALSE ||
             (index <= 2u ? cfront_movss_memory_operand_is_float(
                                context, &operand, index == 0u ? CTOOL_TRUE : CTOOL_FALSE)
                          : cfront_x87_double_memory_operand_is_valid(
                                context, &operand, CTOOL_FALSE)) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK) {
        return CTOOL_OK;
    }
    if (ctool_job_diagnostic_count(context->job) == 0u && status != CTOOL_ERR_UNSUPPORTED) {
        return cfront_storage_failure(context, status);
    }
    return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                               keyword,
                               "GNU x87 powf assembly requires one volatile float =m output, "
                               "two float m inputs, two double m inputs, a memory clobber, and no "
                               "other clobbers");
}

static ctool_status_t cfront_validate_sqrtsd_register_assembly(cfront_context_t *context,
                                                               const ctool_c_pp_token_t *keyword,
                                                               const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t output;
    ctool_c_assembly_operand_t input;
    ctool_status_t status = CTOOL_OK;
    if (cfront_sqrtsd_register_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    if (assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE || assembly->output_count != 1u ||
        assembly->input_count != 1u || assembly->first_operand > context->assembly_operands.count ||
        2u > context->assembly_operands.count - assembly->first_operand) {
        status = CTOOL_ERR_UNSUPPORTED;
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_get(&context->assembly_operands, assembly->first_operand, &output);
        if (status == CTOOL_OK && (cfront_string_literal(output.constraint, "=x") == CTOOL_FALSE ||
                                   cfront_x87_double_memory_operand_is_valid(
                                       context, &output, CTOOL_TRUE) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK) {
        status =
            cfront_vector_get(&context->assembly_operands, assembly->first_operand + 1u, &input);
        if (status == CTOOL_OK && (cfront_string_literal(input.constraint, "x") == CTOOL_FALSE ||
                                   cfront_x87_double_memory_operand_is_valid(
                                       context, &input, CTOOL_FALSE) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK) {
        return CTOOL_OK;
    }
    if (ctool_job_diagnostic_count(context->job) == 0u && status != CTOOL_ERR_UNSUPPORTED) {
        return cfront_storage_failure(context, status);
    }
    return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                               keyword,
                               "GNU SQRTSD assembly requires one volatile double =x output, "
                               "one double x input, and no clobbers");
}

static ctool_status_t
cfront_validate_x87_atan2_memory_assembly(cfront_context_t *context,
                                          const ctool_c_pp_token_t *keyword,
                                          const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t operand;
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;
    if (cfront_x87_atan2_memory_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 2u ||
        assembly->first_operand > context->assembly_operands.count ||
        3u > context->assembly_operands.count - assembly->first_operand) {
        status = CTOOL_ERR_UNSUPPORTED;
    }
    for (index = 0u; status == CTOOL_OK && index < 3u; index++) {
        status = cfront_vector_get(&context->assembly_operands, assembly->first_operand + index,
                                   &operand);
        if (status == CTOOL_OK &&
            (cfront_string_literal(operand.constraint, index == 0u ? "=m" : "m") == CTOOL_FALSE ||
             cfront_x87_double_memory_operand_is_valid(
                 context, &operand, index == 0u ? CTOOL_TRUE : CTOOL_FALSE) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK) {
        return CTOOL_OK;
    }
    if (ctool_job_diagnostic_count(context->job) == 0u && status != CTOOL_ERR_UNSUPPORTED) {
        return cfront_storage_failure(context, status);
    }
    return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                               keyword,
                               "GNU x87 atan2 assembly requires one volatile double =m output, "
                               "two double m inputs, a memory clobber, and no other clobbers");
}

static ctool_status_t cfront_validate_x87_exp_memory_assembly(cfront_context_t *context,
                                                              const ctool_c_pp_token_t *keyword,
                                                              const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t operand;
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;
    if (cfront_x87_exp_memory_template(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) ||
        assembly->output_count != 1u || assembly->input_count != 2u ||
        assembly->first_operand > context->assembly_operands.count ||
        3u > context->assembly_operands.count - assembly->first_operand) {
        status = CTOOL_ERR_UNSUPPORTED;
    }
    for (index = 0u; status == CTOOL_OK && index < 3u; index++) {
        status = cfront_vector_get(&context->assembly_operands, assembly->first_operand + index,
                                   &operand);
        if (status == CTOOL_OK &&
            (cfront_string_literal(operand.constraint, index == 0u ? "=m" : "m") == CTOOL_FALSE ||
             cfront_x87_double_memory_operand_is_valid(
                 context, &operand, index == 0u ? CTOOL_TRUE : CTOOL_FALSE) == CTOOL_FALSE)) {
            status = CTOOL_ERR_UNSUPPORTED;
        }
    }
    if (status == CTOOL_OK) {
        return CTOOL_OK;
    }
    if (ctool_job_diagnostic_count(context->job) == 0u && status != CTOOL_ERR_UNSUPPORTED) {
        return cfront_storage_failure(context, status);
    }
    return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                               keyword,
                               "GNU x87 exp assembly requires one volatile double =m output, "
                               "two double m inputs, a memory clobber, and no other clobbers");
}

static ctool_status_t
cfront_validate_descriptor_table_assembly(cfront_context_t *context,
                                          const ctool_c_pp_token_t *keyword,
                                          const ctool_c_assembly_t *assembly) {
    cfront_descriptor_table_assembly_kind_t kind =
        cfront_descriptor_table_assembly_kind(assembly->template_text);
    ctool_c_assembly_operand_t operand;
    cfront_integer_type_t integer;
    ctool_c_type_layout_t layout;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_u32 expected_flags;
    ctool_u32 expected_inputs;
    ctool_status_t status;
    if (kind == CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_NONE) {
        return CTOOL_OK;
    }
    expected_flags = CTOOL_C_ASSEMBLY_VOLATILE;
    expected_inputs = 0u;
    if (kind == CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA ||
        kind == CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER | CTOOL_C_ASSEMBLY_AX_CLOBBER;
        expected_inputs = 1u;
    } else if (kind == CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_RELOAD_CODE) {
        expected_flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
    } else if (kind == CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS) {
        expected_inputs = 1u;
    }
    if (assembly->flags != expected_flags || assembly->output_count != 0u ||
        assembly->input_count != expected_inputs ||
        assembly->first_operand > context->assembly_operands.count ||
        expected_inputs > context->assembly_operands.count - assembly->first_operand) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword,
                                   "GNU descriptor-table assembly requires its exact operands and "
                                   "clobbers");
    }
    if (expected_inputs == 0u) {
        return CTOOL_OK;
    }
    status = cfront_vector_get(&context->assembly_operands, assembly->first_operand, &operand);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (kind == CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS) {
        status = cfront_integer_type(context, operand.type, &integer, &is_integer);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
        if (cfront_string_literal(operand.constraint, "r") == CTOOL_TRUE &&
            is_integer == CTOOL_TRUE && integer.width == 16u) {
            return CTOOL_OK;
        }
    } else if (cfront_string_literal(operand.constraint, "m") == CTOOL_TRUE) {
        status =
            cfront_layout_query_now(context, operand.type, (const cfront_vector_t *)0, keyword,
                                    CTOOL_C_PARSE_DIAG_STATEMENT,
                                    "GNU descriptor-table assembly requires a complete six-byte "
                                    "memory operand",
                                    &layout, (ctool_u32 *)0, (ctool_u32 *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        if (layout.is_object == CTOOL_TRUE && layout.is_complete_object == CTOOL_TRUE &&
            layout.size == 6u) {
            return CTOOL_OK;
        }
    }
    return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                               keyword,
                               "GNU descriptor-table assembly operand does not match the exact "
                               "template");
}

static ctool_status_t cfront_validate_call_next_assembly(cfront_context_t *context,
                                                         const ctool_c_pp_token_t *keyword,
                                                         const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t operand;
    cfront_integer_type_t integer;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_status_t status;
    if (cfront_assembly_template_starts_call(assembly->template_text) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    if (cfront_string_literal(assembly->template_text, "call 1f\n1: popl %0") == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword,
                                   "GNU inline assembly call template is outside this slice");
    }
    if (assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE || assembly->output_count != 1u ||
        assembly->input_count != 0u ||
        assembly->first_operand >= context->assembly_operands.count) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword,
                                   "GNU call-next assembly requires one volatile =r 32-bit integer "
                                   "output");
    }
    status = cfront_vector_get(&context->assembly_operands, assembly->first_operand, &operand);
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, operand.type, &integer, &is_integer);
    }
    if (status != CTOOL_OK) {
        return ctool_job_diagnostic_count(context->job) == 0u
                   ? cfront_storage_failure(context, status)
                   : status;
    }
    if (cfront_string_literal(operand.constraint, "=r") == CTOOL_FALSE ||
        is_integer == CTOOL_FALSE || integer.width != 32u) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword,
                                   "GNU call-next assembly requires one volatile =r 32-bit integer "
                                   "output");
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_validate_flags_restore_assembly(cfront_context_t *context,
                                                             const ctool_c_pp_token_t *keyword,
                                                             const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t operand;
    ctool_c_type_node_t input_node;
    cfront_integer_type_t integer;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_bool exact_template = cfront_flags_restore_assembly_template(assembly->template_text);
    ctool_u32 input_base = CTOOL_C_TYPE_NONE;
    ctool_u32 input_qualifiers = 0u;
    ctool_status_t status;
    if (exact_template == CTOOL_FALSE) {
        return (assembly->flags & CTOOL_C_ASSEMBLY_CC_CLOBBER) == 0u
                   ? CTOOL_OK
                   : cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                         CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                                         "GNU inline assembly clobber is outside this slice");
    }
    if (assembly->flags != (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_CC_CLOBBER) ||
        assembly->output_count != 0u || assembly->input_count != 1u ||
        assembly->first_operand >= context->assembly_operands.count) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword,
                                   "GNU flags-restore assembly requires one volatile non-atomic "
                                   "32-bit r input and one cc clobber");
    }
    status = cfront_vector_get(&context->assembly_operands, assembly->first_operand, &operand);
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, operand.type, &integer, &is_integer);
    }
    if (status == CTOOL_OK) {
        status = cfront_underlying_type(context, operand.type, &input_base, &input_qualifiers,
                                        &input_node);
    }
    if (status != CTOOL_OK) {
        return ctool_job_diagnostic_count(context->job) == 0u
                   ? cfront_storage_failure(context, status)
                   : status;
    }
    (void)input_base;
    if (cfront_string_literal(operand.constraint, "r") == CTOOL_FALSE ||
        operand.matching_output != CTOOL_C_AST_NONE || is_integer == CTOOL_FALSE ||
        integer.width != 32u ||
        ((input_qualifiers | input_node.qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword,
                                   "GNU flags-restore assembly requires one volatile non-atomic "
                                   "32-bit r input and one cc clobber");
    }
    return CTOOL_OK;
}

static ctool_u32 cfront_state_memory_assembly_width(ctool_string_t template_text) {
    if (cfront_string_literal(template_text, "fnstsw %0") == CTOOL_TRUE ||
        cfront_string_literal(template_text, "fnstcw %0") == CTOOL_TRUE) {
        return 16u;
    }
    return cfront_string_literal(template_text, "stmxcsr %0") == CTOOL_TRUE ? 32u : 0u;
}

static ctool_status_t cfront_validate_state_memory_assembly(cfront_context_t *context,
                                                            const ctool_c_pp_token_t *keyword,
                                                            const ctool_c_assembly_t *assembly) {
    ctool_c_assembly_operand_t operand;
    cfront_integer_type_t integer;
    ctool_bool is_integer = CTOOL_FALSE;
    ctool_u32 expected_width = cfront_state_memory_assembly_width(assembly->template_text);
    ctool_u32 index;
    ctool_status_t status;
    if (cfront_movss_memory_template_kind(assembly->template_text) != CFRONT_MOVSS_MEMORY_NONE ||
        cfront_x87_memory_template(assembly->template_text) == CTOOL_TRUE) {
        return CTOOL_OK;
    }
    if (expected_width == 0u) {
        for (index = 0u; index < assembly->output_count; index++) {
            status = cfront_vector_get(&context->assembly_operands, assembly->first_operand + index,
                                       &operand);
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            if (cfront_string_literal(operand.constraint, "=m") == CTOOL_TRUE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                    "GNU inline assembly =m output template is outside this slice");
            }
        }
        return CTOOL_OK;
    }
    if ((assembly->flags & CTOOL_C_ASSEMBLY_VOLATILE) == 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword, "GNU state-memory assembly requires volatile assembly");
    }
    if (assembly->flags != CTOOL_C_ASSEMBLY_VOLATILE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword, "GNU state-memory assembly does not accept clobbers");
    }
    if (assembly->output_count != 1u || assembly->input_count != 0u) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
            "GNU state-memory assembly requires one =m output and no inputs");
    }
    status = cfront_vector_get(&context->assembly_operands, assembly->first_operand, &operand);
    if (status == CTOOL_OK) {
        status = cfront_integer_type(context, operand.type, &integer, &is_integer);
    }
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    if (cfront_string_literal(operand.constraint, "=m") == CTOOL_FALSE ||
        is_integer == CTOOL_FALSE || integer.width != expected_width) {
        return cfront_emit_failure(
            context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
            "GNU state-memory assembly operand does not match the instruction");
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_validate_empty_assembly_barrier(cfront_context_t *context,
                                                             const ctool_c_pp_token_t *keyword,
                                                             const ctool_c_assembly_t *assembly) {
    if (assembly->template_text.size != 0u) {
        return CTOOL_OK;
    }
    if (assembly->flags == (CTOOL_C_ASSEMBLY_VOLATILE | CTOOL_C_ASSEMBLY_MEMORY_CLOBBER) &&
        assembly->output_count == 0u && assembly->input_count == 0u) {
        return CTOOL_OK;
    }
    return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                               keyword,
                               "GNU empty assembly barrier requires one memory clobber and no "
                               "operands");
}

ctool_status_t cfront_parse_gnu_assembly_statement(cfront_context_t *context,
                                                          ctool_u32 *statement_out) {
    const ctool_c_pp_token_t *keyword = cfront_advance(context);
    ctool_c_assembly_t assembly;
    ctool_c_statement_t statement;
    cfront_vector_t assembly_operand_names;
    ctool_u32 fixed_registers = 0u;
    ctool_u32 matched_outputs = 0u;
    ctool_u32 assembly_index = CTOOL_C_AST_NONE;
    ctool_u32 template_index;
    ctool_bool basic_assembly = CTOOL_FALSE;
    ctool_bool template_has_instruction = CTOOL_FALSE;
    ctool_status_t status = CTOOL_OK;
    cfront_zero(&assembly, (ctool_u32)sizeof(assembly));
    cfront_zero(&assembly_operand_names, (ctool_u32)sizeof(assembly_operand_names));
    assembly.first_operand = context->assembly_operands.count;
    assembly.location = keyword->location;
    assembly.physical_location = keyword->physical_location;
    if (context->request->gnu_extensions == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword, "GNU inline assembly requires GNU extensions");
    }
    if (cfront_body_assembly_volatile(context) == CTOOL_TRUE) {
        assembly.flags |= CTOOL_C_ASSEMBLY_VOLATILE;
        (void)cfront_advance(context);
    }
    if (cfront_peek_is(context, "goto") == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   cfront_peek(context), "GNU asm goto is outside this slice");
    }
    if (cfront_peek_is(context, "inline") == CTOOL_TRUE ||
        cfront_body_assembly_volatile(context) == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   cfront_peek(context),
                                   "GNU inline assembly modifier is outside this slice");
    }
    status = cfront_expected(context, "(");
    if (status == CTOOL_OK) {
        status = cfront_decode_assembly_string(
            context, keyword, "GNU inline assembly requires a narrow string template",
            &assembly.template_text);
    }
    if (status == CTOOL_OK) {
        for (template_index = 0u; template_index < assembly.template_text.size; template_index++) {
            char character = assembly.template_text.data[template_index];
            if (character != ' ' && character != '\t' && character != '\r' && character != '\n') {
                template_has_instruction = CTOOL_TRUE;
                break;
            }
        }
        if (template_has_instruction == CTOOL_FALSE && assembly.template_text.size != 0u) {
            status = cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                         CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                                         "GNU inline assembly template requires an instruction");
        }
    }
    if (status == CTOOL_OK && cfront_peek_is(context, ")") == CTOOL_TRUE) {
        basic_assembly = CTOOL_TRUE;
        assembly.flags |= CTOOL_C_ASSEMBLY_BASIC | CTOOL_C_ASSEMBLY_VOLATILE;
    }
    if (status == CTOOL_OK && basic_assembly == CTOOL_FALSE) {
        status = cfront_expected(context, ":");
    }
    if (status == CTOOL_OK && basic_assembly == CTOOL_FALSE) {
        status =
            cfront_vector_open(context, &assembly_operand_names, (ctool_u32)sizeof(ctool_string_t));
    }
    if (status == CTOOL_OK && basic_assembly == CTOOL_FALSE) {
        status = cfront_collect_assembly_operand_names(context, context->position,
                                                       &assembly_operand_names);
    }
    if (status == CTOOL_OK && basic_assembly == CTOOL_FALSE) {
        status = cfront_normalize_assembly_operand_names(context, keyword, &assembly_operand_names,
                                                         &assembly.template_text);
    }
    while (status == CTOOL_OK && basic_assembly == CTOOL_FALSE &&
           cfront_peek_is(context, ":") == CTOOL_FALSE &&
           cfront_peek_is(context, ")") == CTOOL_FALSE) {
        status = cfront_parse_assembly_output(context, assembly.template_text, &fixed_registers);
        if (status == CTOOL_OK) {
            if (assembly.output_count == 4u) {
                status = cfront_emit_failure(
                    context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                    cfront_peek(context),
                    "GNU inline assembly supports at most four output registers");
            } else {
                assembly.output_count++;
            }
        }
        if (status == CTOOL_OK && cfront_peek_is(context, ",") == CTOOL_TRUE) {
            (void)cfront_advance(context);
        } else {
            break;
        }
    }
    if (status == CTOOL_OK && basic_assembly == CTOOL_FALSE &&
        cfront_peek_is(context, ":") == CTOOL_TRUE) {
        (void)cfront_advance(context);
        while (status == CTOOL_OK && cfront_peek_is(context, ":") == CTOOL_FALSE &&
               cfront_peek_is(context, ")") == CTOOL_FALSE) {
            status = cfront_parse_assembly_input(context, assembly.template_text,
                                                 assembly.first_operand, assembly.output_count,
                                                 &matched_outputs, &fixed_registers);
            if (status == CTOOL_OK) {
                assembly.input_count++;
            }
            if (status == CTOOL_OK && cfront_peek_is(context, ",") == CTOOL_TRUE) {
                (void)cfront_advance(context);
            } else {
                break;
            }
        }
    }
    if (status == CTOOL_OK && basic_assembly == CTOOL_FALSE && assembly.output_count == 0u) {
        assembly.flags |= CTOOL_C_ASSEMBLY_VOLATILE;
    }
    if (status == CTOOL_OK && basic_assembly == CTOOL_FALSE &&
        cfront_peek_is(context, ":") == CTOOL_TRUE) {
        ctool_bool saw_memory = CTOOL_FALSE;
        ctool_u32 saw_xmm = 0u;
        ctool_bool saw_ax = CTOOL_FALSE;
        ctool_bool saw_cc = CTOOL_FALSE;
        ctool_bool saw_eax = CTOOL_FALSE;
        ctool_bool saw_ecx = CTOOL_FALSE;
        ctool_bool saw_edi = CTOOL_FALSE;
        (void)cfront_advance(context);
        while (status == CTOOL_OK && cfront_peek_is(context, ")") == CTOOL_FALSE) {
            const ctool_c_pp_token_t *clobber_token = cfront_peek(context);
            ctool_string_t clobber = {0};
            ctool_u32 xmm_flag = 0u;
            status = cfront_decode_assembly_string(
                context, clobber_token, "GNU inline assembly clobber requires a string name",
                &clobber);
            if (status == CTOOL_OK) {
                xmm_flag = cfront_xmm_clobber_flag(clobber);
            }
            if (status == CTOOL_OK && cfront_string_literal(clobber, "memory") == CTOOL_FALSE &&
                xmm_flag == 0u && cfront_string_literal(clobber, "ax") == CTOOL_FALSE &&
                cfront_string_literal(clobber, "cc") == CTOOL_FALSE &&
                cfront_string_literal(clobber, "eax") == CTOOL_FALSE &&
                cfront_string_literal(clobber, "ecx") == CTOOL_FALSE &&
                cfront_string_literal(clobber, "edi") == CTOOL_FALSE) {
                status = cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                             CTOOL_C_PARSE_DIAG_STATEMENT, clobber_token,
                                             "GNU inline assembly clobber is outside this slice");
            }
            if (status == CTOOL_OK && cfront_string_literal(clobber, "memory") == CTOOL_TRUE &&
                saw_memory == CTOOL_TRUE) {
                status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                             clobber_token,
                                             "GNU inline assembly memory clobber is listed twice");
            }
            if (status == CTOOL_OK && xmm_flag != 0u && (saw_xmm & xmm_flag) != 0u) {
                status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                             clobber_token, cfront_xmm_duplicate_message(xmm_flag));
            }
            if (status == CTOOL_OK && cfront_string_literal(clobber, "ax") == CTOOL_TRUE &&
                saw_ax == CTOOL_TRUE) {
                status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                             clobber_token,
                                             "GNU inline assembly ax clobber is listed twice");
            }
            if (status == CTOOL_OK && cfront_string_literal(clobber, "cc") == CTOOL_TRUE &&
                saw_cc == CTOOL_TRUE) {
                status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                             clobber_token,
                                             "GNU inline assembly cc clobber is listed twice");
            }
            if (status == CTOOL_OK && cfront_string_literal(clobber, "eax") == CTOOL_TRUE &&
                saw_eax == CTOOL_TRUE) {
                status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                             clobber_token,
                                             "GNU inline assembly eax clobber is listed twice");
            }
            if (status == CTOOL_OK && cfront_string_literal(clobber, "ecx") == CTOOL_TRUE &&
                saw_ecx == CTOOL_TRUE) {
                status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                             clobber_token,
                                             "GNU inline assembly ecx clobber is listed twice");
            }
            if (status == CTOOL_OK && cfront_string_literal(clobber, "edi") == CTOOL_TRUE &&
                saw_edi == CTOOL_TRUE) {
                status = cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATEMENT,
                                             clobber_token,
                                             "GNU inline assembly edi clobber is listed twice");
            }
            if (status == CTOOL_OK && cfront_string_literal(clobber, "memory") == CTOOL_TRUE) {
                saw_memory = CTOOL_TRUE;
                assembly.flags |= CTOOL_C_ASSEMBLY_MEMORY_CLOBBER;
            } else if (status == CTOOL_OK && xmm_flag != 0u) {
                saw_xmm |= xmm_flag;
                assembly.flags |= xmm_flag;
            } else if (status == CTOOL_OK && cfront_string_literal(clobber, "ax") == CTOOL_TRUE) {
                saw_ax = CTOOL_TRUE;
                assembly.flags |= CTOOL_C_ASSEMBLY_AX_CLOBBER;
            } else if (status == CTOOL_OK && cfront_string_literal(clobber, "cc") == CTOOL_TRUE) {
                saw_cc = CTOOL_TRUE;
                assembly.flags |= CTOOL_C_ASSEMBLY_CC_CLOBBER;
            } else if (status == CTOOL_OK && cfront_string_literal(clobber, "eax") == CTOOL_TRUE) {
                saw_eax = CTOOL_TRUE;
                assembly.flags |= CTOOL_C_ASSEMBLY_EAX_CLOBBER;
            } else if (status == CTOOL_OK && cfront_string_literal(clobber, "ecx") == CTOOL_TRUE) {
                saw_ecx = CTOOL_TRUE;
                assembly.flags |= CTOOL_C_ASSEMBLY_ECX_CLOBBER;
            } else if (status == CTOOL_OK) {
                saw_edi = CTOOL_TRUE;
                assembly.flags |= CTOOL_C_ASSEMBLY_EDI_CLOBBER;
            }
            if (status == CTOOL_OK && cfront_peek_is(context, ",") == CTOOL_TRUE) {
                (void)cfront_advance(context);
            } else {
                break;
            }
        }
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ")");
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ";");
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_flags_restore_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_empty_assembly_barrier(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_kernel_bss_clear_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_x87_sine_memory_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_x87_round_down_memory_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_x87_pow_memory_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_x87_powf_memory_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_sqrtsd_register_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_x87_atan2_memory_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_x87_exp_memory_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_descriptor_table_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_fxsave_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_state_memory_input_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_kernel_simd_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_movss_memory_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_call_next_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_state_memory_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_validate_naked_control_assembly(context, keyword, &assembly);
    }
    if (status == CTOOL_OK) {
        status = cfront_vector_append(&context->assemblies, &assembly, &assembly_index);
    }
    if (status == CTOOL_OK) {
        cfront_statement_init(&statement, CTOOL_C_STATEMENT_ASSEMBLY, keyword);
        statement.assembly = assembly_index;
        status = cfront_append_statement(context, &statement, statement_out);
    }
    cfront_vector_close(&assembly_operand_names);
    return status == CTOOL_OK ? CTOOL_OK
           : ctool_job_diagnostic_count(context->job) == 0u
               ? cfront_storage_failure(context, status)
               : status;
}

ctool_status_t cfront_parse_gnu_file_assembly(cfront_context_t *context) {
    const ctool_c_pp_token_t *keyword = cfront_advance(context);
    ctool_c_assembly_t assembly;
    ctool_bool has_instruction = CTOOL_FALSE;
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;

    cfront_zero(&assembly, (ctool_u32)sizeof(assembly));
    assembly.location = keyword->location;
    assembly.physical_location = keyword->physical_location;
    if (context->request->gnu_extensions == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   keyword, "GNU file-scope assembly requires GNU extensions");
    }
    if (cfront_peek_is(context, "goto") == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   cfront_peek(context),
                                   "GNU asm goto is outside file-scope assembly");
    }
    if (cfront_peek_is(context, "inline") == CTOOL_TRUE ||
        cfront_body_assembly_volatile(context) == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                   cfront_peek(context),
                                   "GNU file-scope assembly modifier is outside this slice");
    }
    status = cfront_expected(context, "(");
    if (status == CTOOL_OK) {
        status = cfront_decode_assembly_string(
            context, keyword, "GNU file-scope assembly requires a narrow string template",
            &assembly.template_text);
    }
    if (status == CTOOL_OK) {
        for (index = 0u; index < assembly.template_text.size; index++) {
            char character = assembly.template_text.data[index];
            if (character != ' ' && character != '\t' && character != '\r' && character != '\n') {
                has_instruction = CTOOL_TRUE;
                break;
            }
        }
        if (has_instruction == CTOOL_FALSE) {
            status = cfront_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT, keyword,
                "GNU file-scope assembly template requires an instruction");
        }
    }
    if (status == CTOOL_OK && cfront_peek_is(context, ":") == CTOOL_TRUE) {
        status = cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_STATEMENT,
                                     cfront_peek(context),
                                     "GNU file-scope assembly supports only the basic string form");
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ")");
    }
    if (status == CTOOL_OK) {
        status = cfront_expected(context, ";");
    }
    if (status == CTOOL_OK) {
        assembly.flags = CTOOL_C_ASSEMBLY_BASIC | CTOOL_C_ASSEMBLY_VOLATILE;
        status = cfront_vector_append(&context->file_assemblies, &assembly, (ctool_u32 *)0);
    }
    return status == CTOOL_OK ? CTOOL_OK
           : ctool_job_diagnostic_count(context->job) == 0u
               ? cfront_storage_failure(context, status)
               : status;
}
