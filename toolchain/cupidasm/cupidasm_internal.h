/**
 * @file cupidasm_internal.h
 * @brief Declare private CupidASM parsing, layout, and emission interfaces.
 *
 * Shares the statement and symbol records used by the assembler modules.
 */

#ifndef CUPID_TOOLCHAIN_CUPIDASM_INTERNAL_H
#define CUPID_TOOLCHAIN_CUPIDASM_INTERNAL_H

#include "cupidasm.h"

#define ASM_U32_MAX 4294967295u
#define ASM_U64_MAX 18446744073709551615ull

typedef enum {
  ASM_TOKEN_IDENT = 1,
  ASM_TOKEN_NUMBER,
  ASM_TOKEN_STRING,
  ASM_TOKEN_COMMA,
  ASM_TOKEN_COLON,
  ASM_TOKEN_LEFT_PAREN,
  ASM_TOKEN_RIGHT_PAREN,
  ASM_TOKEN_LEFT_BRACKET,
  ASM_TOKEN_RIGHT_BRACKET,
  ASM_TOKEN_PLUS,
  ASM_TOKEN_MINUS,
  ASM_TOKEN_STAR,
  ASM_TOKEN_TILDE,
  ASM_TOKEN_SHIFT_LEFT,
  ASM_TOKEN_SHIFT_RIGHT,
  ASM_TOKEN_CURRENT,
  ASM_TOKEN_SECTION_BASE,
  ASM_TOKEN_PREPROCESSOR
} asm_token_kind_t;

typedef struct {
  asm_token_kind_t kind;
  ctool_string_t text;
  ctool_u64 number;
  ctool_u32 line;
  ctool_u32 column;
} asm_token_t;

typedef enum {
  ASM_SYMBOL_UNDEFINED = 0,
  ASM_SYMBOL_LABEL,
  ASM_SYMBOL_CONSTANT,
  ASM_SYMBOL_ABSOLUTE
} asm_symbol_kind_t;

typedef struct asm_symbol asm_symbol_t;
typedef struct asm_expr asm_expr_t;
typedef struct asm_section asm_section_t;

struct asm_section {
  ctool_string_t name;
  ctool_elf32_section_type_t type;
  ctool_u32 flags;
  ctool_u32 alignment;
  ctool_u32 index;
  ctool_u32 size;
  ctool_u8 *contents;
  ctool_u32 load_address;
  ctool_u32 output_offset;
  asm_section_t *next;
};

struct asm_symbol {
  ctool_string_t name;
  ctool_string_t path;
  asm_symbol_kind_t kind;
  ctool_u64 value;
  asm_expr_t *definition;
  ctool_u32 definition_offset;
  ctool_bool declared;
  ctool_bool resolved;
  ctool_bool resolving;
  ctool_bool global;
  ctool_bool external;
  ctool_bool function;
  asm_section_t *section;
  ctool_u32 object_index;
  asm_symbol_t *next;
};

typedef enum {
  ASM_EXPR_LITERAL = 1,
  ASM_EXPR_SYMBOL,
  ASM_EXPR_CURRENT,
  ASM_EXPR_SECTION_BASE,
  ASM_EXPR_UNARY,
  ASM_EXPR_BINARY
} asm_expr_kind_t;

typedef enum {
  ASM_EXPR_OP_POSITIVE = 1,
  ASM_EXPR_OP_NEGATIVE,
  ASM_EXPR_OP_COMPLEMENT,
  ASM_EXPR_OP_ADD,
  ASM_EXPR_OP_SUBTRACT,
  ASM_EXPR_OP_MULTIPLY,
  ASM_EXPR_OP_SHIFT_LEFT,
  ASM_EXPR_OP_SHIFT_RIGHT
} asm_expr_op_t;

struct asm_expr {
  asm_expr_kind_t kind;
  ctool_string_t path;
  ctool_u32 line;
  ctool_u32 column;

  union {
    ctool_u64 literal;
    asm_symbol_t *symbol;

    struct {
      asm_expr_op_t op;
      asm_expr_t *operand;
    } unary;

    struct {
      asm_expr_op_t op;
      asm_expr_t *left;
      asm_expr_t *right;
    } binary;
  } as;
};

typedef enum {
  ASM_OPERAND_REGISTER = 1,
  ASM_OPERAND_EXPRESSION,
  ASM_OPERAND_MEMORY,
  ASM_OPERAND_FAR_POINTER
} asm_operand_kind_t;

typedef struct {
  asm_operand_kind_t kind;
  ctool_x86_reg_t reg;
  asm_expr_t *expression;
  asm_expr_t *second_expression;
  ctool_u16 width_bits;
  ctool_u16 address_bits;
  ctool_x86_reg_t segment;
  ctool_x86_reg_t base;
  ctool_x86_reg_t index;
  ctool_u8 scale;
} asm_operand_t;

typedef struct asm_data_value asm_data_value_t;

struct asm_data_value {
  asm_expr_t *expression;
  ctool_string_t string;
  ctool_bool is_string;
  ctool_u32 element_count;
  asm_data_value_t *next;
};

typedef enum {
  ASM_STATEMENT_LABEL = 1,
  ASM_STATEMENT_EQU,
  ASM_STATEMENT_INSTRUCTION,
  ASM_STATEMENT_DATA,
  ASM_STATEMENT_ALIGNMENT,
  ASM_STATEMENT_RESERVE
} asm_statement_kind_t;

typedef struct asm_statement asm_statement_t;

struct asm_statement {
  asm_statement_kind_t kind;
  ctool_string_t path;
  ctool_u32 line;
  ctool_u32 column;
  ctool_u32 offset;
  ctool_u32 size;
  ctool_x86_mode_t mode;
  asm_section_t *section;

  union {
    asm_symbol_t *label;
    asm_symbol_t *equ;

    struct {
      ctool_x86_mnemonic_t mnemonic;
      ctool_u8 prefixes;
      ctool_u16 address_bits;
      ctool_u16 branch_bits;
      ctool_u8 operand_count;
      asm_operand_t operands[CTOOL_X86_MAX_OPERANDS];
    } instruction;

    struct {
      ctool_u8 width;
      asm_data_value_t *values;
      ctool_u32 value_count;
      asm_expr_t *repeat;
      ctool_u32 repeat_count;
    } data;

    struct {
      asm_expr_t *boundary;
      asm_expr_t *fill;
      ctool_u8 fill_value;
    } alignment;

    struct {
      ctool_u8 width;
      asm_expr_t *count;
      ctool_u32 element_count;
    } reserve;
  } as;

  asm_statement_t *next;
};

typedef struct {
  ctool_bool parent_active;
  ctool_bool selected;
  ctool_bool has_else;
} asm_conditional_t;

typedef struct {
  ctool_job_t *job;
  const ctool_source_t *source;
  const ctool_asm_request_t *request;
  asm_statement_t *statements;
  asm_statement_t *statement_tail;
  asm_symbol_t *symbols;
  asm_section_t *sections;
  asm_section_t *section_tail;
  asm_section_t *current_section;
  asm_section_t *raw_source_section;
  ctool_u32 section_count;
  ctool_string_t current_global;
  ctool_x86_mode_t mode;
  ctool_u32 origin;
  ctool_bool have_origin;
  ctool_path_t include_stack[CTOOL_ASM_MAX_INCLUDE_DEPTH];
  ctool_u32 include_depth;
  asm_conditional_t conditionals[64];
  ctool_u32 conditional_depth;
  ctool_u32 conditional_base;
  ctool_status_t failure_status;
  ctool_u32 failure_code;
  ctool_u32 failure_line;
  ctool_u32 failure_column;
  ctool_string_t failure_path;
  ctool_string_t active_path;
  const char *failure_message;
} asm_context_t;

typedef struct {
  asm_symbol_t *positive;
  asm_symbol_t *negative;
  ctool_u64 constant;
} asm_linear_expression_t;

void asm_fail(asm_context_t *context, ctool_status_t status, ctool_u32 code,
              ctool_u32 line, ctool_u32 column, const char *message);
asm_section_t *asm_get_section(asm_context_t *context, ctool_string_t spelling,
                               ctool_u32 line, ctool_u32 column);
asm_symbol_t *asm_find_symbol(asm_context_t *context, ctool_string_t name);
ctool_status_t asm_qualified_name(asm_context_t *context,
                                  ctool_string_t spelling,
                                  ctool_string_t *name_out);
asm_symbol_t *asm_intern_symbol(asm_context_t *context, ctool_string_t spelling,
                                ctool_u32 line, ctool_u32 column);
asm_statement_t *asm_append_statement(asm_context_t *context,
                                      asm_statement_kind_t kind, ctool_u32 line,
                                      ctool_u32 column);
ctool_status_t asm_select_entry(asm_context_t *context,
                                ctool_asm_result_t *result);

ctool_bool asm_character_is_alpha(char character);
ctool_bool asm_character_is_alnum(char character);
ctool_bool asm_string_equal(ctool_string_t left, ctool_string_t right);
ctool_bool asm_string_equal_folded(ctool_string_t left, ctool_string_t right);
ctool_bool asm_string_equal_case(ctool_string_t value, const char *literal);
ctool_status_t asm_tokenize_line(asm_context_t *context, const char *line_text,
                                 ctool_u32 line_size, ctool_u32 line_number,
                                 asm_token_t *tokens, ctool_u32 token_capacity,
                                 ctool_u32 *count_out);

asm_expr_t *asm_new_expression(asm_context_t *context, asm_expr_kind_t kind,
                               const asm_token_t *token);
ctool_status_t asm_parse_unary(asm_context_t *context,
                               const asm_token_t *tokens, ctool_u32 count,
                               ctool_u32 *index, asm_expr_t **expression_out);
ctool_status_t asm_make_binary(asm_context_t *context,
                               const asm_token_t *operator_token,
                               asm_expr_op_t op, asm_expr_t *left,
                               asm_expr_t *right, asm_expr_t **expression_out);
ctool_status_t asm_parse_multiply(asm_context_t *context,
                                  const asm_token_t *tokens, ctool_u32 count,
                                  ctool_u32 *index,
                                  asm_expr_t **expression_out);
ctool_status_t asm_evaluate_symbol(asm_context_t *context,
                                   const asm_expr_t *expression,
                                   ctool_u32 current_offset,
                                   ctool_bool diagnose, ctool_u64 *value_out);
ctool_status_t asm_evaluate_expression(asm_context_t *context,
                                       const asm_expr_t *expression,
                                       ctool_u32 current_offset,
                                       ctool_bool diagnose,
                                       ctool_u64 *value_out);
ctool_status_t asm_define_symbol(asm_context_t *context,
                                 const asm_token_t *name,
                                 asm_symbol_kind_t kind, asm_expr_t *definition,
                                 asm_symbol_t **symbol_out);

ctool_u8 asm_data_width(ctool_string_t directive);
ctool_u8 asm_reserve_width(ctool_string_t directive);
ctool_status_t asm_string_byte(ctool_string_t string, ctool_u32 *index,
                               ctool_u8 *value_out);
ctool_status_t asm_parse_data(asm_context_t *context, const asm_token_t *tokens,
                              ctool_u32 count, ctool_u32 directive_index,
                              asm_expr_t *repeat);
ctool_status_t asm_parse_reserve(asm_context_t *context,
                                 const asm_token_t *tokens, ctool_u32 count,
                                 ctool_u32 directive_index);
ctool_status_t asm_parse_alignment(asm_context_t *context,
                                   const asm_token_t *tokens, ctool_u32 count,
                                   ctool_u32 directive_index);
ctool_status_t asm_parse_expression(asm_context_t *context,
                                    const asm_token_t *tokens, ctool_u32 count,
                                    ctool_u32 *index,
                                    asm_expr_t **expression_out);
ctool_status_t asm_parse_instruction(asm_context_t *context,
                                     const asm_token_t *tokens, ctool_u32 count,
                                     ctool_u32 start);
ctool_bool asm_condition_active(const asm_context_t *context);
ctool_bool asm_conditional_line(const char *line, ctool_u32 size);
ctool_status_t asm_parse_line(asm_context_t *context, const asm_token_t *tokens,
                              ctool_u32 count);

ctool_status_t asm_parse_source_file(asm_context_t *context,
                                     const ctool_source_t *source);
ctool_status_t asm_parse_source(asm_context_t *context);
ctool_bool asm_mnemonic_is_direct_branch(ctool_x86_mnemonic_t mnemonic);
ctool_status_t asm_expression_raw_value(asm_context_t *context,
                                        const asm_expr_t *expression,
                                        ctool_u32 current_offset,
                                        ctool_u32 *value_out);
ctool_status_t asm_linearize_expression(asm_context_t *context,
                                        const asm_expr_t *expression,
                                        ctool_u32 current_offset,
                                        asm_linear_expression_t *linear_out);
ctool_i32 asm_i32_from_bits(ctool_u32 bits);
ctool_status_t asm_encode_statement(asm_context_t *context,
                                    asm_statement_t *statement,
                                    ctool_bool final,
                                    ctool_x86_encoding_t *encoding);
ctool_status_t asm_layout(asm_context_t *context);
ctool_status_t asm_emit_raw(asm_context_t *context, ctool_buffer_t *output);

ctool_status_t asm_emit_object(asm_context_t *context, ctool_buffer_t *output,
                               ctool_asm_result_t *result);

ctool_status_t asm_publish_raw_ranges(asm_context_t *context,
                                      ctool_asm_result_t *result);
ctool_status_t asm_publish_raw_edges(asm_context_t *context,
                                     ctool_u32 source_size,
                                     ctool_asm_result_t *result);
ctool_bool asm_section_is_code(const asm_section_t *section);
ctool_status_t asm_align_u32(ctool_u32 value, ctool_u32 alignment,
                             ctool_u32 *aligned_out);
ctool_status_t asm_fixed_layout_sections(asm_context_t *context,
                                         ctool_u32 *code_file_out,
                                         ctool_u32 *code_memory_out,
                                         ctool_u32 *data_file_out,
                                         ctool_u32 *data_memory_out);
ctool_status_t asm_emit_fixed(asm_context_t *context, ctool_buffer_t *output,
                              ctool_asm_result_t *result);

#endif
