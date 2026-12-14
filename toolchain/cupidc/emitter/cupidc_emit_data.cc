/**
 * @file cupidc_emit_data.cc
 * @brief Lay out CupidC static data and symbols.
 *
 * Assigns sections and symbols to definitions and writes integer, floating,
 * aggregate, and string initializers with their relocations.
 */

#define CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL
#include "cupidc_emit_internal.h"
#undef CUPID_TOOLCHAIN_CUPIDC_STATIC_LONG_DOUBLE_INTERNAL

static ctool_bool cemit_bytes_are_zero(ctool_bytes_t bytes) {
    ctool_u32 index;
    if (bytes.data == (const ctool_u8 *)0 && bytes.size != 0u) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < bytes.size; index++) {
        if (bytes.data[index] != 0u) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

ctool_status_t cemit_index_initializers(cemit_context_t *context) {
    ctool_u32 element_cursor = 0u;
    ctool_u32 index;
    for (index = 0u; index < context->unit->initializer_count; index++) {
        const ctool_c_initializer_t *initializer = &context->unit->initializers[index];
        ctool_bool is_zero = CTOOL_FALSE;
        ctool_u32 edge_index;
        if (initializer->type >= context->unit->graph.type_count) {
            return cemit_invalid_unit(context, &initializer->location);
        }
        if (initializer->kind != CTOOL_C_INITIALIZER_FLOATING &&
            initializer->floating_high_bits != 0u) {
            return cemit_invalid_unit(context, &initializer->location);
        }
        if (initializer->kind == CTOOL_C_INITIALIZER_EXPRESSION) {
            if (initializer->expression >= context->unit->expression_count ||
                context->unit->expressions[initializer->expression].type >=
                    context->unit->graph.type_count ||
                initializer->integer_bits != 0u ||
                initializer->string_bytes.data != (const ctool_u8 *)0 ||
                initializer->string_bytes.size != 0u ||
                initializer->address_kind != CTOOL_C_INITIALIZER_ADDRESS_NONE ||
                initializer->address_reference != CTOOL_C_AST_NONE ||
                initializer->address_addend != 0 ||
                initializer->first_element != CTOOL_C_AST_NONE ||
                initializer->element_count != 0u) {
                return cemit_invalid_unit(context, &initializer->location);
            }
        } else if (initializer->kind == CTOOL_C_INITIALIZER_ZERO) {
            is_zero = CTOOL_TRUE;
        } else if (initializer->kind == CTOOL_C_INITIALIZER_INTEGER) {
            is_zero = initializer->integer_bits == 0u ? CTOOL_TRUE : CTOOL_FALSE;
        } else if (initializer->kind == CTOOL_C_INITIALIZER_FLOATING) {
            const ctool_c_type_node_t *floating;
            const ctool_c_type_layout_t *layout;
            ctool_u32 qualifiers;
            if (initializer->type >= context->unit->layout.type_count ||
                cemit_underlying_type(context, initializer->type, &qualifiers, &floating) ==
                    CTOOL_FALSE) {
                return cemit_invalid_unit(context, &initializer->location);
            }
            layout = &context->unit->layout.types[initializer->type];
            if (((qualifiers | floating->qualifiers) & CTOOL_C_QUAL_ATOMIC) != 0u ||
                !((floating->kind == CTOOL_C_TYPE_FLOAT && layout->size == 4u &&
                   (initializer->integer_bits & 0xffffffff00000000ull) == 0ull &&
                   initializer->floating_high_bits == 0u) ||
                  (floating->kind == CTOOL_C_TYPE_DOUBLE && layout->size == 8u &&
                   initializer->floating_high_bits == 0u) ||
                  (floating->kind == CTOOL_C_TYPE_LONG_DOUBLE && layout->size == 12u &&
                   cfront_decode_static_long_double_payload(
                       initializer->integer_bits, initializer->floating_high_bits,
                       (cfront_static_long_double_decoded_t *)0) == CTOOL_TRUE)) ||
                initializer->expression != CTOOL_C_AST_NONE ||
                initializer->string_bytes.data != (const ctool_u8 *)0 ||
                initializer->string_bytes.size != 0u ||
                initializer->address_kind != CTOOL_C_INITIALIZER_ADDRESS_NONE ||
                initializer->address_reference != CTOOL_C_AST_NONE ||
                initializer->address_addend != 0 ||
                initializer->first_element != CTOOL_C_AST_NONE ||
                initializer->element_count != 0u) {
                return cemit_invalid_unit(context, &initializer->location);
            }
            is_zero = initializer->integer_bits == 0u && initializer->floating_high_bits == 0u
                          ? CTOOL_TRUE
                          : CTOOL_FALSE;
        } else if (initializer->kind == CTOOL_C_INITIALIZER_STRING) {
            if (initializer->string_bytes.data == (const ctool_u8 *)0 &&
                initializer->string_bytes.size != 0u) {
                return cemit_invalid_unit(context, &initializer->location);
            }
            is_zero = cemit_bytes_are_zero(initializer->string_bytes);
        } else if (initializer->kind == CTOOL_C_INITIALIZER_ADDRESS) {
            if ((initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_STRING &&
                 (initializer->address_reference != CTOOL_C_AST_NONE ||
                  initializer->string_bytes.data == (const ctool_u8 *)0 ||
                  initializer->string_bytes.size == 0u)) ||
                (initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_BINDING &&
                 initializer->address_reference >= context->unit->binding_count) ||
                (initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_BLOCK_BINDING &&
                 (initializer->address_reference >= context->unit->block_binding_count ||
                  context->unit->block_bindings[initializer->address_reference].kind !=
                      CTOOL_C_BINDING_OBJECT ||
                  context->unit->block_bindings[initializer->address_reference].storage !=
                      CTOOL_C_STORAGE_STATIC)) ||
                (initializer->address_kind != CTOOL_C_INITIALIZER_ADDRESS_STRING &&
                 initializer->address_kind != CTOOL_C_INITIALIZER_ADDRESS_BINDING &&
                 initializer->address_kind != CTOOL_C_INITIALIZER_ADDRESS_BLOCK_BINDING)) {
                return cemit_invalid_unit(context, &initializer->location);
            }
            if (initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_BINDING) {
                const ctool_c_binding_t *addressed =
                    &context->unit->bindings[initializer->address_reference];
                if (addressed->kind == CTOOL_C_BINDING_FUNCTION &&
                    (addressed->attributes & CTOOL_C_DECL_ATTR_RETURNS_TWICE) != 0u) {
                    return cemit_emit_failure(
                        context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_INITIALIZER,
                        &initializer->location,
                        "CupidC requires returns_twice functions to be called "
                        "directly instead of stored in a function pointer");
                }
                context->binding_needed[initializer->address_reference] = CTOOL_TRUE;
            }
        } else if (initializer->kind == CTOOL_C_INITIALIZER_LIST) {
            const ctool_c_type_node_t *parent_type =
                cemit_unwrapped_type(context, initializer->type);
            ctool_u32 highest_subobject = 0u;
            if (parent_type == (const ctool_c_type_node_t *)0 || initializer->element_count == 0u ||
                initializer->first_element != element_cursor ||
                initializer->first_element > context->unit->initializer_element_count ||
                initializer->element_count >
                    context->unit->initializer_element_count - initializer->first_element) {
                return cemit_invalid_unit(context, &initializer->location);
            }
            if (parent_type->kind == CTOOL_C_TYPE_ARRAY) {
                if (parent_type->array_bound_kind != CTOOL_C_ARRAY_FIXED ||
                    parent_type->referenced_type >= context->unit->graph.type_count) {
                    return cemit_invalid_unit(context, &initializer->location);
                }
            } else if (parent_type->kind == CTOOL_C_TYPE_RECORD) {
                if (parent_type->record_kind != CTOOL_C_RECORD_STRUCT &&
                    parent_type->record_kind != CTOOL_C_RECORD_UNION) {
                    return cemit_emit_failure(
                        context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_INITIALIZER,
                        &initializer->location,
                        "CupidC object emission does not yet support this aggregate initializer");
                }
                if (parent_type->record_complete == CTOOL_FALSE ||
                    parent_type->first_member > context->unit->graph.member_count ||
                    parent_type->member_count >
                        context->unit->graph.member_count - parent_type->first_member) {
                    return cemit_invalid_unit(context, &initializer->location);
                }
                if (parent_type->record_kind == CTOOL_C_RECORD_UNION &&
                    initializer->element_count != 1u) {
                    return cemit_invalid_unit(context, &initializer->location);
                }
            } else {
                return cemit_invalid_unit(context, &initializer->location);
            }
            is_zero = CTOOL_TRUE;
            for (edge_index = 0u; edge_index < initializer->element_count; edge_index++) {
                const ctool_c_initializer_element_t *edge =
                    &context->unit->initializer_elements[initializer->first_element + edge_index];
                const ctool_c_initializer_t *child;
                ctool_u32 child_type = CTOOL_C_TYPE_NONE;
                if (edge->initializer >= index) {
                    return cemit_invalid_unit(context, &initializer->location);
                }
                child = &context->unit->initializers[edge->initializer];
                if (edge->subobject > highest_subobject) {
                    highest_subobject = edge->subobject;
                } else {
                    for (ctool_u32 previous = 0u; previous < edge_index; previous++) {
                        const ctool_c_initializer_element_t *previous_edge =
                            &context->unit->initializer_elements[initializer->first_element + previous];
                        if (previous_edge->subobject == edge->subobject) {
                            return cemit_invalid_unit(context, &initializer->location);
                        }
                    }
                }
                if (parent_type->kind == CTOOL_C_TYPE_ARRAY) {
                    if (edge->subobject >= parent_type->element_count) {
                        return cemit_invalid_unit(context, &initializer->location);
                    }
                    child_type = parent_type->referenced_type;
                } else {
                    const ctool_c_record_member_t *member;
                    const ctool_c_type_node_t *member_type;
                    if (edge->subobject < parent_type->first_member ||
                        edge->subobject - parent_type->first_member >= parent_type->member_count ||
                        edge->subobject >= context->unit->layout.member_count) {
                        return cemit_invalid_unit(context, &initializer->location);
                    }
                    member = &context->unit->graph.members[edge->subobject];
                    if (member->type >= context->unit->graph.type_count ||
                        (member->is_bit_field == CTOOL_TRUE && member->name.size == 0u)) {
                        return cemit_invalid_unit(context, &initializer->location);
                    }
                    member_type = cemit_unwrapped_type(context, member->type);
                    if (member_type == (const ctool_c_type_node_t *)0 ||
                        (edge->subobject + 1u ==
                             parent_type->first_member + parent_type->member_count &&
                         member_type->kind == CTOOL_C_TYPE_ARRAY &&
                         member_type->array_bound_kind == CTOOL_C_ARRAY_UNSPECIFIED)) {
                        return cemit_invalid_unit(context, &initializer->location);
                    }
                    child_type = member->type;
                }
                if (child->type != child_type) {
                    return cemit_invalid_unit(context, &initializer->location);
                }
                ctool_bool child_is_zero = context->initializer_is_zero[edge->initializer];
                if (parent_type->kind == CTOOL_C_TYPE_RECORD &&
                    context->unit->graph.members[edge->subobject].is_bit_field == CTOOL_TRUE) {
                    ctool_u32 width = context->unit->layout.members[edge->subobject].bit_width;
                    if (width == 0u || width > 64u ||
                        (child->kind != CTOOL_C_INITIALIZER_ZERO &&
                         child->kind != CTOOL_C_INITIALIZER_INTEGER &&
                         child->kind != CTOOL_C_INITIALIZER_EXPRESSION)) {
                        return cemit_invalid_unit(context, &initializer->location);
                    }
                    if (child->kind == CTOOL_C_INITIALIZER_INTEGER) {
                        ctool_u64 mask =
                            width == 64u ? ~(ctool_u64)0u : (((ctool_u64)1u << width) - 1u);
                        child_is_zero =
                            (child->integer_bits & mask) == 0u ? CTOOL_TRUE : CTOOL_FALSE;
                    }
                }
                if (child_is_zero == CTOOL_FALSE) {
                    is_zero = CTOOL_FALSE;
                }
            }
            element_cursor += initializer->element_count;
        } else {
            return cemit_invalid_unit(context, &initializer->location);
        }
        context->initializer_is_zero[index] = is_zero;
    }
    if (element_cursor != context->unit->initializer_element_count) {
        return cemit_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    return CTOOL_OK;
}

static ctool_status_t cemit_make_literal_name(cemit_context_t *context, ctool_string_t *name_out) {
    char reversed[10];
    char *name;
    ctool_u32 value = context->literal_count;
    ctool_u32 digits = 0u;
    ctool_u32 index;
    ctool_status_t status;
    do {
        reversed[digits++] = (char)('0' + (char)(value % 10u));
        value /= 10u;
    } while (value != 0u);
    status = ctool_arena_alloc(context->arena, 3u + digits + 1u, 1u, (void **)&name);
    if (status != CTOOL_OK) {
        return status;
    }
    name[0] = '.';
    name[1] = 'L';
    name[2] = 'C';
    for (index = 0u; index < digits; index++) {
        name[3u + index] = reversed[digits - 1u - index];
    }
    name[3u + digits] = '\0';
    name_out->data = name;
    name_out->size = 3u + digits;
    context->literal_count++;
    return CTOOL_OK;
}

static ctool_status_t cemit_make_block_static_name(cemit_context_t *context,
                                                   ctool_u32 block_binding_index,
                                                   ctool_string_t *name_out) {
    const ctool_c_block_binding_t *binding;
    char reversed[10];
    char *name;
    ctool_u32 value = block_binding_index;
    ctool_u32 digits = 0u;
    ctool_u32 prefix_size;
    ctool_u32 name_size;
    ctool_u32 index;
    ctool_status_t status;
    if (block_binding_index >= context->unit->block_binding_count ||
        name_out == (ctool_string_t *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    binding = &context->unit->block_bindings[block_binding_index];
    if (binding->name.data == (const char *)0 || binding->name.size == 0u) {
        return cemit_invalid_unit(context, &binding->location);
    }
    do {
        reversed[digits++] = (char)('0' + (char)(value % 10u));
        value /= 10u;
    } while (value != 0u);
    prefix_size = 5u + digits;
    if (cemit_add_overflows(prefix_size, binding->name.size) == CTOOL_TRUE ||
        prefix_size + binding->name.size == 0xffffffffu) {
        return CTOOL_ERR_OVERFLOW;
    }
    name_size = prefix_size + binding->name.size;
    status = ctool_arena_alloc(context->arena, name_size + 1u, 1u, (void **)&name);
    if (status != CTOOL_OK) {
        return status;
    }
    name[0] = '.';
    name[1] = 'L';
    name[2] = 'B';
    name[3] = 'S';
    for (index = 0u; index < digits; index++) {
        name[4u + index] = reversed[digits - 1u - index];
    }
    name[4u + digits] = '.';
    for (index = 0u; index < binding->name.size; index++) {
        name[prefix_size + index] = binding->name.data[index];
    }
    name[name_size] = '\0';
    name_out->data = name;
    name_out->size = name_size;
    return CTOOL_OK;
}

ctool_status_t cemit_ensure_binding_symbol(cemit_context_t *context, ctool_u32 binding_index,
                                                  ctool_u32 *symbol_out) {
    const ctool_c_binding_t *binding;
    ctool_elf32_symbol_spec_t *symbol;
    ctool_u32 symbol_index;
    if (binding_index >= context->unit->binding_count) {
        return cemit_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    if (context->binding_symbols[binding_index] != CTOOL_C_AST_NONE) {
        *symbol_out = context->binding_symbols[binding_index];
        return CTOOL_OK;
    }
    binding = &context->unit->bindings[binding_index];
    if ((binding->kind != CTOOL_C_BINDING_OBJECT && binding->kind != CTOOL_C_BINDING_FUNCTION) ||
        (binding->linkage != CTOOL_C_LINKAGE_INTERNAL &&
         binding->linkage != CTOOL_C_LINKAGE_EXTERNAL) ||
        (binding->attributes & ~CTOOL_C_DECL_ATTR_ALL) != 0u ||
        ((binding->attributes & CTOOL_C_DECL_ATTR_NORETURN) != 0u &&
         binding->kind != CTOOL_C_BINDING_FUNCTION) ||
        ((binding->attributes & CTOOL_C_DECL_ATTR_RETURNS_TWICE) != 0u &&
         binding->kind != CTOOL_C_BINDING_FUNCTION) ||
        ((binding->attributes & CTOOL_C_DECL_ATTR_FUNCTION_CODEGEN) != 0u &&
         binding->kind != CTOOL_C_BINDING_FUNCTION) ||
        ((binding->attributes & CTOOL_C_DECL_ATTR_WEAK) != 0u &&
         binding->linkage != CTOOL_C_LINKAGE_EXTERNAL) ||
        binding->name.data == (const char *)0 || binding->name.size == 0u) {
        return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                  &binding->location,
                                  "CupidC cannot create an ELF symbol for this binding");
    }
    if (context->symbol_count >= context->symbol_capacity) {
        return CTOOL_ERR_INTERNAL;
    }
    symbol_index = context->symbol_count++;
    symbol = &context->symbols[symbol_index];
    symbol->name = binding->name;
    symbol->binding = binding->linkage == CTOOL_C_LINKAGE_INTERNAL ? CTOOL_ELF32_BIND_LOCAL
                      : (binding->attributes & CTOOL_C_DECL_ATTR_WEAK) != 0u
                          ? CTOOL_ELF32_BIND_WEAK
                          : CTOOL_ELF32_BIND_GLOBAL;
    symbol->type = binding->kind == CTOOL_C_BINDING_FUNCTION ? CTOOL_ELF32_SYMBOL_FUNCTION
                                                             : CTOOL_ELF32_SYMBOL_OBJECT;
    symbol->visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbol->placement = CTOOL_ELF32_SYMBOL_UNDEFINED;
    symbol->section = CTOOL_ELF32_NO_SECTION;
    context->binding_symbols[binding_index] = symbol_index;
    *symbol_out = symbol_index;
    return CTOOL_OK;
}

static ctool_status_t cemit_add_file_assembly_symbol(cemit_context_t *context, const char *name,
                                                     ctool_u32 *symbol_out) {
    ctool_elf32_symbol_spec_t *symbol;
    ctool_u32 symbol_index;
    if (name == (const char *)0 || name[0] == '\0' || symbol_out == (ctool_u32 *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if (context->symbol_count >= context->symbol_capacity) {
        return CTOOL_ERR_INTERNAL;
    }
    symbol_index = context->symbol_count++;
    symbol = &context->symbols[symbol_index];
    symbol->name = ctool_string(name);
    symbol->binding = CTOOL_ELF32_BIND_LOCAL;
    symbol->type = CTOOL_ELF32_SYMBOL_NOTYPE;
    symbol->visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbol->placement = CTOOL_ELF32_SYMBOL_UNDEFINED;
    symbol->section = CTOOL_ELF32_NO_SECTION;
    symbol->value = 0u;
    symbol->size = 0u;
    symbol->alignment = 0u;
    *symbol_out = symbol_index;
    return CTOOL_OK;
}

ctool_status_t cemit_index_file_assembly_symbols(cemit_context_t *context) {
    ctool_status_t status = CTOOL_OK;
    if (context->fabs_mask_assembly == CTOOL_C_AST_NONE) {
        if (context->fabs_mask_d_symbol != CTOOL_C_AST_NONE ||
            context->fabs_mask_s_symbol != CTOOL_C_AST_NONE) {
            return CTOOL_ERR_INTERNAL;
        }
    } else {
        if (context->fabs_mask_assembly >= context->ir.file_assembly_count ||
            context->fabs_mask_d_symbol != CTOOL_C_AST_NONE ||
            context->fabs_mask_s_symbol != CTOOL_C_AST_NONE) {
            return CTOOL_ERR_INTERNAL;
        }
        status =
            cemit_add_file_assembly_symbol(context, "fabs_mask_d", &context->fabs_mask_d_symbol);
        if (status == CTOOL_OK) {
            status = cemit_add_file_assembly_symbol(context, "fabs_mask_s",
                                                    &context->fabs_mask_s_symbol);
        }
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (context->exp_log_constant_assembly == CTOOL_C_AST_NONE) {
        return context->log2e_constant_symbol == CTOOL_C_AST_NONE &&
                       context->ln2_constant_symbol == CTOOL_C_AST_NONE
                   ? CTOOL_OK
                   : CTOOL_ERR_INTERNAL;
    }
    if (context->exp_log_constant_assembly >= context->ir.file_assembly_count ||
        context->log2e_constant_symbol != CTOOL_C_AST_NONE ||
        context->ln2_constant_symbol != CTOOL_C_AST_NONE) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_add_file_assembly_symbol(context, "libm_log2e_const",
                                            &context->log2e_constant_symbol);
    if (status == CTOOL_OK) {
        status = cemit_add_file_assembly_symbol(context, "libm_ln2_const",
                                                &context->ln2_constant_symbol);
    }
    return status;
}

static ctool_status_t cemit_ensure_block_binding_symbol(cemit_context_t *context,
                                                        ctool_u32 block_binding_index,
                                                        ctool_u32 *symbol_out) {
    const ctool_c_block_binding_t *binding;
    ctool_elf32_symbol_spec_t *symbol;
    ctool_u32 symbol_index;
    ctool_status_t status;
    if (block_binding_index >= context->unit->block_binding_count || symbol_out == (ctool_u32 *)0 ||
        context->block_binding_symbols == (ctool_u32 *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if (context->block_binding_symbols[block_binding_index] != CTOOL_C_AST_NONE) {
        *symbol_out = context->block_binding_symbols[block_binding_index];
        return CTOOL_OK;
    }
    binding = &context->unit->block_bindings[block_binding_index];
    if (binding->kind != CTOOL_C_BINDING_OBJECT || binding->storage != CTOOL_C_STORAGE_STATIC ||
        binding->initializer >= context->unit->initializer_count ||
        binding->type >= context->unit->layout.type_count) {
        return cemit_invalid_unit(context, &binding->location);
    }
    if (context->symbol_count >= context->symbol_capacity) {
        return CTOOL_ERR_INTERNAL;
    }
    symbol_index = context->symbol_count;
    symbol = &context->symbols[symbol_index];
    status = cemit_make_block_static_name(context, block_binding_index, &symbol->name);
    if (status != CTOOL_OK) {
        return status;
    }
    symbol->binding = CTOOL_ELF32_BIND_LOCAL;
    symbol->type = CTOOL_ELF32_SYMBOL_OBJECT;
    symbol->visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbol->placement = CTOOL_ELF32_SYMBOL_UNDEFINED;
    symbol->section = CTOOL_ELF32_NO_SECTION;
    context->block_binding_symbols[block_binding_index] = symbol_index;
    context->symbol_count++;
    *symbol_out = symbol_index;
    return CTOOL_OK;
}

ctool_status_t cemit_index_symbols(cemit_context_t *context) {
    ctool_u32 binding;
    for (binding = 0u; binding < context->unit->binding_count; binding++) {
        if (context->binding_needed[binding] == CTOOL_TRUE) {
            ctool_u32 symbol;
            ctool_status_t status = cemit_ensure_binding_symbol(context, binding, &symbol);
            if (status != CTOOL_OK) {
                return status;
            }
        }
    }
    return CTOOL_OK;
}

ctool_status_t cemit_index_block_static_symbols(cemit_context_t *context) {
    ctool_u32 index;
    if (context->unit->block_binding_count != 0u &&
        context->block_binding_symbols == (ctool_u32 *)0) {
        return CTOOL_ERR_INTERNAL;
    }
    for (index = 0u; index < context->unit->block_binding_count; index++) {
        context->block_binding_symbols[index] = CTOOL_C_AST_NONE;
    }
    for (index = 0u; index < context->unit->block_binding_count; index++) {
        if (context->unit->block_bindings[index].storage == CTOOL_C_STORAGE_STATIC) {
            ctool_u32 symbol;
            ctool_status_t status = cemit_ensure_block_binding_symbol(context, index, &symbol);
            if (status != CTOOL_OK) {
                return status;
            }
        }
    }
    return CTOOL_OK;
}

ctool_buffer_t *cemit_section_buffer(cemit_context_t *context, ctool_u32 section) {
    if (section == CEMIT_SECTION_TEXT) {
        return context->text;
    }
    if (section == CEMIT_SECTION_RODATA) {
        return context->rodata;
    }
    if (section == CEMIT_SECTION_DATA) {
        return context->data;
    }
    return section >= CEMIT_SECTION_COUNT &&
                   section - CEMIT_SECTION_COUNT < context->named_section_count
               ? context->named_sections[section - CEMIT_SECTION_COUNT].contents
               : (ctool_buffer_t *)0;
}

ctool_u32 cemit_section_flags(const cemit_context_t *context, ctool_u32 section) {
    if (section == CEMIT_SECTION_TEXT) {
        return CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR;
    }
    if (section == CEMIT_SECTION_RODATA) {
        return CTOOL_ELF32_SHF_ALLOC;
    }
    if (section == CEMIT_SECTION_DATA || section == CEMIT_SECTION_BSS) {
        return CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE;
    }
    return section >= CEMIT_SECTION_COUNT &&
                   section - CEMIT_SECTION_COUNT < context->named_section_count
               ? context->named_sections[section - CEMIT_SECTION_COUNT].flags
               : 0u;
}

ctool_string_t cemit_section_name(const cemit_context_t *context, ctool_u32 section) {
    if (section == CEMIT_SECTION_TEXT) {
        return ctool_string(".text");
    }
    if (section == CEMIT_SECTION_RODATA) {
        return ctool_string(".rodata");
    }
    if (section == CEMIT_SECTION_DATA) {
        return ctool_string(".data");
    }
    if (section == CEMIT_SECTION_BSS) {
        return ctool_string(".bss");
    }
    return section >= CEMIT_SECTION_COUNT &&
                   section - CEMIT_SECTION_COUNT < context->named_section_count
               ? context->named_sections[section - CEMIT_SECTION_COUNT].name
               : ctool_string("");
}

ctool_u32 cemit_section_alignment(const cemit_context_t *context, ctool_u32 section) {
    if (section < CEMIT_SECTION_COUNT) {
        return context->section_alignment[section];
    }
    return section - CEMIT_SECTION_COUNT < context->named_section_count
               ? context->named_sections[section - CEMIT_SECTION_COUNT].alignment
               : 0u;
}

ctool_status_t cemit_raise_section_alignment(cemit_context_t *context, ctool_u32 section,
                                                    ctool_u32 alignment) {
    if (section < CEMIT_SECTION_COUNT) {
        if (context->section_alignment[section] < alignment) {
            context->section_alignment[section] = alignment;
        }
        return CTOOL_OK;
    }
    if (section - CEMIT_SECTION_COUNT >= context->named_section_count) {
        return CTOOL_ERR_INTERNAL;
    }
    if (context->named_sections[section - CEMIT_SECTION_COUNT].alignment < alignment) {
        context->named_sections[section - CEMIT_SECTION_COUNT].alignment = alignment;
    }
    return CTOOL_OK;
}

static ctool_status_t cemit_get_named_section(cemit_context_t *context, ctool_string_t name,
                                              ctool_u32 flags,
                                              const ctool_c_pp_location_t *location,
                                              ctool_u32 *section_out) {
    const ctool_limits_t *limits = ctool_job_limits(context->job);
    ctool_u32 initial_capacity = limits->output_bytes < 256u ? limits->output_bytes : 256u;
    ctool_u32 section;
    ctool_status_t status;
    for (section = 0u; section < CEMIT_SECTION_COUNT; section++) {
        if (cemit_strings_equal(name, cemit_section_name(context, section)) == CTOOL_TRUE) {
            if (section == CEMIT_SECTION_BSS || cemit_section_flags(context, section) != flags) {
                return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SECTION,
                                          location,
                                          "ELF section name is reused with incompatible flags");
            }
            *section_out = section;
            return CTOOL_OK;
        }
    }
    for (section = 0u; section < context->named_section_count; section++) {
        cemit_named_section_t *candidate = &context->named_sections[section];
        if (cemit_strings_equal(name, candidate->name) == CTOOL_TRUE) {
            if (candidate->flags != flags) {
                return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SECTION,
                                          location,
                                          "ELF section name is reused with incompatible flags");
            }
            *section_out = CEMIT_SECTION_COUNT + section;
            return CTOOL_OK;
        }
    }
    if (context->named_section_count >= context->named_section_capacity) {
        return CTOOL_ERR_INTERNAL;
    }
    section = context->named_section_count;
    status = ctool_job_open_buffer(context->job, initial_capacity, limits->output_bytes,
                                   &context->named_sections[section].contents);
    if (status != CTOOL_OK) {
        return status;
    }
    context->named_sections[section].name = name;
    context->named_sections[section].flags = flags;
    context->named_sections[section].alignment = 0u;
    context->named_section_count++;
    *section_out = CEMIT_SECTION_COUNT + section;
    return CTOOL_OK;
}

ctool_status_t cemit_index_named_sections(cemit_context_t *context) {
    ctool_u32 binding;
    for (binding = 0u; binding < context->unit->binding_count; binding++) {
        const ctool_c_binding_t *candidate = &context->unit->bindings[binding];
        ctool_u32 flags;
        ctool_status_t status;
        context->binding_sections[binding] = CTOOL_C_AST_NONE;
        if ((candidate->attributes & CTOOL_C_DECL_ATTR_SECTION) == 0u) {
            continue;
        }
        flags = candidate->kind == CTOOL_C_BINDING_FUNCTION
                    ? CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_EXECINSTR
                : cemit_type_is_const(context, candidate->type) == CTOOL_TRUE
                    ? CTOOL_ELF32_SHF_ALLOC
                    : CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE;
        status = cemit_get_named_section(context, candidate->section_name, flags,
                                         &candidate->location, &context->binding_sections[binding]);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    return CTOOL_OK;
}

ctool_status_t cemit_align_buffer(cemit_context_t *context, ctool_u32 section,
                                         ctool_u32 alignment) {
    ctool_buffer_t *buffer = cemit_section_buffer(context, section);
    ctool_u32 aligned;
    ctool_u32 size;
    ctool_status_t status;
    if (buffer == (ctool_buffer_t *)0) {
        return CTOOL_ERR_INTERNAL;
    }
    size = ctool_buffer_view(buffer).size;
    status = cemit_align_value(size, alignment, &aligned);
    if (status != CTOOL_OK) {
        return status;
    }
    return ctool_buffer_fill(
        buffer,
        (cemit_section_flags(context, section) & CTOOL_ELF32_SHF_EXECINSTR) != 0u ? 0x90u : 0u,
        aligned - size);
}

static ctool_status_t cemit_patch_integer(cemit_context_t *context, ctool_u32 section,
                                          ctool_u32 offset, ctool_u32 size, ctool_u64 bits) {
    ctool_buffer_t *buffer = cemit_section_buffer(context, section);
    ctool_bytes_t view;
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;
    if (buffer == (ctool_buffer_t *)0 || size == 0u || size > 8u) {
        return CTOOL_ERR_INTERNAL;
    }
    view = ctool_buffer_view(buffer);
    if (offset > view.size || size > view.size - offset) {
        return CTOOL_ERR_INTERNAL;
    }
    for (index = 0u; index < size && status == CTOOL_OK; index++) {
        status = ctool_buffer_patch_u8(buffer, offset + index,
                                       (ctool_u8)((bits >> (index * 8u)) & 0xffu));
    }
    return status;
}

ctool_status_t cemit_add_relocation(cemit_context_t *context, ctool_u32 section,
                                           ctool_u32 offset, ctool_u32 symbol,
                                           ctool_elf32_relocation_type_t type, ctool_i32 addend) {
    ctool_elf32_relocation_spec_t *relocation;
    ctool_status_t status;
    if (context->relocation_count >= context->relocation_capacity ||
        symbol >= context->symbol_count) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_patch_integer(context, section, offset, 4u, (ctool_u64)(ctool_u32)addend);
    if (status != CTOOL_OK) {
        return status;
    }
    relocation = &context->relocations[context->relocation_count++];
    relocation->target_section = section;
    relocation->offset = offset;
    relocation->symbol = symbol;
    relocation->type = type;
    relocation->addend = addend;
    return CTOOL_OK;
}

ctool_status_t cemit_add_literal_bytes(cemit_context_t *context, ctool_bytes_t bytes,
                                              ctool_u32 *symbol_out) {
    ctool_elf32_symbol_spec_t *symbol;
    ctool_u32 offset = ctool_buffer_view(context->rodata).size;
    ctool_status_t status;
    if (context->symbol_count >= context->symbol_capacity) {
        return CTOOL_ERR_INTERNAL;
    }
    if (bytes.data == (const ctool_u8 *)0 || bytes.size == 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = ctool_buffer_append(context->rodata, bytes);
    if (status != CTOOL_OK) {
        return status;
    }
    symbol = &context->symbols[context->symbol_count];
    status = cemit_make_literal_name(context, &symbol->name);
    if (status != CTOOL_OK) {
        return status;
    }
    symbol->binding = CTOOL_ELF32_BIND_LOCAL;
    symbol->type = CTOOL_ELF32_SYMBOL_OBJECT;
    symbol->visibility = CTOOL_ELF32_VIS_DEFAULT;
    symbol->placement = CTOOL_ELF32_SYMBOL_DEFINED;
    symbol->section = CEMIT_SECTION_RODATA;
    symbol->value = offset;
    symbol->size = bytes.size;
    symbol->alignment = 0u;
    *symbol_out = context->symbol_count++;
    if (context->section_alignment[CEMIT_SECTION_RODATA] < 1u) {
        context->section_alignment[CEMIT_SECTION_RODATA] = 1u;
    }
    return CTOOL_OK;
}

static ctool_status_t cemit_add_string_literal(cemit_context_t *context,
                                               const ctool_c_initializer_t *initializer,
                                               ctool_u32 *symbol_out) {
    return cemit_add_literal_bytes(context, initializer->string_bytes, symbol_out);
}

static ctool_status_t cemit_encode_initializer(cemit_context_t *context,
                                               ctool_u32 initializer_index, ctool_u32 section,
                                               ctool_u32 offset, ctool_u32 depth);

static ctool_status_t cemit_encode_bit_field(cemit_context_t *context,
                                             const ctool_c_initializer_t *initializer,
                                             const ctool_c_member_layout_t *layout,
                                             ctool_u32 section, ctool_u32 offset) {
    ctool_buffer_t *buffer = cemit_section_buffer(context, section);
    ctool_bytes_t view;
    ctool_u64 storage = 0u;
    ctool_u64 mask;
    ctool_u64 value;
    ctool_u32 index;
    if (buffer == (ctool_buffer_t *)0 || layout->size == 0u || layout->size > 8u ||
        layout->bit_width == 0u || layout->bit_width > 64u ||
        layout->bit_offset > layout->size * 8u ||
        layout->bit_width > layout->size * 8u - layout->bit_offset ||
        (initializer->kind != CTOOL_C_INITIALIZER_ZERO &&
         initializer->kind != CTOOL_C_INITIALIZER_INTEGER)) {
        return cemit_invalid_unit(context, &initializer->location);
    }
    view = ctool_buffer_view(buffer);
    if (offset > view.size || layout->size > view.size - offset) {
        return cemit_invalid_unit(context, &initializer->location);
    }
    for (index = 0u; index < layout->size; index++) {
        storage |= (ctool_u64)view.data[offset + index] << (index * 8u);
    }
    mask = layout->bit_width == 64u ? ~(ctool_u64)0u : (((ctool_u64)1u << layout->bit_width) - 1u);
    value =
        initializer->kind == CTOOL_C_INITIALIZER_INTEGER ? initializer->integer_bits & mask : 0u;
    storage &= ~(mask << layout->bit_offset);
    storage |= value << layout->bit_offset;
    return cemit_patch_integer(context, section, offset, layout->size, storage);
}

static ctool_status_t cemit_encode_list(cemit_context_t *context,
                                        const ctool_c_initializer_t *initializer, ctool_u32 section,
                                        ctool_u32 offset, ctool_u32 depth) {
    const ctool_c_type_node_t *type = cemit_unwrapped_type(context, initializer->type);
    ctool_u32 edge_index;
    if (type == (const ctool_c_type_node_t *)0) {
        return cemit_invalid_unit(context, &initializer->location);
    }
    for (edge_index = 0u; edge_index < initializer->element_count; edge_index++) {
        const ctool_c_initializer_element_t *edge =
            &context->unit->initializer_elements[initializer->first_element + edge_index];
        const ctool_c_initializer_t *child = &context->unit->initializers[edge->initializer];
        ctool_u32 child_offset;
        ctool_status_t status;
        if (type->kind == CTOOL_C_TYPE_ARRAY) {
            const ctool_c_type_layout_t *element_layout;
            if (type->referenced_type >= context->unit->layout.type_count ||
                edge->subobject >= type->element_count) {
                return cemit_invalid_unit(context, &initializer->location);
            }
            element_layout = &context->unit->layout.types[type->referenced_type];
            if (cemit_multiply_overflows(edge->subobject, element_layout->size) == CTOOL_TRUE ||
                cemit_add_overflows(offset, edge->subobject * element_layout->size) == CTOOL_TRUE) {
                return cemit_invalid_unit(context, &initializer->location);
            }
            child_offset = offset + edge->subobject * element_layout->size;
        } else if (type->kind == CTOOL_C_TYPE_RECORD &&
                   (type->record_kind == CTOOL_C_RECORD_STRUCT ||
                    type->record_kind == CTOOL_C_RECORD_UNION)) {
            const ctool_c_record_member_t *member;
            const ctool_c_member_layout_t *member_layout;
            if (type->first_member > context->unit->graph.member_count ||
                type->member_count > context->unit->graph.member_count - type->first_member ||
                edge->subobject < type->first_member ||
                edge->subobject - type->first_member >= type->member_count ||
                edge->subobject >= context->unit->layout.member_count) {
                return cemit_invalid_unit(context, &initializer->location);
            }
            member = &context->unit->graph.members[edge->subobject];
            member_layout = &context->unit->layout.members[edge->subobject];
            if (cemit_add_overflows(offset, member_layout->byte_offset) == CTOOL_TRUE) {
                return cemit_invalid_unit(context, &initializer->location);
            }
            child_offset = offset + member_layout->byte_offset;
            if (member->is_bit_field == CTOOL_TRUE) {
                status =
                    cemit_encode_bit_field(context, child, member_layout, section, child_offset);
                if (status != CTOOL_OK) {
                    return status;
                }
                continue;
            }
        } else {
            return cemit_emit_failure(
                context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_INITIALIZER,
                &initializer->location,
                "CupidC object emission does not yet support this aggregate initializer");
        }
        status =
            cemit_encode_initializer(context, edge->initializer, section, child_offset, depth + 1u);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cemit_encode_initializer(cemit_context_t *context,
                                               ctool_u32 initializer_index, ctool_u32 section,
                                               ctool_u32 offset, ctool_u32 depth) {
    const ctool_c_initializer_t *initializer;
    const ctool_c_type_layout_t *layout;
    ctool_buffer_t *buffer;
    ctool_status_t status;
    ctool_u32 symbol = CTOOL_C_AST_NONE;
    ctool_u32 index;
    if (initializer_index >= context->unit->initializer_count ||
        depth > CTOOL_C_PARSE_NESTING_LIMIT) {
        return cemit_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    initializer = &context->unit->initializers[initializer_index];
    layout = &context->unit->layout.types[initializer->type];
    if (initializer->kind == CTOOL_C_INITIALIZER_EXPRESSION) {
        return cemit_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_INITIALIZER,
                                  &initializer->location,
                                  "CupidC object emission requires static initializer values");
    }
    if (initializer->kind == CTOOL_C_INITIALIZER_ZERO) {
        return CTOOL_OK;
    }
    if (initializer->kind == CTOOL_C_INITIALIZER_INTEGER) {
        return cemit_patch_integer(context, section, offset, layout->size,
                                   initializer->integer_bits);
    }
    if (initializer->kind == CTOOL_C_INITIALIZER_FLOATING) {
        if (layout->size == 12u) {
            if (cemit_add_overflows(offset, 8u) == CTOOL_TRUE) {
                return cemit_invalid_unit(context, &initializer->location);
            }
            status = cemit_patch_integer(context, section, offset, 8u, initializer->integer_bits);
            if (status != CTOOL_OK) {
                return status;
            }
            return cemit_patch_integer(context, section, offset + 8u, 2u,
                                       initializer->floating_high_bits);
        }
        return cemit_patch_integer(context, section, offset, layout->size,
                                   initializer->integer_bits);
    }
    if (initializer->kind == CTOOL_C_INITIALIZER_STRING) {
        buffer = cemit_section_buffer(context, section);
        if (buffer == (ctool_buffer_t *)0 || initializer->string_bytes.size > layout->size) {
            return cemit_invalid_unit(context, &initializer->location);
        }
        for (index = 0u; index < initializer->string_bytes.size; index++) {
            status = ctool_buffer_patch_u8(buffer, offset + index,
                                           initializer->string_bytes.data[index]);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        return CTOOL_OK;
    }
    if (initializer->kind == CTOOL_C_INITIALIZER_ADDRESS) {
        if (layout->size != 4u) {
            return cemit_invalid_unit(context, &initializer->location);
        }
        if (initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_BINDING) {
            status = cemit_ensure_binding_symbol(context, initializer->address_reference, &symbol);
        } else if (initializer->address_kind == CTOOL_C_INITIALIZER_ADDRESS_BLOCK_BINDING) {
            status =
                cemit_ensure_block_binding_symbol(context, initializer->address_reference, &symbol);
        } else {
            status = cemit_add_string_literal(context, initializer, &symbol);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (symbol == CTOOL_C_AST_NONE) {
            return CTOOL_ERR_INTERNAL;
        }
        return cemit_add_relocation(context, section, offset, symbol, CTOOL_ELF32_R_386_32,
                                    initializer->address_addend);
    }
    if (initializer->kind == CTOOL_C_INITIALIZER_LIST) {
        return cemit_encode_list(context, initializer, section, offset, depth);
    }
    return cemit_invalid_unit(context, &initializer->location);
}

static ctool_status_t cemit_place_static_object(cemit_context_t *context, ctool_u32 type,
                                                ctool_u32 initializer_index, ctool_u32 alignment,
                                                ctool_u32 symbol_index, ctool_u32 section_override,
                                                const ctool_c_pp_location_t *location) {
    const ctool_c_type_layout_t *layout;
    const ctool_c_initializer_t *initializer;
    ctool_elf32_symbol_spec_t *symbol;
    ctool_u32 section;
    ctool_u32 offset;
    ctool_status_t status;
    ctool_mut_bytes_t reserved;
    if (type >= context->unit->layout.type_count ||
        initializer_index >= context->unit->initializer_count ||
        symbol_index >= context->symbol_count) {
        return cemit_invalid_unit(context, location);
    }
    layout = &context->unit->layout.types[type];
    initializer = &context->unit->initializers[initializer_index];
    symbol = &context->symbols[symbol_index];
    if (layout->is_complete_object == CTOOL_FALSE || layout->is_object == CTOOL_FALSE ||
        layout->size == 0u || layout->alignment == 0u ||
        cemit_power_of_two(layout->alignment) == CTOOL_FALSE || alignment < layout->alignment ||
        cemit_power_of_two(alignment) == CTOOL_FALSE || initializer->type != type ||
        symbol->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        symbol->placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        symbol->section != CTOOL_ELF32_NO_SECTION) {
        return cemit_invalid_unit(context, location);
    }
    if (section_override != CTOOL_C_AST_NONE) {
        section = section_override;
    } else if (cemit_type_is_const(context, type) == CTOOL_TRUE) {
        section = CEMIT_SECTION_RODATA;
    } else if (context->initializer_is_zero[initializer_index] == CTOOL_TRUE) {
        section = CEMIT_SECTION_BSS;
    } else {
        section = CEMIT_SECTION_DATA;
    }
    if (section == CEMIT_SECTION_BSS) {
        status = cemit_align_value(context->bss_size, alignment, &offset);
        if (status == CTOOL_OK && cemit_add_overflows(offset, layout->size) == CTOOL_TRUE) {
            status = CTOOL_ERR_OVERFLOW;
        }
        if (status != CTOOL_OK) {
            return status;
        }
        context->bss_size = offset + layout->size;
    } else {
        ctool_buffer_t *buffer = cemit_section_buffer(context, section);
        status = cemit_align_buffer(context, section, alignment);
        if (status != CTOOL_OK) {
            return status;
        }
        status = ctool_buffer_reserve_zero(buffer, layout->size, &offset, &reserved);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    status = cemit_raise_section_alignment(context, section, alignment);
    if (status != CTOOL_OK) {
        return status;
    }
    symbol->placement = CTOOL_ELF32_SYMBOL_DEFINED;
    symbol->section = section;
    symbol->value = offset;
    symbol->size = layout->size;
    symbol->alignment = 0u;
    if (section != CEMIT_SECTION_BSS) {
        status = cemit_encode_initializer(context, initializer_index, section, offset, 0u);
    }
    return status;
}

ctool_status_t cemit_place_definition(cemit_context_t *context, ctool_u32 definition_index) {
    const ctool_c_object_definition_t *definition;
    const ctool_c_binding_t *binding;
    const ctool_c_type_layout_t *layout;
    ctool_u32 alignment;
    ctool_u32 symbol_index = CTOOL_C_AST_NONE;
    ctool_status_t status;
    if (definition_index >= context->unit->object_definition_count) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    definition = &context->unit->object_definitions[definition_index];
    if (definition->binding >= context->unit->binding_count ||
        definition->declared_type >= context->unit->layout.type_count) {
        return cemit_invalid_unit(context, &definition->location);
    }
    binding = &context->unit->bindings[definition->binding];
    layout = &context->unit->layout.types[definition->declared_type];
    alignment = layout->alignment;
    if (binding->minimum_alignment > alignment) {
        alignment = binding->minimum_alignment;
    }
    status = cemit_ensure_binding_symbol(context, definition->binding, &symbol_index);
    if (status != CTOOL_OK) {
        return status;
    }
    return cemit_place_static_object(
        context, definition->declared_type, definition->initializer, alignment, symbol_index,
        context->binding_sections[definition->binding], &definition->location);
}

ctool_status_t cemit_place_block_static(cemit_context_t *context,
                                               ctool_u32 block_binding_index) {
    const ctool_c_block_binding_t *binding;
    ctool_u32 symbol_index = CTOOL_C_AST_NONE;
    ctool_status_t status;
    if (block_binding_index >= context->unit->block_binding_count) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    binding = &context->unit->block_bindings[block_binding_index];
    if (binding->storage != CTOOL_C_STORAGE_STATIC) {
        return CTOOL_OK;
    }
    if (binding->kind != CTOOL_C_BINDING_OBJECT ||
        binding->type >= context->unit->layout.type_count ||
        binding->initializer >= context->unit->initializer_count) {
        return cemit_invalid_unit(context, &binding->location);
    }
    status = cemit_ensure_block_binding_symbol(context, block_binding_index, &symbol_index);
    if (status != CTOOL_OK) {
        return status;
    }
    return cemit_place_static_object(context, binding->type, binding->initializer,
                                     context->unit->layout.types[binding->type].alignment,
                                     symbol_index, CTOOL_C_AST_NONE, &binding->location);
}

ctool_x86_reg_t cemit_x86_register(ctool_x86_reg_class_t class_id, ctool_u8 index) {
    ctool_x86_reg_t reg;
    reg.class_id = class_id;
    reg.index = index;
    return reg;
}

static ctool_x86_value_t cemit_x86_constant(ctool_u32 bits) {
    ctool_x86_value_t value;
    value.kind = CTOOL_X86_VALUE_CONSTANT;
    value.bits = bits;
    value.addend = 0;
    value.reference = 0u;
    return value;
}

ctool_x86_operand_t cemit_x86_register_operand(ctool_x86_reg_class_t class_id,
                                                      ctool_u8 index) {
    ctool_x86_operand_t operand;
    cemit_zero(&operand, (ctool_u32)sizeof(operand));
    operand.kind = CTOOL_X86_OPERAND_REGISTER;
    operand.as.reg = cemit_x86_register(class_id, index);
    return operand;
}

ctool_x86_operand_t cemit_x86_value_operand(ctool_x86_operand_kind_t kind,
                                                   ctool_u16 width_bits, ctool_u16 encoding_bits,
                                                   ctool_u32 bits) {
    ctool_x86_operand_t operand;
    cemit_zero(&operand, (ctool_u32)sizeof(operand));
    operand.kind = kind;
    operand.width_bits = width_bits;
    operand.encoding_bits = encoding_bits;
    operand.as.value = cemit_x86_constant(bits);
    return operand;
}

ctool_x86_operand_t cemit_x86_memory_operand(ctool_x86_reg_t base, ctool_i32 displacement,
                                                    ctool_u16 displacement_bits) {
    ctool_x86_operand_t operand;
    cemit_zero(&operand, (ctool_u32)sizeof(operand));
    operand.kind = CTOOL_X86_OPERAND_MEMORY;
    operand.width_bits = 32u;
    operand.as.memory.address_bits = 32u;
    operand.as.memory.segment = cemit_x86_register(CTOOL_X86_REG_NONE, 0u);
    operand.as.memory.base = base;
    operand.as.memory.index = cemit_x86_register(CTOOL_X86_REG_NONE, 0u);
    operand.as.memory.scale = 1u;
    operand.as.memory.displacement = cemit_x86_constant((ctool_u32)displacement);
    operand.as.memory.displacement_bits = displacement_bits;
    return operand;
}
