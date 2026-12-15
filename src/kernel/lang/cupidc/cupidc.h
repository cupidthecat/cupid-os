/**
 * @file cupidc.h
 * @brief Define the kernel CupidC compiler state and entry points.
 *
 * Shell commands use this interface to run code, save an ELF32 program
 * or disassemble it. The REPL retains bindings, symbols and emitted bytes
 * across commands. JIT code and saved programs use separate arenas.
 *
 * Features:
 * - Tokens, scalar and vector types, records and callback signatures
 * - Code and data buffers, symbol tables and forward references
 * - Kernel bindings, inline assembly and direct port I/O
 */

#ifndef CUPIDC_H
#define CUPIDC_H

#include "types.h"
#include "dis.h"

/* The compiler allocates its tables together in cc_state_t. Code and
 * data have separate buffers. Keep the table sizes in mind when adding
 * fields to symbols, records or patch entries. */
#define CC_MAX_CODE (1024u * 1024u)  /* 1 MB code buffer */
#define CC_MAX_DATA (8192u * 1024u)  /* 8 MB data/string buffer */
#define CC_MAX_SYMBOLS 4096          /* max symbols in scope */
#define CC_MAX_LOCALS 256            /* max locals per function */
#define CC_MAX_PARAMS 32             /* max function parameters */
#define CC_MAX_PATCHES 4096          /* max forward-ref patches */
#define CC_MAX_CONTROL_DEPTH 128     /* max nested breakable controls */
#define CC_MAX_STATEMENT_DEPTH 1024  /* max active statement parser calls */
#define CC_MAX_BREAKS_PER_CONTROL 64 /* max breaks per control */
#define CC_MAX_IDENT 96              /* max identifier length */
#define CC_MAX_STRING 1024           /* max string literal length */
#define CC_MAX_ERRORS 1              /* fail-fast: stop at first */
#define CC_MAX_STRUCTS 64            /* max struct definitions */
#define CC_MAX_FIELDS 32             /* max fields per struct */
#define CC_MAX_LABELS 128            /* local labels per function/top */
#define CC_MAX_LABEL_PATCHES 128     /* pending goto patches/label */
#define CC_MAX_TYPEDEFS 16            /* max source typedef aliases */
/* Keep the source-facing 32-signature budget after the active kernel callback
 * descriptor occupies one record in the shared graph. */
#define CC_MAX_RAW_FUNCTION_POINTER_SIGNATURES 33
#define CC_RAW_FUNCTION_POINTER_SIGNATURE_BASE CC_MAX_TYPEDEFS
#define CC_MAX_FUNCTION_POINTER_SIGNATURE_DEPTH 16
#if (CC_RAW_FUNCTION_POINTER_SIGNATURE_BASE + \
     CC_MAX_RAW_FUNCTION_POINTER_SIGNATURES) > 128
#error "function-pointer signature handles must fit in int8_t"
#endif

/* JIT and saved ELF each have 1 MiB for code and 8 MiB for data.
 * A saved program can call the REPL while it still owns its ELF lease. */
#define CC_JIT_CODE_BASE 0x02200000u
#define CC_JIT_DATA_BASE 0x02300000u

#define CC_AOT_CODE_BASE 0x01100000u
#define CC_AOT_DATA_BASE 0x01200000u /* 1 MB after code */

/* Token Types */
typedef enum {
  /* Keywords */
  CC_TOK_INT,
  CC_TOK_CHAR,
  CC_TOK_VOID,
  CC_TOK_U0,
  CC_TOK_U8,
  CC_TOK_U16,
  CC_TOK_U32,
  CC_TOK_I8,
  CC_TOK_I16,
  CC_TOK_I32,
  CC_TOK_FLOAT,
  CC_TOK_DOUBLE,
  CC_TOK_FLOAT4,
  CC_TOK_DOUBLE2,
  CC_TOK_IF,
  CC_TOK_ELSE,
  CC_TOK_WHILE,
  CC_TOK_FOR,
  CC_TOK_RETURN,
  CC_TOK_ASM,
  CC_TOK_BREAK,
  CC_TOK_CONTINUE,
  CC_TOK_STRUCT,
  CC_TOK_CLASS,
  CC_TOK_SIZEOF,
  CC_TOK_DO,
  CC_TOK_SWITCH,
  CC_TOK_CASE,
  CC_TOK_DEFAULT,
  CC_TOK_NEW,
  CC_TOK_DEL,
  CC_TOK_BOOL,
  CC_TOK_ENUM,
  CC_TOK_UNSIGNED,
  CC_TOK_TYPEDEF,
  CC_TOK_CONST,
  CC_TOK_STATIC,
  CC_TOK_VOLATILE,
  CC_TOK_REG,
  CC_TOK_NOREG,
  CC_TOK_LONG,
  CC_TOK_SHORT,
  CC_TOK_SIGNED,
  CC_TOK_U64,
  CC_TOK_I64,
  CC_TOK_EXTERN,
  CC_TOK_INLINE,
  CC_TOK_REGISTER,
  CC_TOK_RESTRICT,
  CC_TOK_GOTO,
  CC_TOK_ATTRIBUTE,

  /* Identifiers and literals */
  CC_TOK_IDENT,    /* variable/function names */
  CC_TOK_NUMBER,   /* integer literals */
  CC_TOK_FLIT,     /* float/double literals (1.5, .5, 1e10) */
  CC_TOK_STRING,   /* "string literals" */
  CC_TOK_CHAR_LIT, /* 'A' */

  /* Operators */
  CC_TOK_PLUS,
  CC_TOK_MINUS,
  CC_TOK_STAR,
  CC_TOK_SLASH,
  CC_TOK_PERCENT,
  CC_TOK_EQ,
  CC_TOK_EQEQ,
  CC_TOK_NE,
  CC_TOK_LT,
  CC_TOK_GT,
  CC_TOK_LE,
  CC_TOK_GE,
  CC_TOK_AND,
  CC_TOK_OR,
  CC_TOK_NOT,
  CC_TOK_BAND,
  CC_TOK_BOR,
  CC_TOK_BXOR,
  CC_TOK_BNOT,
  CC_TOK_SHL,
  CC_TOK_SHR,
  CC_TOK_PLUSEQ,
  CC_TOK_MINUSEQ,
  CC_TOK_STAREQ,
  CC_TOK_SLASHEQ,
  CC_TOK_PERCENTEQ,
  CC_TOK_ANDEQ,
  CC_TOK_OREQ,
  CC_TOK_XOREQ,
  CC_TOK_SHLEQ,
  CC_TOK_SHREQ,
  CC_TOK_PLUSPLUS,
  CC_TOK_MINUSMINUS,
  CC_TOK_AMP, /* & (address-of, also bitwise AND) */

  /* Delimiters */
  CC_TOK_LPAREN,
  CC_TOK_RPAREN,
  CC_TOK_LBRACE,
  CC_TOK_RBRACE,
  CC_TOK_LBRACK,
  CC_TOK_RBRACK,
  CC_TOK_SEMICOLON,
  CC_TOK_COMMA,
  CC_TOK_DOT,
  CC_TOK_ELLIPSIS,
  CC_TOK_ARROW,
  CC_TOK_COLON,
  CC_TOK_QUESTION,

  CC_TOK_EOF,
  CC_TOK_ERROR,
  CC_TOK_WIDE_NUMBER
} cc_token_type_t;

typedef struct {
  cc_token_type_t type;
  char text[CC_MAX_STRING]; /* holds idents & string content */
  int32_t int_value;
  uint32_t int_high; /* high word of CC_TOK_WIDE_NUMBER */
  int int_is_unsigned;
  double fval;     /* filled when type == CC_TOK_FLIT */
  int flit_bits;   /* 32 ('f'/'F' suffix) or 64 (no suffix) */
  int line;
} cc_token_t;

/* A checkpoint belongs to the current source. It excludes diagnostics. */
typedef struct {
    int pos;
    int line;
    cc_token_t cur;
    cc_token_t peek_buf;
    int has_peek;
} cc_lexer_checkpoint_t;

/* Symbol Table */

/* Symbol kind */
typedef enum {
  SYM_LOCAL,  /* local variable (EBP-relative) */
  SYM_PARAM,  /* function parameter (EBP+relative) */
  SYM_FUNC,   /* user-defined function */
  SYM_KERNEL, /* kernel binding (absolute address) */
  SYM_GLOBAL  /* global variable in data section */
} cc_sym_kind_t;

/* Type representation */
typedef enum {
  TYPE_INT,        /* 32-bit int */
  TYPE_CHAR,       /* 8-bit char */
  TYPE_VOID,       /* void (functions only) */
  TYPE_PTR,        /* pointer (any) */
  TYPE_INT_PTR,    /* int* */
  TYPE_CHAR_PTR,   /* char* */
  TYPE_STRUCT,     /* struct value (stack-allocated) */
  TYPE_STRUCT_PTR, /* pointer to struct */
  TYPE_FUNC_PTR,   /* int (*fn)(...) - function pointer */
  TYPE_FLOAT,      /* 32-bit IEEE-754 single (SSE scalar) */
  TYPE_DOUBLE,     /* 64-bit IEEE-754 double (SSE scalar) */
  TYPE_FLOAT4,     /* 4x float SIMD vector (16 bytes) */
  TYPE_DOUBLE2,    /* 2x double SIMD vector (16 bytes) */
  TYPE_FLOAT_PTR,  /* float* */
  TYPE_DOUBLE_PTR, /* double* */
  TYPE_UINT,       /* 32-bit unsigned int */
  TYPE_UINT_PTR,   /* unsigned int* */
  TYPE_SHORT,      /* signed 16-bit integer */
  TYPE_USHORT,     /* unsigned 16-bit integer */
  TYPE_SHORT_PTR,  /* signed 16-bit integer* */
  TYPE_USHORT_PTR, /* unsigned 16-bit integer* */
  TYPE_I64,        /* signed 64-bit integer */
  TYPE_U64,        /* unsigned 64-bit integer */
  TYPE_I64_PTR,    /* signed 64-bit integer* */
  TYPE_U64_PTR     /* unsigned 64-bit integer* */
} cc_type_t;

typedef struct {
  cc_type_t return_type;
  int return_struct_index;
  uint32_t return_const_qualifiers;
  int param_count;
  uint8_t param_types[CC_MAX_PARAMS];
  int8_t param_struct_indices[CC_MAX_PARAMS];
  int has_param_types;
  int is_variadic;
} cc_function_pointer_signature_t;

/* HolyC-style scalar spellings share the represented C types. */
#define TYPE_U0 TYPE_VOID
#define TYPE_U8 TYPE_CHAR
#define TYPE_U16 TYPE_USHORT
#define TYPE_U32 TYPE_UINT
#define TYPE_I8 TYPE_CHAR
#define TYPE_I16 TYPE_SHORT
#define TYPE_I32 TYPE_INT
#define TYPE_BOOL TYPE_INT

/* Symbol entry */
typedef struct {
  char name[CC_MAX_IDENT];
  cc_sym_kind_t kind;
  cc_type_t type;
  int32_t offset;   /* stack offset or code offset */
  uint32_t address; /* absolute address (kernel/func) */
  int param_count;  /* for functions */
  uint8_t param_types[CC_MAX_PARAMS]; /* fixed parameter types when known */
  /* Record identity for TYPE_STRUCT_PTR; callback-signature handle for a
   * file-scope TYPE_FUNC_PTR parameter; -1 when neither applies. */
  int8_t param_struct_indices[CC_MAX_PARAMS];
  int has_param_types; /* parsed prototype or definition supplied types */
  int function_signature_is_provisional; /* inferred from a local initializer */
  int is_variadic;     /* fixed parameters may be followed by ellipsis */
  int is_defined;   /* has function body been emitted? */
  int is_array;     /* stack-allocated array? */
  uint32_t const_qualifiers; /* low bit qualifies the object or array element */
  uint32_t return_const_qualifiers; /* pointed-to qualifiers of a callable result */
  cc_type_t function_pointer_return_type; /* declared result for named indirect calls */
  /* Retained callback signature for function-pointer arrays, or -1. */
  int function_pointer_signature_handle;
  int struct_index; /* record identity for struct values, pointers,
                       and callback results */
  int array_elem_size; /* element size for array subscript scaling */
  int array_object_size; /* complete fixed-array size before frame padding */
  cc_type_t array_elem_type; /* declared element type for fixed arrays */
  int array_rank; /* number of fixed-array dimensions, from 1 through 3 */
  /* For 3D arrays: array_dim2 is the size in bytes that each element of
   * the SECOND subscript advances by. For 2D and 1D arrays it is 0.
   * Example: char foo[A][B][C] sets array_elem_size = B*C and array_dim2
   * = C, so foo[i][j] adds i*B*C + j*C and foo[i][j][k] adds another k.*/
  int array_dim2;
  /* Compile-time integer constant value. Set for enum entries so they
   * can be used in array-size const-expressions and other contexts that
   * need a constant integer. The symbol type supplies width and signedness. */
  int     is_const_int;
  uint32_t const_int_low;
  uint32_t const_int_high;
} cc_symbol_t;

typedef struct {
  char name[CC_MAX_IDENT];
  cc_type_t type;
  int32_t offset;   /* byte offset within struct */
  int struct_index; /* if type is struct, which struct */
  int array_count;  /* >0 if this field is a fixed array */
  uint32_t const_qualifiers; /* low bit qualifies the member or array element */
  /* Retained callback signature, or -1 for other field types. */
  int function_pointer_signature_handle;
} cc_field_t;

typedef struct {
  char name[CC_MAX_IDENT];
  cc_field_t fields[CC_MAX_FIELDS];
  int field_count;
  int32_t total_size; /* total size in bytes (includes field padding) */
  int32_t align;      /* natural alignment in bytes */
  int is_complete;    /* 1 after full definition parsed, 0 for forward tag */
} cc_struct_def_t;

typedef enum {
  CC_PATCH_CODE_RELATIVE = 0,
  CC_PATCH_CODE_ABSOLUTE,
  CC_PATCH_DATA_ABSOLUTE
} cc_patch_kind_t;

typedef struct {
  uint32_t buffer_offset;  /* offset in the buffer selected by kind */
  char name[CC_MAX_IDENT]; /* target symbol name */
  cc_patch_kind_t kind;
} cc_patch_t;

typedef struct {
  char name[CC_MAX_IDENT];
  uint32_t code_offset;
  int is_defined;
  uint32_t patches[CC_MAX_LABEL_PATCHES];
  int patch_count;
} cc_label_t;

typedef enum {
  CC_CONTROL_LOOP,
  CC_CONTROL_SWITCH
} cc_control_kind_t;

typedef struct {
  cc_type_t type;
  int struct_index; /* which struct, if TYPE_STRUCT */
  int indirect_lvalue;
  cc_symbol_t *direct_lvalue_sym;
  cc_symbol_t *function_signature_sym;
  cc_symbol_t *function_signature_candidates[CC_MAX_PARAMS];
  int function_signature_count;
  int function_signature_handle;
  int function_signature_erased;
  int is_null_pointer_constant;
  int is_integer_constant_expression;
  uint32_t integer_constant_value;
  int integer_constant_is_unsigned;
  int simd_lane;
  /* Bit zero qualifies this object. Higher bits follow dereferences. */
  uint32_t const_qualifiers;
  /* After the first 3D subscript this stride becomes elem_size. */
  int dim2;
  /* Rank distinguishes a single-element row from its scalar. */
  int array_rank;
  int elem_size; /* element size for array subscripts */
  /* sizeof uses the full remaining row, even if the stride is smaller. */
  int array_object_size;
  /* Pointers alone cannot distinguish scalar and vector arrays. */
  cc_type_t array_elem_type;
} cc_expr_t;

typedef struct {
  int struct_index; /* set by cc_parse_type */
  cc_type_t base;
  int pointer_depth;
  int array_count;
  /* Bit zero qualifies this object. Higher bits follow dereferences. */
  uint32_t const_qualifiers;
  uint32_t base_const_qualifiers;
  int typedef_index;
} cc_declarator_t;

typedef enum {
    CC_SIGNATURE_ROLLBACK_PRESCAN_UNKNOWN,
    CC_SIGNATURE_ROLLBACK_UNTYPED_PROVISIONAL
} cc_signature_rollback_kind_t;

typedef struct {
    int symbol_index;
    cc_signature_rollback_kind_t kind;
    cc_type_t prior_type;
    int prior_struct_index;
    uint32_t prior_return_const_qualifiers;
} cc_signature_rollback_entry_t;


/* Symbols themselves are saved at the unused end of the symbol arena.
 * Each transaction records the original value only on the first write. */
typedef struct {
  int active;
  int checkpoint;
  int count;
  int indices[CC_MAX_SYMBOLS];
  uint32_t saved[(CC_MAX_SYMBOLS + 31) / 32];
} cc_symbol_snapshots_t;

typedef struct {
  int active;
  int count;
  cc_signature_rollback_entry_t entries[CC_MAX_SYMBOLS];
  uint32_t saved[(CC_MAX_SYMBOLS + 31) / 32];
} cc_signature_journal_t;

/* Compiler State */
typedef struct {
  /* Source */
  const char *source;
  int pos;
  int line;

  /* Current/peeked token */
  cc_token_t cur;
  cc_token_t peek_buf;
  int has_peek;

  /* Code generation */
  uint8_t *code;      /* code output buffer */
  uint32_t code_pos;  /* current write position in code */
  uint32_t code_base; /* base address of code in memory */

  /* Data section (string literals, globals) */
  uint8_t *data;      /* data output buffer */
  uint32_t data_pos;  /* current write position in data */
  uint32_t data_base; /* base address of data in memory */

  /* Symbol table */
  cc_symbol_t symbols[CC_MAX_SYMBOLS];
  int sym_count;
  /* Bucket links are one-based so a zeroed state has empty chains. */
  int sym_heads[1024];
  int sym_previous[CC_MAX_SYMBOLS];
  int sym_indexed;

  /* Struct definitions */
  cc_struct_def_t structs[CC_MAX_STRUCTS];
  int struct_count;

  /* Local scope tracking */
  int local_offset;     /* current stack offset for locals */
  int max_local_offset; /* deepest stack offset seen (most negative) */
  int scope_start;      /* symbol index at function start */
  int param_count;      /* params in current function */
  cc_type_t current_return_type; /* value type expected by return */
  uint32_t current_return_const_qualifiers;

  /* Forward reference patches */
  cc_patch_t patches[CC_MAX_PATCHES];
  int patch_count;

  /* Function/top-level labels for goto */
  cc_label_t labels[CC_MAX_LABELS];
  int label_count;

  /* `break` uses the innermost control. `continue` finds a loop. */
  uint32_t break_patches[CC_MAX_CONTROL_DEPTH][CC_MAX_BREAKS_PER_CONTROL];
  int break_counts[CC_MAX_CONTROL_DEPTH];
  cc_control_kind_t control_kinds[CC_MAX_CONTROL_DEPTH];
  uint32_t continue_targets[CC_MAX_CONTROL_DEPTH];
  int control_depth;
  int statement_depth;
  struct cc_switch_scope *switch_scope;
  /* Temporary parser storage uses the calling compiler's allocator. */
  void *(*allocate_scratch)(size_t bytes);
  void (*release_scratch)(void *pointer);

  /* Error state */
  int error;
  char error_msg[128];

  /* Entry point */
  uint32_t entry_offset; /* offset of main() in code */
  int has_entry;

  /* Mode */
  int jit_mode; /* 1 = JIT (execute), 0 = AOT (save) */

  /* Typedef aliases (global scope only) */
  char typedef_names[CC_MAX_TYPEDEFS][CC_MAX_IDENT];
  cc_type_t typedef_types[CC_MAX_TYPEDEFS];
  int typedef_struct_indices[CC_MAX_TYPEDEFS];
  int typedef_array_counts[CC_MAX_TYPEDEFS];
  uint32_t typedef_const_qualifiers[CC_MAX_TYPEDEFS];
  int typedef_function_pointer_signature_valid[CC_MAX_TYPEDEFS];
  cc_type_t typedef_function_pointer_return_types[CC_MAX_TYPEDEFS];
  int typedef_function_pointer_return_struct_indices[CC_MAX_TYPEDEFS];
  uint32_t typedef_function_pointer_return_const_qualifiers[CC_MAX_TYPEDEFS];
  int typedef_function_pointer_param_counts[CC_MAX_TYPEDEFS];
  uint8_t
      typedef_function_pointer_param_types[CC_MAX_TYPEDEFS][CC_MAX_PARAMS];
  int8_t typedef_function_pointer_param_struct_indices[CC_MAX_TYPEDEFS]
                                                       [CC_MAX_PARAMS];
  int typedef_function_pointer_has_param_types[CC_MAX_TYPEDEFS];
  int typedef_function_pointer_is_variadic[CC_MAX_TYPEDEFS];
  int typedef_count;

  /* Raw callback parameters need stable nested signatures on their owning
   * free-function symbols. Handles at or above the base select this pool;
   * smaller handles still name signature-bearing typedefs. */
  cc_function_pointer_signature_t
      raw_function_pointer_signatures[CC_MAX_RAW_FUNCTION_POINTER_SIGNATURES];
  int raw_function_pointer_signature_count;

  /* HolyC-style top-level / auto-main handling.
   * The parser auto-emits a trailing `call main` when a file has top-level
   * statements AND defines main() - so legacy programs can omit the
   * explicit `main();` call. These flags suppress the auto-call when the
   * top-level code already calls main itself (otherwise main runs twice).*/
  int in_top_level;            /* 1 while parsing top-level stmts */
  int main_called_top_level;   /* 1 if user called main() at top level */

  /* Parsing a second source must not change a suspended session. */
  cc_expr_t expr;
  cc_declarator_t declarator;
  int expression_depth;
  int sizeof_simd_row_depth;
  int grouped_simd_row_depth;
  cc_symbol_snapshots_t snapshots;
  cc_signature_journal_t signatures;
} cc_state_t;

/* Public API */

/**
 * cupidc_jit - Compile and immediately execute a .cc source file.
 *
 * @param path  VFS path to the .cc source file
*/
void cupidc_jit(const char *path);

/**
 * cupidc_jit_status - Compile and execute, returning success/failure.
 *
 * @param path  VFS path to the .cc source file
 * @return 0 on success, -1 on compile/load/run setup failure
*/
int cupidc_jit_status(const char *path);

/**
 * cupidc_aot - Compile a .cc source to an ELF32 binary on disk.
 *
 * @param src_path   VFS path to the .cc source file
 * @param out_path   VFS path for the output ELF binary
*/
void cupidc_aot(const char *src_path, const char *out_path);

/**
 * cupidc_dis - Compile a .cc source and disassemble generated code.
 *
 * @param src_path  VFS path to .cc source file
 * @param out_fn    Output callback (NULL uses kernel print)
*/
void cupidc_dis(const char *src_path, dis_output_fn out_fn);

/* The scanner owns expansion. The driver supplies writable source buffers
 * and releases each one through the same allocator as the scratch state. */
#define CC_PP_MAX_OUTPUT (1024u * 1024u)
#define CC_PP_MAX_EXE_FUNCS 128
typedef struct {
  char *(*read)(const char *path, int allow_empty);
  void *(*allocate)(size_t bytes);
  void (*release)(void *buffer);
} cc_source_io_t;

/* Write at most CC_PP_MAX_OUTPUT bytes including the terminator.
 * Return NULL on success or a static diagnostic on failure. */
const char *cc_expand_source(const cc_source_io_t *io, const char *path, int jit_mode,
                             char *out, int *exe_skipped);

void cc_lex_init(cc_state_t *cc, const char *source);
/* Consume into cc->cur. Use cc_lex_next when a copy must survive another read. */
cc_token_type_t cc_lex_advance(cc_state_t *cc);
cc_token_t cc_lex_next(cc_state_t *cc);
cc_token_t cc_lex_peek(cc_state_t *cc);
cc_token_type_t cc_lex_peek_type(cc_state_t *cc);

void cc_checkpoint_lexer(cc_state_t *cc, cc_lexer_checkpoint_t *checkpoint);
void cc_restore_lexer(cc_state_t *cc, const cc_lexer_checkpoint_t *checkpoint);
int cc_take_floating_literal(cc_state_t *cc, cc_token_t *token, int *negate);
uint64_t cc_integer_fp_bits(uint64_t magnitude, int is_unsigned, int is_double);
int cc_fp_literal_integer_value(double number, int negate, int is_unsigned,
                               uint32_t width, uint64_t *value);

void cc_parse_program(cc_state_t *cc);
void cc_error(cc_state_t *cc, const char *msg);

/* Shell i386 output. Word operators take EBX and EAX. Wide operators
 * take XMM1 and XMM0 and return the result type to the parser. */
void cc_emit_word_operation(cc_state_t *cc, cc_token_type_t op, cc_type_t operation_type);
cc_type_t cc_emit_wide_operation(cc_state_t *cc, cc_token_type_t op,
                                 cc_type_t left, cc_type_t right);

void cc_emit8(cc_state_t *cc, uint8_t b);
void cc_emit32(cc_state_t *cc, uint32_t v);
uint32_t cc_emit_jmp_placeholder(cc_state_t *cc);
uint32_t cc_emit_jcc_placeholder(cc_state_t *cc, uint8_t cond);
void cc_patch_jump(cc_state_t *cc, uint32_t patch_pos);
void cc_emit_add_esp(cc_state_t *cc, int32_t val);
void cc_emit_movzx_eax_al(cc_state_t *cc);
void cc_emit_integer_xmm_op(cc_state_t *cc, uint8_t opcode, int dest, int src);
void cc_emit_movd_from_xmm(cc_state_t *cc, int dest, int src);
void cc_emit_widen_word(cc_state_t *cc, cc_type_t type, int xmm);
void cc_emit_shift_right_wide_immediate(cc_state_t *cc, int xmm, int bits);
void cc_emit_accept_wide_result(cc_state_t *cc);
void cc_emit_wide_return(cc_state_t *cc);
void cc_emit_push_xmm_double(cc_state_t *cc, int xmm);
void cc_emit_movaps_xmm_xmm(cc_state_t *cc, int dst, int src);
void cc_emit_compare_xmm1_xmm0(cc_state_t *cc, int is_double, cc_token_type_t op);
void cc_emit_scalar_truth_xmm0(cc_state_t *cc, int is_double);

void cc_emit_fp_to_integer(cc_state_t *cc, cc_type_t target_type, cc_type_t source_type);
void cc_emit_mov_eax_imm(cc_state_t *cc, uint32_t val);
void cc_emit_push_imm(cc_state_t *cc, uint32_t val);
void cc_emit_sub_esp(cc_state_t *cc, uint32_t val);
void cc_emit_normalize_halfword(cc_state_t *cc, cc_type_t type);
void cc_emit_movss_xmm_esp(cc_state_t *cc, int xmm);
void cc_emit_movsd_xmm_esp(cc_state_t *cc, int xmm);
void cc_emit_sse_scalar_op(cc_state_t *cc, int is_double, uint8_t op_byte, int xmm_dst,
                               int xmm_src);
void cc_emit_convert_scalar_to_fp(cc_state_t *cc, cc_type_t source, cc_type_t target,
                                      int xmm);
void cc_emit_update_xmm0_scalar(cc_state_t *cc, int is_double, int decrement);
void cc_emit_update_xmm0_vector(cc_state_t *cc, cc_type_t vector_type, int decrement);

/* Code and data offsets are relative to the start of their own buffers. */
int cc_data_reserve(cc_state_t *cc, uint32_t bytes);
uint32_t cc_emit_data_bytes(cc_state_t *cc, const uint8_t *bytes, uint32_t n);
int cc_write_constant_bytes(cc_state_t *cc, uint32_t offset, uint32_t width,
                            uint64_t bits);
int cc_patch_data32(cc_state_t *cc, uint32_t offset, uint32_t value);
void cc_patch_code32(cc_state_t *cc, uint32_t offset, uint32_t value);
int cc_record_function_patch(cc_state_t *cc, const char *name, uint32_t offset,
                             cc_patch_kind_t kind);
/* A complete program must resolve every new patch. REPL lines can defer targets. */
void cc_resolve_function_patches(cc_state_t *cc, int first, int require_all);
void cc_labels_reset(cc_state_t *cc);
void cc_define_label(cc_state_t *cc, const char *name);
void cc_record_goto(cc_state_t *cc, const char *name, uint32_t patch_pos);
void cc_resolve_labels(cc_state_t *cc);

int cc_write_elf(cc_state_t *cc, const char *path);

void cc_sym_init(cc_state_t *cc);
void cc_sym_reindex(cc_state_t *cc);
cc_symbol_t *cc_sym_find(cc_state_t *cc, const char *name);
cc_symbol_t *cc_sym_add(cc_state_t *cc, const char *name, cc_sym_kind_t kind,
                        cc_type_t type);
int cc_register_kernel_bindings(cc_state_t *cc);
int cc_register_kernel_binding_legacy(
    cc_state_t *cc, const char *name, uint32_t address,
    int parameter_count, cc_type_t return_type);
int cc_register_kernel_binding(
    cc_state_t *cc, const char *name, uint32_t address,
    const cc_function_pointer_signature_t *signature);
int cc_retain_kernel_binding_callback_signature(
    cc_state_t *cc,
    const cc_function_pointer_signature_t *signature);

/*  *  REPL (HolyC-style interactive shell)
 **/

/* Persistent REPL state - lives until reboot or explicit reset */
typedef struct {
  cc_state_t *cc;          /* Persistent compiler state (symbols/code/data accumulate) */
  uint32_t stmt_count;     /* Counter for internal label generation */
  uint32_t code_committed; /* Bytes of code permanently committed */
  uint32_t data_committed; /* Bytes of data permanently committed */
  int sym_committed;       /* Number of symbols permanently committed */
  int struct_committed;    /* Number of structs permanently committed */
  cc_struct_def_t structs_committed[CC_MAX_STRUCTS];
  int typedef_committed;   /* Number of typedefs permanently committed */
  int raw_function_pointer_signature_committed;
  int patch_committed;     /* Number of patches permanently committed */
  int32_t last_answer;     /* Result of last expression (like TempleOS Fs->answer) */
  int last_answer_valid;   /* Whether last_answer holds a meaningful value */
  uint32_t last_eval_ms;   /* Last successful REPL execution time in milliseconds */
  int last_result_is_void; /* Last executed REPL statement returned void */
  int new_answer;          /* Prompt should display the last successful result */
  int active;              /* REPL initialized? */
} repl_state_t;

/**
 * repl_init - Initialize the persistent REPL state.
 * Called once at shell startup. Allocates cc_state_t, registers kernel bindings.
*/
void repl_init(void);

/**
 * repl_eval - Try to JIT-compile and execute a line as CupidC.
 *
 * @param line  The input line (will be copied internally)
 * @return 0 on success, -1 on compilation failure (caller should fall back)
*/
int repl_eval(const char *line);

/**
 * repl_consume_prompt_result - Fetch and clear the pending prompt result.
 *
 * @param value      Receives last answer when available
 * @param has_value  Receives 1 if answer should be printed, 0 for void/no value
 * @param elapsed_ms Receives elapsed execution time in milliseconds
 * @return 1 if a prompt result was pending, 0 otherwise
*/
int repl_consume_prompt_result(int32_t *value, int *has_value,
                               uint32_t *elapsed_ms);

/**
 * repl_reset - Wipe REPL state and reinitialize.
 * Frees the old compiler state, allocates fresh, re-registers bindings.
*/
void repl_reset(void);

/* Preserve completed records as well as the struct-table boundary. A failed
 * REPL line may fill an existing forward tag without adding a new entry. */
void cc_repl_checkpoint_structs(repl_state_t *state);
void cc_repl_restore_structs(repl_state_t *state);

/**
 * cc_parse_repl_line - Parse a single REPL line (statement, expression, or declaration).
 * Sets cc->has_entry and cc->entry_offset if code needs to be executed.
 * Sets *is_expr to 1 if the line was an expression (for auto-print).
 *
 * @param cc      Compiler state
 * @param is_expr Output: set to 1 if the line is an expression-statement
*/
void cc_parse_repl_line(cc_state_t *cc, int *is_expr);

#endif /* CUPIDC_H */
