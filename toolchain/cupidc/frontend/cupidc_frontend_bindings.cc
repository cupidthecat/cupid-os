/**
 * @file cupidc_frontend_bindings.cc
 * @brief Manage CupidC declaration and scope bindings.
 *
 * Tracks visible names, redeclarations, linkage and tag scopes for
 * file, prototype and block declarations.
 */

#include "cupidc_frontend_internal.h"

ctool_status_t cfront_binding_get(const cfront_context_t *context, ctool_u32 index,
                                         ctool_c_binding_t *binding_out) {
    return cfront_vector_get(&context->bindings, index, binding_out);
}

ctool_status_t cfront_block_binding_get(const cfront_context_t *context, ctool_u32 index,
                                               ctool_c_block_binding_t *binding_out) {
    return cfront_vector_get(&context->block_bindings, index, binding_out);
}

ctool_bool cfront_find_block_binding(const cfront_context_t *context, ctool_u32 first,
                                            ctool_string_t name,
                                            ctool_c_block_binding_t *binding_out,
                                            ctool_u32 *index_out) {
    ctool_u32 active = context->active_block_binding_indices.count;
    ctool_bytes_t indices = ctool_buffer_view(context->active_block_binding_indices.storage);
    ctool_bytes_t bindings = ctool_buffer_view(context->block_bindings.storage);
    ctool_u32 stride = (ctool_u32)sizeof(ctool_c_block_binding_t);
    if (context->has_pending_block_binding == CTOOL_TRUE &&
        cfront_string_equal(context->pending_block_binding.name, name) == CTOOL_TRUE) {
        if (binding_out != (ctool_c_block_binding_t *)0) {
            *binding_out = context->pending_block_binding;
        }
        if (index_out != (ctool_u32 *)0) {
            *index_out = context->pending_block_binding_index;
        }
        return CTOOL_TRUE;
    }
    if (active > indices.size / (ctool_u32)sizeof(ctool_u32) ||
        context->block_bindings.count > bindings.size / stride) {
        return CTOOL_FALSE;
    }
    while (active > first) {
        ctool_string_t candidate;
        ctool_u32 index;
        const ctool_u8 *record;
        active--;
        cfront_copy(&index, indices.data + active * (ctool_u32)sizeof(index),
                    (ctool_u32)sizeof(index));
        if (index >= context->block_bindings.count) {
            return CTOOL_FALSE;
        }
        record = bindings.data + index * stride;
        /* The name is the first field. Only a match needs the whole record. */
        cfront_copy(&candidate, record, (ctool_u32)sizeof(candidate));
        if (cfront_string_equal(candidate, name) == CTOOL_TRUE) {
            if (binding_out != (ctool_c_block_binding_t *)0) {
                cfront_copy(binding_out, record, stride);
            }
            if (index_out != (ctool_u32 *)0) {
                *index_out = index;
            }
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

ctool_bool cfront_find_active_block_binding(const cfront_context_t *context,
                                                   ctool_string_t name,
                                                   ctool_c_block_binding_t *binding_out,
                                                   ctool_u32 *index_out) {
    return cfront_find_block_binding(context, 0u, name, binding_out, index_out);
}

static ctool_bool cfront_prototype_name_exists_range(const cfront_context_t *context,
                                                     ctool_u32 first, ctool_u32 end,
                                                     ctool_string_t name) {
    ctool_u32 index = end;
    while (index > first) {
        ctool_string_t candidate;
        index--;
        if (cfront_vector_get(&context->prototype_names, index, &candidate) != CTOOL_OK) {
            return CTOOL_FALSE;
        }
        if (cfront_string_equal(candidate, name) == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

static ctool_bool cfront_prototype_name_exists_from(const cfront_context_t *context,
                                                    ctool_u32 first, ctool_string_t name) {
    return cfront_prototype_name_exists_range(context, first, context->prototype_names.count, name);
}

static ctool_u32 cfront_binding_bucket(ctool_string_t name) {
    ctool_u32 hash = 2166136261u;
    for (ctool_u32 i = 0u; i < name.size; i++) {
        hash = (hash ^ (ctool_u8)name.data[i]) * 16777619u;
    }
    return hash & (CFRONT_BINDING_BUCKETS - 1u);
}

ctool_status_t cfront_store_binding(cfront_context_t *context,
                                           const ctool_c_binding_t *binding,
                                           ctool_u32 *index_out) {
    ctool_u32 bucket = cfront_binding_bucket(binding->name);
    cfront_binding_link_t link = {bucket, context->binding_heads[bucket]};
    ctool_u32 mark = context->bindings.count;
    ctool_status_t status = cfront_vector_append(&context->binding_links, &link, (ctool_u32 *)0);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_vector_append(&context->bindings, binding, index_out);
    if (status == CTOOL_OK) {
        context->binding_heads[bucket] = context->bindings.count;
    } else {
        (void)cfront_vector_rewind(&context->binding_links, mark);
    }
    return status;
}

/* Prototype bindings and provisional enumerators can leave the vector.
 * Unlink them newest first so each bucket regains its earlier head. */
ctool_status_t cfront_rewind_bindings(cfront_context_t *context, ctool_u32 count) {
    ctool_status_t status = cfront_vector_rewind(&context->bindings, count);
    if (status != CTOOL_OK) {
        return status;
    }
    for (ctool_u32 index = context->binding_links.count; index > count; index--) {
        cfront_binding_link_t link;
        status = cfront_vector_get(&context->binding_links, index - 1u, &link);
        if (status != CTOOL_OK) {
            return status;
        }
        context->binding_heads[link.bucket] = link.previous;
    }
    return cfront_vector_rewind(&context->binding_links, count);
}

/* Bucket chains retain reverse declaration order. Test names for equality
 * before accepting a declaration so collisions cannot affect scope. */
static ctool_bool cfront_lookup_binding(const cfront_context_t *context, ctool_u32 first,
                                        ctool_u32 end, ctool_string_t name,
                                        cfront_binding_search_t search,
                                        ctool_c_binding_t *binding_out, ctool_u32 *index_out) {
    ctool_u32 cursor = context->binding_heads[cfront_binding_bucket(name)];
    while (cursor > first) {
        ctool_c_binding_t binding;
        cfront_binding_link_t link;
        ctool_u32 index = cursor - 1u;
        if (cfront_vector_get(&context->binding_links, index, &link) != CTOOL_OK) {
            return CTOOL_FALSE;
        }
        cursor = link.previous;
        if (index >= end) {
            continue;
        }
        if (cfront_binding_get(context, index, &binding) != CTOOL_OK) {
            return CTOOL_FALSE;
        }
        if (cfront_string_equal(binding.name, name) != CTOOL_TRUE) {
            continue;
        }
        if (search == CFRONT_BINDING_FILE && binding.file_scope_visible != CTOOL_TRUE) {
            continue;
        }
        if (search == CFRONT_BINDING_EXTERNAL &&
            (binding.linkage != CTOOL_C_LINKAGE_EXTERNAL ||
             (binding.kind != CTOOL_C_BINDING_OBJECT && binding.kind != CTOOL_C_BINDING_FUNCTION))) {
            continue;
        }
        if (binding_out != (ctool_c_binding_t *)0) {
            *binding_out = binding;
        }
        if (index_out != (ctool_u32 *)0) {
            *index_out = index;
        }
        return CTOOL_TRUE;
    }
    return CTOOL_FALSE;
}

static ctool_bool cfront_find_binding_range(const cfront_context_t *context, ctool_u32 first,
                                            ctool_u32 end, ctool_string_t name,
                                            ctool_c_binding_t *binding_out) {
    return cfront_lookup_binding(context, first, end, name, CFRONT_BINDING_ANY,
                                 binding_out, (ctool_u32 *)0);
}

static ctool_bool cfront_find_file_binding_range(const cfront_context_t *context, ctool_u32 first,
                                                 ctool_u32 end, ctool_string_t name,
                                                 ctool_c_binding_t *binding_out) {
    return cfront_lookup_binding(context, first, end, name, CFRONT_BINDING_FILE,
                                 binding_out, (ctool_u32 *)0);
}

ctool_bool cfront_find_binding_from(const cfront_context_t *context, ctool_u32 first,
                                           ctool_string_t name, ctool_c_binding_t *binding_out) {
    return cfront_find_binding_range(context, first, context->bindings.count, name, binding_out);
}

ctool_bool cfront_find_binding(const cfront_context_t *context, ctool_string_t name,
                                      ctool_c_binding_t *binding_out) {
    ctool_u32 level = context->prototype_binding_marks.count;
    ctool_u32 file_binding_end = context->bindings.count;
    if (level != context->prototype_name_marks.count) {
        return CTOOL_FALSE;
    }
    while (level != 0u) {
        ctool_u32 binding_first;
        ctool_u32 binding_end = file_binding_end;
        ctool_u32 name_first;
        ctool_u32 name_end = context->prototype_names.count;
        if (cfront_vector_get(&context->prototype_binding_marks, level - 1u, &binding_first) !=
                CTOOL_OK ||
            cfront_vector_get(&context->prototype_name_marks, level - 1u, &name_first) !=
                CTOOL_OK) {
            return CTOOL_FALSE;
        }
        if (level < context->prototype_binding_marks.count) {
            if (cfront_vector_get(&context->prototype_binding_marks, level, &binding_end) !=
                    CTOOL_OK ||
                cfront_vector_get(&context->prototype_name_marks, level, &name_end) != CTOOL_OK) {
                return CTOOL_FALSE;
            }
        }
        if (cfront_find_binding_range(context, binding_first, binding_end, name, binding_out) ==
            CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
        if (cfront_prototype_name_exists_range(context, name_first, name_end, name) == CTOOL_TRUE) {
            return CTOOL_FALSE;
        }
        file_binding_end = binding_first;
        level--;
    }
    return cfront_find_file_binding_range(context, 0u, file_binding_end, name, binding_out);
}

ctool_bool cfront_find_typedef(const cfront_context_t *context, ctool_string_t name,
                                      ctool_u32 *type_out) {
    ctool_c_block_binding_t block_binding;
    ctool_c_binding_t binding;
    ctool_u32 parameter;
    ctool_u32 parameter_type;
    if (cfront_find_active_block_binding(context, name, &block_binding, (ctool_u32 *)0) ==
        CTOOL_TRUE) {
        if (block_binding.kind == CTOOL_C_BINDING_TYPEDEF) {
            *type_out = block_binding.type;
            return CTOOL_TRUE;
        }
        return CTOOL_FALSE;
    }
    if (cfront_find_active_parameter(context, name, &parameter, &parameter_type) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    if (cfront_find_binding(context, name, &binding) == CTOOL_TRUE &&
        binding.kind == CTOOL_C_BINDING_TYPEDEF) {
        *type_out = binding.type;
        return CTOOL_TRUE;
    }
    return CTOOL_FALSE;
}

static ctool_c_linkage_t cfront_binding_linkage(ctool_c_binding_kind_t kind,
                                                ctool_c_storage_class_t storage) {
    if (kind != CTOOL_C_BINDING_OBJECT && kind != CTOOL_C_BINDING_FUNCTION) {
        return CTOOL_C_LINKAGE_NONE;
    }
    return storage == CTOOL_C_STORAGE_STATIC ? CTOOL_C_LINKAGE_INTERNAL : CTOOL_C_LINKAGE_EXTERNAL;
}

static ctool_bool cfront_redeclaration_linkage_compatible(const ctool_c_binding_t *existing,
                                                          ctool_c_binding_kind_t kind,
                                                          ctool_c_storage_class_t storage) {
    if (kind == CTOOL_C_BINDING_TYPEDEF) {
        return existing->storage == CTOOL_C_STORAGE_TYPEDEF && storage == CTOOL_C_STORAGE_TYPEDEF
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (kind != CTOOL_C_BINDING_OBJECT && kind != CTOOL_C_BINDING_FUNCTION) {
        return CTOOL_FALSE;
    }
    if (storage == CTOOL_C_STORAGE_STATIC) {
        return existing->linkage == CTOOL_C_LINKAGE_INTERNAL ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (storage == CTOOL_C_STORAGE_EXTERN ||
        (kind == CTOOL_C_BINDING_FUNCTION && storage == CTOOL_C_STORAGE_NONE)) {
        return existing->linkage == CTOOL_C_LINKAGE_NONE ? CTOOL_FALSE : CTOOL_TRUE;
    }
    if (kind == CTOOL_C_BINDING_OBJECT && storage == CTOOL_C_STORAGE_NONE) {
        return existing->linkage == CTOOL_C_LINKAGE_EXTERNAL ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return CTOOL_FALSE;
}

ctool_bool cfront_find_file_binding_index(const cfront_context_t *context,
                                                 ctool_string_t name,
                                                 ctool_c_binding_t *binding_out,
                                                 ctool_u32 *index_out) {
    return cfront_lookup_binding(context, 0u, context->bindings.count, name, CFRONT_BINDING_FILE,
                                 binding_out, index_out);
}

ctool_bool cfront_find_visible_function_type(const cfront_context_t *context,
                                                    ctool_string_t name, ctool_u32 *type_out) {
    ctool_c_block_binding_t block_binding;
    ctool_c_binding_t file_binding;
    ctool_u32 parameter;
    ctool_u32 parameter_type;
    if (cfront_find_active_block_binding(context, name, &block_binding, (ctool_u32 *)0) ==
        CTOOL_TRUE) {
        if (block_binding.kind == CTOOL_C_BINDING_FUNCTION &&
            block_binding.linkage_binding != CTOOL_C_AST_NONE) {
            *type_out = block_binding.type;
            return CTOOL_TRUE;
        }
        return CTOOL_FALSE;
    }
    if (cfront_find_active_parameter(context, name, &parameter, &parameter_type) == CTOOL_TRUE) {
        (void)parameter;
        (void)parameter_type;
        return CTOOL_FALSE;
    }
    if (cfront_find_file_binding_index(context, name, &file_binding, (ctool_u32 *)0) ==
            CTOOL_TRUE &&
        file_binding.kind == CTOOL_C_BINDING_FUNCTION) {
        *type_out = file_binding.type;
        return CTOOL_TRUE;
    }
    return CTOOL_FALSE;
}

static ctool_bool cfront_find_external_linkage_binding_index(const cfront_context_t *context,
                                                             ctool_string_t name,
                                                             ctool_c_binding_t *binding_out,
                                                             ctool_u32 *index_out) {
    return cfront_lookup_binding(context, 0u, context->bindings.count, name, CFRONT_BINDING_EXTERNAL,
                                 binding_out, index_out);
}

ctool_status_t cfront_append_binding(cfront_context_t *context, ctool_c_binding_kind_t kind,
                                            ctool_c_storage_class_t storage, ctool_string_t name,
                                            ctool_u32 type, cfront_binding_semantics_t semantics,
                                            const ctool_c_pp_token_t *token,
                                            const ctool_c_pp_location_t *location,
                                            const ctool_c_pp_location_t *physical_location,
                                            ctool_u64 integer_bits, ctool_bool integer_unsigned,
                                            ctool_u32 *binding_out) {
    ctool_c_binding_t existing;
    ctool_c_binding_t binding;
    ctool_u32 existing_index = CFRONT_NONE;
    ctool_bool duplicate = CTOOL_FALSE;
    ctool_bool declaration_inline =
        (semantics.function_declaration_flags & CTOOL_C_FUNCTION_DECL_INLINE) != 0u ? CTOOL_TRUE
                                                                                    : CTOOL_FALSE;
    ctool_bool publishes_file_name =
        context->prototype_scope_depth == 0u && context->in_function_body == CTOOL_FALSE
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    if (name.size == 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATOR, token,
                                   "declaration requires an identifier");
    }
    if (kind == CTOOL_C_BINDING_FUNCTION &&
        (semantics.attributes & (CTOOL_C_DECL_ATTR_NORETURN | CTOOL_C_DECL_ATTR_RETURNS_TWICE)) ==
            (CTOOL_C_DECL_ATTR_NORETURN | CTOOL_C_DECL_ATTR_RETURNS_TWICE)) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE, token,
                                   "function cannot be both noreturn and returns_twice");
    }
    if (context->prototype_scope_depth != 0u) {
        duplicate = cfront_find_binding_from(context, context->prototype_binding_mark, name,
                                             &existing) == CTOOL_TRUE ||
                            cfront_prototype_name_exists_from(context, context->prototype_name_mark,
                                                              name) == CTOOL_TRUE
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
    } else if (context->in_function_body == CTOOL_TRUE) {
        ctool_c_block_binding_t visible_block;
        ctool_u32 visible_block_index;
        ctool_u32 parameter;
        ctool_u32 parameter_type;
        ctool_bool nearer_name = CTOOL_FALSE;
        if (cfront_find_active_block_binding(context, name, &visible_block, &visible_block_index) ==
            CTOOL_TRUE) {
            (void)visible_block_index;
            nearer_name = CTOOL_TRUE;
            if (((visible_block.kind == CTOOL_C_BINDING_OBJECT &&
                  visible_block.storage == CTOOL_C_STORAGE_EXTERN) ||
                 (visible_block.kind == CTOOL_C_BINDING_FUNCTION &&
                  (visible_block.storage == CTOOL_C_STORAGE_NONE ||
                   visible_block.storage == CTOOL_C_STORAGE_EXTERN))) &&
                visible_block.linkage_binding < context->bindings.count &&
                cfront_binding_get(context, visible_block.linkage_binding, &existing) == CTOOL_OK) {
                duplicate = CTOOL_TRUE;
                existing_index = visible_block.linkage_binding;
            }
        } else if (cfront_find_active_parameter(context, name, &parameter, &parameter_type) ==
                   CTOOL_TRUE) {
            (void)parameter;
            (void)parameter_type;
            nearer_name = CTOOL_TRUE;
        }
        if (nearer_name == CTOOL_FALSE) {
            duplicate = cfront_find_file_binding_index(context, name, &existing, &existing_index);
            if (duplicate == CTOOL_TRUE && (existing.kind != CTOOL_C_BINDING_OBJECT &&
                                            existing.kind != CTOOL_C_BINDING_FUNCTION)) {
                duplicate = CTOOL_FALSE;
                existing_index = CFRONT_NONE;
            }
        }
        if (duplicate == CTOOL_FALSE) {
            duplicate = cfront_find_external_linkage_binding_index(context, name, &existing,
                                                                   &existing_index);
        }
    } else {
        duplicate = cfront_find_file_binding_index(context, name, &existing, &existing_index);
        if (duplicate == CTOOL_FALSE &&
            (kind == CTOOL_C_BINDING_OBJECT || kind == CTOOL_C_BINDING_FUNCTION)) {
            duplicate = cfront_find_external_linkage_binding_index(context, name, &existing,
                                                                   &existing_index);
        }
    }
    if (kind == CTOOL_C_BINDING_FUNCTION && publishes_file_name == CTOOL_TRUE &&
        declaration_inline == CTOOL_TRUE && storage == CTOOL_C_STORAGE_EXTERN &&
        (duplicate == CTOOL_FALSE || (existing.kind == CTOOL_C_BINDING_FUNCTION &&
                                      existing.linkage == CTOOL_C_LINKAGE_EXTERNAL))) {
        semantics.function_declaration_flags |= CTOOL_C_FUNCTION_DECL_EXTERNAL_DEFINITION;
    }
    /* Retain the provisional result once a file-scope non-inline declaration
     * and any inline declaration have both appeared. Finalization rejects the
     * declaration set when the translation unit has no function body. */
    if (duplicate == CTOOL_TRUE && kind == CTOOL_C_BINDING_FUNCTION &&
        existing.kind == CTOOL_C_BINDING_FUNCTION && existing.linkage == CTOOL_C_LINKAGE_EXTERNAL &&
        ((declaration_inline == CTOOL_FALSE && publishes_file_name == CTOOL_TRUE &&
          (existing.function_declaration_flags & CTOOL_C_FUNCTION_DECL_INLINE) != 0u) ||
         (declaration_inline == CTOOL_TRUE && existing.file_scope_visible == CTOOL_TRUE &&
          (existing.function_declaration_flags & CTOOL_C_FUNCTION_DECL_INLINE) == 0u))) {
        semantics.function_declaration_flags |= CTOOL_C_FUNCTION_DECL_EXTERNAL_DEFINITION;
    }
    if (duplicate == CTOOL_TRUE) {
        if (context->prototype_scope_depth == 0u && kind != CTOOL_C_BINDING_ENUMERATOR &&
            existing.kind == kind &&
            cfront_redeclaration_linkage_compatible(&existing, kind, storage) == CTOOL_TRUE) {
            ctool_bool compatible = CTOOL_FALSE;
            ctool_status_t status;
            if ((existing.attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u &&
                (semantics.attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u &&
                cfront_string_equal(existing.section_name, semantics.section_name) == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                           semantics.section_token,
                                           "compatible declarations name different ELF sections");
            }
            if (kind == CTOOL_C_BINDING_TYPEDEF) {
                status = cfront_types_same(context, existing.type, type, &compatible);
            } else {
                status = cfront_types_compatible(context, existing.type, type, &compatible);
            }
            if (status == CTOOL_OK && compatible == CTOOL_TRUE) {
                ctool_u32 existing_type_alignment = 0u;
                ctool_u32 new_type_alignment = 0u;
                ctool_u32 composite = existing.type;
                if (kind == CTOOL_C_BINDING_FUNCTION &&
                    ((existing.attributes | semantics.attributes) &
                     (CTOOL_C_DECL_ATTR_NORETURN | CTOOL_C_DECL_ATTR_RETURNS_TWICE)) ==
                        (CTOOL_C_DECL_ATTR_NORETURN | CTOOL_C_DECL_ATTR_RETURNS_TWICE)) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE, token,
                        "function cannot be both noreturn and returns_twice");
                }
                status = cfront_type_attribute_alignment(context, existing.type,
                                                         &existing_type_alignment);
                if (status == CTOOL_OK) {
                    status = cfront_type_attribute_alignment(context, type, &new_type_alignment);
                }
                if (status == CTOOL_OK && new_type_alignment > existing_type_alignment) {
                    status = cfront_composite_type(context, type, existing.type, &composite);
                } else if (status == CTOOL_OK) {
                    status = cfront_composite_type(context, existing.type, type, &composite);
                }
                if (status == CTOOL_OK &&
                    (composite != existing.type ||
                     (semantics.attributes & ~existing.attributes) != 0u ||
                     (semantics.function_declaration_flags &
                      ~existing.function_declaration_flags) != 0u ||
                     semantics.minimum_alignment > existing.minimum_alignment ||
                     (((semantics.attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u) &&
                      ((existing.attributes & CTOOL_C_DECL_ATTR_SECTION) == 0u)) ||
                     (publishes_file_name == CTOOL_TRUE &&
                      existing.file_scope_visible == CTOOL_FALSE))) {
                    ctool_c_binding_t replacement = existing;
                    replacement.type = composite;
                    if (kind == CTOOL_C_BINDING_FUNCTION && context->prototype_scope_depth == 0u) {
                        if (context->in_function_body == CTOOL_TRUE &&
                            existing.file_scope_visible == CTOOL_TRUE) {
                            replacement.type = existing.type;
                        } else if (context->in_function_body == CTOOL_FALSE &&
                                   existing.file_scope_visible == CTOOL_FALSE) {
                            replacement.type = type;
                        }
                    }
                    if (publishes_file_name == CTOOL_TRUE) {
                        replacement.file_scope_visible = CTOOL_TRUE;
                    }
                    replacement.attributes |= semantics.attributes;
                    if ((semantics.attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u &&
                        (existing.attributes & CTOOL_C_DECL_ATTR_SECTION) == 0u) {
                        replacement.section_name = semantics.section_name;
                    }
                    replacement.function_declaration_flags |= semantics.function_declaration_flags;
                    if (semantics.minimum_alignment > replacement.minimum_alignment) {
                        replacement.minimum_alignment = semantics.minimum_alignment;
                    }
                    status = cfront_vector_replace(context, &context->bindings, existing_index,
                                                   &replacement);
                }
            }
            if (status == CTOOL_OK && compatible == CTOOL_TRUE) {
                if (binding_out != (ctool_u32 *)0) {
                    *binding_out = existing_index;
                }
                return CTOOL_OK;
            }
            if (status != CTOOL_OK) {
                if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
                    status == CTOOL_ERR_NO_MEMORY) {
                    return cfront_storage_failure(context, status);
                }
                return cfront_emit_failure(context, status, CTOOL_C_PARSE_DIAG_INTERNAL, token,
                                           "declaration type compatibility check "
                                           "failed");
            }
        }
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_REDEFINITION, token,
                                   "ordinary identifier has a conflicting "
                                   "declaration");
    }
    cfront_zero(&binding, (ctool_u32)sizeof(binding));
    binding.name = name;
    binding.kind = kind;
    binding.storage = storage;
    binding.linkage = cfront_binding_linkage(kind, storage);
    binding.file_scope_visible = publishes_file_name;
    binding.attributes = semantics.attributes;
    binding.section_name = (semantics.attributes & CTOOL_C_DECL_ATTR_SECTION) != 0u
                               ? semantics.section_name
                               : ctool_string("");
    binding.function_declaration_flags = semantics.function_declaration_flags;
    binding.minimum_alignment = semantics.minimum_alignment;
    binding.type = type;
    if (location != (const ctool_c_pp_location_t *)0 &&
        physical_location != (const ctool_c_pp_location_t *)0) {
        binding.location = *location;
        binding.physical_location = *physical_location;
    }
    binding.integer_bits = integer_bits;
    binding.integer_unsigned = integer_unsigned;
    return cfront_store_binding(context, &binding, binding_out);
}

ctool_bool cfront_find_tag_from(const cfront_context_t *context, ctool_u32 first,
                                       ctool_string_t name, ctool_c_tag_t *tag_out) {
    ctool_u32 index = context->tags.count;
    while (index > first) {
        ctool_c_tag_t tag;
        index--;
        if (cfront_vector_get(&context->tags, index, &tag) != CTOOL_OK) {
            return CTOOL_FALSE;
        }
        if (cfront_string_equal(tag.name, name) == CTOOL_TRUE) {
            if (tag_out != (ctool_c_tag_t *)0) {
                *tag_out = tag;
            }
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

ctool_bool cfront_find_tag(const cfront_context_t *context, ctool_string_t name,
                                  ctool_c_tag_t *tag_out) {
    return cfront_find_tag_from(context, 0u, name, tag_out);
}

ctool_status_t cfront_current_tag_scope_mark(const cfront_context_t *context,
                                                    ctool_u32 *mark_out) {
    cfront_block_scope_mark_t block_mark;
    if (mark_out == (ctool_u32 *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if (context->prototype_scope_depth != 0u) {
        *mark_out = context->prototype_tag_mark;
        return CTOOL_OK;
    }
    if (context->in_function_body == CTOOL_FALSE) {
        *mark_out = 0u;
        return CTOOL_OK;
    }
    if (context->block_scope_marks.count == 0u ||
        cfront_vector_get(&context->block_scope_marks, context->block_scope_marks.count - 1u,
                          &block_mark) != CTOOL_OK) {
        return CTOOL_ERR_INTERNAL;
    }
    *mark_out = block_mark.tag_mark;
    return CTOOL_OK;
}

ctool_status_t cfront_validate_block_tag_specifier(cfront_context_t *context,
                                                          const cfront_specifiers_t *specifiers) {
    ctool_c_type_node_t tag_type;
    ctool_u32 tag_base;
    ctool_u32 tag_qualifiers;
    ctool_status_t status;
    if (specifiers->block_tag_specifier_token == (const ctool_c_pp_token_t *)0) {
        return CTOOL_OK;
    }
    status =
        cfront_underlying_type(context, specifiers->type, &tag_base, &tag_qualifiers, &tag_type);
    (void)tag_base;
    (void)tag_qualifiers;
    if (status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   specifiers->block_tag_specifier_token,
                                   "block tag type is unavailable");
    }
    if (tag_type.kind == CTOOL_C_TYPE_ENUM) {
        return CTOOL_OK;
    }
    return tag_type.kind == CTOOL_C_TYPE_RECORD ? CTOOL_OK : CTOOL_ERR_INTERNAL;
}

ctool_status_t cfront_append_tag(cfront_context_t *context, ctool_string_t name,
                                        ctool_u32 type, const ctool_c_pp_token_t *token) {
    ctool_c_tag_t tag;
    cfront_zero(&tag, (ctool_u32)sizeof(tag));
    tag.name = name;
    tag.type = type;
    tag.location = token->location;
    tag.physical_location = token->physical_location;
    return cfront_vector_append(&context->tags, &tag, (ctool_u32 *)0);
}
