/**
 * @file cupidc_tokens.cc
 * @brief Report diagnostics and consume shell CupidC tokens.
 *
 * The parser keeps the first error for the shell while sending subsequent
 * diagnostics to the serial console.
 */

#include "cupidc_parser.h"
#include "serial.h"

/* Error Handling */

void cc_error(cc_state_t *cc, const char *msg) {
    /* Log each failure to serial, but keep the first public diagnostic. Top-level
     * recovery clears cc->error temporarily and leaves error_msg as the record. */
    int line = cc->cur.line;
    if (line == 0)
        line = cc->line;
    serial_printf("[cupidc] error (line %d): %s\n", line, msg);
    if (cc->error)
        return;
    cc->error = 1;
    if (cc->error_msg[0] != '\0')
        return;

    /* Build error message */
    int i = 0;
    const char *prefix = "CupidC Error (line ";
    while (prefix[i] && i < 100) {
        cc->error_msg[i] = prefix[i];
        i++;
    }

    /* line number (already computed above) */
    char num[12];
    int ni = 0;
    if (line == 0) {
        num[ni++] = '0';
    } else {
        int tmp = line;
        char rev[12];
        int ri = 0;
        while (tmp > 0) {
            rev[ri++] = (char)('0' + tmp % 10);
            tmp /= 10;
        }
        while (ri > 0) {
            num[ni++] = rev[--ri];
        }
    }
    num[ni] = '\0';
    int j = 0;
    while (num[j] && i < 120) {
        cc->error_msg[i++] = num[j++];
    }

    const char *mid = "): ";
    j = 0;
    while (mid[j] && i < 120) {
        cc->error_msg[i++] = mid[j++];
    }

    j = 0;
    while (msg[j] && i < 126) {
        cc->error_msg[i++] = msg[j++];
    }
    cc->error_msg[i++] = '\n';
    cc->error_msg[i] = '\0';
}

/* Token Helpers */

cc_token_type_t cc_advance(cc_state_t *cc) {
    cc_token_type_t type = cc_lex_advance(cc);
    if (type == CC_TOK_ERROR)
        cc_error(cc, cc->cur.text[0] != '\0' ? cc->cur.text : "invalid token");
    return type;
}

cc_token_t cc_next(cc_state_t *cc) {
    cc_advance(cc);
    return cc->cur;
}

int cc_expect(cc_state_t *cc, cc_token_type_t type) {
    if (cc_advance(cc) != type) {
        const cc_token_t *tok = &cc->cur;
        /* Include the bad token's text and a numeric type tag so callers
         * can diagnose which token cupidc choked on. The previous bare
         * "unexpected token" was not actionable.*/
        char buf[96];
        int p = 0;
        const char *prefix = "unexpected token: '";
        while (prefix[p] && p < 19) {
            buf[p] = prefix[p];
            p++;
        }
        int t = 0;
        while (tok->text[t] && p < 90 && t < 64) {
            buf[p++] = tok->text[t++];
        }
        buf[p++] = '\'';
        buf[p++] = ' ';
        buf[p++] = '(';
        buf[p++] = 't';
        buf[p++] = 'y';
        buf[p++] = 'p';
        buf[p++] = 'e';
        buf[p++] = '=';
        /* Append type as decimal */
        int tt = (int)tok->type;
        char num[12];
        int n = 0;
        if (tt == 0) {
            num[n++] = '0';
        } else {
            int neg = 0;
            if (tt < 0) {
                neg = 1;
                tt = -tt;
            }
            char rev[12];
            int r = 0;
            while (tt > 0 && r < 11) {
                rev[r++] = (char)('0' + (tt % 10));
                tt /= 10;
            }
            if (neg)
                num[n++] = '-';
            while (r > 0)
                num[n++] = rev[--r];
        }
        for (int k = 0; k < n && p < 94; k++)
            buf[p++] = num[k];
        buf[p++] = ')';
        buf[p] = 0;
        cc_error(cc, buf);
        return 0;
    }
    return 1;
}

int cc_match(cc_state_t *cc, cc_token_type_t type) {
    if (cc_lex_peek_type(cc) == type) {
        cc_advance(cc);
        return 1;
    }
    return 0;
}

/* Store one C string literal, including every adjacent literal token.
 * Individual tokens stay bounded so lexer state remains compact, while the
 * joined string can use the compiler's full data section. */
uint32_t cc_emit_adjacent_string_literal(cc_state_t *cc, cc_token_t first) {
    uint32_t str_addr = cc->data_base + cc->data_pos;
    cc_token_t part = first;
    for (;;) {
        uint32_t length = (uint32_t)part.int_value;
        /* Keep one byte available for the final terminator at every step. */
        if (!cc_data_reserve(cc, length + 1u))
            return 0;
        for (uint32_t i = 0; i < length; i++) {
            cc->data[cc->data_pos++] = (uint8_t)part.text[i];
        }
        if (cc_lex_peek_type(cc) != CC_TOK_STRING)
            break;
        part = cc_next(cc);
    }
    cc->data[cc->data_pos++] = 0;
    return str_addr;
}

void cc_skip_attributes(cc_state_t *cc) {
    while (cc_lex_peek_type(cc) == CC_TOK_ATTRIBUTE) {
        cc_advance(cc);
        if (cc_lex_peek_type(cc) == CC_TOK_LPAREN) {
            int depth = 0;
            do {
                cc_token_t t = cc_next(cc);
                if (t.type == CC_TOK_LPAREN)
                    depth++;
                else if (t.type == CC_TOK_RPAREN)
                    depth--;
                else if (t.type == CC_TOK_EOF) {
                    cc_error(cc, "unterminated attribute");
                    return;
                }
            } while (depth > 0 && !cc->error);
        }
    }
}
