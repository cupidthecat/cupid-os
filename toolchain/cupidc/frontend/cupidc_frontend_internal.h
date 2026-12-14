/**
 * @file cupidc_frontend_internal.h
 * @brief Declare the private interfaces of the CupidC parser.
 *
 * Shares parser state and the operations that build declarations, typed
 * expressions, statements, and the final translation unit.
 */

#ifndef CUPID_TOOLCHAIN_CUPIDC_FRONTEND_INTERNAL_H
#define CUPID_TOOLCHAIN_CUPIDC_FRONTEND_INTERNAL_H

#include "cupidc_frontend.h"

#define CFRONT_U32_MAX 0xffffffffu
#define CFRONT_NONE 0xffffffffu
#define CFRONT_GNU_DEFAULT_ALIGNMENT 16u
#define CFRONT_BINDING_BUCKETS 1024u

typedef struct {
    ctool_buffer_t *storage;
    ctool_u32 element_size;
    ctool_u32 count;
} cfront_vector_t;

typedef struct {
    cfront_vector_t versions;
    ctool_buffer_t *logical_map;
    ctool_u32 count;
} cfront_type_store_t;

typedef enum {
    CFRONT_D_NAME = 1,
    CFRONT_D_POINTER,
    CFRONT_D_ARRAY,
    CFRONT_D_FUNCTION,
    CFRONT_D_PARAMETER_TAG
} cfront_declarator_kind_t;

typedef struct {
    cfront_declarator_kind_t kind;
    ctool_u32 child;
    ctool_string_t name;
    ctool_c_pp_location_t location;
    ctool_c_pp_location_t physical_location;

    union {
        struct {
            ctool_u32 qualifiers;
            ctool_c_array_bound_kind_t array_bound_kind;
            ctool_u32 element_count;
        } type;

        struct {
            ctool_u32 first_parameter_tag;
            ctool_u32 parameter_tag_count;
            ctool_u32 first_parameter_enumerator;
            ctool_u32 parameter_enumerator_count;
        } function;
    } detail;

    ctool_u32 parameter_head;
    ctool_u32 parameter_count;
    ctool_bool has_prototype;
    ctool_bool variadic;
} cfront_declarator_t;

typedef struct {
    ctool_u32 qualifiers;
    ctool_c_pp_location_t location;
    ctool_c_pp_location_t physical_location;
} cfront_pointer_spec_t;

typedef struct {
    ctool_c_parameter_t parameter;
    ctool_u32 type;
    ctool_u32 previous;
} cfront_pending_parameter_t;

typedef struct {
    ctool_c_record_member_t member;
    ctool_u32 previous;
} cfront_pending_member_t;

typedef struct {
    ctool_string_t name;
    ctool_c_pp_location_t location;
    ctool_c_pp_location_t physical_location;
} cfront_visible_name_t;

typedef enum {
    CFRONT_STORAGE_NONE = 0,
    CFRONT_STORAGE_TYPEDEF,
    CFRONT_STORAGE_EXTERN,
    CFRONT_STORAGE_STATIC,
    CFRONT_STORAGE_AUTO,
    CFRONT_STORAGE_REGISTER
} cfront_storage_t;

typedef enum {
    CFRONT_INITIALIZER_DOMAIN_NONE = 0,
    CFRONT_INITIALIZER_DOMAIN_AUTOMATIC,
    CFRONT_INITIALIZER_DOMAIN_STATIC
} cfront_initializer_domain_t;

typedef struct {
    ctool_bool packed;
    const ctool_c_pp_token_t *packed_token;
    ctool_bool has_alignment;
    ctool_u32 alignment;
    const ctool_c_pp_token_t *alignment_token;
    ctool_bool noreturn;
    const ctool_c_pp_token_t *noreturn_token;
    ctool_bool returns_twice;
    const ctool_c_pp_token_t *returns_twice_token;
    ctool_bool weak;
    const ctool_c_pp_token_t *weak_token;
    ctool_bool has_section;
    ctool_string_t section_name;
    const ctool_c_pp_token_t *section_token;
    ctool_bool unused;
    const ctool_c_pp_token_t *unused_token;
    ctool_bool used;
    const ctool_c_pp_token_t *used_token;
    ctool_bool noinline;
    const ctool_c_pp_token_t *noinline_token;
    ctool_bool naked;
    const ctool_c_pp_token_t *naked_token;
    ctool_bool target_general_regs_only;
    const ctool_c_pp_token_t *target_token;
} cfront_attributes_t;

typedef struct {
    ctool_u32 attributes;
    ctool_u32 function_declaration_flags;
    ctool_u32 minimum_alignment;
    ctool_string_t section_name;
    const ctool_c_pp_token_t *section_token;
} cfront_binding_semantics_t;

typedef struct {
    ctool_u32 type;
    cfront_storage_t storage;
    ctool_u32 function_declaration_flags;
    const ctool_c_pp_token_t *inline_token;
    ctool_u32 pack_alignment;
    ctool_c_pp_location_t location;
    ctool_c_pp_location_t physical_location;
    ctool_bool anonymous_record_definition;
    ctool_bool tag_definition;
    ctool_bool tag_previously_visible;
    ctool_bool empty_declaration_valid;
    const ctool_c_pp_token_t *block_tag_specifier_token;
    cfront_attributes_t attributes;
} cfront_specifiers_t;

typedef enum {
    CFRONT_INTEGER_SIGNED_32 = 1,
    CFRONT_INTEGER_UNSIGNED_32,
    CFRONT_INTEGER_SIGNED_64,
    CFRONT_INTEGER_UNSIGNED_64
} cfront_integer_kind_t;

typedef struct {
    ctool_u64 bits;
    cfront_integer_kind_t kind;
} cfront_integer_t;

typedef struct {
    ctool_u32 expression;
    ctool_u32 type;
    ctool_bool is_lvalue;
    ctool_bool is_bit_field;
    ctool_u32 bit_width;
    ctool_bool address_forbidden;
    ctool_bool integer_constant_expression;
    ctool_bool integer_constant_value_valid;
    cfront_integer_t integer_constant_value;
    ctool_bool void_cast_null_pointer_constant;
    /* A zero integer cast to a non-atomic pointer is not a C null pointer
     * constant. Static initialization still needs its all-zero object
     * representation after ordinary pointer compatibility is checked. */
    ctool_bool pointer_cast_zero;
    /* Private parse-time form for a linkable address constant. It is kept out
     * of the public expression tape and consumed by static initialization. */
    ctool_bool static_address_known;
    ctool_c_initializer_address_kind_t static_address_kind;
    ctool_u32 static_address_binding;
    ctool_i32 static_address_addend;
} cfront_expression_value_t;

typedef struct {
    ctool_u32 member;
    ctool_u32 parent;
} cfront_member_search_item_t;

typedef struct {
    ctool_c_type_kind_t kind;
    ctool_u32 type;
    ctool_u32 rank;
    ctool_u32 width;
    ctool_bool is_unsigned;
} cfront_integer_type_t;

typedef struct {
    ctool_u32 controlling_type;
    ctool_u32 first_case;
    ctool_bool has_default;
} cfront_switch_context_t;

typedef struct {
    ctool_c_label_t label;
    const ctool_c_pp_token_t *first_goto_token;
    ctool_bool defined;
} cfront_function_label_t;

typedef struct {
    ctool_c_object_definition_t definition;
    const ctool_c_pp_token_t *token;
} cfront_object_definition_t;

typedef struct {
    ctool_u32 binding_mark;
    ctool_u32 tag_mark;
} cfront_block_scope_mark_t;

typedef enum {
    CFRONT_CUPID_TYPE_NONE = 0,
    CFRONT_CUPID_TYPE_U0,
    CFRONT_CUPID_TYPE_U8,
    CFRONT_CUPID_TYPE_U16,
    CFRONT_CUPID_TYPE_U32,
    CFRONT_CUPID_TYPE_U64,
    CFRONT_CUPID_TYPE_I8,
    CFRONT_CUPID_TYPE_I16,
    CFRONT_CUPID_TYPE_I32,
    CFRONT_CUPID_TYPE_I64,
    CFRONT_CUPID_TYPE_BOOL,
    CFRONT_CUPID_TYPE_FLOAT4,
    CFRONT_CUPID_TYPE_DOUBLE2
} cfront_cupid_type_t;

typedef struct {
    ctool_u32 bucket;
    ctool_u32 previous;
} cfront_binding_link_t;

typedef enum {
    CFRONT_BINDING_ANY,
    CFRONT_BINDING_FILE,
    CFRONT_BINDING_EXTERNAL
} cfront_binding_search_t;

typedef struct {
    ctool_job_t *job;
    const ctool_c_pp_result_t *tape;
    const ctool_c_parse_request_t *request;
    ctool_u32 position;
    cfront_type_store_t types;
    cfront_vector_t members;
    cfront_vector_t parameter_types;
    cfront_vector_t parameters;
    cfront_vector_t bindings;
    cfront_vector_t binding_links;
    /* One-based binding indices. Zero ends a chain. */
    ctool_u32 binding_heads[CFRONT_BINDING_BUCKETS];
    cfront_vector_t tags;
    cfront_vector_t declarators;
    cfront_vector_t pointer_specs;
    cfront_vector_t pending_parameters;
    cfront_vector_t pending_members;
    cfront_vector_t temporary_indices;
    cfront_vector_t visible_names;
    cfront_vector_t prototype_names;
    cfront_vector_t prototype_binding_marks;
    cfront_vector_t prototype_name_marks;
    cfront_vector_t enum_binding_copies;
    cfront_vector_t parameter_enumerators;
    cfront_vector_t type_walk_seen;
    cfront_vector_t object_definitions;
    cfront_vector_t function_definitions;
    cfront_vector_t block_bindings;
    cfront_vector_t labels;
    cfront_vector_t initializers;
    cfront_vector_t initializer_elements;
    cfront_vector_t pending_initializer_elements;
    cfront_vector_t active_block_binding_indices;
    cfront_vector_t block_scope_marks;
    cfront_vector_t statements;
    cfront_vector_t statement_children;
    cfront_vector_t assemblies;
    cfront_vector_t file_assemblies;
    cfront_vector_t assembly_operands;
    cfront_vector_t switch_contexts;
    cfront_vector_t switch_case_values;
    cfront_vector_t expressions;
    cfront_vector_t expression_children;
    /* A block identifier enters scope immediately after its declarator, before
     * its initializer. Keep one provisional binding visible while its
     * assignment-expression is parsed, then publish the finalized binding. */
    ctool_c_block_binding_t pending_block_binding;
    ctool_u32 pending_block_binding_index;
    ctool_bool has_pending_block_binding;
    ctool_u32 syntax_depth;
    ctool_u32 statement_nesting_depth;
    ctool_u32 breakable_statement_depth;
    ctool_u32 iteration_statement_depth;
    ctool_u32 constant_evaluation_suppression_depth;
    ctool_u32 static_initializer_depth;
    ctool_u32 prototype_scope_depth;
    ctool_u32 prototype_binding_mark;
    ctool_u32 prototype_tag_mark;
    ctool_u32 prototype_name_mark;
    ctool_u32 active_function_type;
    ctool_u32 active_function_binding;
    ctool_u32 active_function_first_statement;
    ctool_u32 active_function_first_label;
    ctool_u32 active_function_binding_mark;
    ctool_u32 active_function_tag_mark;
    ctool_bool in_function_body;
    ctool_u32 builtin_va_list_type;
    ctool_u32 float4_type;
    ctool_u32 double2_type;
    ctool_u32 scalar_types[CTOOL_C_TYPE_LONG_DOUBLE + 1u];
} cfront_context_t;

ctool_c_storage_class_t cfront_public_storage(cfront_storage_t storage);
typedef enum {
    CFRONT_TYPE_PROPERTY_FLEXIBLE_ARRAY = 0,
    CFRONT_TYPE_PROPERTY_NONMODIFIABLE,
    CFRONT_TYPE_PROPERTY_ATOMIC_LONG_DOUBLE
} cfront_type_property_t;

typedef enum {
    CFRONT_TYPE_SAME = 1,
    CFRONT_TYPE_COMPATIBLE,
    CFRONT_TYPE_CAN_REPRESENT_COMPOSITE
} cfront_type_relation_t;

typedef struct {
    ctool_u32 type;
    ctool_u32 qualifiers;
} cfront_type_ref_t;

typedef struct {
    cfront_type_ref_t left;
    cfront_type_ref_t right;
    ctool_bool parameter;
} cfront_type_pair_t;

typedef struct {
    ctool_u32 type;
    ctool_c_type_node_t node;
    ctool_u32 qualifiers;
} cfront_type_view_t;

typedef struct {
    ctool_c_type_node_t left;
    ctool_c_type_node_t right;
    ctool_u32 left_qualifiers;
    ctool_u32 right_qualifiers;
    ctool_bool compatible;
    ctool_bool atomic_match;
    ctool_bool left_object;
    ctool_bool right_object;
} cfront_pointer_pair_t;

typedef struct {
    cfront_type_pair_t pair;
    ctool_bool expanded;
    ctool_bool aligned_composite;
    cfront_type_pair_t aligned_child;
    ctool_u32 aligned_qualifiers;
} cfront_composite_frame_t;

typedef struct {
    cfront_type_pair_t pair;
    ctool_u32 type;
} cfront_composite_result_t;

typedef struct {
    ctool_u64 high;
    ctool_u64 low;
} cfront_u128_t;

typedef enum {
    CFRONT_SCALAR_VALUE_INTEGER = 0,
    CFRONT_SCALAR_VALUE_POINTER,
    CFRONT_SCALAR_VALUE_FLOATING,
    CFRONT_SCALAR_VALUE_ATOMIC_FLOATING,
    CFRONT_SCALAR_VALUE_OTHER
} cfront_scalar_value_kind_t;

typedef enum {
    CFRONT_BODY_BINARY_ARITHMETIC = 1,
    CFRONT_BODY_BINARY_SHIFT,
    CFRONT_BODY_BINARY_COMPARISON,
    CFRONT_BODY_BINARY_LOGICAL
} cfront_body_binary_semantics_t;

typedef struct {
    const char *spelling;
    ctool_c_expression_operator_t operation;
    cfront_body_binary_semantics_t semantics;
    ctool_u32 precedence;
} cfront_body_operator_t;

typedef struct {
    const ctool_c_pp_token_t *token;
    cfront_body_operator_t descriptor;
} cfront_pending_body_operator_t;

typedef enum {
    CFRONT_ASSIGNMENT_PLAIN = 1,
    CFRONT_ASSIGNMENT_COMPOUND,
    CFRONT_ASSIGNMENT_UPDATE
} cfront_assignment_form_t;

typedef struct {
    const char *spelling;
    ctool_c_expression_operator_t operation;
    ctool_bool shift;
} cfront_compound_operator_t;

typedef enum {
    CFRONT_MOVSS_MEMORY_NONE = 0,
    CFRONT_MOVSS_MEMORY_ROUND_TRIP,
    CFRONT_MOVSS_MEMORY_LOAD,
    CFRONT_MOVSS_MEMORY_STORE
} cfront_movss_memory_kind_t;

typedef enum {
    CFRONT_KERNEL_SIMD_NONE = 0,
    CFRONT_KERNEL_SIMD_COPY_64,
    CFRONT_KERNEL_SIMD_COPY_16,
    CFRONT_KERNEL_SIMD_BROADCAST,
    CFRONT_KERNEL_SIMD_STORE_16,
    CFRONT_KERNEL_SIMD_BLEND_16,
    CFRONT_KERNEL_SIMD_ADD_16
} cfront_kernel_simd_kind_t;

typedef enum {
    CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_NONE = 0,
    CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_DATA,
    CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_RELOAD_CODE,
    CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_ALL,
    CFRONT_DESCRIPTOR_TABLE_ASSEMBLY_LOAD_GS
} cfront_descriptor_table_assembly_kind_t;

typedef enum {
    CFRONT_STATIC_SCALAR_NONE = 0,
    CFRONT_STATIC_SCALAR_INTEGER,
    CFRONT_STATIC_SCALAR_FLOATING
} cfront_static_scalar_kind_t;

typedef struct {
    cfront_static_scalar_kind_t kind;
    cfront_integer_t integer;
    ctool_c_type_kind_t floating_kind;
    ctool_u64 floating_bits;
    ctool_u32 floating_high_bits;
} cfront_static_scalar_t;

typedef struct {
    ctool_c_type_kind_t kind;
    ctool_bool negative;
    ctool_bool zero;
    ctool_bool infinity;
    ctool_bool nan;
    ctool_i32 exponent;
    ctool_u64 significand;
} cfront_static_floating_t;

void cfront_zero(void *destination, ctool_u32 size);
void cfront_copy(void *destination, const void *source, ctool_u32 size);
ctool_bool cfront_multiply_overflows(ctool_u32 left, ctool_u32 right);
ctool_bool cfront_bool_valid(ctool_bool value);
ctool_bool cfront_string_equal(ctool_string_t left, ctool_string_t right);
ctool_bool cfront_string_literal(ctool_string_t value, const char *literal);
ctool_bool cfront_x87_fraction_template_equal(ctool_string_t value, const char *corrected_literal);
ctool_status_t cfront_vector_open(cfront_context_t *context, cfront_vector_t *vector, ctool_u32 element_size);
void cfront_vector_close(cfront_vector_t *vector);
ctool_status_t cfront_vector_append(cfront_vector_t *vector, const void *value, ctool_u32 *index_out);
ctool_status_t cfront_vector_get(const cfront_vector_t *vector, ctool_u32 index, void *value_out);
ctool_status_t cfront_vector_replace(cfront_context_t *context, cfront_vector_t *vector, ctool_u32 index, const void *value);
ctool_u32 cfront_vector_mark(const cfront_vector_t *vector);
ctool_status_t cfront_vector_rewind(cfront_vector_t *vector, ctool_u32 count);
ctool_status_t cfront_type_append(cfront_context_t *context, const ctool_c_type_node_t *node, ctool_u32 *type_out);
ctool_status_t cfront_type_get(const cfront_context_t *context, ctool_u32 type, ctool_c_type_node_t *node_out);
ctool_status_t cfront_type_update(cfront_context_t *context, ctool_u32 type, const ctool_c_type_node_t *node);
const ctool_c_pp_token_t *cfront_token(const cfront_context_t *context, ctool_u32 position);
const ctool_c_pp_token_t *cfront_peek(const cfront_context_t *context);
ctool_bool cfront_token_is(const ctool_c_pp_token_t *token, const char *spelling);
ctool_bool cfront_peek_is(const cfront_context_t *context, const char *spelling);
cfront_cupid_type_t cfront_cupid_type_specifier(const cfront_context_t *context, const ctool_c_pp_token_t *token);
ctool_bool cfront_reserved_identifier(const cfront_context_t *context, const ctool_c_pp_token_t *token);
const ctool_c_pp_token_t *cfront_advance(cfront_context_t *context);
ctool_status_t cfront_emit_failure_string(cfront_context_t *context, ctool_status_t status, ctool_u32 code, const ctool_c_pp_token_t *token, ctool_string_t message);
ctool_status_t cfront_emit_location_failure(cfront_context_t *context, ctool_status_t status, ctool_u32 code, const ctool_c_pp_location_t *location, const char *message);
ctool_status_t cfront_emit_failure(cfront_context_t *context, ctool_status_t status, ctool_u32 code, const ctool_c_pp_token_t *token, const char *message);
ctool_status_t cfront_validate_function_specifier_context( cfront_context_t *context, const cfront_specifiers_t *specifiers, ctool_bool function_declaration_allowed, const char *message);
ctool_status_t cfront_enter_syntax(cfront_context_t *context, const ctool_c_pp_token_t *token);
void cfront_leave_syntax(cfront_context_t *context);
ctool_status_t cfront_expected(cfront_context_t *context, const char *spelling);
ctool_status_t cfront_storage_failure_at(cfront_context_t *context, ctool_status_t status, const ctool_c_pp_token_t *token);
ctool_status_t cfront_storage_failure(cfront_context_t *context, ctool_status_t status);

void cfront_node_init(ctool_c_type_node_t *node, ctool_c_type_kind_t kind, const ctool_c_pp_token_t *token);
ctool_status_t cfront_scalar_type(cfront_context_t *context, ctool_c_type_kind_t kind, const ctool_c_pp_token_t *token, ctool_u32 *type_out);
ctool_status_t cfront_cupid_type(cfront_context_t *context, cfront_cupid_type_t cupid_type, const ctool_c_pp_token_t *token, ctool_u32 *type_out);
ctool_status_t cfront_qualified_type(cfront_context_t *context, ctool_u32 base, ctool_u32 qualifiers, const ctool_c_pp_token_t *token, ctool_u32 *type_out);
ctool_status_t cfront_aligned_type(cfront_context_t *context, ctool_u32 base, ctool_u32 alignment, const ctool_c_pp_token_t *token, ctool_u32 *type_out);
ctool_status_t cfront_underlying_type(const cfront_context_t *context, ctool_u32 type, ctool_u32 *base_out, ctool_u32 *qualifiers_out, ctool_c_type_node_t *node_out);
ctool_status_t cfront_unqualified_parameter_type(cfront_context_t *context, ctool_u32 type, ctool_u32 *type_out);
ctool_status_t cfront_type_is_complete_object_now(const cfront_context_t *context, ctool_u32 type, ctool_bool *complete_out);
ctool_status_t cfront_type_contains_property(cfront_context_t *context, ctool_u32 type, cfront_type_property_t property, ctool_bool *contains_out);
ctool_status_t cfront_type_contains_flexible_array(cfront_context_t *context, ctool_u32 type, ctool_bool *contains_out);
ctool_status_t cfront_type_is_modifiable_object(cfront_context_t *context, ctool_u32 type, ctool_bool *modifiable_out);
ctool_status_t cfront_type_view(const cfront_context_t *context, cfront_type_ref_t reference, ctool_bool parameter, cfront_type_view_t *view_out);
ctool_bool cfront_integer_type_kind(ctool_c_type_kind_t kind);
ctool_status_t cfront_compare_type_refs(cfront_context_t *context, cfront_type_ref_t left, cfront_type_ref_t right, ctool_bool parameter, cfront_type_relation_t relation, ctool_bool *matches_out);
ctool_status_t cfront_types_compatible(cfront_context_t *context, ctool_u32 left, ctool_u32 right, ctool_bool *compatible_out);
ctool_status_t cfront_types_same(cfront_context_t *context, ctool_u32 left, ctool_u32 right, ctool_bool *same_out);
ctool_status_t cfront_classify_pointer_pair(cfront_context_t *context, ctool_u32 left_referent_type, ctool_u32 right_referent_type, cfront_pointer_pair_t *pair_out);
ctool_bool cfront_pointer_assignment_qualifiers_allowed(const cfront_pointer_pair_t *pair);
ctool_status_t cfront_compatibility_pointer_conversion_is_valid(cfront_context_t *context, ctool_u32 left_type, ctool_u32 right_type, ctool_bool *valid_out);
ctool_bool cfront_find_composite_result(const cfront_vector_t *results, const cfront_type_pair_t *pair, ctool_u32 *type_out);
ctool_status_t cfront_materialize_type_ref(cfront_context_t *context, cfront_type_ref_t reference, ctool_bool parameter, ctool_u32 *type_out);
ctool_status_t cfront_validate_completed_record(cfront_context_t *context, ctool_c_record_kind_t record_kind, ctool_u32 first_member, ctool_u32 member_count, const ctool_c_pp_token_t *diagnostic_token);
ctool_status_t cfront_resolve_member_path(cfront_context_t *context, ctool_u32 record_type, ctool_string_t name, const ctool_c_pp_token_t *member_token, cfront_vector_t *path);
ctool_status_t cfront_parse_member_declaration(cfront_context_t *context, ctool_u32 *member_head, ctool_u32 *member_count);

ctool_status_t cfront_materialize_view_without_qualifiers(cfront_context_t *context, const cfront_type_view_t *view, ctool_u32 removed_qualifiers, ctool_u32 *type_out);
ctool_status_t cfront_composite_type(cfront_context_t *context, ctool_u32 left, ctool_u32 right, ctool_u32 *composite_out);
ctool_status_t cfront_type_attribute_alignment(const cfront_context_t *context, ctool_u32 type, ctool_u32 *alignment_out);

ctool_status_t cfront_binding_get(const cfront_context_t *context, ctool_u32 index, ctool_c_binding_t *binding_out);
ctool_status_t cfront_block_binding_get(const cfront_context_t *context, ctool_u32 index, ctool_c_block_binding_t *binding_out);
ctool_bool cfront_find_block_binding(const cfront_context_t *context, ctool_u32 first, ctool_string_t name, ctool_c_block_binding_t *binding_out, ctool_u32 *index_out);
ctool_bool cfront_find_active_block_binding(const cfront_context_t *context, ctool_string_t name, ctool_c_block_binding_t *binding_out, ctool_u32 *index_out);
ctool_status_t cfront_store_binding(cfront_context_t *context, const ctool_c_binding_t *binding, ctool_u32 *index_out);
ctool_status_t cfront_rewind_bindings(cfront_context_t *context, ctool_u32 count);
ctool_bool cfront_find_binding_from(const cfront_context_t *context, ctool_u32 first, ctool_string_t name, ctool_c_binding_t *binding_out);
ctool_bool cfront_find_binding(const cfront_context_t *context, ctool_string_t name, ctool_c_binding_t *binding_out);
ctool_bool cfront_find_typedef(const cfront_context_t *context, ctool_string_t name, ctool_u32 *type_out);
ctool_bool cfront_find_file_binding_index(const cfront_context_t *context, ctool_string_t name, ctool_c_binding_t *binding_out, ctool_u32 *index_out);
ctool_bool cfront_find_visible_function_type(const cfront_context_t *context, ctool_string_t name, ctool_u32 *type_out);
ctool_status_t cfront_append_binding(cfront_context_t *context, ctool_c_binding_kind_t kind, ctool_c_storage_class_t storage, ctool_string_t name, ctool_u32 type, cfront_binding_semantics_t semantics, const ctool_c_pp_token_t *token, const ctool_c_pp_location_t *location, const ctool_c_pp_location_t *physical_location, ctool_u64 integer_bits, ctool_bool integer_unsigned, ctool_u32 *binding_out);
ctool_bool cfront_find_tag_from(const cfront_context_t *context, ctool_u32 first, ctool_string_t name, ctool_c_tag_t *tag_out);
ctool_bool cfront_find_tag(const cfront_context_t *context, ctool_string_t name, ctool_c_tag_t *tag_out);
ctool_status_t cfront_current_tag_scope_mark(const cfront_context_t *context, ctool_u32 *mark_out);
ctool_status_t cfront_validate_block_tag_specifier(cfront_context_t *context, const cfront_specifiers_t *specifiers);
ctool_status_t cfront_append_tag(cfront_context_t *context, ctool_string_t name, ctool_u32 type, const ctool_c_pp_token_t *token);

ctool_bool cfront_integer_unsigned(cfront_integer_kind_t kind);
ctool_u32 cfront_integer_width(cfront_integer_kind_t kind);
ctool_u64 cfront_integer_mask(cfront_integer_kind_t kind);
ctool_u64 cfront_integer_normalize_bits(ctool_u64 bits, cfront_integer_kind_t kind);
ctool_bool cfront_integer_negative(const cfront_integer_t *value);
ctool_u64 cfront_integer_magnitude(const cfront_integer_t *value);
cfront_integer_t cfront_integer_convert_to_type(cfront_integer_t value, const cfront_integer_type_t *target);
ctool_status_t cfront_parse_number_token(cfront_context_t *context, const ctool_c_pp_token_t *token, ctool_u32 diagnostic_code, cfront_integer_t *value_out, ctool_c_type_kind_t *type_kind_out);
ctool_bool cfront_parenthesized_type_name_starts(const cfront_context_t *context);
ctool_status_t cfront_parse_sizeof_query(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, ctool_u32 diagnostic_code, ctool_u32 *size_out);
ctool_status_t cfront_parse_alignof_query(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, ctool_u32 diagnostic_code, ctool_u32 *alignment_out);
ctool_status_t cfront_parse_offsetof_query(cfront_context_t *context, const ctool_c_pp_token_t *builtin_token, ctool_u32 diagnostic_code, ctool_u32 *offset_out);
ctool_status_t cfront_parse_constant_conditional(cfront_context_t *context, cfront_integer_t *value_out);

ctool_bool cfront_attributes_any(const cfront_attributes_t *attributes);
const ctool_c_pp_token_t * cfront_first_attribute_token(const cfront_attributes_t *attributes);
ctool_status_t cfront_parse_attributes(cfront_context_t *context, cfront_attributes_t *attributes);
ctool_status_t cfront_parse_static_assert(cfront_context_t *context);
ctool_bool cfront_starts_declaration_specifier(const cfront_context_t *context, const ctool_c_pp_token_t *token);
ctool_status_t cfront_parse_specifiers(cfront_context_t *context, cfront_specifiers_t *spec_out);

ctool_status_t cfront_parse_declarator(cfront_context_t *context, ctool_bool allow_abstract, ctool_u32 *root_out);
ctool_status_t cfront_parse_declarator_body(cfront_context_t *context, ctool_bool allow_abstract, ctool_u32 *root_out);
ctool_status_t cfront_build_declarator(cfront_context_t *context, ctool_u32 root, ctool_u32 base_type, ctool_u32 *type_out, ctool_string_t *name_out, ctool_c_pp_location_t *location_out, ctool_c_pp_location_t *physical_location_out);
ctool_status_t cfront_parse_type_name(cfront_context_t *context, ctool_u32 *type_out);

void cfront_expression_init(ctool_c_expression_t *expression, ctool_c_expression_kind_t kind, const ctool_c_pp_location_t *location, const ctool_c_pp_location_t *physical_location);
void cfront_statement_init(ctool_c_statement_t *statement, ctool_c_statement_kind_t kind, const ctool_c_pp_token_t *token);
ctool_status_t cfront_append_expression(cfront_context_t *context, const ctool_c_expression_t *expression, ctool_u32 *expression_out);
ctool_status_t cfront_attach_expression_block_bindings(cfront_context_t *context, ctool_u32 expression_index, ctool_u32 first_binding, ctool_u32 binding_count, ctool_u32 child_offset, const ctool_c_pp_token_t *token);
ctool_status_t cfront_append_statement(cfront_context_t *context, const ctool_c_statement_t *statement, ctool_u32 *statement_out);
ctool_bool cfront_ordinary_narrow_string_token(const ctool_c_pp_token_t *token);
ctool_status_t cfront_decode_body_string(cfront_context_t *context, ctool_bytes_t *owned_out);
ctool_status_t cfront_parse_body_string(cfront_context_t *context, cfront_expression_value_t *value_out);
ctool_bool cfront_find_active_parameter(const cfront_context_t *context, ctool_string_t name, ctool_u32 *parameter_out, ctool_u32 *type_out);
ctool_status_t cfront_enter_block_scope(cfront_context_t *context);
ctool_status_t cfront_leave_block_scope(cfront_context_t *context);
ctool_bool cfront_current_block_name_exists(const cfront_context_t *context, ctool_string_t name);
void cfront_block_binding_init(ctool_c_block_binding_t *binding, ctool_string_t name, ctool_u32 type, cfront_storage_t storage, const ctool_c_pp_location_t *location, const ctool_c_pp_location_t *physical_location);
void cfront_initializer_init(ctool_c_initializer_t *initializer, ctool_c_initializer_kind_t kind, ctool_u32 type, const ctool_c_pp_token_t *token);
ctool_status_t cfront_append_initializer(cfront_context_t *context, const ctool_c_initializer_t *initializer, ctool_u32 *initializer_out);
ctool_status_t cfront_attach_initializer_block_bindings(cfront_context_t *context, ctool_u32 initializer_index, ctool_u32 first_binding, ctool_u32 binding_count, const ctool_c_pp_token_t *token);
ctool_status_t cfront_append_pending_initializer_element(cfront_context_t *context, const ctool_c_initializer_element_t *element);
ctool_status_t cfront_publish_initializer_elements(cfront_context_t *context, ctool_u32 pending_mark, ctool_u32 *first_out, ctool_u32 *count_out);
ctool_status_t cfront_append_block_binding(cfront_context_t *context, const ctool_c_block_binding_t *binding, const ctool_c_pp_token_t *name_token, ctool_bool compatible_redeclaration, ctool_u32 *binding_out);
ctool_status_t cfront_append_block_enumerator(cfront_context_t *context, const ctool_c_pp_token_t *token, ctool_u32 type, cfront_integer_t value);
ctool_status_t cfront_publish_parameter_enumerator(cfront_context_t *context, const ctool_c_binding_t *enumerator, const ctool_c_pp_token_t *definition_token);
ctool_status_t cfront_prepare_pending_block_binding(cfront_context_t *context, const ctool_c_block_binding_t *binding);
ctool_status_t cfront_publish_pending_block_binding(cfront_context_t *context, const ctool_c_block_binding_t *binding, ctool_u32 *binding_out);
void cfront_clear_pending_block_binding(cfront_context_t *context);
ctool_status_t cfront_validate_new_block_binding_name(cfront_context_t *context, ctool_string_t name, const ctool_c_pp_token_t *name_token);

ctool_status_t cfront_integer_type(const cfront_context_t *context, ctool_u32 type, cfront_integer_type_t *integer_out, ctool_bool *is_integer_out);
ctool_status_t cfront_common_integer_type(cfront_context_t *context, const cfront_integer_type_t *left, const cfront_integer_type_t *right, const ctool_c_pp_token_t *operator_token, ctool_u32 *type_out);
ctool_status_t cfront_floating_type(const cfront_context_t *context, ctool_u32 type, ctool_bool *is_floating_out);
ctool_bool cfront_body_floating_constant(ctool_string_t spelling);
ctool_u32 cfront_u64_width(ctool_u64 value);
ctool_bool cfront_u128_shifted_u64(ctool_u64 value, ctool_u32 shift, cfront_u128_t *result_out);
ctool_bool cfront_u128_divide_u64(cfront_u128_t numerator, ctool_u64 denominator, ctool_u64 *quotient_out, ctool_u64 *remainder_out);
void cfront_static_address_clear(cfront_expression_value_t *value);
void cfront_constant_value_clear(cfront_expression_value_t *value);
void cfront_constant_integer_set(cfront_expression_value_t *value, cfront_integer_t constant);
ctool_status_t cfront_constant_integer_convert(cfront_context_t *context, ctool_u32 target_type, cfront_expression_value_t *value);
void cfront_constant_apply_unary(ctool_c_expression_operator_t operation, const cfront_expression_value_t *operand, cfront_expression_value_t *result);
void cfront_constant_apply_binary(ctool_c_expression_operator_t operation, const cfront_expression_value_t *left, const cfront_expression_value_t *right, cfront_expression_value_t *result);
ctool_bool cfront_is_null_pointer_constant(const cfront_expression_value_t *value);
ctool_status_t cfront_parse_body_integer_constant(cfront_context_t *context, cfront_expression_value_t *value_out);
ctool_status_t cfront_append_folded_u32_constant(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, ctool_u32 bits, cfront_expression_value_t *value_out);
ctool_status_t cfront_decode_character_constant(cfront_context_t *context, const ctool_c_pp_token_t *token, ctool_u32 diagnostic_code, ctool_u32 *value_out);
ctool_status_t cfront_parse_body_character_constant(cfront_context_t *context, cfront_expression_value_t *value_out);

ctool_status_t cfront_parse_body_primary(cfront_context_t *context, cfront_expression_value_t *value_out);
ctool_status_t cfront_append_conversion_with_reference(cfront_context_t *context, ctool_c_conversion_kind_t conversion, ctool_u32 target_type, ctool_u32 reference, cfront_expression_value_t *value);
ctool_status_t cfront_append_conversion(cfront_context_t *context, ctool_c_conversion_kind_t conversion, ctool_u32 target_type, cfront_expression_value_t *value);
ctool_status_t cfront_append_one_child_expression( cfront_context_t *context, ctool_c_expression_kind_t kind, ctool_c_expression_operator_t operation, const ctool_c_pp_token_t *operator_token, ctool_u32 result_type, ctool_u32 reference, ctool_bool is_lvalue, ctool_bool is_bit_field, ctool_u32 bit_width, ctool_bool address_forbidden, cfront_expression_value_t *operand);
ctool_status_t cfront_set_expression_conversion(cfront_context_t *context, ctool_u32 expression_index, ctool_c_conversion_kind_t conversion, const ctool_c_pp_token_t *token);
ctool_status_t cfront_pointer_type_at(cfront_context_t *context, ctool_u32 referenced, const ctool_c_pp_token_t *token, ctool_u32 *type_out);
ctool_status_t cfront_builtin_va_list_type(cfront_context_t *context, const ctool_c_pp_token_t *token, ctool_u32 *type_out);
ctool_status_t cfront_unqualified_type_preserving_alignments(cfront_context_t *context, ctool_u32 source_type, ctool_u32 *type_out);
ctool_status_t cfront_apply_default_conversion(cfront_context_t *context, cfront_expression_value_t *value);
ctool_status_t cfront_parse_variadic_builtin(cfront_context_t *context, cfront_expression_value_t *value_out);
ctool_bool cfront_atomic_order_valid(ctool_c_expression_kind_t kind, ctool_u32 order);
ctool_status_t cfront_parse_atomic_builtin(cfront_context_t *context, cfront_expression_value_t *value_out);

ctool_status_t cfront_append_integer_conversion_if_needed( cfront_context_t *context, ctool_c_conversion_kind_t conversion, ctool_u32 target_type, cfront_expression_value_t *value);
ctool_status_t cfront_integer_promotion_type(cfront_context_t *context, const ctool_c_pp_token_t *token, ctool_u32 source_type, ctool_bool is_bit_field, ctool_u32 bit_width, ctool_u32 *target_out, ctool_bool *is_integer_out);
ctool_status_t cfront_apply_integer_promotion(cfront_context_t *context, const ctool_c_pp_token_t *token, cfront_expression_value_t *value);
ctool_status_t cfront_apply_default_or_integer_promotion(cfront_context_t *context, const ctool_c_pp_token_t *token, cfront_expression_value_t *value, ctool_bool *is_integer_out);
ctool_status_t cfront_apply_default_argument_promotions(cfront_context_t *context, const ctool_c_pp_token_t *token, cfront_expression_value_t *value);
ctool_status_t cfront_apply_usual_integer_conversions( cfront_context_t *context, const ctool_c_pp_token_t *operator_token, cfront_expression_value_t *left, cfront_expression_value_t *right, ctool_u32 *type_out);
ctool_status_t cfront_prepare_floating_unary(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, ctool_c_expression_operator_t operation, cfront_expression_value_t *value, ctool_bool *handled_out);
ctool_status_t cfront_prepare_floating_binary(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, ctool_c_expression_operator_t operation, ctool_bool comparison, ctool_bool conditional, cfront_expression_value_t *left, cfront_expression_value_t *right, ctool_u32 *type_out, ctool_bool *handled_out);
ctool_status_t cfront_classify_scalar_value(cfront_context_t *context, cfront_expression_value_t *value, cfront_scalar_value_kind_t *kind_out);
ctool_status_t cfront_require_scalar_value(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, cfront_expression_value_t *value);
ctool_status_t cfront_apply_assignment_conversion(cfront_context_t *context, ctool_u32 target_type, const ctool_c_pp_token_t *source_token, const char *failure_message, cfront_expression_value_t *value);
ctool_status_t cfront_static_pointer_cast_child(cfront_context_t *context, const ctool_c_expression_t *cast, ctool_u32 *child_out, ctool_bool *preserves_out);
ctool_status_t cfront_extract_static_binding_address( cfront_context_t *context, const cfront_expression_value_t *value, ctool_c_initializer_address_kind_t *kind_out, ctool_u32 *binding_out, ctool_i32 *addend_out, ctool_bool *matched_out);
ctool_status_t cfront_append_unary_expression(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, ctool_c_expression_operator_t operation, ctool_u32 type, cfront_expression_value_t *operand);
ctool_status_t cfront_apply_address_operator(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, cfront_expression_value_t *operand);
ctool_status_t cfront_apply_dereference_operator(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, cfront_expression_value_t *operand);
ctool_status_t cfront_apply_cast(cfront_context_t *context, const ctool_c_pp_token_t *cast_token, ctool_u32 target_type, cfront_expression_value_t *operand);
ctool_status_t cfront_append_binary_expression(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, ctool_c_expression_kind_t kind, ctool_c_expression_operator_t operation, ctool_u32 type, ctool_u32 computation_type, cfront_expression_value_t *left, const cfront_expression_value_t *right);
ctool_status_t cfront_append_conditional_expression( cfront_context_t *context, const ctool_c_pp_token_t *operator_token, ctool_u32 type, const cfront_expression_value_t *condition, const cfront_expression_value_t *when_nonzero, const cfront_expression_value_t *when_zero, cfront_expression_value_t *value_out);
ctool_status_t cfront_prepare_conditional_pointer_result( cfront_context_t *context, const ctool_c_pp_token_t *operator_token, cfront_expression_value_t *when_nonzero, cfront_expression_value_t *when_zero, ctool_u32 *type_out);

ctool_status_t cfront_extract_static_string_address(cfront_context_t *context, const cfront_expression_value_t *value, ctool_bytes_t *bytes_out, ctool_bool *matched_out);
ctool_bool cfront_static_address_add_elements(ctool_i32 base_addend, cfront_integer_t elements, ctool_u32 element_size, ctool_bool subtract, ctool_i32 *addend_out);
ctool_status_t cfront_parse_body_postfix(cfront_context_t *context, cfront_expression_value_t *value);

ctool_status_t cfront_prepare_pointer_additive(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, ctool_c_expression_operator_t operation, cfront_expression_value_t *left, cfront_expression_value_t *right, ctool_bool *handled_out, ctool_u32 *result_type_out);
ctool_status_t cfront_parse_body_unary(cfront_context_t *context, cfront_expression_value_t *value_out);
ctool_status_t cfront_apply_update(cfront_context_t *context, const ctool_c_pp_token_t *operator_token, ctool_c_expression_operator_t operation, cfront_expression_value_t *operand);
ctool_status_t cfront_parse_body_conditional(cfront_context_t *context, cfront_expression_value_t *value_out);
ctool_status_t cfront_parse_body_assignment(cfront_context_t *context, cfront_expression_value_t *value_out);
ctool_status_t cfront_parse_body_expression(cfront_context_t *context, cfront_expression_value_t *value_out);
ctool_bool cfront_body_statement_keyword(const cfront_context_t *context);

ctool_bool cfront_body_starts_gnu_assembly(const cfront_context_t *context);
ctool_bool cfront_body_assembly_volatile(const cfront_context_t *context);
ctool_status_t cfront_decode_assembly_string(cfront_context_t *context, const ctool_c_pp_token_t *token, const char *missing_message, ctool_string_t *text_out);
cfront_kernel_simd_kind_t cfront_kernel_simd_template_kind(ctool_string_t template_text);
ctool_u32 cfront_xmm_clobber_flag(ctool_string_t name);
const char *cfront_xmm_duplicate_message(ctool_u32 flag);
cfront_movss_memory_kind_t cfront_movss_memory_template_kind(ctool_string_t template_text);
ctool_bool cfront_sqrtsd_register_template(ctool_string_t template_text);
ctool_bool cfront_x87_atan2_memory_template(ctool_string_t template_text);
ctool_bool cfront_x87_exp_memory_template(ctool_string_t template_text);
ctool_bool cfront_x87_sine_memory_template(ctool_string_t template_text);
ctool_bool cfront_flags_restore_assembly_template(ctool_string_t template_text);
ctool_bool cfront_x87_round_down_memory_template(ctool_string_t template_text);
ctool_bool cfront_x87_pow_memory_template(ctool_string_t template_text);
ctool_bool cfront_x87_powf_memory_template(ctool_string_t template_text);
cfront_descriptor_table_assembly_kind_t cfront_descriptor_table_assembly_kind(ctool_string_t template_text);
ctool_bool cfront_x87_memory_template(ctool_string_t template_text);
ctool_status_t cfront_collect_assembly_operand_names(cfront_context_t *context, ctool_u32 first_position, cfront_vector_t *names);
ctool_status_t cfront_normalize_assembly_operand_names(cfront_context_t *context, const ctool_c_pp_token_t *keyword, cfront_vector_t *names, ctool_string_t *template_io);
ctool_status_t cfront_parse_assembly_output(cfront_context_t *context, ctool_string_t template_text, ctool_u32 *fixed_registers_io);
ctool_u32 cfront_state_memory_input_width(ctool_string_t template_text);
ctool_status_t cfront_parse_assembly_input(cfront_context_t *context, ctool_string_t template_text, ctool_u32 first_operand, ctool_u32 output_count, ctool_u32 *matched_outputs_io, ctool_u32 *fixed_registers_io);

ctool_bool cfront_identifier_first_character(char character);
ctool_bool cfront_identifier_character(char character);
ctool_bool cfront_naked_ipi_wrapper_template(ctool_string_t template_text, ctool_string_t *callee_out);
ctool_status_t cfront_parse_gnu_assembly_statement(cfront_context_t *context, ctool_u32 *statement_out);
ctool_status_t cfront_parse_gnu_file_assembly(cfront_context_t *context);

ctool_status_t cfront_parse_block_initializer(cfront_context_t *context, ctool_u32 *object_type_io, const ctool_c_pp_token_t *initializer_token, ctool_u32 *initializer_out);
ctool_status_t cfront_parse_compound_literal(cfront_context_t *context, const ctool_c_pp_token_t *literal_token, ctool_u32 type, cfront_expression_value_t *value_out);
ctool_bool cfront_character_type_kind(ctool_c_type_kind_t kind);
ctool_status_t cfront_inspect_initializer_target(cfront_context_t *context, ctool_u32 type, ctool_u32 *base_out, ctool_c_type_node_t *target_out, ctool_c_type_node_t *element_out, ctool_u32 *element_qualifiers_out);
ctool_status_t cfront_static_string_pointer_compatible(cfront_context_t *context, const ctool_c_type_node_t *pointer, ctool_bool *compatible_out);
ctool_status_t cfront_parse_string_initializer(cfront_context_t *context, ctool_u32 *object_type_io, const ctool_c_pp_token_t *value_token, ctool_bool static_storage, ctool_u32 *initializer_out);
ctool_status_t cfront_record_initializer_member_at(cfront_context_t *context, const ctool_c_type_node_t *record, ctool_u32 member_offset, ctool_u32 *member_index_out, ctool_c_record_member_t *member_out, ctool_bool *eligible_out);
ctool_status_t cfront_parse_aggregate_initializer( cfront_context_t *context, ctool_u32 *object_type_io, const ctool_c_pp_token_t *origin, ctool_bool explicit_braces, ctool_bool static_storage, const cfront_expression_value_t *prepared_value, const ctool_c_pp_token_t *prepared_token, ctool_u32 *initializer_out);

ctool_status_t cfront_convert_static_floating_bits(cfront_context_t *context, ctool_c_type_kind_t source_kind, ctool_u64 source_bits, ctool_c_type_kind_t target_kind, ctool_u64 *target_bits_out);
ctool_status_t cfront_static_decode_long_double(cfront_context_t *context, ctool_u64 significand, ctool_u32 high_bits, const ctool_c_pp_location_t *location, cfront_static_floating_t *value_out);
ctool_bool cfront_static_floating_format(ctool_c_type_kind_t kind, ctool_u32 *precision_out, ctool_u32 *fraction_width_out, ctool_i32 *minimum_exponent_out, ctool_i32 *maximum_exponent_out, ctool_u32 *bias_out, ctool_u64 *sign_mask_out);
ctool_u64 cfront_static_floating_special_bits(ctool_c_type_kind_t kind, ctool_bool negative, ctool_bool nan);
ctool_u64 cfront_static_shift_right_jam_u64(ctool_u64 value, ctool_u32 distance);
ctool_status_t cfront_static_pack_rounded(cfront_context_t *context, ctool_c_type_kind_t kind, ctool_bool negative, ctool_i32 exponent, ctool_u64 extended, const ctool_c_pp_location_t *location, ctool_u64 *bits_out);
ctool_status_t cfront_static_pack_exact_u128(cfront_context_t *context, ctool_c_type_kind_t kind, ctool_bool negative, cfront_u128_t magnitude, ctool_i32 scale, const ctool_c_pp_location_t *location, ctool_u64 *bits_out);
ctool_status_t cfront_static_decode_floating(cfront_context_t *context, ctool_c_type_kind_t kind, ctool_u64 bits, const ctool_c_pp_location_t *location, cfront_static_floating_t *value_out);
ctool_status_t cfront_static_decode_scalar_floating(cfront_context_t *context, const cfront_static_scalar_t *value, const ctool_c_pp_location_t *location, cfront_static_floating_t *value_out);
ctool_status_t cfront_static_add_long_double( cfront_context_t *context, ctool_u64 left_significand, ctool_u32 left_high_bits, ctool_u64 right_significand, ctool_u32 right_high_bits, ctool_bool subtract, const ctool_c_pp_location_t *location, ctool_u64 *significand_out, ctool_u32 *high_bits_out);
ctool_status_t cfront_static_multiply_long_double(cfront_context_t *context, ctool_u64 left_significand, ctool_u32 left_high_bits, ctool_u64 right_significand, ctool_u32 right_high_bits, const ctool_c_pp_location_t *location, ctool_u64 *significand_out, ctool_u32 *high_bits_out);
ctool_status_t cfront_static_divide_long_double(cfront_context_t *context, ctool_u64 left_significand, ctool_u32 left_high_bits, ctool_u64 right_significand, ctool_u32 right_high_bits, const ctool_c_pp_location_t *location, ctool_u64 *significand_out, ctool_u32 *high_bits_out);
ctool_status_t cfront_static_add_floating(cfront_context_t *context, ctool_c_type_kind_t kind, ctool_u64 left_bits, ctool_u64 right_bits, ctool_bool subtract, const ctool_c_pp_location_t *location, ctool_u64 *bits_out);
ctool_status_t cfront_static_multiply_floating(cfront_context_t *context, ctool_c_type_kind_t kind, ctool_u64 left_bits, ctool_u64 right_bits, const ctool_c_pp_location_t *location, ctool_u64 *bits_out);
ctool_status_t cfront_static_divide_floating(cfront_context_t *context, ctool_c_type_kind_t kind, ctool_u64 left_bits, ctool_u64 right_bits, const ctool_c_pp_location_t *location, ctool_u64 *bits_out);
ctool_u32 cfront_static_floating_precision(ctool_c_type_kind_t kind);
ctool_status_t cfront_static_compare_floating(cfront_context_t *context, const cfront_static_scalar_t *left_value, const cfront_static_scalar_t *right_value, ctool_c_expression_operator_t operation, const ctool_c_pp_location_t *location, ctool_bool *result_out);

cfront_integer_kind_t cfront_static_integer_kind(const cfront_integer_type_t *integer);
void cfront_static_integer_to_long_double(const cfront_integer_t *integer, ctool_u64 *significand_out, ctool_u32 *high_bits_out);
ctool_status_t cfront_convert_static_scalar(cfront_context_t *context, ctool_u32 target_type, const ctool_c_pp_location_t *location, cfront_static_scalar_t *value, ctool_bool *matched_out);
ctool_status_t cfront_evaluate_static_scalar(cfront_context_t *context, ctool_u32 expression_index, ctool_u32 depth, const ctool_c_pp_location_t *fallback_location, cfront_static_scalar_t *value_out, ctool_bool *matched_out);
ctool_bool cfront_static_initializer_has_floating_syntax(const cfront_context_t *context, ctool_bool literals_only);

ctool_status_t cfront_parse_static_initializer(cfront_context_t *context, ctool_u32 *object_type_io, ctool_u32 *initializer_out);
ctool_bool cfront_find_object_definition(const cfront_context_t *context, ctool_u32 binding, cfront_object_definition_t *definition_out, ctool_u32 *index_out);
ctool_status_t cfront_record_object_definition( cfront_context_t *context, ctool_u32 binding, ctool_u32 declared_type, cfront_storage_t storage, ctool_c_object_definition_kind_t kind, ctool_u32 initializer, const ctool_c_pp_token_t *token, const ctool_c_pp_location_t *location, const ctool_c_pp_location_t *physical_location);
ctool_status_t cfront_update_definition_binding_type(cfront_context_t *context, ctool_u32 binding_index, ctool_u32 definition_type, const ctool_c_pp_token_t *token);
ctool_status_t cfront_finalize_object_definitions(cfront_context_t *context);
ctool_status_t cfront_finalize_function_declarations(cfront_context_t *context);
ctool_status_t cfront_parse_block_declaration(cfront_context_t *context, ctool_bool is_for_initializer, ctool_u32 *statement_out);

ctool_status_t cfront_require_controlling_value(cfront_context_t *context, const ctool_c_pp_token_t *token, cfront_expression_value_t *value);
ctool_status_t cfront_parse_compound_statement(cfront_context_t *context, ctool_u32 *statement_out);

ctool_status_t cfront_parse_external_declaration(cfront_context_t *context);
ctool_status_t cfront_enum_type(cfront_context_t *context, ctool_u32 *type_out, ctool_bool *anonymous_definition_out, ctool_bool *definition_out, ctool_bool *tag_previously_visible_out);

ctool_status_t cfront_freeze(cfront_context_t *context, ctool_c_translation_unit_t *unit);

ctool_status_t cfront_alloc_array(cfront_context_t *context, ctool_u32 count, ctool_u32 element_size, void **allocation_out);
ctool_status_t cfront_layout_query_now(cfront_context_t *context, ctool_u32 type, const cfront_vector_t *member_path, const ctool_c_pp_token_t *token, ctool_u32 diagnostic_code, const char *incomplete_message, ctool_c_type_layout_t *layout_out, ctool_u32 *member_offset_out, ctool_u32 *member_alignment_out);
ctool_status_t cfront_copy_string_owned(cfront_context_t *context, ctool_string_t source, ctool_string_t *copy_out);
ctool_status_t cfront_copy_location_owned(cfront_context_t *context, const ctool_c_pp_location_t *source, ctool_c_pp_location_t *copy_out);
ctool_bool cfront_frozen_conversion_reference_is_valid( const cfront_context_t *context, ctool_u32 expression_index, const ctool_c_expression_t *expression, const ctool_c_expression_t *expressions, const ctool_u32 *expression_children, const ctool_c_record_member_t *members);

#endif
