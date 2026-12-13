/**
 * @file cupidasm_lex.cc
 * @brief Read CupidASM tokens and number spellings.
 *
 * Scans one source line at a time, classifies literals, names, and
 * punctuation, and preserves token locations for diagnostics.
 */

#include "cupidasm_internal.h"

ctool_bool asm_character_is_alpha(char character) {
    return ((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
            character == '_' || character == '.')
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool asm_character_is_digit(char character) {
    return character >= '0' && character <= '9' ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool asm_character_is_alnum(char character) {
    return asm_character_is_alpha(character) == CTOOL_TRUE ||
                   asm_character_is_digit(character) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static char asm_lower(char character) {
    if (character >= 'A' && character <= 'Z') {
        return (char)(character + ('a' - 'A'));
    }
    return character;
}

ctool_bool asm_string_equal(ctool_string_t left, ctool_string_t right) {
    ctool_u32 index;
    if (left.size != right.size) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < left.size; index++) {
        if (left.data[index] != right.data[index]) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

ctool_bool asm_string_equal_folded(ctool_string_t left, ctool_string_t right) {
    ctool_u32 index;
    if (left.size != right.size) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < left.size; index++) {
        if (asm_lower(left.data[index]) != asm_lower(right.data[index])) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

ctool_bool asm_string_equal_case(ctool_string_t value, const char *literal) {
    ctool_u32 size = 0u;
    ctool_u32 index;
    while (literal[size] != '\0') {
        size++;
    }
    if (value.size != size) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < size; index++) {
        if (asm_lower(value.data[index]) != asm_lower(literal[index])) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_status_t asm_parse_number(ctool_string_t spelling, ctool_u64 *value_out) {
    ctool_u32 base = 10u;
    ctool_u32 index = 0u;
    ctool_u32 end = spelling.size;
    ctool_u64 value = 0ull;
    if (spelling.size >= 2u && spelling.data[0] == '0' &&
        (spelling.data[1] == 'x' || spelling.data[1] == 'X')) {
        base = 16u;
        index = 2u;
    } else if (spelling.size >= 2u && (spelling.data[spelling.size - 1u] == 'b' ||
                                       spelling.data[spelling.size - 1u] == 'B')) {
        base = 2u;
        end--;
    }
    if (index == end) {
        return CTOOL_ERR_INPUT;
    }
    while (index < end) {
        ctool_u32 digit;
        char character = spelling.data[index];
        if (character >= '0' && character <= '9') {
            digit = (ctool_u32)(character - '0');
        } else if (character >= 'a' && character <= 'f') {
            digit = 10u + (ctool_u32)(character - 'a');
        } else if (character >= 'A' && character <= 'F') {
            digit = 10u + (ctool_u32)(character - 'A');
        } else {
            return CTOOL_ERR_INPUT;
        }
        if (digit >= base || value > (ASM_U64_MAX - (ctool_u64)digit) / (ctool_u64)base) {
            return CTOOL_ERR_OVERFLOW;
        }
        value = value * (ctool_u64)base + (ctool_u64)digit;
        index++;
    }
    *value_out = value;
    return CTOOL_OK;
}

ctool_status_t asm_tokenize_line(asm_context_t *context, const char *line_text,
                                        ctool_u32 line_size, ctool_u32 line_number,
                                        asm_token_t *tokens, ctool_u32 token_capacity,
                                        ctool_u32 *count_out) {
    ctool_u32 position = 0u;
    ctool_u32 count = 0u;
    while (position < line_size) {
        ctool_u32 start;
        char character = line_text[position];
        if (character == ' ' || character == '\t' || character == '\r') {
            position++;
            continue;
        }
        if (character == ';') {
            break;
        }
        if (count == token_capacity) {
            asm_fail(context, CTOOL_ERR_LIMIT, CTOOL_ASM_DIAG_LIMIT, line_number, position + 1u,
                     "too many tokens on Cupid ASM source line");
            return CTOOL_ERR_LIMIT;
        }
        tokens[count].line = line_number;
        tokens[count].column = position + 1u;
        tokens[count].number = 0ull;
        if (character == '%' && position + 1u < line_size &&
            asm_character_is_alpha(line_text[position + 1u]) == CTOOL_TRUE) {
            start = position + 1u;
            position += 2u;
            while (position < line_size &&
                   asm_character_is_alnum(line_text[position]) == CTOOL_TRUE) {
                position++;
            }
            tokens[count].kind = ASM_TOKEN_PREPROCESSOR;
            tokens[count].text.data = line_text + start;
            tokens[count].text.size = position - start;
        } else if (asm_character_is_alpha(character) == CTOOL_TRUE) {
            start = position;
            position++;
            while (position < line_size &&
                   asm_character_is_alnum(line_text[position]) == CTOOL_TRUE) {
                position++;
            }
            tokens[count].kind = ASM_TOKEN_IDENT;
            tokens[count].text.data = line_text + start;
            tokens[count].text.size = position - start;
        } else if (asm_character_is_digit(character) == CTOOL_TRUE) {
            ctool_status_t status;
            start = position;
            position++;
            while (position < line_size &&
                   asm_character_is_alnum(line_text[position]) == CTOOL_TRUE) {
                position++;
            }
            tokens[count].kind = ASM_TOKEN_NUMBER;
            tokens[count].text.data = line_text + start;
            tokens[count].text.size = position - start;
            status = asm_parse_number(tokens[count].text, &tokens[count].number);
            if (status != CTOOL_OK) {
                asm_fail(context, status, CTOOL_ASM_DIAG_LEXICAL, line_number, start + 1u,
                         "invalid numeric literal");
                return status;
            }
        } else if (character == '\'') {
            ctool_u64 value;
            start = position;
            position++;
            if (position == line_size) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_LEXICAL, line_number, start + 1u,
                         "unterminated character literal");
                return CTOOL_ERR_INPUT;
            }
            if (line_text[position] == '\\') {
                position++;
                if (position == line_size) {
                    asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_LEXICAL, line_number,
                             start + 1u, "unterminated character literal escape");
                    return CTOOL_ERR_INPUT;
                }
                switch (line_text[position]) {
                    case '0':
                        value = 0ull;
                        break;
                    case 'n':
                        value = 10ull;
                        break;
                    case 'r':
                        value = 13ull;
                        break;
                    case 't':
                        value = 9ull;
                        break;
                    case '\\':
                        value = 92ull;
                        break;
                    case '\'':
                        value = 39ull;
                        break;
                    case '"':
                        value = 34ull;
                        break;
                    default:
                        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_LEXICAL, line_number,
                                 position + 1u, "unsupported character literal escape");
                        return CTOOL_ERR_INPUT;
                }
            } else {
                value = (ctool_u64)(ctool_u8)line_text[position];
            }
            position++;
            if (position >= line_size || line_text[position] != '\'') {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_LEXICAL, line_number, start + 1u,
                         "character literal must contain exactly one character");
                return CTOOL_ERR_INPUT;
            }
            position++;
            tokens[count].kind = ASM_TOKEN_NUMBER;
            tokens[count].number = value;
            tokens[count].text.data = line_text + start;
            tokens[count].text.size = position - start;
        } else if (character == '"') {
            start = position + 1u;
            position++;
            while (position < line_size && line_text[position] != '"') {
                if (line_text[position] == '\\') {
                    position++;
                    if (position == line_size) {
                        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_LEXICAL, line_number,
                                 start, "unterminated Cupid ASM string escape");
                        return CTOOL_ERR_INPUT;
                    }
                }
                position++;
            }
            if (position == line_size) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_LEXICAL, line_number, start,
                         "unterminated Cupid ASM string literal");
                return CTOOL_ERR_INPUT;
            }
            tokens[count].kind = ASM_TOKEN_STRING;
            tokens[count].text.data = line_text + start;
            tokens[count].text.size = position - start;
            position++;
        } else {
            tokens[count].text.data = line_text + position;
            tokens[count].text.size = 1u;
            if (character == ',') {
                tokens[count].kind = ASM_TOKEN_COMMA;
            } else if (character == ':') {
                tokens[count].kind = ASM_TOKEN_COLON;
            } else if (character == '(') {
                tokens[count].kind = ASM_TOKEN_LEFT_PAREN;
            } else if (character == ')') {
                tokens[count].kind = ASM_TOKEN_RIGHT_PAREN;
            } else if (character == '[') {
                tokens[count].kind = ASM_TOKEN_LEFT_BRACKET;
            } else if (character == ']') {
                tokens[count].kind = ASM_TOKEN_RIGHT_BRACKET;
            } else if (character == '+') {
                tokens[count].kind = ASM_TOKEN_PLUS;
            } else if (character == '-') {
                tokens[count].kind = ASM_TOKEN_MINUS;
            } else if (character == '*') {
                tokens[count].kind = ASM_TOKEN_STAR;
            } else if (character == '~') {
                tokens[count].kind = ASM_TOKEN_TILDE;
            } else if ((character == '<' || character == '>') && position + 1u < line_size &&
                       line_text[position + 1u] == character) {
                tokens[count].kind =
                    character == '<' ? ASM_TOKEN_SHIFT_LEFT : ASM_TOKEN_SHIFT_RIGHT;
                tokens[count].text.size = 2u;
                position++;
            } else if (character == '$') {
                if (position + 1u < line_size && line_text[position + 1u] == '$') {
                    tokens[count].kind = ASM_TOKEN_SECTION_BASE;
                    tokens[count].text.size = 2u;
                    position++;
                } else {
                    tokens[count].kind = ASM_TOKEN_CURRENT;
                }
            } else {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_LEXICAL, line_number,
                         position + 1u, "unsupported character in Cupid ASM source");
                return CTOOL_ERR_INPUT;
            }
            position++;
        }
        count++;
    }
    *count_out = count;
    return CTOOL_OK;
}
