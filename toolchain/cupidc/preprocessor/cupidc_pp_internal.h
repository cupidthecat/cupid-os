/**
 * @file cupidc_pp_internal.h
 * @brief Declare interfaces between the preprocessor modules.
 *
 * Shares request state and position-aware tokens between the lexer, macro
 * expander, directive handler, and conditional evaluator.
 */

#ifndef CUPID_TOOLCHAIN_CUPIDC_PP_INTERNAL_H
#define CUPID_TOOLCHAIN_CUPIDC_PP_INTERNAL_H

#include "cupidc_pp.h"

#define PP_INCLUDE_DEPTH_LIMIT 64u
#define PP_CONDITIONAL_DEPTH_LIMIT 64u
#define PP_CONDITIONAL_EXPRESSION_DEPTH_LIMIT 256u
#define PP_MACRO_EXPANSION_DEPTH_LIMIT 256u
#define PP_MACRO_PARAMETER_LIMIT 256u
#define PP_PRAGMA_PACK_DEPTH_LIMIT 256u
#define PP_NOT_A_PARAMETER 0xffffffffu
#define PP_OUTPUT_CHUNK_TOKENS 128u
#define PP_TOKEN_LIMIT 1000000u
#define PP_IF_SIGN_BIT 0x8000000000000000ull
#define PP_IF_SIGNED_MAX 0x7fffffffffffffffull
#define PP_IF_U64_MAX 0xffffffffffffffffull
#define PP_LEXER_DIRECTIVE_NONE 0u
#define PP_LEXER_DIRECTIVE_MARKER 1u
#define PP_LEXER_DIRECTIVE_INCLUDE 2u

typedef struct {
    char *text;
    ctool_u32 size;
    ctool_u32 *splice_offsets;
    ctool_u32 splice_count;
} pp_input_t;

typedef struct {
    ctool_c_pp_token_kind_t kind;
    ctool_string_t spelling;
    ctool_c_pp_location_t location;
    ctool_c_pp_location_t physical_location;
    ctool_u32 pack_alignment;
    /* Nonzero only for a raw directive marker.  This is the physical line
     * immediately following the retained newline that terminates its logical
     * directive line, including any preceding spliced physical lines. */
    ctool_u32 following_physical_line;
    ctool_bool leading_space;
    ctool_bool at_line_start;
    ctool_bool header_name;
    ctool_bool location_presumed;
} pp_token_t;

typedef struct pp_macro pp_macro_t;
typedef struct pp_source_cache pp_source_cache_t;
typedef struct pp_hide pp_hide_t;
typedef struct pp_expand_node pp_expand_node_t;
typedef struct pp_pack_frame pp_pack_frame_t;
typedef struct pp_presumed_name pp_presumed_name_t;
typedef struct pp_location_frame pp_location_frame_t;

typedef enum { PP_EXPAND_TOKEN = 1, PP_EXPAND_PLACEMARKER, PP_EXPAND_PASTE } pp_expand_kind_t;

struct pp_macro {
    ctool_string_t name;
    ctool_bool defined;
    ctool_bool function_like;
    ctool_bool variadic;
    const ctool_string_t *parameters;
    ctool_u32 parameter_count;
    const pp_token_t *replacement;
    const ctool_u32 *replacement_parameters;
    const ctool_bool *parameter_expanded;
    ctool_u32 replacement_count;
    pp_macro_t *next;
};

struct pp_hide {
    pp_macro_t *macro;
    const pp_hide_t *next;
};

struct pp_expand_node {
    pp_expand_kind_t kind;
    pp_token_t token;
    const pp_hide_t *hide;
    ctool_bool condition_defined;
    pp_expand_node_t *next;
};

typedef struct {
    pp_expand_node_t *head;
    pp_expand_node_t *tail;
    ctool_u32 count;
    ctool_bool trailing_space;
} pp_expand_list_t;

struct pp_source_cache {
    ctool_source_t source;
    pp_token_t *tokens;
    ctool_u32 token_count;
    ctool_bool tokenized;
    ctool_bool entered;
    ctool_bool pragma_once;
    pp_source_cache_t *next;
};

struct pp_presumed_name {
    ctool_string_t text;
    pp_presumed_name_t *next;
};

struct pp_location_frame {
    ctool_string_t presumed_name;
    ctool_u32 physical_anchor;
    ctool_u32 presumed_anchor;
    pp_location_frame_t *previous;
};

struct pp_pack_frame {
    ctool_u32 saved_alignment;
    ctool_string_t name;
    ctool_bool named;
    pp_pack_frame_t *next;
};

typedef struct pp_output_chunk pp_output_chunk_t;

struct pp_output_chunk {
    ctool_c_pp_token_t tokens[PP_OUTPUT_CHUNK_TOKENS];
    ctool_u32 count;
    pp_output_chunk_t *next;
};

typedef struct pp_conditional pp_conditional_t;

struct pp_conditional {
    ctool_bool parent_active;
    ctool_bool current_active;
    ctool_bool branch_taken;
    ctool_bool saw_else;
    ctool_c_pp_location_t opening_location;
    pp_conditional_t *previous;
};

typedef struct {
    ctool_job_t *job;
    const ctool_source_t *source;
    const ctool_c_pp_request_t *request;
    ctool_string_t path;
    ctool_string_t failure_path;
    char *include_operand;
    char *line_operand;
    pp_macro_t *macros;
    pp_source_cache_t *sources;
    pp_source_cache_t *source_entry;
    pp_presumed_name_t *presumed_names;
    pp_location_frame_t *location_frame;
    pp_pack_frame_t *pack_stack;
    pp_pack_frame_t *free_pack_frames;
    pp_output_chunk_t *output_head;
    pp_output_chunk_t *output_tail;
    ctool_u32 output_count;
    ctool_u32 include_depth;
    ctool_u32 expansion_depth;
    ctool_u32 expansion_node_count;
    ctool_u32 pack_depth;
    ctool_u32 pack_alignment;
    ctool_bool condition_expression;
    ctool_status_t failure_status;
    ctool_u32 failure_code;
    ctool_u32 failure_line;
    ctool_u32 failure_column;
    const char *failure_message;
} pp_context_t;

ctool_bool pp_is_alpha(char character);
ctool_bool pp_is_digit(char character);
ctool_bool pp_is_alnum(char character);
ctool_bool pp_is_space(char character);
void pp_fail(pp_context_t *context, ctool_status_t status, ctool_u32 code, ctool_u32 line,
             ctool_u32 column, const char *message);
ctool_status_t pp_presume_token(pp_context_t *context, const pp_token_t *source,
                                pp_token_t *token_out);
void pp_fail_at_location(pp_context_t *context, ctool_status_t status, ctool_u32 code,
                         ctool_c_pp_location_t location, const char *message);
ctool_status_t pp_fail_at_token(pp_context_t *context, ctool_status_t status, ctool_u32 code,
                                const pp_token_t *token, const char *message);
ctool_bool pp_string_equal(ctool_string_t left, ctool_string_t right);
void pp_copy_characters(char *destination, ctool_string_t source);
ctool_bool pp_token_equal_literal(const pp_token_t *token, const char *literal);
ctool_bool pp_token_is_stringify_operator(const pp_token_t *token);
ctool_bool pp_token_is_paste_operator(const pp_token_t *token);
ctool_bool pp_name_is_predefined(ctool_string_t name);
ctool_bool pp_name_is_variadic_identifier(ctool_string_t name);
ctool_status_t pp_reject_reserved_variadic_identifier(pp_context_t *context,
                                                      const pp_token_t *token);
pp_macro_t *pp_macro_find(pp_context_t *context, ctool_string_t name);
ctool_bool pp_macro_is_defined(pp_context_t *context, ctool_string_t name);
ctool_status_t pp_define_macro(pp_context_t *context, ctool_string_t name, ctool_bool function_like,
                               const ctool_string_t *parameters, ctool_u32 parameter_count,
                               ctool_bool variadic, const pp_token_t *replacement,
                               ctool_u32 replacement_count, ctool_u32 line, ctool_u32 column);
ctool_status_t pp_define_object_macro(pp_context_t *context, ctool_string_t name,
                                      const pp_token_t *replacement, ctool_u32 replacement_count,
                                      ctool_u32 line, ctool_u32 column);
ctool_status_t pp_undefine_macro(pp_context_t *context, ctool_string_t name, ctool_u32 line,
                                 ctool_u32 column);
ctool_status_t pp_output_append(pp_context_t *context, const pp_token_t *token);

ctool_status_t pp_normalize(pp_context_t *context, pp_input_t *input);
ctool_status_t pp_tokenize(pp_context_t *context, const pp_input_t *input, pp_token_t **tokens_out,
                           ctool_u32 *token_count_out);

void pp_expand_list_zero(pp_expand_list_t *list);
ctool_status_t pp_expand_list_append_copy(pp_context_t *context, pp_expand_list_t *list,
                                          const pp_token_t *token, const pp_hide_t *hide);
ctool_status_t pp_expand_work(pp_context_t *context, pp_expand_list_t *work,
                              pp_expand_list_t *private_output);
ctool_status_t pp_emit_expanded_range(pp_context_t *context, const pp_token_t *tokens,
                                      ctool_u32 token_count);

ctool_bool pp_token_is_identifier(const pp_token_t *token);
ctool_status_t pp_source_cache_add(pp_context_t *context, const ctool_source_t *source,
                                   pp_source_cache_t **entry_out);
ctool_status_t pp_directive_error(pp_context_t *context, const pp_token_t *marker, ctool_u32 code,
                                  const char *message);
ctool_status_t pp_process_source(pp_context_t *context, const ctool_source_t *source);
ctool_status_t pp_install_macro_actions(pp_context_t *context);
ctool_status_t pp_process_forced_includes(pp_context_t *context);

ctool_status_t pp_condition_name(pp_context_t *context, const pp_token_t *marker,
                                 const pp_token_t *tokens, ctool_u32 begin, ctool_u32 end,
                                 ctool_bool negate, ctool_bool *value_out);
ctool_i32 pp_integer_digit_value(char character);
ctool_bool pp_integer_is_u_suffix(char character);
ctool_bool pp_integer_is_l_suffix(char character);
ctool_status_t pp_evaluate_condition(pp_context_t *context, const pp_token_t *marker,
                                     const pp_token_t *tokens, ctool_u32 begin, ctool_u32 end,
                                     ctool_bool *value_out);

#endif
