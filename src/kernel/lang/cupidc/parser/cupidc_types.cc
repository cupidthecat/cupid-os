/**
 * @file cupidc_types.cc
 * @brief Parse type names and compute record, array and pointer layouts.
 *
 * Declarators extend a base type with pointer qualifiers and array dimensions.
 * Record fields use the same size and alignment rules.
 */

#include "cupidc_types.h"
#include "cupidc_callbacks.h"
#include "cupidc_machine.h"
#include "cupidc_parser.h"
#include "string.h"

int cc_is_type_prefix(cc_token_type_t t) {
    return t == CC_TOK_CONST || t == CC_TOK_UNSIGNED || t == CC_TOK_SIGNED || t == CC_TOK_LONG ||
           t == CC_TOK_SHORT || t == CC_TOK_VOLATILE || t == CC_TOK_REG || t == CC_TOK_NOREG ||
           t == CC_TOK_EXTERN || t == CC_TOK_INLINE || t == CC_TOK_REGISTER ||
           t == CC_TOK_RESTRICT || t == CC_TOK_STATIC || t == CC_TOK_ATTRIBUTE;
}

static int cc_is_concrete_type(cc_token_type_t t) {
    return t == CC_TOK_INT || t == CC_TOK_CHAR || t == CC_TOK_VOID || t == CC_TOK_U0 ||
           t == CC_TOK_U8 || t == CC_TOK_U16 || t == CC_TOK_U32 || t == CC_TOK_U64 ||
           t == CC_TOK_I8 || t == CC_TOK_I16 || t == CC_TOK_I32 || t == CC_TOK_I64 ||
           t == CC_TOK_FLOAT || t == CC_TOK_DOUBLE || t == CC_TOK_FLOAT4 || t == CC_TOK_DOUBLE2 ||
           t == CC_TOK_STRUCT || t == CC_TOK_BOOL;
}

static int cc_is_type(cc_token_type_t t) {
    return cc_is_concrete_type(t) || cc_is_type_prefix(t);
}

static cc_type_t cc_find_typedef(cc_state_t *cc, const char *name) {
    int i;
    for (i = 0; i < cc->typedef_count; i++) {
        if (strcmp(cc->typedef_names[i], name) == 0) {
            return cc->typedef_types[i];
        }
    }
    return (cc_type_t)-1;
}

static int cc_find_typedef_index(cc_state_t *cc, const char *name) {
    int i;
    for (i = 0; i < cc->typedef_count; i++) {
        if (strcmp(cc->typedef_names[i], name) == 0)
            return i;
    }
    return -1;
}

static int cc_find_typedef_struct_index(cc_state_t *cc, const char *name) {
    int i;
    for (i = 0; i < cc->typedef_count; i++) {
        if (strcmp(cc->typedef_names[i], name) == 0)
            return cc->typedef_struct_indices[i];
    }
    return -1;
}

static int cc_find_typedef_array_count(cc_state_t *cc, const char *name) {
    int i;
    for (i = 0; i < cc->typedef_count; i++) {
        if (strcmp(cc->typedef_names[i], name) == 0)
            return cc->typedef_array_counts[i];
    }
    return 0;
}

static uint32_t cc_find_typedef_const_qualifiers(cc_state_t *cc, const char *name) {
    int i;
    for (i = 0; i < cc->typedef_count; i++) {
        if (strcmp(cc->typedef_names[i], name) == 0)
            return cc->typedef_const_qualifiers[i];
    }
    return 0;
}

void cc_add_typedef_alias(cc_state_t *cc, const char *name, cc_type_t type, int struct_index,
                          int array_count, uint32_t const_qualifiers) {
    if (cc->typedef_count >= CC_MAX_TYPEDEFS) {
        cc_error(cc, "too many typedef aliases");
        return;
    }

    int name_index = 0;
    while (name[name_index] && name_index < CC_MAX_IDENT - 1) {
        cc->typedef_names[cc->typedef_count][name_index] = name[name_index];
        name_index++;
    }
    cc->typedef_names[cc->typedef_count][name_index] = '\0';
    cc->typedef_types[cc->typedef_count] = type;
    cc->typedef_struct_indices[cc->typedef_count] = struct_index;
    cc->typedef_array_counts[cc->typedef_count] = array_count;
    cc->typedef_const_qualifiers[cc->typedef_count] = const_qualifiers;
    cc->typedef_function_pointer_signature_valid[cc->typedef_count] = 0;
    cc->typedef_function_pointer_return_types[cc->typedef_count] = TYPE_VOID;
    cc->typedef_function_pointer_return_struct_indices[cc->typedef_count] = -1;
    cc->typedef_function_pointer_return_const_qualifiers[cc->typedef_count] = 0;
    cc->typedef_function_pointer_param_counts[cc->typedef_count] = 0;
    memset(cc->typedef_function_pointer_param_types[cc->typedef_count], 0,
           sizeof(cc->typedef_function_pointer_param_types[cc->typedef_count]));
    memset(cc->typedef_function_pointer_param_struct_indices[cc->typedef_count], -1,
           sizeof(cc->typedef_function_pointer_param_struct_indices[cc->typedef_count]));
    cc->typedef_function_pointer_has_param_types[cc->typedef_count] = 0;
    cc->typedef_function_pointer_is_variadic[cc->typedef_count] = 0;
    cc->typedef_count++;
}

static int cc_find_struct(cc_state_t *cc, const char *name);

int cc_is_type_or_typedef(cc_state_t *cc, cc_token_t tok) {
    return cc_is_type(tok.type) ||
           (tok.type == CC_TOK_IDENT &&
            ((int)cc_find_typedef(cc, tok.text) >= 0 || cc_find_struct(cc, tok.text) >= 0));
}

int cc_last_type_function_pointer_signature_handle(cc_state_t *cc, cc_type_t type) {
    if (type != TYPE_FUNC_PTR || cc->declarator.typedef_index < 0 ||
        cc->declarator.typedef_index >= cc->typedef_count ||
        !cc->typedef_function_pointer_signature_valid[cc->declarator.typedef_index])
        return -1;
    return cc->declarator.typedef_index;
}

int cc_parse_record_field_declarator(cc_state_t *cc, cc_type_t *field_type, int *field_struct_index,
                                     int *field_array_count, cc_token_t *field_name,
                                     int *signature_handle, uint32_t *field_qualifiers) {
    if (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
        if (!cc_parse_raw_function_pointer_field(cc, *field_type, *field_struct_index,
                                                 *field_array_count, field_name, signature_handle,
                                                 field_qualifiers))
            return 0;
        *field_type = TYPE_FUNC_PTR;
        *field_struct_index = -1;
        *field_array_count = 0;
        return 1;
    }

    *field_name = cc_next(cc);
    if (field_name->type != CC_TOK_IDENT) {
        cc_error(cc, "expected field name");
        return 0;
    }
    return 1;
}

void cc_retain_field_function_pointer_signature(cc_field_t *field, int signature_handle) {
    field->function_pointer_signature_handle = signature_handle;
}

int cc_is_object_pointer_type(cc_type_t type) {
    return type == TYPE_PTR || type == TYPE_INT_PTR || type == TYPE_UINT_PTR ||
           type == TYPE_SHORT_PTR || type == TYPE_USHORT_PTR || type == TYPE_CHAR_PTR ||
           type == TYPE_STRUCT_PTR || type == TYPE_FLOAT_PTR || type == TYPE_DOUBLE_PTR ||
           cc_is_wide_pointer_type(type);
}

uint32_t cc_pointer_result_qualifiers(cc_type_t type, uint32_t qualifiers) {
    return cc_is_object_pointer_type(type) ? qualifiers & ~CC_CONST_OBJECT : 0;
}

cc_type_t cc_pointed_object_type(cc_type_t type) {
    if (type == TYPE_I64_PTR)
        return TYPE_I64;
    if (type == TYPE_U64_PTR)
        return TYPE_U64;
    if (type == TYPE_SHORT_PTR)
        return TYPE_SHORT;
    if (type == TYPE_USHORT_PTR)
        return TYPE_USHORT;
    if (type == TYPE_CHAR_PTR)
        return TYPE_CHAR;
    if (type == TYPE_STRUCT_PTR)
        return TYPE_STRUCT;
    if (type == TYPE_FLOAT_PTR)
        return TYPE_FLOAT;
    if (type == TYPE_DOUBLE_PTR)
        return TYPE_DOUBLE;
    if (type == TYPE_UINT_PTR)
        return TYPE_UINT;
    if (type == TYPE_INT_PTR || type == TYPE_PTR || type == TYPE_FUNC_PTR)
        return TYPE_INT;
    return TYPE_VOID;
}

cc_type_t cc_object_pointer_type(cc_type_t type) {
    if (type == TYPE_I64)
        return TYPE_I64_PTR;
    if (type == TYPE_U64)
        return TYPE_U64_PTR;
    if (type == TYPE_SHORT)
        return TYPE_SHORT_PTR;
    if (type == TYPE_USHORT)
        return TYPE_USHORT_PTR;
    if (type == TYPE_CHAR)
        return TYPE_CHAR_PTR;
    if (type == TYPE_STRUCT)
        return TYPE_STRUCT_PTR;
    if (type == TYPE_FLOAT)
        return TYPE_FLOAT_PTR;
    if (type == TYPE_DOUBLE)
        return TYPE_DOUBLE_PTR;
    if (type == TYPE_UINT)
        return TYPE_UINT_PTR;
    if (type == TYPE_INT)
        return TYPE_INT_PTR;
    return TYPE_PTR;
}

cc_type_t cc_apply_pointer_declarator(cc_state_t *cc, cc_type_t base, int pointer_depth) {
    if (pointer_depth <= 0)
        return base;
    if (base == TYPE_FLOAT4 || base == TYPE_DOUBLE2) {
        cc_error(cc, "SIMD pointer types are not supported");
        return TYPE_PTR;
    }
    if (pointer_depth == 1)
        return cc_object_pointer_type(base);
    if (base == TYPE_FLOAT || base == TYPE_DOUBLE) {
        cc_error(cc, "floating pointer depth greater than one is not supported");
        return TYPE_PTR;
    }
    return TYPE_PTR;
}

static cc_type_t cc_decay_array_parameter_type(cc_state_t *cc, cc_type_t element_type) {
    if (element_type == TYPE_FLOAT4 || element_type == TYPE_DOUBLE2) {
        cc_error(cc, "SIMD array parameters are not supported");
        return TYPE_PTR;
    }
    return cc_object_pointer_type(element_type);
}

cc_type_t cc_adjust_array_parameter_declarator(cc_state_t *cc, cc_type_t element_type,
                                               int typedef_array_count) {
    if (typedef_array_count > 0) {
        if (cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
            cc_error(cc, "pointer to typedef array is not supported");
            return TYPE_PTR;
        }
        return cc_decay_array_parameter_type(cc, element_type);
    }
    if (cc_lex_peek_type(cc) != CC_TOK_LBRACK)
        return element_type;

    cc_advance(cc);
    if (cc_lex_peek_type(cc) != CC_TOK_RBRACK) {
        int32_t ignored_count;
        cc_parse_const_int_expr(cc, &ignored_count);
    }
    cc_expect(cc, CC_TOK_RBRACK);
    return cc_decay_array_parameter_type(cc, element_type);
}

static int cc_find_struct(cc_state_t *cc, const char *name) {
    for (int i = 0; i < cc->struct_count; i++) {
        if (strcmp(cc->structs[i].name, name) == 0)
            return i;
    }
    return -1;
}

int cc_get_or_add_struct_tag(cc_state_t *cc, const char *name) {
    int si = cc_find_struct(cc, name);
    if (si >= 0)
        return si;

    if (cc->struct_count >= CC_MAX_STRUCTS) {
        cc_error(cc, "too many struct definitions");
        return -1;
    }

    si = cc->struct_count++;
    cc_struct_def_t *sd = &cc->structs[si];
    memset(sd, 0, sizeof(*sd));
    int i = 0;
    while (name[i] && i < CC_MAX_IDENT - 1) {
        sd->name[i] = name[i];
        i++;
    }
    sd->name[i] = '\0';
    sd->align = 4;
    sd->is_complete = 0;
    return si;
}

int cc_struct_is_complete(cc_state_t *cc, int struct_index) {
    return struct_index >= 0 && struct_index < cc->struct_count &&
           cc->structs[struct_index].is_complete;
}

cc_field_t *cc_find_field(cc_state_t *cc, int struct_index, const char *name) {
    if (struct_index < 0 || struct_index >= cc->struct_count)
        return NULL;
    cc_struct_def_t *sd = &cc->structs[struct_index];
    for (int i = 0; i < sd->field_count; i++) {
        if (strcmp(sd->fields[i].name, name) == 0)
            return &sd->fields[i];
    }
    return NULL;
}

void cc_make_method_symbol(char *out, const char *class_name, const char *method_name) {
    int i = 0;
    int j = 0;
    while (class_name[i] && j < CC_MAX_IDENT - 1) {
        out[j++] = class_name[i++];
    }
    if (j < CC_MAX_IDENT - 1)
        out[j++] = '_';
    i = 0;
    while (method_name[i] && j < CC_MAX_IDENT - 1) {
        out[j++] = method_name[i++];
    }
    out[j] = '\0';
}

/* Forward declarations needed by the struct-body path inside cc_parse_type.
 * The helpers are defined further down. */

int cc_checked_record_field_layout(cc_state_t *cc, int32_t current_size, int32_t field_size,
                                   int32_t field_align, int32_t *field_offset, int32_t *next_size) {
    /* Every record allocation is rounded to a four-byte boundary. Keep the
     * unrounded size inside the range where that final alignment is safe. */
    const int32_t max_size = 0x7ffffffc;
    if (current_size < 0 || field_size < 0 || field_align <= 0) {
        cc_error(cc, "record field size is invalid");
        return 0;
    }
    int32_t remainder = current_size % field_align;
    int32_t padding = remainder == 0 ? 0 : field_align - remainder;
    if (current_size > max_size - padding) {
        cc_error(cc, "record size overflow");
        return 0;
    }
    int32_t aligned_size = current_size + padding;
    if (field_size > max_size - aligned_size) {
        cc_error(cc, "record size overflow");
        return 0;
    }
    *field_offset = aligned_size;
    *next_size = aligned_size + field_size;
    return 1;
}

static void cc_discard_array_declarator_suffixes(cc_state_t *cc) {
    while (cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
        cc_advance(cc);
        while (cc_lex_peek_type(cc) != CC_TOK_RBRACK && cc_lex_peek_type(cc) != CC_TOK_EOF)
            cc_advance(cc);
        if (cc_lex_peek_type(cc) == CC_TOK_RBRACK)
            cc_advance(cc);
    }
}

int cc_parse_typedef_array_declarator(cc_state_t *cc, cc_type_t element_type, int struct_index,
                                      int inherited_count, int *array_count) {
    *array_count = inherited_count;
    if (cc_lex_peek_type(cc) != CC_TOK_LBRACK)
        return 1;
    if (inherited_count > 0) {
        cc_error(cc, "multidimensional typedef arrays are not supported");
        cc_discard_array_declarator_suffixes(cc);
        return 0;
    }

    cc_advance(cc);
    if (cc_lex_peek_type(cc) == CC_TOK_RBRACK) {
        cc_advance(cc);
        cc_error(cc, "typedef array size is required");
        return 0;
    }
    int32_t count;
    if (!cc_parse_const_int_expr(cc, &count)) {
        cc_error(cc, "expected array size");
        return 0;
    }
    if (!cc_expect(cc, CC_TOK_RBRACK))
        return 0;
    if (count <= 0) {
        cc_error(cc, "array size must be positive");
        return 0;
    }
    if (cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
        cc_error(cc, "multidimensional typedef arrays are not supported");
        cc_discard_array_declarator_suffixes(cc);
        return 0;
    }
    if (element_type == TYPE_STRUCT && !cc_struct_is_complete(cc, struct_index)) {
        cc_error(cc, "array of incomplete struct type");
        return 0;
    }
    int32_t element_size = cc_type_size(cc, element_type, struct_index);
    int32_t total_size;
    if (element_size <= 0) {
        cc_error(cc, "invalid array element type");
        return 0;
    }
    if (!cc_checked_array_bytes(cc, count, element_size, &total_size))
        return 0;
    *array_count = count;
    return 1;
}

/* Parse a struct body after its opening brace. Both anonymous and tagged
 * typedef declarations use this path so their layout and diagnostics agree. */
static int cc_parse_struct_body(cc_state_t *cc, int struct_index) {
    if (struct_index < 0 || struct_index >= cc->struct_count)
        return 0;
    cc_struct_def_t *sd = &cc->structs[struct_index];
    if (sd->is_complete) {
        cc_error(cc, "redefinition of struct");
        return 0;
    }

    sd->field_count = 0;
    sd->total_size = 0;
    sd->align = 1;
    sd->is_complete = 0;
    int32_t field_offset = 0;
    int32_t struct_align = 1;
    while (!cc->error && cc_lex_peek_type(cc) != CC_TOK_RBRACE &&
           cc_lex_peek_type(cc) != CC_TOK_EOF) {
        if (sd->field_count >= CC_MAX_FIELDS) {
            cc_error(cc, "too many fields in struct");
            return 0;
        }
        cc_type_t field_type = cc_parse_type(cc);
        int field_struct_index = cc->declarator.struct_index;
        int field_array_count = cc->declarator.array_count;
        uint32_t field_const_qualifiers = cc->declarator.const_qualifiers;
        int field_function_pointer_signature_handle =
            cc_last_type_function_pointer_signature_handle(cc, field_type);
        cc_token_t field_name;
        if (!cc_parse_record_field_declarator(
                cc, &field_type, &field_struct_index, &field_array_count, &field_name,
                &field_function_pointer_signature_handle, &field_const_qualifiers))
            return 0;

        cc_field_t *field = &sd->fields[sd->field_count++];
        int name_index = 0;
        while (field_name.text[name_index] && name_index < CC_MAX_IDENT - 1) {
            field->name[name_index] = field_name.text[name_index];
            name_index++;
        }
        field->name[name_index] = '\0';
        field->type = field_type;
        field->struct_index = field_struct_index;
        field->array_count = field_array_count;
        field->const_qualifiers = field_const_qualifiers;
        if (cc_lex_peek_type(cc) == CC_TOK_LBRACK) {
            if (field_array_count > 0) {
                cc_error(cc, "array declarator after typedef array is not supported");
                return 0;
            }
            cc_advance(cc);
            int32_t array_count;
            if (!cc_parse_const_int_expr(cc, &array_count)) {
                cc_error(cc, "expected array size");
                return 0;
            }
            if (array_count <= 0) {
                cc_error(cc, "array size must be positive");
                return 0;
            }
            field->array_count = array_count;
            if (!cc_expect(cc, CC_TOK_RBRACK))
                return 0;
        }
        cc_retain_field_function_pointer_signature(field, field_function_pointer_signature_handle);
        if (field_type == TYPE_STRUCT && !cc_struct_is_complete(cc, field_struct_index)) {
            cc_error(cc, "field has incomplete struct type");
            return 0;
        }
        if (field->array_count > 0 && (field_type == TYPE_FLOAT4 || field_type == TYPE_DOUBLE2)) {
            cc_error(cc, "SIMD struct field arrays are not supported");
            return 0;
        }

        int32_t element_size = cc_type_size(cc, field_type, field_struct_index);
        int32_t field_align = cc_type_align(cc, field_type, field_struct_index);
        int32_t field_size = element_size;
        if (field->array_count > 0 &&
            !cc_checked_array_bytes(cc, field->array_count, element_size, &field_size))
            return 0;
        int32_t next_field_offset;
        if (!cc_checked_record_field_layout(cc, field_offset, field_size, field_align,
                                            &field->offset, &next_field_offset))
            return 0;
        field_offset = next_field_offset;
        if (field_align > struct_align)
            struct_align = field_align;
        if (!cc_expect(cc, CC_TOK_SEMICOLON))
            return 0;
    }

    if (!cc_expect(cc, CC_TOK_RBRACE))
        return 0;
    int32_t final_offset;
    int32_t final_size;
    if (!cc_checked_record_field_layout(cc, field_offset, 0, struct_align, &final_offset,
                                        &final_size))
        return 0;
    sd->align = struct_align;
    sd->total_size = final_size;
    sd->is_complete = 1;
    return 1;
}

uint32_t cc_parse_pointer_qualifiers(cc_state_t *cc) {
    uint32_t qualifiers = 0;
    cc_token_type_t token = cc_lex_peek_type(cc);
    while (cc_is_type_prefix(token)) {
        if (token == CC_TOK_ATTRIBUTE) {
            cc_skip_attributes(cc);
        } else {
            if (token == CC_TOK_CONST)
                qualifiers |= CC_CONST_OBJECT;
            cc_advance(cc);
        }
        token = cc_lex_peek_type(cc);
    }
    return qualifiers;
}

cc_type_t cc_parse_type(cc_state_t *cc) {
    cc_token_t tok = cc_next(cc);
    cc_type_t base;
    uint32_t base_qualifiers = 0;
    int saw_signed = 0;
    int saw_unsigned = 0;
    int saw_short = 0;
    int saw_long = 0;
    cc->declarator.struct_index = -1;
    cc->declarator.base = TYPE_INT;
    cc->declarator.pointer_depth = 0;
    cc->declarator.array_count = 0;
    cc->declarator.const_qualifiers = 0;
    cc->declarator.base_const_qualifiers = 0;
    cc->declarator.typedef_index = -1;

    /* Accept storage classes, qualifiers, and width modifiers around the base type. */
    while (cc_is_type_prefix(tok.type)) {
        if (tok.type == CC_TOK_ATTRIBUTE) {
            cc->has_peek = 1;
            cc->peek_buf = tok;
            cc_skip_attributes(cc);
            tok = cc_next(cc);
            continue;
        }
        if (tok.type == CC_TOK_SHORT) {
            if (saw_short) {
                cc_error(cc, "short specifier may appear only once");
                return TYPE_INT;
            }
            saw_short = 1;
        } else if (tok.type == CC_TOK_LONG) {
            saw_long++;
            if (saw_long > 2) {
                cc_error(cc, "long specifier may appear at most twice");
                return TYPE_INT;
            }
        }
        if (tok.type == CC_TOK_CONST)
            base_qualifiers |= CC_CONST_OBJECT;
        else if (tok.type == CC_TOK_SIGNED)
            saw_signed = 1;
        else if (tok.type == CC_TOK_UNSIGNED)
            saw_unsigned = 1;
        if (saw_signed && saw_unsigned) {
            cc_error(cc, "type cannot be both signed and unsigned");
            return TYPE_INT;
        }
        if (tok.type == CC_TOK_LONG || tok.type == CC_TOK_SHORT || tok.type == CC_TOK_SIGNED ||
            tok.type == CC_TOK_UNSIGNED) {
            cc_token_type_t nt = cc_lex_peek_type(cc);
            if (!cc_is_concrete_type(nt) && !cc_is_type_prefix(nt)) {
                base = TYPE_INT;
                goto have_base;
            }
        }
        tok = cc_next(cc);
    }

    switch (tok.type) {
        case CC_TOK_INT:
            base = TYPE_INT;
            break;
        case CC_TOK_CHAR:
            base = TYPE_CHAR;
            break;
        case CC_TOK_VOID:
            base = TYPE_VOID;
            break;
        case CC_TOK_U0:
            base = TYPE_U0;
            break;
        case CC_TOK_U8:
            base = TYPE_U8;
            break;
        case CC_TOK_U16:
            base = TYPE_U16;
            break;
        case CC_TOK_U32:
            base = TYPE_U32;
            break;
        case CC_TOK_U64:
            base = TYPE_U64;
            break;
        case CC_TOK_I8:
            base = TYPE_I8;
            break;
        case CC_TOK_I16:
            base = TYPE_I16;
            break;
        case CC_TOK_I32:
            base = TYPE_I32;
            break;
        case CC_TOK_I64:
            base = TYPE_I64;
            break;
        case CC_TOK_BOOL:
            base = TYPE_BOOL;
            break; /* Bool/bool is alias for int */
        case CC_TOK_FLOAT:
            base = TYPE_FLOAT;
            break;
        case CC_TOK_DOUBLE:
            base = TYPE_DOUBLE;
            break;
        case CC_TOK_FLOAT4:
            base = TYPE_FLOAT4;
            break;
        case CC_TOK_DOUBLE2:
            base = TYPE_DOUBLE2;
            break;
        case CC_TOK_IDENT: {
            /* Check if this is a typedef alias */
            cc_type_t td = cc_find_typedef(cc, tok.text);
            if ((int)td >= 0) {
                cc->declarator.typedef_index = cc_find_typedef_index(cc, tok.text);
                cc->declarator.struct_index = cc_find_typedef_struct_index(cc, tok.text);
                cc->declarator.array_count = cc_find_typedef_array_count(cc, tok.text);
                base_qualifiers |= cc_find_typedef_const_qualifiers(cc, tok.text);
                base = td;
                break;
            }
            {
                int si = cc_find_struct(cc, tok.text);
                if (si >= 0) {
                    cc->declarator.struct_index = si;
                    base = TYPE_STRUCT;
                    break;
                }
            }
            cc_error(cc, "expected type");
            return TYPE_INT;
        }
        case CC_TOK_STRUCT: {
            cc_token_t name_tok = cc_next(cc);
            /* Anonymous struct: `struct { fields }` - typically used inside
             * `typedef struct { ... } Name;`. Generate a synthetic tag and
             * parse the body inline so the alias machinery sees a complete
             * TYPE_STRUCT. Each anon struct gets a unique name via a static
             * counter so multiple anonymous structs don't collide.*/
            if (name_tok.type == CC_TOK_LBRACE) {
                static int anon_counter = 0;
                char anon_name[32];
                const char *prefix = "__anon_struct_";
                int ai = 0;
                while (prefix[ai] && ai < 24) {
                    anon_name[ai] = prefix[ai];
                    ai++;
                }
                int n_local = anon_counter++;
                char digits[12];
                int dn = 0;
                if (n_local == 0)
                    digits[dn++] = '0';
                else {
                    char rev[12];
                    int rn = 0;
                    while (n_local > 0 && rn < 11) {
                        rev[rn++] = (char)('0' + (n_local % 10));
                        n_local /= 10;
                    }
                    while (rn > 0)
                        digits[dn++] = rev[--rn];
                }
                for (int k = 0; k < dn && ai < 31; k++)
                    anon_name[ai++] = digits[k];
                anon_name[ai] = 0;
                int si = cc_get_or_add_struct_tag(cc, anon_name);
                if (si < 0)
                    return TYPE_INT;
                if (!cc_parse_struct_body(cc, si))
                    return TYPE_INT;
                cc->declarator.struct_index = si;
                cc->declarator.array_count = 0;
                base = TYPE_STRUCT;
                break;
            }
            if (name_tok.type != CC_TOK_IDENT) {
                cc_error(cc, "expected struct name");
                return TYPE_INT;
            }
            int si = cc_get_or_add_struct_tag(cc, name_tok.text);
            if (si < 0)
                return TYPE_INT;
            if (cc_lex_peek_type(cc) == CC_TOK_LBRACE) {
                cc_advance(cc);
                if (!cc_parse_struct_body(cc, si))
                    return TYPE_INT;
            }
            cc->declarator.struct_index = si;
            cc->declarator.array_count = 0;
            base = TYPE_STRUCT;
            break;
        }
        default:
            cc_error(cc, "expected type");
            return TYPE_INT;
    }

have_base:
    /* Allow trailing qualifiers after base type (e.g. char const *). */
    while (cc_is_type_prefix(cc_lex_peek_type(cc))) {
        cc_token_type_t prefix = cc_lex_peek_type(cc);
        if (prefix == CC_TOK_SHORT) {
            if (saw_short) {
                cc_error(cc, "short specifier may appear only once");
                return TYPE_INT;
            }
            saw_short = 1;
        } else if (prefix == CC_TOK_LONG) {
            saw_long++;
            if (saw_long > 2) {
                cc_error(cc, "long specifier may appear at most twice");
                return TYPE_INT;
            }
        }
        if (prefix == CC_TOK_CONST)
            base_qualifiers |= CC_CONST_OBJECT;
        else if (prefix == CC_TOK_SIGNED)
            saw_signed = 1;
        else if (prefix == CC_TOK_UNSIGNED)
            saw_unsigned = 1;
        if (saw_signed && saw_unsigned) {
            cc_error(cc, "type cannot be both signed and unsigned");
            return TYPE_INT;
        }
        if (prefix == CC_TOK_ATTRIBUTE)
            cc_skip_attributes(cc);
        else
            cc_advance(cc);
    }

    if (saw_short) {
        if (saw_long || (base != TYPE_INT && base != TYPE_UINT)) {
            cc_error(cc, "short requires an integer type without long");
            return TYPE_INT;
        }
        base = saw_unsigned ? TYPE_USHORT : TYPE_SHORT;
    }
    if (saw_long == 2) {
        if (base != TYPE_INT && base != TYPE_UINT) {
            cc_error(cc, "long long requires an integer base type");
            return TYPE_INT;
        }
        base = base == TYPE_UINT ? TYPE_U64 : TYPE_I64;
    }
    if (saw_unsigned) {
        if (base == TYPE_I64)
            base = TYPE_U64;
        else if (base == TYPE_SHORT)
            base = TYPE_USHORT;
        else if (base == TYPE_INT)
            base = TYPE_UINT;
        else if (base != TYPE_UINT && base != TYPE_U64 && base != TYPE_CHAR &&
                 base != TYPE_USHORT) {
            cc_error(cc, "unsigned requires an integer type");
            return TYPE_INT;
        }
    }

    cc->declarator.base = base;
    cc->declarator.base_const_qualifiers = base_qualifiers;
    cc->declarator.const_qualifiers = base_qualifiers;

    /* Pointer depth support: T*, T**, ... */
    int pointer_depth = 0;
    while (cc_lex_peek_type(cc) == CC_TOK_STAR) {
        cc_advance(cc);
        pointer_depth++;
        cc->declarator.const_qualifiers =
            (cc->declarator.const_qualifiers << 1) | cc_parse_pointer_qualifiers(cc);
    }
    cc->declarator.pointer_depth = pointer_depth;
    if (pointer_depth > 0 && cc->declarator.array_count > 0) {
        cc_error(cc, "pointer to typedef array is not supported");
        return TYPE_PTR;
    }
    return cc_apply_pointer_declarator(cc, base, pointer_depth);
}

int32_t cc_align_up(int32_t value, int32_t align) {
    if (align <= 1)
        return value;
    return (value + align - 1) & ~(align - 1);
}

int32_t cc_type_align(cc_state_t *cc, cc_type_t type, int struct_index) {
    switch (type) {
        case TYPE_SHORT:
        case TYPE_USHORT:
            return 2;
        case TYPE_CHAR:
            return 1;
        case TYPE_STRUCT:
            if (struct_index >= 0 && struct_index < cc->struct_count &&
                cc->structs[struct_index].align > 0)
                return cc->structs[struct_index].align;
            return 4;
        default:
            return 4;
    }
}

int32_t cc_type_size(cc_state_t *cc, cc_type_t type, int struct_index) {
    switch (type) {
        case TYPE_SHORT:
        case TYPE_USHORT:
            return 2;
        case TYPE_CHAR:
            return 1;
        case TYPE_VOID:
            return 0;
        case TYPE_STRUCT:
            if (struct_index >= 0 && struct_index < cc->struct_count)
                return cc->structs[struct_index].total_size;
            return 0;
        case TYPE_FLOAT:
            return 4;
        case TYPE_DOUBLE:
        case TYPE_I64:
        case TYPE_U64:
            return 8;
        case TYPE_FLOAT4:
            return 16;
        case TYPE_DOUBLE2:
            return 16;
        default:
            return 4;
    }
}

/* Keep every array byte calculation inside signed parser limits before the
 * result is aligned or subtracted from a frame offset. The reserve helpers
 * can reject a large positive request, but they cannot recognize a product
 * that already wrapped back to a small value. */
int cc_checked_array_bytes(cc_state_t *cc, int32_t count, int32_t stride, int32_t *out) {
    const int32_t max_aligned_bytes = 0x7ffffffc;
    if (count <= 0 || stride <= 0) {
        cc_error(cc, "array size must be positive");
        return 0;
    }
    if (count > max_aligned_bytes / stride) {
        cc_error(cc, "array allocation size overflow");
        return 0;
    }
    *out = count * stride;
    return 1;
}

int cc_reserve_local_frame(cc_state_t *cc, int32_t bytes, int32_t align, int32_t *out_offset) {
    /* Function epilogues round the final frame to 16 bytes. This ceiling keeps
     * that last addition in range as locals accumulate. */
    const int32_t max_frame_bytes = 0x7ffffff0;
    if (bytes < 0 || align <= 0 || cc->local_offset > 0) {
        cc_error(cc, "local frame allocation is invalid");
        return 0;
    }
    if (bytes == 0) {
        *out_offset = cc->local_offset;
        return 1;
    }
    int32_t used = 0 - cc->local_offset;
    int32_t remainder = used % align;
    int32_t padding = remainder == 0 ? 0 : align - remainder;
    if (used > max_frame_bytes - padding) {
        cc_error(cc, "local frame size overflow");
        return 0;
    }
    int32_t aligned_used = used + padding;
    if (bytes > max_frame_bytes - aligned_used) {
        cc_error(cc, "local frame size overflow");
        return 0;
    }
    cc->local_offset = 0 - (aligned_used + bytes);
    if (cc->local_offset < cc->max_local_offset)
        cc->max_local_offset = cc->local_offset;
    *out_offset = cc->local_offset;
    return 1;
}

int32_t cc_sizeof_symbol_deref(cc_state_t *cc, cc_symbol_t *sym, int deref_count) {
    cc_type_t type = sym->type;
    cc_type_t array_elem_type = sym->array_elem_type;
    int struct_index = sym->struct_index;
    int elem_size = sym->array_elem_size;
    int dim2 = sym->array_dim2;
    int array_rank = sym->array_rank;
    int is_array = sym->is_array;

    int i;
    for (i = 0; i < deref_count; i++) {
        int last = (i == deref_count - 1);

        if (is_array) {
            if (array_elem_type == TYPE_FLOAT || array_elem_type == TYPE_DOUBLE ||
                array_elem_type == TYPE_FLOAT4 || array_elem_type == TYPE_DOUBLE2 ||
                cc_is_wide_integer_type(array_elem_type)) {
                int scalar_size = cc_type_size(cc, array_elem_type, -1);
                if (last)
                    return elem_size > 0 ? elem_size : scalar_size;
                if (array_rank > 1) {
                    elem_size = array_rank > 2 ? dim2 : scalar_size;
                    dim2 = 0;
                    array_rank--;
                    continue;
                }
                type = array_elem_type;
                is_array = 0;
                continue;
            }
            if (type == TYPE_STRUCT_PTR) {
                if (last)
                    return cc_type_size(cc, TYPE_STRUCT, struct_index);
                type = TYPE_STRUCT;
                is_array = 0;
                continue;
            }
            if (type == TYPE_CHAR_PTR) {
                if (last)
                    return elem_size > 0 ? elem_size : 1;
                if (array_rank > 1) {
                    elem_size = array_rank > 2 ? dim2 : 1;
                    dim2 = 0;
                    array_rank--;
                    continue;
                }
                type = TYPE_CHAR;
                is_array = 0;
                continue;
            }
            if (type == TYPE_INT_PTR) {
                if (last)
                    return elem_size > 0 ? elem_size : 4;
                if (array_rank > 1) {
                    elem_size = array_rank > 2 ? dim2 : 4;
                    dim2 = 0;
                    array_rank--;
                    continue;
                }
                type = TYPE_INT;
                is_array = 0;
                continue;
            }
            if (type == TYPE_UINT_PTR || type == TYPE_SHORT_PTR || type == TYPE_USHORT_PTR) {
                cc_type_t scalar_type = cc_pointed_object_type(type);
                int scalar_size = cc_type_size(cc, scalar_type, -1);
                if (last)
                    return elem_size > 0 ? elem_size : scalar_size;
                if (array_rank > 1) {
                    elem_size = array_rank > 2 ? dim2 : scalar_size;
                    dim2 = 0;
                    array_rank--;
                    continue;
                }
                type = scalar_type;
                is_array = 0;
                continue;
            }
        }

        if (type == TYPE_STRUCT_PTR) {
            if (last)
                return cc_type_size(cc, TYPE_STRUCT, struct_index);
            type = TYPE_STRUCT;
            continue;
        }
        if (type == TYPE_CHAR_PTR) {
            if (last)
                return 1;
            type = TYPE_CHAR;
            continue;
        }
        if (type == TYPE_INT_PTR || type == TYPE_UINT_PTR || type == TYPE_PTR ||
            type == TYPE_FUNC_PTR) {
            if (last)
                return 4;
            type = type == TYPE_UINT_PTR ? TYPE_UINT : TYPE_INT;
            continue;
        }
        if (type == TYPE_SHORT_PTR || type == TYPE_USHORT_PTR || type == TYPE_FLOAT_PTR ||
            type == TYPE_DOUBLE_PTR || cc_is_wide_pointer_type(type)) {
            if (last)
                return cc_type_size(cc, cc_pointed_object_type(type), -1);
            type = cc_pointed_object_type(type);
            continue;
        }

        /* Non-pointer dereference is invalid (e.g., sizeof(*x) where x is int). */
        if (last)
            return 0;
        return 0;
    }

    return cc_type_size(cc, type, struct_index);
}
