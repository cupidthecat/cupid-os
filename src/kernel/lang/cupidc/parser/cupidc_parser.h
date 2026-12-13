/**
 * @file cupidc_parser.h
 * @brief Connect the shell parser entry points and grammar rules.
 *
 * The top-level parser and block parser share token handling and dispatch to
 * the same declaration and statement routines.
 */

#ifndef CUPIDC_PARSER_H
#define CUPIDC_PARSER_H

#include "cupidc.h"

/* Report diagnostics and consume shell CupidC tokens. */
cc_token_type_t cc_advance(cc_state_t *cc);
cc_token_t cc_next(cc_state_t *cc);
int cc_expect(cc_state_t *cc, cc_token_type_t type);
int cc_match(cc_state_t *cc, cc_token_type_t type);
uint32_t cc_emit_adjacent_string_literal(cc_state_t *cc, cc_token_t first);
void cc_skip_attributes(cc_state_t *cc);

/* Parse inline x86 assembly and its operands. */
void cc_parse_asm_block(cc_state_t *cc);

/* Parse blocks, branches, loops and return statements. */
void cc_parse_statement(cc_state_t *cc);

/* Parse local declarations, array bounds and initializers. */
int cc_skip_brace_initializer(cc_state_t *cc);
int cc_declare_array(cc_state_t *cc, const char *name, cc_type_t type, int si, uint32_t qualifiers,
                     int alias_count, int local);
void cc_parse_static_local_declaration(cc_state_t *cc, cc_type_t type);
void cc_parse_declaration(cc_state_t *cc, cc_type_t type);

/* Scan function headers and compile function and method bodies. */
void cc_prescan_functions(cc_state_t *cc);
void cc_parse_function(cc_state_t *cc);
void cc_parse_class_method(cc_state_t *cc, int class_index, cc_type_t ret_type,
                           int ret_struct_index, uint32_t return_const_qualifiers,
                           const char *method_name);

#endif
