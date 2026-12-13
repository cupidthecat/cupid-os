/**
 * @file cupidc_pp_lex.cc
 * @brief Lex CupidC preprocessing tokens.
 *
 * Normalizes newlines, records line splices, and scans source and pasted
 * text into tokens with physical locations.
 */

#include "cupidc_pp_internal.h"

typedef struct {
    const pp_input_t *input;
    ctool_u32 position;
    ctool_u32 splice_index;
    ctool_u32 line;
    ctool_u32 column;
} pp_cursor_t;

typedef struct {
    ctool_c_pp_token_kind_t kind;
    ctool_u32 offset;
    ctool_u32 size;
    ctool_u32 line;
    ctool_u32 column;
    ctool_bool leading_space;
    ctool_bool at_line_start;
    ctool_bool header_name;
} pp_lexeme_t;

typedef struct {
    pp_cursor_t cursor;
    ctool_bool at_line_start;
    ctool_bool leading_space;
    ctool_u32 directive_state;
} pp_lexer_t;

static ctool_bool pp_raw_newline(const ctool_u8 *data, ctool_u32 size, ctool_u32 position,
                                 ctool_u32 *byte_count_out) {
    if (position >= size) {
        return CTOOL_FALSE;
    }
    if (data[position] == (ctool_u8)'\n') {
        *byte_count_out = 1u;
        return CTOOL_TRUE;
    }
    if (data[position] == (ctool_u8)'\r') {
        *byte_count_out = position + 1u < size && data[position + 1u] == (ctool_u8)'\n' ? 2u : 1u;
        return CTOOL_TRUE;
    }
    return CTOOL_FALSE;
}

ctool_status_t pp_normalize(pp_context_t *context, pp_input_t *input) {
    const ctool_u8 *raw = context->source->contents.data;
    ctool_u32 raw_size = context->source->contents.size;
    ctool_u32 raw_position = 0u;
    ctool_u32 output_size = 0u;
    ctool_u32 splice_count = 0u;
    ctool_u32 newline_size;
    ctool_u32 output_position = 0u;
    ctool_u32 splice_index = 0u;
    ctool_status_t status;

    while (raw_position < raw_size) {
        if (raw[raw_position] == (ctool_u8)'\\' &&
            pp_raw_newline(raw, raw_size, raw_position + 1u, &newline_size) == CTOOL_TRUE) {
            splice_count++;
            raw_position += 1u + newline_size;
        } else {
            if (pp_raw_newline(raw, raw_size, raw_position, &newline_size) == CTOOL_TRUE) {
                raw_position += newline_size;
            } else {
                raw_position++;
            }
            output_size++;
        }
    }
    if (output_size == 0xffffffffu) {
        pp_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PP_DIAG_LIMIT, 0u, 0u,
                "CupidC preprocessing input is too large");
        return CTOOL_ERR_OVERFLOW;
    }
    status = ctool_arena_alloc(ctool_job_arena(context->job), output_size + 1u, 1u,
                               (void **)&input->text);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, 0u, 0u,
                "CupidC preprocessing source storage limit exceeded");
        return status;
    }
    input->splice_offsets = (ctool_u32 *)0;
    if (splice_count != 0u) {
        status = ctool_arena_alloc_zero(
            ctool_job_arena(context->job), splice_count, (ctool_u32)sizeof(*input->splice_offsets),
            (ctool_u32)sizeof(ctool_u32), (void **)&input->splice_offsets);
        if (status != CTOOL_OK) {
            pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, 0u, 0u,
                    "CupidC preprocessing splice storage limit exceeded");
            return status;
        }
    }

    raw_position = 0u;
    while (raw_position < raw_size) {
        if (raw[raw_position] == (ctool_u8)'\\' &&
            pp_raw_newline(raw, raw_size, raw_position + 1u, &newline_size) == CTOOL_TRUE) {
            input->splice_offsets[splice_index] = output_position;
            splice_index++;
            raw_position += 1u + newline_size;
        } else if (pp_raw_newline(raw, raw_size, raw_position, &newline_size) == CTOOL_TRUE) {
            input->text[output_position] = '\n';
            output_position++;
            raw_position += newline_size;
        } else {
            input->text[output_position] = (char)raw[raw_position];
            output_position++;
            raw_position++;
        }
    }
    input->text[output_position] = '\0';
    input->size = output_position;
    input->splice_count = splice_count;
    return CTOOL_OK;
}

static void pp_cursor_init(pp_cursor_t *cursor, const pp_input_t *input) {
    cursor->input = input;
    cursor->position = 0u;
    cursor->splice_index = 0u;
    cursor->line = 1u;
    cursor->column = 1u;
}

static void pp_lexer_init(pp_lexer_t *lexer, const pp_input_t *input) {
    pp_cursor_init(&lexer->cursor, input);
    lexer->at_line_start = CTOOL_TRUE;
    lexer->leading_space = CTOOL_FALSE;
    lexer->directive_state = PP_LEXER_DIRECTIVE_NONE;
}

static void pp_cursor_sync(pp_cursor_t *cursor) {
    while (cursor->splice_index < cursor->input->splice_count &&
           cursor->input->splice_offsets[cursor->splice_index] == cursor->position) {
        cursor->line++;
        cursor->column = 1u;
        cursor->splice_index++;
    }
}

static ctool_bool pp_cursor_current(pp_cursor_t *cursor, char *character_out) {
    pp_cursor_sync(cursor);
    if (cursor->position >= cursor->input->size) {
        return CTOOL_FALSE;
    }
    *character_out = cursor->input->text[cursor->position];
    return CTOOL_TRUE;
}

static void pp_cursor_advance(pp_cursor_t *cursor) {
    char character;
    if (pp_cursor_current(cursor, &character) == CTOOL_FALSE) {
        return;
    }
    cursor->position++;
    if (character == '\n') {
        cursor->line++;
        cursor->column = 1u;
    } else {
        cursor->column++;
    }
}

static ctool_bool pp_cursor_peek(pp_cursor_t cursor, ctool_u32 distance, char *character_out) {
    ctool_u32 index;
    for (index = 0u; index < distance; index++) {
        if (pp_cursor_current(&cursor, character_out) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
        pp_cursor_advance(&cursor);
    }
    return pp_cursor_current(&cursor, character_out);
}

static ctool_bool pp_cursor_matches(pp_cursor_t cursor, const char *literal) {
    ctool_u32 index = 0u;
    char character;
    while (literal[index] != '\0') {
        if (pp_cursor_current(&cursor, &character) == CTOOL_FALSE || character != literal[index]) {
            return CTOOL_FALSE;
        }
        pp_cursor_advance(&cursor);
        index++;
    }
    return CTOOL_TRUE;
}

static ctool_bool pp_is_literal_start(pp_cursor_t cursor, ctool_u32 *prefix_size_out,
                                      char *quote_out) {
    char first;
    char second;
    char third;
    if (pp_cursor_peek(cursor, 0u, &first) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (first == '\'' || first == '"') {
        *prefix_size_out = 0u;
        *quote_out = first;
        return CTOOL_TRUE;
    }
    if ((first == 'L' || first == 'u' || first == 'U') &&
        pp_cursor_peek(cursor, 1u, &second) == CTOOL_TRUE && (second == '\'' || second == '"')) {
        *prefix_size_out = 1u;
        *quote_out = second;
        return CTOOL_TRUE;
    }
    if (first == 'u' && pp_cursor_peek(cursor, 1u, &second) == CTOOL_TRUE && second == '8' &&
        pp_cursor_peek(cursor, 2u, &third) == CTOOL_TRUE && third == '"') {
        *prefix_size_out = 2u;
        *quote_out = third;
        return CTOOL_TRUE;
    }
    return CTOOL_FALSE;
}

static ctool_u32 pp_punctuator_size(pp_cursor_t cursor) {
    static const char *const punctuators[] = {"%:%:", ">>=", "<<=", "...", "##", "->", "++", "--",
                                              "<<",   ">>",  "<=",  ">=",  "==", "!=", "&&", "||",
                                              "*=",   "/=",  "%=",  "+=",  "-=", "&=", "^=", "|=",
                                              "<:",   ":>",  "<%",  "%>",  "%:"};
    static const char singles[] = "[](){}.,&*+-~!/%<>=^|?:;#";
    ctool_u32 index;
    char character;
    for (index = 0u; index < (ctool_u32)(sizeof(punctuators) / sizeof(punctuators[0])); index++) {
        if (pp_cursor_matches(cursor, punctuators[index]) == CTOOL_TRUE) {
            ctool_u32 size = 0u;
            while (punctuators[index][size] != '\0') {
                size++;
            }
            return size;
        }
    }
    if (pp_cursor_current(&cursor, &character) == CTOOL_FALSE) {
        return 0u;
    }
    for (index = 0u; singles[index] != '\0'; index++) {
        if (character == singles[index]) {
            return 1u;
        }
    }
    return 0u;
}

static ctool_bool pp_lexeme_equal(const pp_input_t *input, const pp_lexeme_t *lexeme,
                                  const char *literal) {
    ctool_u32 index = 0u;
    while (literal[index] != '\0') {
        if (index >= lexeme->size || input->text[lexeme->offset + index] != literal[index]) {
            return CTOOL_FALSE;
        }
        index++;
    }
    return index == lexeme->size ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_status_t pp_next_token(pp_context_t *context, pp_lexer_t *lexer, pp_lexeme_t *lexeme,
                                    ctool_bool *have_token_out) {
    pp_cursor_t *cursor = &lexer->cursor;
    char character;
    char next;
    ctool_u32 prefix_size;
    char quote;
    ctool_u32 punctuator_size;
    ctool_u32 index;

    *have_token_out = CTOOL_FALSE;
    for (;;) {
        if (pp_cursor_current(cursor, &character) == CTOOL_FALSE) {
            return CTOOL_OK;
        }
        if (pp_is_space(character) == CTOOL_TRUE) {
            lexer->leading_space = CTOOL_TRUE;
            if (character == '\n') {
                lexer->at_line_start = CTOOL_TRUE;
                lexer->directive_state = PP_LEXER_DIRECTIVE_NONE;
            }
            pp_cursor_advance(cursor);
            continue;
        }
        if (character == '/' && pp_cursor_peek(*cursor, 1u, &next) == CTOOL_TRUE && next == '/') {
            lexer->leading_space = CTOOL_TRUE;
            pp_cursor_advance(cursor);
            pp_cursor_advance(cursor);
            while (pp_cursor_current(cursor, &character) == CTOOL_TRUE && character != '\n') {
                pp_cursor_advance(cursor);
            }
            continue;
        }
        if (character == '/' && pp_cursor_peek(*cursor, 1u, &next) == CTOOL_TRUE && next == '*') {
            ctool_u32 comment_line = cursor->line;
            ctool_u32 comment_column = cursor->column;
            ctool_bool closed = CTOOL_FALSE;
            lexer->leading_space = CTOOL_TRUE;
            pp_cursor_advance(cursor);
            pp_cursor_advance(cursor);
            while (pp_cursor_current(cursor, &character) == CTOOL_TRUE) {
                if (character == '*' && pp_cursor_peek(*cursor, 1u, &next) == CTOOL_TRUE &&
                    next == '/') {
                    pp_cursor_advance(cursor);
                    pp_cursor_advance(cursor);
                    closed = CTOOL_TRUE;
                    break;
                }
                if (character == '\n') {
                    lexer->at_line_start = CTOOL_TRUE;
                    lexer->directive_state = PP_LEXER_DIRECTIVE_NONE;
                }
                pp_cursor_advance(cursor);
            }
            if (closed == CTOOL_FALSE) {
                pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_LEXICAL, comment_line,
                        comment_column, "unterminated CupidC block comment");
                return CTOOL_ERR_INPUT;
            }
            continue;
        }
        break;
    }

    lexeme->offset = cursor->position;
    lexeme->line = cursor->line;
    lexeme->column = cursor->column;
    lexeme->leading_space = lexer->leading_space;
    lexeme->at_line_start = lexer->at_line_start;
    lexeme->header_name = CTOOL_FALSE;
    if (lexer->directive_state == PP_LEXER_DIRECTIVE_INCLUDE && character == '<') {
        pp_cursor_t header = *cursor;
        pp_cursor_advance(&header);
        while (pp_cursor_current(&header, &character) == CTOOL_TRUE && character != '\n' &&
               character != '>') {
            pp_cursor_advance(&header);
        }
        if (pp_cursor_current(&header, &character) == CTOOL_TRUE && character == '>') {
            pp_cursor_advance(&header);
            *cursor = header;
            lexeme->kind = CTOOL_C_PP_TOKEN_PUNCTUATOR;
            lexeme->header_name = CTOOL_TRUE;
        }
    }
    if (lexeme->header_name == CTOOL_FALSE) {
        (void)pp_cursor_current(cursor, &character);
    }
    if (lexeme->header_name == CTOOL_TRUE) {
        /* Header-name contents are not tokenized as comments or whitespace. */
    } else if (pp_is_literal_start(*cursor, &prefix_size, &quote) == CTOOL_TRUE) {
        for (index = 0u; index <= prefix_size; index++) {
            pp_cursor_advance(cursor);
        }
        for (;;) {
            if (pp_cursor_current(cursor, &character) == CTOOL_FALSE || character == '\n') {
                pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_LEXICAL, lexeme->line,
                        lexeme->column,
                        quote == '"' ? "unterminated CupidC string literal"
                                     : "unterminated CupidC character literal");
                return CTOOL_ERR_INPUT;
            }
            pp_cursor_advance(cursor);
            if (character == quote) {
                break;
            }
            if (character == '\\') {
                if (pp_cursor_current(cursor, &character) == CTOOL_FALSE || character == '\n') {
                    pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_LEXICAL, lexeme->line,
                            lexeme->column,
                            quote == '"' ? "unterminated CupidC string literal"
                                         : "unterminated CupidC character literal");
                    return CTOOL_ERR_INPUT;
                }
                pp_cursor_advance(cursor);
            }
        }
        lexeme->kind = quote == '"' ? CTOOL_C_PP_TOKEN_STRING : CTOOL_C_PP_TOKEN_CHARACTER;
    } else if (pp_is_alpha(character) == CTOOL_TRUE) {
        do {
            pp_cursor_advance(cursor);
        } while (pp_cursor_current(cursor, &character) == CTOOL_TRUE &&
                 pp_is_alnum(character) == CTOOL_TRUE);
        lexeme->kind = CTOOL_C_PP_TOKEN_IDENTIFIER;
    } else if (pp_is_digit(character) == CTOOL_TRUE ||
               (character == '.' && pp_cursor_peek(*cursor, 1u, &next) == CTOOL_TRUE &&
                pp_is_digit(next) == CTOOL_TRUE)) {
        pp_cursor_advance(cursor);
        while (pp_cursor_current(cursor, &character) == CTOOL_TRUE) {
            char previous = cursor->input->text[cursor->position - 1u];
            if (pp_is_alnum(character) == CTOOL_TRUE || character == '_' || character == '.') {
                pp_cursor_advance(cursor);
            } else if ((character == '+' || character == '-') &&
                       (previous == 'e' || previous == 'E' || previous == 'p' || previous == 'P')) {
                pp_cursor_advance(cursor);
            } else {
                break;
            }
        }
        lexeme->kind = CTOOL_C_PP_TOKEN_NUMBER;
    } else {
        punctuator_size = pp_punctuator_size(*cursor);
        if (punctuator_size == 0u) {
            pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_LEXICAL, lexeme->line, lexeme->column,
                    "invalid character in CupidC preprocessing input");
            return CTOOL_ERR_INPUT;
        }
        for (index = 0u; index < punctuator_size; index++) {
            pp_cursor_advance(cursor);
        }
        lexeme->kind = CTOOL_C_PP_TOKEN_PUNCTUATOR;
    }
    lexeme->size = cursor->position - lexeme->offset;
    if (lexeme->header_name == CTOOL_TRUE) {
        lexer->directive_state = PP_LEXER_DIRECTIVE_NONE;
    } else if (lexeme->at_line_start == CTOOL_TRUE && lexeme->kind == CTOOL_C_PP_TOKEN_PUNCTUATOR &&
               (pp_lexeme_equal(cursor->input, lexeme, "#") == CTOOL_TRUE ||
                pp_lexeme_equal(cursor->input, lexeme, "%:") == CTOOL_TRUE)) {
        lexer->directive_state = PP_LEXER_DIRECTIVE_MARKER;
    } else if (lexer->directive_state == PP_LEXER_DIRECTIVE_MARKER &&
               lexeme->kind == CTOOL_C_PP_TOKEN_IDENTIFIER &&
               pp_lexeme_equal(cursor->input, lexeme, "include") == CTOOL_TRUE) {
        lexer->directive_state = PP_LEXER_DIRECTIVE_INCLUDE;
    } else {
        lexer->directive_state = PP_LEXER_DIRECTIVE_NONE;
    }
    lexer->at_line_start = CTOOL_FALSE;
    lexer->leading_space = CTOOL_FALSE;
    *have_token_out = CTOOL_TRUE;
    return CTOOL_OK;
}

static ctool_bool pp_raw_directive_marker(const pp_token_t *token) {
    return token->at_line_start == CTOOL_TRUE && token->kind == CTOOL_C_PP_TOKEN_PUNCTUATOR &&
                   ((token->spelling.size == 1u && token->spelling.data[0] == '#') ||
                    (token->spelling.size == 2u && token->spelling.data[0] == '%' &&
                     token->spelling.data[1] == ':'))
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static void pp_record_directive_following_lines(const pp_input_t *input, pp_token_t *tokens,
                                                ctool_u32 token_count) {
    ctool_u32 position = 0u;
    ctool_u32 token_index = 0u;
    ctool_u32 splice_index = 0u;
    ctool_u32 physical_line = 1u;
    pp_token_t *pending = (pp_token_t *)0;
    for (;;) {
        while (splice_index < input->splice_count &&
               input->splice_offsets[splice_index] == position) {
            physical_line++;
            splice_index++;
        }
        while (token_index < token_count &&
               tokens[token_index].spelling.data == input->text + position) {
            if (pp_raw_directive_marker(&tokens[token_index]) == CTOOL_TRUE) {
                pending = &tokens[token_index];
            }
            token_index++;
        }
        if (position == input->size || input->text[position] == '\n') {
            if (pending != (pp_token_t *)0) {
                pending->following_physical_line = physical_line + 1u;
                pending = (pp_token_t *)0;
            }
            if (position == input->size) {
                break;
            }
            physical_line++;
        }
        position++;
    }
}

ctool_status_t pp_tokenize(pp_context_t *context, const pp_input_t *input,
                                  pp_token_t **tokens_out, ctool_u32 *token_count_out) {
    pp_lexer_t lexer;
    pp_lexeme_t lexeme;
    ctool_bool have_token;
    ctool_u32 token_count = 0u;
    ctool_u32 index;
    pp_token_t *tokens = (pp_token_t *)0;
    ctool_status_t status;

    *tokens_out = (pp_token_t *)0;
    *token_count_out = 0u;
    pp_lexer_init(&lexer, input);
    for (;;) {
        status = pp_next_token(context, &lexer, &lexeme, &have_token);
        if (status != CTOOL_OK || have_token == CTOOL_FALSE) {
            break;
        }
        if (token_count == PP_TOKEN_LIMIT) {
            pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_LIMIT, lexeme.line, lexeme.column,
                    "CupidC preprocessing token limit exceeded");
            return CTOOL_ERR_LIMIT;
        }
        token_count++;
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (token_count == 0u) {
        return CTOOL_OK;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), token_count,
                                    (ctool_u32)sizeof(*tokens), (ctool_u32)sizeof(void *),
                                    (void **)&tokens);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, 0u, 0u,
                "CupidC preprocessing token storage limit exceeded");
        return status;
    }

    pp_lexer_init(&lexer, input);
    for (index = 0u; index < token_count; index++) {
        status = pp_next_token(context, &lexer, &lexeme, &have_token);
        if (status != CTOOL_OK || have_token == CTOOL_FALSE) {
            pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_LIMIT, 0u, 0u,
                    "CupidC preprocessing tokenization became inconsistent");
            return status != CTOOL_OK ? status : CTOOL_ERR_INTERNAL;
        }
        tokens[index].kind = lexeme.kind;
        tokens[index].spelling.data = input->text + lexeme.offset;
        tokens[index].spelling.size = lexeme.size;
        tokens[index].location.path = context->path;
        tokens[index].location.line = lexeme.line;
        tokens[index].location.column = lexeme.column;
        tokens[index].physical_location = tokens[index].location;
        tokens[index].pack_alignment = 0u;
        tokens[index].following_physical_line = 0u;
        tokens[index].leading_space = lexeme.leading_space;
        tokens[index].at_line_start = lexeme.at_line_start;
        tokens[index].header_name = lexeme.header_name;
        tokens[index].location_presumed = CTOOL_FALSE;
    }
    pp_record_directive_following_lines(input, tokens, token_count);
    *tokens_out = tokens;
    *token_count_out = token_count;
    return CTOOL_OK;
}
